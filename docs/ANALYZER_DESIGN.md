# Semantic Analyzer Design Decisions

This document explains the architecture and implementation choices made for the semantic analysis stage of the Onet Compili compiler. Like `docs/LEXER_DESIGN.md` and `docs/PARSER_DESIGN.md`, this records our own decisions and reasoning, not copied material.

The semantic analyzer is built on top of the parser's AST and performs **two main functions**:
1. **Semantic validation** (non-modifying checks)
2. **Code optimization** (AST transformations)

## 0. Architecture Overview

The analyzer is implemented as a multi-phase visitor over the AST:

```
Phase 1: Symbol Table Construction
         ↓
Phase 2: Semantic Checks (errors/warnings)
         ↓
Phase 3: Optimizations (AST modifications)
```

The design follows the "separate passes" approach rather than doing everything in one traversal. This makes each phase simpler to understand and test independently, at the cost of multiple tree walks.

## 1. Symbol Table: Scope-based with Parent Pointers

Symbol resolution uses a **scope tree** where each `Scope` object maintains:
- A map of local symbols (variables, types, routines)
- A pointer to its enclosing scope

Lookups walk up the parent chain. This handles:
- Global declarations (top-level scope)
- Routine parameters and local variables (routine scope)
- Nested blocks like `if`, `while`, `for` (block scopes)
- Shadowing (inner scope names hide outer ones)

`Symbol` entries track:
- `kind`: Variable | Type | Routine
- Usage information (`isUsed`, `isInitialized`) for dead code detection
- Type information for checking
- For routines: parameter types, return type, and a pointer to the body (needed for potential inlining)

Why not a flat symbol table? Because the language allows:
```
var x is 10
routine foo() is
    var x is 20  // shadows the global x
    print x      // prints 20, not 10
end
```

## 2. Two-Pass Declaration Processing

**First pass**: Register all top-level declarations (var, type, routine) in the global scope. This allows forward references:
```
routine isEven(n: integer): boolean  // forward declaration
routine isOdd(n: integer): boolean is
    return isEven(n - 1)  // uses isEven before its body appears
end
```

**Second pass**: Process routine bodies, building nested scopes and registering local declarations.

Consequence: A forward-declared routine can be called from anywhere below its header, matching samples like `10_forward_declaration_mutual_recursion.imp`.

## 3. Implemented Semantic Checks (Non-Modifying)

### 3.1 Declarations Before Use
Every variable/type/routine reference is checked against the symbol table. Errors reported:
- Undeclared identifier
- Using a type name where a variable is expected (or vice versa)
- Calling a non-routine

### 3.2 Correct Keyword Usage
- `return` must appear inside a routine → Error if `currentRoutine_ == nullptr`
- Return value presence must match routine signature:
  - `return expr` in void routine → Error
  - `return` (no value) in non-void routine → Error
- (Note: `break` is not in the grammar yet, so no check implemented)

### 3.3 Type Checking
Implemented checks:
- Variable initialization: `var x: integer is 3.14` → Type mismatch warning
- Assignment: `x := expr` → Check that `expr`'s type matches `x`'s declared type
- Routine call arguments:
  - Argument count must match parameter count
  - Argument types should match parameter types (warnings, not errors, to allow limited type coercion in a future stage)
- Return type: `return expr` → `expr`'s type must match routine's return type

`inferType(expr)` walks the expression and returns its inferred type. Limitations:
- Only handles primitive types (integer, real, boolean) and named types
- Does not resolve field types in records (would need full type resolution)
- Binary/unary operations return a simplified type (e.g., `1 + 2` returns `integer`)

`checkTypesCompatible()` performs structural equality for types:
- Primitives: exact match on `primitiveKind`
- Named types: name equality
- Arrays: element types must be compatible (size not checked, matching language semantics)
- Records: field-by-field comparison

### 3.4 Array Bound Checking
Limited to **constant indices**: if `arr[i]` where `i` is an integer literal, check that `i >= 0`. Negative indices generate an error.

Full bounds checking (upper bound) would require:
- Tracking array sizes from type declarations
- Resolving the array's type from its expression
- Propagating size constraints through assignments

This is implemented for the common case (literal indices) but not for variable indices, matching the "where possible" qualifier in the assignment.

### 3.5 Unused Variable Warnings
Every symbol tracks `isUsed`. After analysis, if a variable was declared but never read, a warning is generated. This is done before optimization so the warning shows up even if the optimizer later removes the variable.

## 4. Implemented Optimizations (AST-Modifying)

### 4.1 Constant Expression Simplification
`isConstantExpression()` checks if an expression tree contains only literals. If yes, `simplifyConstantExpression()` evaluates it at compile time:
- `5 + 3 * 2` → `11` (respecting precedence from the parser)
- `3 < 5` → `true`
- `10 > 20` → `false`
- `not true` → `false`

Supported operations:
- Arithmetic: `+`, `-`, `*`, `/`, `%`
- Comparisons: `<`, `<=`, `>`, `>=`, `=`, `/=`
- Boolean: `and`, `or`, `xor`, `not`
- Unary sign: `+`, `-`

Division/modulo by zero is **not** evaluated (the expression is left unoptimized) to avoid introducing compile-time errors for code that might not execute.

### 4.2 Branch Simplification
If an `if` statement's condition is a boolean literal:
- `if true then A else B end` → replace entire `if` with statements `A`
- `if false then A else B end` → replace entire `if` with statements `B` (or remove entirely if no `else`)

This interacts well with constant folding: after folding turns `if 3 < 5 then` into `if true then`, branch simplification can remove the test.

Current limitation: The simplified branch body is marked but not yet spliced into the parent statement list. A complete implementation would replace the `If` node with its chosen branch's statements.

### 4.3 Unreachable Code Removal
Statements after a `return` in the same block are unreachable:
```
routine foo(): integer is
    return 1
    print 42  // removed
    var x is 5  // removed
end
```

The optimizer scans each routine body and, upon finding a `return`, removes all subsequent statements in that block.

Limitations:
- Only handles direct `return`, not `return` inside nested `if`/`while`
- Does not track definite returns (e.g., `if` with returns in both branches)

### 4.4 Unused Variable Removal
After checking `isUsed` for every variable symbol, declarations of unused variables are removed from the AST. This applies to:
- Local variables
- Global variables (if never referenced by any routine)

Interaction with other optimizations: If constant folding+inlining eliminates a variable's only use, it becomes unused and is then removed.

### 4.5 Function Inlining (Not Fully Implemented)
Planned but not completed in this version. The infrastructure exists:
- Routine bodies are stored in symbols
- `tryInlineFunction()` stub exists
- Would replace a call `foo(args)` with a copy of `foo`'s body, substituting parameters with arguments

Reason for incompleteness: Inline requires:
1. Cloning the routine's body AST
2. Substituting parameter names with argument expressions
3. Handling variable name conflicts (renaming locals if they collide)
4. Converting routine `return` into assignment to a temporary

This is complex enough that we prioritized other optimizations for the initial version. The design allows adding it later without architectural changes.

## 5. Error Reporting

Like the lexer and parser stages, semantic errors carry `(message, line, column)` and format as:
```
error at LINE:COL: MESSAGE
warning at LINE:COL: MESSAGE
```

Errors stop compilation. Warnings are informational and do not prevent code generation.

Design choice: **All semantic checks run before optimization**. Errors are reported on the original, unoptimized AST. This means error messages reference the code the user wrote, not a transformed version.

## 6. Multi-Phase vs. Single-Pass

Why three separate phases?

| Phase | Purpose | Mutates AST? |
|-------|---------|--------------|
| 1: Symbol Table | Populate scopes, handle forward declarations | No |
| 2: Checks | Validate semantics, report errors | No |
| 3: Optimize | Transform code | Yes |

Alternative: A single-pass "syntax-directed" analyzer that builds symbols, checks semantics, and optimizes all at once.

Advantages of multi-phase:
- Each phase is independently testable
- Errors are reported on the original tree (not mid-optimization)
- Optimization can be disabled without changing check code

Disadvantage: More tree traversals (3x walk cost). At this project's scale, that cost is negligible.

## 7. What's Deliberately Out of Scope

This stage does **not** include:
- **Control flow analysis** beyond simple "statement after return". A full CFG would detect:
  - "Non-void routine doesn't return on all paths" (we only check if there's *any* return)
  - Definite assignment before use (we warn if initialization is missing, but don't track control flow)
- **Advanced type inference**: Types are taken from declarations, not inferred from usage.
- **Sophisticated inlining heuristics**: No cost model for when to inline (function size, call frequency).
- **Loop optimizations**: No strength reduction, loop unrolling, or invariant hoisting.

These are left for a potential future stage (or for the capstone project if we continue). The current implementation focuses on catching **obvious errors** and performing **safe, simple optimizations** that demonstrate the analyzer's role in a real compiler pipeline.

## 8. Testing Strategy

The `tests/` directory includes purpose-built semantic test files:
- `semantic_test_01_constant_folding.imp`: Arithmetic and comparison folding
- `semantic_test_02_unused_vars.imp`: Variable usage tracking
- `semantic_test_03_branch_simplification.imp`: Constant condition elimination
- `semantic_test_04_unreachable_code.imp`: Statement removal after `return`
- `semantic_test_05_undeclared_variable.imp`: Error case: missing declaration
- `semantic_test_06_return_outside_routine.imp`: Error case: `return` at top level
- `semantic_test_07_type_checking.imp`: Valid type usage
- `semantic_test_08_array_bounds.imp`: Negative index error

The `analyze` tool runs all phases and reports:
- Diagnostic messages (errors/warnings)
- Optimization statistics (how many of each optimization were applied)
- The final (possibly optimized) AST

This allows comparing the AST before and after optimization to verify correctness.

## 9. Integration with Existing Stages

The analyzer depends on:
- `Lexer` for tokenizing (indirectly, via the tokens in the AST nodes)
- `Parser` for the AST structure (`Program`, `Stmt`, `Expr`, `TypeNode`)

The analyzer **modifies the AST in place**. Later stages (code generation to WASM) will work on the optimized tree. If we need the original tree for debugging, we can:
- Disable optimizations (`analyze --no-optimize`)
- Clone the tree before optimization (not implemented, but straightforward)

This matches the design of real compilers: GCC/Clang perform optimizations on IR, LLVM runs passes in sequence, and the final pass generates machine code from the transformed representation.

## 10. Known Limitations and Future Work

1. **Incomplete type system**: Records and arrays are only partially checked. Full field resolution would require a "type environment" that maps record types to their field signatures.
2. **No data flow analysis**: We don't track definite initialization or detect "use of uninitialized variable" beyond checking if an initializer was provided.
3. **Optimization incompleteness**: Function inlining is stubbed, not implemented. Loop optimizations are not attempted.
4. **No "may-alias" analysis**: We assume variables don't alias. This is safe for now (the language has no pointers), but matters if we add reference semantics.
5. **Warnings only, not errors, for type mismatches**: We chose to warn rather than error on some type issues (e.g., argument type mismatches) to allow limited implicit conversions. A stricter language definition might make these errors.

Each of these is a deliberate scope cut for this milestone, not an oversight.

---

This document, like the AST and the parser before it, is original work written for this project. It records our design and explains the rationale behind each choice.
