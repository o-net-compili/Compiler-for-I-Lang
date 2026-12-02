# Third-party sources and references

Policy: code in `src/lexer/` and `src/parser/` is original, written by
hand for this project's specific grammar (`Project I.pdf`). Nothing was
copied verbatim from an external website or repository. This file exists
to be transparent about which *general techniques* the implementation
follows, and will be kept up to date if any future code in this
repository is adapted from an external source (with an exact link and
the exact fragment used).

## Course lecture material (provided by the course, not an external site)

`2026 CC BS3 02 Lexical Analysis.pdf` — "Compiler Construction: Practical
Introduction", Lecture 2, Eugene Zouev, Innopolis University, Fall 2026.
This is the course's own teaching material, supplied by the user, not a
third-party internet source — listed here anyway for full transparency
about what shaped the design:

| What was used | Where (this repo) | Slide(s) |
|---|---|---|
| General shape of a hand-written scanner: a `switch` on the current character, `get()`/lookahead-style helpers, one `case` per operator/delimiter, no scanner-generator tooling | `src/lexer/Lexer.cpp`, `nextToken()` | Slide 21 ("Scanner implementation (1)") |
| Recognizing keywords via a hash table (`text -> code`) rather than a chain of `strcmp`/`if-else` | `src/lexer/Keywords.h` (implemented with `std::unordered_map`, not a hand-rolled hash function like the slide's Dragon Book example) | Slides 19, 24 ("Scanner Generator", "Scanner implementation (4)") |
| `Token` as a plain struct with common attributes (code/kind, source span, literal value, source text) instead of an OOP class hierarchy — chosen because this language only has two literal kinds (integer, real), so the "simple struct" variant fits, not the "advanced OOP" one also shown on the same slide | `src/lexer/Token.h` | Slide 27 ("Token Representation (1)"); the OOP alternative on slide 28 was considered and not used |
| Two lexer/parser integration models ("get token on demand" vs. "buffer the whole token stream") | `src/lexer/Lexer.h`, both `nextToken()` and `tokenize()` are exposed | Slides 30, 32 ("Classic Case (1)/(2)") |
| Comments and whitespace treated as non-semantic and dropped by the scanner | `src/lexer/Lexer.cpp`, `skipWhitespaceAndComments()` | Slides 12–15 |

No line of code was transcribed from these slides — only the architectural
ideas listed above. All identifiers, the concrete `TokenKind` enum, the
`..`/`.`/real-literal disambiguation, the newline-as-separator handling, and
the CMake/test setup are specific to this project's grammar and were not
present in the lecture material.

`2026 CC BS3 03 Syntax Analysis.pdf` — Lecture 3, "Syntax Analysis", same
course/instructor/semester. Supplied by the user, listed for the same
transparency reason:

| What was used | Where (this repo) | Slide(s) |
|---|---|---|
| Hand-written recursive-descent parsing: one parsing function per non-terminal, each non-terminal on the right-hand side of a rule becomes a call to its function | `src/parser/Parser.cpp`, every `parse*()` function | Slide 28 ("Recursive descent parsing: Common rules") |
| Converting left recursion (`Expr -> Expr + Term`) to the iterative EBNF form (`Expr -> Term {+\|- Term}`) before writing the recursive-descent code | `src/parser/Parser.cpp`, the `while (checkAny(...))` loops in `parseExpression`/`parseRelation`/`parseSimple`/`parseFactor`, and `finishModifiablePrimaryChain`'s loop | Slides 22–24 ("Recursive descent parser: example", the fourth/fifth approaches) |
| Precedence via a chain of non-terminals, each level handling one operator tier and delegating to the next for its operands (`Expr -> Term -> Factor` on the slide) | `src/parser/Parser.cpp`, `parseExpression -> parseRelation -> parseSimple -> parseFactor -> parseSummand -> parsePrimary` | Slide 27 ("Syntax analysis: a grammar for expressions", "the third approach") |
| Building a tree as parsing proceeds (`mkBinTree`/`mkUnaryTree` on the slide) rather than only recognizing the input | `src/parser/Ast.h`, `src/parser/Parser.cpp` (`makeExpr`, `bin->lhs`/`bin->rhs` assembly) | Slide 24 ("Recursive descent parser: example", the `Tree parseExpr()` version) |
| Two lexer/parser integration models; the buffered-token-stream one is what a hand-written recursive-descent parser needs when it occasionally requires lookahead past one token | `src/parser/Parser.h`/`.cpp` (`Parser(std::vector<Token>)`, built from `Lexer::tokenize()`) | Slides 5–6 ("Interaction (1)/(2)") |

As with the lexer, only the architectural ideas above were used - no code
was transcribed. The concrete grammar (`docs/PARSER_DESIGN.md`), the AST
node shapes in `src/parser/Ast.h`, the `ModifiablePrimary`/`RoutineCall`
disambiguation, the `Range`/`reverse` handling, and the `not`/unary-sign
placement are specific to this project's language and were not present in
the lecture material.

`2026 CC BS3 04 Compilation Structures.pdf` and `2026 CC BS3 05 YACC-Bison
Basics.pdf` — Lectures 4 and 5, same course. Used only as reference points
when explaining design choices in `defense_parser/00_KAK_VSE_RABOTAET.md`
(tagged-node vs. class-hierarchy AST, declarations mixed with statements,
why a hand-written LL(1) parser instead of an LALR(1) Bison grammar). No
code from them was used, and the symbol/type tables they describe belong to
the next (semantic) stage.

## Standard library / language documentation

The final stage adds `src/codegen/WasmGenerator.cpp` and `WasmBinary.h`,
which directly encode a WebAssembly module. The binary format and opcode
values follow the official specification. No implementation fragments were
copied from it. The host uses Node.js built-in WebAssembly support.

- https://webassembly.github.io/spec/core/binary/index.html
- https://webassembly.github.io/spec/core/binary/instructions.html

The supplied lectures 08–12 were reviewed for the final stage. Lecture 09,
page 16 and pages 20–27, informs AST-to-stack-machine mappings. Lecture 10,
pages 3–7 and 15–20, informs the explanation of memory and calls. Lecture 08,
pages 5–6 and 11, informs conservative handling of side effects during
optimization. Lecture 11 and lecture 12 supply comparison with Python's
object model and LLVM's typed representation. The concrete layouts, host
ABI, binary writer and lowering code are project-specific.

- C++17 standard library facilities used: `std::string`, `std::vector`,
  `std::unordered_map`, `std::optional`, `std::runtime_error`,
  `std::stoll`/`std::stod` (cppreference.com, used only as API reference,
  no code copied).

## Nothing else was used

No code from Stack Overflow, GitHub, blog posts, or AI-generated snippets
found online was pasted into this repository. If that changes in a later
commit, this file will be updated with the exact URL and the exact
paragraph/function that was adapted, per project policy.
