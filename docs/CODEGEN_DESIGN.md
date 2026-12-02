# WebAssembly code generation

## Scope and entry points

`imp_compile` compiles the existing imperative-language AST to a WebAssembly binary module. The implementation uses C++17 and the standard library. The public library entry point is `imp::generateWasm(const Program&)`, returning a byte vector. `runtime/run_wasm.js` instantiates that module and calls a selected exported routine.

The executable pipeline is implemented in `src/tools/compile.cpp`.

```text
source -> lexer -> parser -> original AST validation/lowering
       -> semantic analysis and optional optimization
       -> final lowering -> .wasm -> WebAssembly engine
```

The first lowering validates the original AST before optimizations can discard a branch or declaration. With optimizations enabled, the final tree is lowered again. With `--no-optimize`, the first binary is retained after successful semantic analysis. Compilation errors occur before opening the output file.

## Decisions based on the available project

The repository's progress reports select WebAssembly. Existing samples establish 1-based array indexing, reference semantics for user-defined structures, inclusive reversed ranges, real-to-integer rounding, boolean-to-number conversion, recursion, forward declarations and sizeless array parameters.

The original `Project I.pdf` referenced by earlier files is absent from this workspace. The supplied lectures explain compilation techniques. The following language details are explicit implementation decisions where the available project leaves room for interpretation.

| Detail | Implemented rule |
|---|---|
| Integer width | Signed 64-bit, matching the lexer and AST literal representation |
| Primitive defaults | `0`, `0.0`, `false` |
| Aggregate defaults | Allocate a fresh object and recursively initialize its contents |
| Real to integer | Round to nearest, with halfway values away from zero, then trap if outside `i64` |
| Integer to boolean | Accept 0 and 1, fail at runtime for other values |
| Real to boolean | Compilation error |
| Logical evaluation | Evaluate both operands from left to right |
| Range evaluation | Evaluate both bounds once on loop entry |
| Range direction | `low .. high` includes both endpoints, `reverse` iterates high to low |
| Empty range | `low > high` executes zero iterations in either direction |
| Loop variable | Read-only binding local to the loop |
| Array iteration | Copy the current element value into the loop binding, including reference values |
| Print | Space-separated primitive values, followed by a newline |
| Aggregate equality | Compare object addresses after structural type compatibility checks |
| Type aliases | Resolve to their structural type |
| Missing return | Runtime failure when execution reaches the end of a non-void routine |

These rules should be compared with the full language specification if that file becomes available.

## Backend types and lexical binding

| Language type | WASM value type | Heap slot |
|---|---|---|
| `integer` | `i64` | 8 bytes |
| `real` | `f64` | 8 bytes |
| `boolean` | `i32` containing 0 or 1 | First 4 bytes of an 8-byte slot |
| Array reference | `i32` byte address | First 4 bytes of an 8-byte slot |
| Record reference | `i32` byte address | First 4 bytes of an 8-byte slot |
| Void routine result | No value | No slot |

The backend keeps resolved `Type` objects and `Binding` entries. Bindings distinguish globals, function locals, type names, record fields and loop variables. A stack of maps implements lexical lookup and duplicate-declaration checks. Locals from different source blocks receive distinct machine indices.

Type definitions retain their local declaration environment. An inner variable with the same spelling therefore does not change the interpretation of a size or field initializer written in an outer type definition. Previous fields are available to later field initializers. Actual field values are represented by temporary locals during object initialization.

All routine headers are registered before their bodies are emitted. A routine referenced by a global initializer can have its signature registered lazily. Forward declarations merge into one routine. Signature checks compare structural types, presence of array bounds and literal integer bounds, recursively through aggregates. Equivalence of arbitrary dynamic size expressions is not proved. Parameter-dependent bounds are resolved in the declaration's parameter environment, and the definition supplies the runtime checks.

Global variables are bound in source order and initialized by the module start function in source order. Reading or assigning a global before its initializer finishes raises a runtime error, including access through a routine called during initialization.

The previous analyzer exposes diagnostics and statistics, while its type tables are private and incomplete for fields and arrays. The backend therefore resolves the types required for instruction selection and checks operations, fields, indices, conditions, calls and conversions during lowering.

## Expression and statement mapping

| AST construct | Generated behavior |
|---|---|
| Literal | Typed constant instruction |
| Local/global variable | `local.get` / `global.get` |
| Primitive assignment | Expression, conversion, `local.set` / `global.set` |
| Field or element read | Address calculation and typed `load` |
| Field or element write | Address calculation, converted value and typed `store` |
| Binary expression | Left operand, right operand, typed operation |
| Call | Converted arguments followed by `call` |
| Ignored non-void call result | `drop` |
| Return | Converted value when present, then `return` |
| If | Boolean expression followed by `if`, optional `else`, `end` |
| While | Outer exit `block`, inner `loop`, conditional exit and back branch |
| Numeric for | Cached bounds, inclusive endpoint check, increment or decrement |
| Array for | Cached object/length and indexed element loads |
| Print | Evaluate into temporary locals, invoke typed host output functions, end line |

Mixed integer/real arithmetic promotes integer operands to `f64`. Integer division truncates toward zero. Integer remainder uses the signed WASM instruction. Addition, subtraction and multiplication wrap modulo 2^64. Integer division by zero and signed-division overflow trap. Floating-point operations follow WASM `f64` behavior.

The loop endpoint is checked before incrementing or decrementing. This avoids wrapping the induction variable at the maximum or minimum integer value.

## Memory layout

An array reference addresses an 8-byte `i64` length header. The first element starts at byte offset 8. Element `i` has address `base + 8 * i`, with `1 <= i <= length` checked first. `.size` loads the header and is read-only.

A record contains consecutive 8-byte slots in field declaration order. Field `k`, numbered from zero, starts at `base + 8 * k`. A nested aggregate slot contains the address of a separately allocated object. Every default-created aggregate receives fresh nested objects.

Assignments, arguments and returns copy references. Array element types and record field sequences are checked structurally. Sized array parameters check the actual outer length in the callee, where size expressions can refer to its parameters. Explicitly typed array initializers and returns check the outer length in the target type's declaration environment. An inferred variable keeps the returned reference without re-evaluating the callee's size expression in the caller. Sized variable assignments compare the old and new object lengths. Sizeless arrays can receive initialized references and can be used as parameters or results. Length checks are for the outer array at these boundaries; nested aggregate shapes are not recursively checked at runtime.

The bump allocator begins at address 8 and grows linear memory by 64 KiB pages. The declared maximum is 4096 pages, or 256 MiB. Size calculations use `i64` before narrowing to memory addresses. Individual allocations remain live until the module instance is discarded.

## Module format and host ABI

The binary starts with the standard WASM magic and version 1 header. Sections are emitted in standard order. Function types precede imports and declarations. Globals, memory, exports, start and function bodies follow.

`WasmBinary.h` encodes unsigned LEB128 indices/lengths and signed LEB128 constants. Floating-point constants are emitted little-endian. Each function body declares its locals before instructions and records its encoded byte size.

| Function index | Import/helper | Signature |
|---|---|---|
| 0 | `env.print_integer` | `(i64) -> void` |
| 1 | `env.print_real` | `(f64) -> void` |
| 2 | `env.print_boolean` | `(i32) -> void` |
| 3 | `env.print_end` | `() -> void` |
| 4 | `env.fail` | `(i32) -> void` |
| 5 | allocator | `(i64) -> i32` |
| 6 | checked element address | `(i32, i64) -> i32` |
| 7 | rounding conversion | `(f64) -> i64` |
| 8 onward | User routines | Source signatures mapped to WASM |

Each user routine is exported under its source name. The start function initializes globals when the instance is created. A custom section named `imp.signatures` stores a JSON map of exported source signatures for command-line argument conversion. This section does not affect WASM execution.

For `N` source globals, WASM global index 0 holds the heap cursor, indices 1 through `N` hold their values, and indices `N + 1` through `2N` hold `i32` initialization flags. A successful initializer sets its flag to 1. Every source global access checks that flag first; error code 7 reports access before initialization.

The host accumulates one output row between print calls and `print_end`. `i64` crosses the JavaScript boundary as `BigInt`. Integer CLI arguments are range-checked before the call. Boolean CLI arguments accept `true`, `false`, `0` and `1`. The CLI constructs only primitive arguments.

## Corrections to semantic analysis

The integration fixes the raw-pointer/`unique_ptr` reinterpretation in declaration processing, preserves record fields during type cloning and gives record checks their own scope. Inferred local variable types are retained. Conversion compatibility follows the implemented assignment rules. Repeated analysis clears previous state.

Unused-variable elimination scans expression and type references in the subtree. It removes only unused literal initializers whose conversion is proven harmless by matching the declared primitive type. Calls, allocations, indexed reads, arithmetic that may trap and potentially failing conversions are retained. This conservative treatment preserves observable behavior.

Integer folding uses unsigned intermediate bit patterns to obtain the same wrapping results as WASM. Division or remainder involving the minimum integer and -1 is left for the runtime. Unary negation of the minimum integer is also left for the runtime, avoiding C++ signed overflow.

## Validation and limitations

`tests/codegen_tests.js` builds actual modules in a temporary directory. Successful programs must pass `WebAssembly.validate`, instantiate and produce expected output and return values. Error cases exercise compilation and runtime diagnostics. Every case runs with optimizations disabled and enabled. The recheck on 23 November 2026 passed 142 checks (71 scenarios in two modes), plus 55 lexer and 104 parser checks through `scripts/build.ps1`.

Verified examples include recursive and mutually recursive functions, all existing executable sample features, reference mutation, nested records, arrays of records, multidimensional arrays, dynamic sizes, empty arrays/ranges, memory growth, lexical type environments, conversion boundaries, and optimizer preservation of side effects and traps.

The implementation has a sequential heap with instance-wide lifetime. The engine bounds the call stack. Missing non-void returns are checked dynamically. Output supports primitive values. Debug line mappings and a WAT output mode are future extensions. The CMake configuration is supplied, while the local verification used the direct PowerShell build with Clang 14.0.6 and Node.js 26.4.0.

## References

The supplied lecture 09, pages 16 and 20–27, informs the AST-to-stack-instruction mapping. Lecture 10, pages 3–7 and 15–20, explains heap/stack separation and calls. Lecture 08, pages 5–6 and 11, motivates preserving side effects during optimization. Lectures 11 and 12 provide comparison with Python's object execution model and LLVM's typed representation.

The binary encoding follows the official WebAssembly specification. No implementation fragments were copied from it. [WebAssembly binary format](https://webassembly.github.io/spec/core/binary/index.html), [instruction encoding](https://webassembly.github.io/spec/core/binary/instructions.html).
