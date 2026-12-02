#include "Token.h"

namespace imp {

const char* tokenKindToString(TokenKind kind) {
    switch (kind) {
        case TokenKind::Identifier:     return "Identifier";
        case TokenKind::IntegerLiteral: return "IntegerLiteral";
        case TokenKind::RealLiteral:    return "RealLiteral";

        case TokenKind::KwVar:      return "var";
        case TokenKind::KwType:     return "type";
        case TokenKind::KwInteger:  return "integer";
        case TokenKind::KwReal:     return "real";
        case TokenKind::KwBoolean:  return "boolean";
        case TokenKind::KwTrue:     return "true";
        case TokenKind::KwFalse:    return "false";
        case TokenKind::KwIs:       return "is";
        case TokenKind::KwRoutine:  return "routine";
        case TokenKind::KwRecord:   return "record";
        case TokenKind::KwArray:    return "array";
        case TokenKind::KwIf:       return "if";
        case TokenKind::KwThen:     return "then";
        case TokenKind::KwElse:     return "else";
        case TokenKind::KwEnd:      return "end";
        case TokenKind::KwWhile:    return "while";
        case TokenKind::KwLoop:     return "loop";
        case TokenKind::KwFor:      return "for";
        case TokenKind::KwIn:       return "in";
        case TokenKind::KwReverse:  return "reverse";
        case TokenKind::KwReturn:   return "return";
        case TokenKind::KwPrint:    return "print";
        case TokenKind::KwAnd:      return "and";
        case TokenKind::KwOr:       return "or";
        case TokenKind::KwXor:      return "xor";
        case TokenKind::KwNot:      return "not";

        case TokenKind::Assign:     return ":=";
        case TokenKind::Colon:      return ":";
        case TokenKind::Comma:      return ",";
        case TokenKind::Dot:        return ".";
        case TokenKind::DotDot:     return "..";
        case TokenKind::LParen:     return "(";
        case TokenKind::RParen:     return ")";
        case TokenKind::LBracket:   return "[";
        case TokenKind::RBracket:   return "]";
        case TokenKind::Plus:       return "+";
        case TokenKind::Minus:      return "-";
        case TokenKind::Star:       return "*";
        case TokenKind::Slash:      return "/";
        case TokenKind::Percent:    return "%";
        case TokenKind::Less:       return "<";
        case TokenKind::LessEq:     return "<=";
        case TokenKind::Greater:    return ">";
        case TokenKind::GreaterEq:  return ">=";
        case TokenKind::Equal:      return "=";
        case TokenKind::NotEqual:   return "/=";
        case TokenKind::Arrow:      return "=>";

        case TokenKind::Newline:    return "NEWLINE";
        case TokenKind::Semicolon:  return ";";
        case TokenKind::Eof:        return "EOF";
    }
    return "?";
}

}
