#pragma once

#include <optional>
#include <string>
#include <unordered_map>

#include "Token.h"

namespace imp {

inline const std::unordered_map<std::string, TokenKind>& keywordTable() {
    static const std::unordered_map<std::string, TokenKind> table = {
        {"var", TokenKind::KwVar},
        {"type", TokenKind::KwType},
        {"integer", TokenKind::KwInteger},
        {"real", TokenKind::KwReal},
        {"boolean", TokenKind::KwBoolean},
        {"true", TokenKind::KwTrue},
        {"false", TokenKind::KwFalse},
        {"is", TokenKind::KwIs},
        {"routine", TokenKind::KwRoutine},
        {"record", TokenKind::KwRecord},
        {"array", TokenKind::KwArray},
        {"if", TokenKind::KwIf},
        {"then", TokenKind::KwThen},
        {"else", TokenKind::KwElse},
        {"end", TokenKind::KwEnd},
        {"while", TokenKind::KwWhile},
        {"loop", TokenKind::KwLoop},
        {"for", TokenKind::KwFor},
        {"in", TokenKind::KwIn},
        {"reverse", TokenKind::KwReverse},
        {"return", TokenKind::KwReturn},
        {"print", TokenKind::KwPrint},
        {"and", TokenKind::KwAnd},
        {"or", TokenKind::KwOr},
        {"xor", TokenKind::KwXor},
        {"not", TokenKind::KwNot},
    };
    return table;
}

inline std::optional<TokenKind> lookupKeyword(const std::string& text) {
    const auto& table = keywordTable();
    auto it = table.find(text);
    if (it == table.end()) return std::nullopt;
    return it->second;
}

}
