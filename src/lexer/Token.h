#pragma once

#include <string>

namespace imp {

enum class TokenKind {
    Identifier,
    IntegerLiteral,
    RealLiteral,

    //keywords
    KwVar,
    KwType,
    KwInteger,
    KwReal,
    KwBoolean,
    KwTrue,
    KwFalse,
    KwIs,
    KwRoutine,
    KwRecord,
    KwArray,
    KwIf,
    KwThen,
    KwElse,
    KwEnd,
    KwWhile,
    KwLoop,
    KwFor,
    KwIn,
    KwReverse,
    KwReturn,
    KwPrint,
    KwAnd,
    KwOr,
    KwXor,
    KwNot,

    //operators / delimiters
    Assign,      // :=
    Colon,       // :
    Comma,       // ,
    Dot,         // .
    DotDot,      // ..
    LParen,      // (
    RParen,      // )
    LBracket,    // [
    RBracket,    // ]
    Plus,        // +
    Minus,       // -
    Star,        // *
    Slash,       // /
    Percent,     // %
    Less,        // <
    LessEq,      // <=
    Greater,     // >
    GreaterEq,   // >=
    Equal,       // =
    NotEqual,    // /=
    Arrow,       // =>

    //structural
    Newline,
    Semicolon,
    Eof,
};

const char* tokenKindToString(TokenKind kind);

struct Token {
    TokenKind kind = TokenKind::Eof;
    std::string lexeme;      // raw source text (identifiers, keywords, diagnostics)
    long long intValue = 0;  // valid when kind == IntegerLiteral
    double realValue = 0.0;  // valid when kind == RealLiteral
    int line = 0;             // 1-based
    int column = 0;           // 1-based, points at the first character of the token
};

}
