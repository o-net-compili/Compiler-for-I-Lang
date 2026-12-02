# Lexer design decisions

`Project I.pdf` (the language spec) does not fully pin down the lexical
level. This document records the decisions taken to fill those gaps, in the
same spirit as the three grammar gaps already documented in the project
defense (`Lab1_defence.pdf`, slide 9).

## 1. Identifier / literal lexical form (not defined in the spec)

The spec's `Type`/`Program` grammar uses `Identifier`, `IntegerLiteral`,
`RealLiteral` as terminals without defining their character-level form.
Assumption used here (standard, conventional choice):

- `Identifier` = `[a-zA-Z_][a-zA-Z0-9_]*`, excluding the fixed keyword set.
- `IntegerLiteral` = `[0-9]+`.
- `RealLiteral` = `[0-9]+ '.' [0-9]+` (digits required on **both** sides of
  the dot — needed to disambiguate from the range operator, see #2).

The spec also states source text is "a sequence of Unicode characters", but
this first version restricts identifiers/keywords to ASCII letters/digits/
underscore. Extending later only touches `isIdentifierStart`/
`isIdentifierPart` in `Lexer.cpp`.

## 2. `.` vs `..` vs real literal

`ForLoop`'s `Range` uses `..` (`for i in 1 .. 10 loop`), while
`ModifiablePrimary` uses a single `.` for record member access
(`p.x`), and real literals also contain a `.` (`3.14`). These three can
collide right after a digit sequence, e.g. `1..10` vs `1.5`.

Resolution (2-character lookahead after scanning the integer part):

| Next 2 chars after digits | Result |
|---|---|
| `.` followed by a digit | consume as `RealLiteral` (`1.5` -> Real) |
| `.` followed by another `.` | stop at `IntegerLiteral`; the following `..` is scanned as a separate `DotDot` token on the next call |
| `.` followed by anything else | stop at `IntegerLiteral`; a lone `Dot` token follows |

Sample program #14 (`for i in 1 .. arr.size loop`) exercises both the range
operator and dotted access in the same statement and is covered by a unit
test (`tests/lexer_tests.cpp`, `testDotVsRangeVsReal`).

## 3. Newline significance

The spec: *"Declarations are separated from each other by 'new line'
characters or by semicolons."* The same separator rule is implied for
statements inside a `Body`.

Decision: the **lexer stays context-free** and always emits a `Newline`
token for every `\n` (except inside a line comment, where the comment scan
stops right before the `\n` so it is still emitted normally). Deciding
*where* a newline acts as a separator versus where it should be ignored
(e.g., a caller may eventually want to allow wrapping a long expression
across lines) is left to the **parser**, which will skip/consume runs of
`Newline`/`Semicolon` as a single separator where the grammar expects one.
This keeps the lexer simple and pushes all grammar-dependent judgment calls
into the recursive-descent parser, where they belong.

## 4. Comments (`//`)

Not part of the formal grammar in `Project I.pdf` at all, but used
throughout the appendix test programs in `Lab1_defence.pdf` (e.g. `// forward
decl.`, `// rounds -> 8`). Treated as a 4th, undocumented extension to the
base spec (alongside the three already listed on slide 9 of the defense
deck): `//` starts a comment that runs to the end of the line and is
dropped like whitespace. Block comments (`/* ... */`) are not used anywhere
in the samples, so they are not implemented yet.

## 5. Error handling

Unrecognized characters and malformed literals raise a `LexerError`
(carrying line/column) rather than emitting a special `Invalid` token and
continuing. Specifically:

- an integer literal that does not fit into 64 bits (`99999999999999999999999`)
  -> `integer literal '...' is too large` (previously `std::stoll` threw an
  uncaught `std::out_of_range` and the tool crashed);
- a number with letters glued to it (`123abc`, `1.5x`) -> `invalid numeric
  literal` (previously split silently into a number and an identifier);
- a non-ASCII / non-printable byte outside a comment -> the message shows its
  code (`0xD0`) instead of printing half of a UTF-8 character. This is intentionally simple for the first version; multi-error
recovery (collect several lexical errors per file, like a real compiler)
can be added later without changing the token model.

## 6. Buffered vs. on-demand tokenization

Both are exposed: `Lexer::nextToken()` (single token, matches the "classic
case 1" architecture from the course lecture) and `Lexer::tokenize()`
(buffers the whole file, "classic case 2"). The parser will most likely use
the buffered form, since a hand-written recursive-descent parser for this
grammar occasionally benefits from lookahead beyond one token (e.g.
distinguishing a block-bodied routine from an expression-bodied one only
after seeing `is` vs `=>`).
