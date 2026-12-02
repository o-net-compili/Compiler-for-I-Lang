# Parser design decisions

This is the sibling of `docs/LEXER_DESIGN.md`: it records the grammar this
parser actually implements and every place a judgment call had to be made
because `Project I.pdf` doesn't pin something down (or because the sample
programs in `samples/` disagree with the most literal reading of the
spec). Written in the same spirit: nothing here is copied from anywhere,
these are our own decisions, made explicit so they can be defended.

The parser is **hand-written recursive descent**, one function per
production, built on top of `Lexer::tokenize()` (the buffered token
stream - see `docs/LEXER_DESIGN.md` point 6 for why that form was picked
for the parser specifically).

## 0. The grammar implemented here (EBNF)

```
Program         : { ( VariableDecl | TypeDecl | RoutineDecl ) Separator }

VariableDecl    : "var" Identifier ( ":" Type [ "is" Expression ]
                                    | "is" Expression )

TypeDecl        : "type" Identifier "is" Type

Type            : PrimitiveType | ArrayType | RecordType | Identifier
PrimitiveType   : "integer" | "real" | "boolean"
ArrayType       : "array" "[" [ Expression ] "]" Type
RecordType      : "record" { VariableDecl Separator } "end"

RoutineDecl     : "routine" Identifier "(" [ Parameters ] ")" [ ":" Type ]
                   ( "is" Body "end" | "=>" Expression | <empty> )
Parameters      : Parameter { "," Parameter }
Parameter       : Identifier ":" Type

Body            : { (VariableDecl | TypeDecl | Statement) Separator }

Statement       : Assignment | RoutineCallStatement | WhileLoop | ForLoop
                | IfStatement | ReturnStatement | PrintStatement

Assignment      : ModifiablePrimary ":=" Expression
RoutineCallStatement : Identifier "(" [ Expression { "," Expression } ] ")"
WhileLoop       : "while" Expression "loop" Body "end"
ForLoop         : "for" Identifier "in" Range [ "reverse" ] "loop" Body "end"
Range           : Expression [ ".." Expression ]
IfStatement     : "if" Expression "then" Body [ "else" Body ] "end"
ReturnStatement : "return" [ Expression ]
PrintStatement  : "print" Expression { "," Expression }

Expression      : Relation { ( "and" | "or" | "xor" ) Relation }
Relation        : [ "not" ] Simple [ RelOp Simple ]
RelOp           : "<" | "<=" | ">" | ">=" | "=" | "/="
Simple          : Factor { ( "+" | "-" ) Factor }
Factor          : Summand { ( "*" | "/" | "%" ) Summand }
Summand         : [ ( "+" | "-" ) ] ( "(" Expression ")" | Primary )
Primary         : IntegerLiteral | RealLiteral | "true" | "false"
                | RoutineCallExpr | ModifiablePrimary

RoutineCallExpr : Identifier "(" [ Expression { "," Expression } ] ")"
ModifiablePrimary : Identifier { "." Identifier | "[" Expression "]" }

Separator       : one or more of ( Newline | ";" )
```

`Expression -> Relation -> Simple -> Factor -> Summand -> Primary` is the
precedence chain named in the lecture ("Recursive descent parser:
example" slide, `Expr -> Term -> Factor` there); the actual names
(`Simple`/`Factor`/`Summand`) and which operators sit at which level are
this project's, not copied from the slide.

## 1. Why one struct per node category, not an OOP hierarchy

`src/parser/Ast.h` has three "kinds" of node - `Expr`, `TypeNode`, `Stmt`
- each a single struct with an enum `kind` tag and a handful of fields
that are only meaningful for some kinds (e.g. `Expr::intValue` is unused
except when `kind == IntLiteral`). This mirrors the choice already made
(and defended) for `Token` in `src/lexer/Token.h`/`SOURCES.md`: the
language has a small, fixed set of node shapes, so a tagged struct with
unused fields is simpler and requires no virtual dispatch, visitor
pattern, or `dynamic_cast`. The tradeoff (wasted memory for unused
fields, no compiler-enforced exhaustiveness the way a `std::variant` +
`std::visit` would give) is the same one already accepted for `Token`,
for the same reason: at this scale, it's less code and easier to read
than the alternative.

`Stmt` specifically merges *declarations and statements* into one node
type, because the grammar itself does: a routine `Body` is
`{ VariableDecl | TypeDecl | Statement }` - a flat, ordered list where a
`var` can appear between two statements (every sample with local
variables does exactly this). `Program`-level items reuse the same
`Stmt` type too (restricted to `VarDecl`/`TypeDecl`/`RoutineDecl` - the
parser enforces that, the type system doesn't need to) rather than
inventing a near-identical second type just for the top level.

## 2. Assignment vs. routine-call-statement vs. a bare `ModifiablePrimary`

A `Statement` that starts with an `Identifier` could be:
- `foo(args)` - a routine call statement,
- `x := expr`, `p.x := expr`, `arr[i] := expr` - an assignment, with an
  arbitrarily long `.field`/`[index]` chain before the `:=`.

Resolved with one token of lookahead, exactly like the lexer resolves
`.`/`..`/real literals: parse the identifier, and if the very next token
is `(`, commit to a call; otherwise parse the full `ModifiablePrimary`
chain and then *require* `:=` to follow. A `ModifiablePrimary` on its own
(e.g. a bare `p.x` with nothing after it) is therefore a syntax error -
the grammar has no "expression statement" other than a call, so this is
intentional, not an oversight. `parseIdentifierExpr()` is shared between
statement parsing and `Primary` parsing (a call and a `ModifiablePrimary`
are valid in both contexts) so this disambiguation logic lives in exactly
one place.

## 3. `ForLoop`'s `Range` unifies the numeric and array-iteration forms

The samples use the identical shape `for Identifier in X loop ... end`
for two semantically different things:

- a numeric range: `for i in 1 .. 10 reverse loop` (`06`),
- iterating an array's elements directly: `for element in arr loop` (`09`).

Rather than two separate `ForLoop` productions, `Range` is generalized to
`Expression [ ".." Expression ]`: a single `Expression` is the
array-iteration form (`rangeEnd` stays null - see `Stmt::rangeEnd`'s
doc comment in `Ast.h`), and `Expression ".." Expression` is the numeric
range form. Both share one `ForLoop` production and one AST shape.

`reverse` is placed **after** the range and before `loop`
(`1 .. arr.size reverse loop`, sample `14`) because that is where every
sample places it, without exception. This wasn't independently
rediscovered from a grammar reference (`Project I.pdf` isn't available
in this repository, only the samples and the lecture material are) - it
is read directly off the corpus that already anchors the lexer's design
decisions.

## 4. `not` sits as a prefix on `Relation`, not its own precedence tier

`var c is not a` (sample `11`) needs `not` to be parseable as a prefix
operator. It is attached at the `Relation` level: `Relation : ["not"]
Simple [RelOp Simple]`. Consequence: `not` binds to one `Relation` only,
so negating a compound boolean expression needs explicit parentheses
(`not (a and b)`, not `not a and b` - the latter parses as `(not a) and
b`). This mirrors how the lexer stage already flagged "extended `not`"
as one of the three grammar gaps found during the idea defense
(`docs/LEXER_DESIGN.md`'s reference to `Lab1_defence.pdf` slide 9); the
lexer stage only had to recognize the keyword, this stage had to decide
where it binds, and this is the narrowest choice that parses every
sample.

## 5. Unary sign lives on `Summand`, not folded into the literal

`docs/LEXER_DESIGN.md`'s answer to "does the lexer read `-5` as one
token?" is no: `+`/`-` are always standalone tokens, deliberately
matching the grammar's own `[Sign] IntegerLiteral` rule, which treats the
sign as a separate syntactic element handled during parsing, not scanning.
This parser honors that split at `Summand`: `Summand : [Sign] ( "("
Expression ")" | Primary )`, applied to either a parenthesized expression
or a `Primary` - so both `-x` and `-(a + b)` parse, a small
generalization beyond "sign directly on a literal" that costs nothing
extra to implement and removes an arbitrary restriction.

## 6. Newline/semicolon separators: required after an item, runs collapse

Per `docs/LEXER_DESIGN.md` point 3, the lexer always emits `Newline` and
leaves it to the parser to decide where it's a separator. The spec says
declarations are "separated from each other by new line characters or by
semicolons", so the parser enforces exactly that:

- After every declaration, body item (statement / local declaration) and
  record field, `expectItemEnd()` requires the next token to be a
  `Newline`, a `;`, `Eof`, or a token that closes the enclosing list
  (`end`, or `else` inside the then-branch of an `if`).
- Any *run* of separators (blank lines, `;;`, a trailing `;` before `end`)
  is then collapsed by `skipSeparators()`.

Consequences:

| Input | Result |
|---|---|
| `x := 1` newline `y := 2` | OK |
| `x := 1; y := 2` | OK |
| `if a then x := 1 else x := 2 end` (one line) | OK - `else`/`end` close the list |
| `x := 1 y := 2` | error: `expected a new line or ';' after statement, got 'Identifier'` |
| `routine r() => a < b < c` | error at the second `<` (a relation has at most one comparison) |

An earlier version accepted zero separators. That was changed because it
made errors confusing: leftovers of a bad statement were re-read as the
start of the *next* item, so e.g. `var x is 1.` reported
"expected a declaration" instead of pointing at the stray `.`. Newlines are
still significant inside expressions, too: an expression ends at the end of
its line, which is what makes `return` (no value) followed by a statement on
the next line unambiguous.

## 7. `RoutineDecl` forward declarations

`routine isEven(n: integer): boolean` with nothing after the header
(sample `10`, resolved with `routine isOdd` calling it before its real
definition appears later in the file) has no `is`/`=>` at all - the
header is the whole declaration. Recognized when, right after the
optional `: Type`, the next token is a separator or `Eof` rather than
`is`/`=>`; anything else there is a syntax error. `RoutineBodyKind` has
three variants (`Block`, `ExpressionBody`, `ForwardDeclaration`) so the
rest of the compiler (once it exists) can tell a forward declaration
apart from a routine that legitimately does nothing (`is` / `end` with an
empty body, which parses fine as `Block` with an empty `body` vector).

## 8. A known, deliberate gap: `samples/01_routine_call_print.imp`

`samples/01_routine_call_print.imp` opens with a bare line, `a.b.c.d`,
before any declaration. That is a perfectly valid *lexical* sample (the
lexer test suite only checks it tokenizes without error - chained dotted
access was exactly what that file was written to exercise, per
`defense_lexer/README.md`), but it is **not** a valid top-level `Program`
under the grammar above: `Program` only admits
`VariableDecl | TypeDecl | RoutineDecl`, and a bare `ModifiablePrimary`
is neither - it's a fragment of a `Statement`, and `Statement`s only
exist inside a routine `Body`.

This parser rejects that file (syntax error at line 1, "expected a
declaration"), and `tests/parser_tests.cpp` asserts exactly that instead
of silently skipping the file or special-casing it away. The file itself
is left untouched, since it remains a correct, useful lexer-stage sample
and changing it isn't this stage's call to make. This is the same kind
of gap-finding the project already has a track record of doing out loud
(see the three gaps `docs/LEXER_DESIGN.md` references from the idea
defense, and the fourth one it adds itself, `//` comments) - this is
simply the next one, found one stage later.

## 9. Error reporting

Like `LexerError`, `ParserError` carries `(message, line, column)` and
formats as `syntax error at LINE:COL: MESSAGE`. Every `expect(kind,
what)` call reports both what was expected and what was actually found
(`tokenKindToString` of the offending token), reusing the lexer's own
token-kind-to-string table rather than inventing a second one. Like the
lexer, this parser stops at the first syntax error rather than
attempting multi-error recovery - the same "intentionally simple for the
first version" tradeoff `docs/LEXER_DESIGN.md` section 5 already made for
lexical errors, made here for the same reason.

## 10. What's deliberately out of scope here

This stage checks **syntax only**. It does not check that a called
routine exists, that types are used consistently, that a variable is
declared before use, or that `.size` is only ever used on an array (the
parser treats `arr.size` exactly like any other `.field` access - see
`ExprKind::FieldAccess` - because syntactically that's exactly what it
is; teaching the compiler that `.size` is special is a semantic-analysis
concern, not a parsing one, matching how `docs/LEXER_DESIGN.md` already
treats `.size` as a lexical non-issue). All of that is left for the
semantic-analysis stage that follows this one.
