#pragma once

#include <stdexcept>
#include <string>
#include <vector>

#include "Token.h"

namespace imp {

class LexerError : public std::runtime_error {
public:
    LexerError(const std::string& message, int line, int column)
        : std::runtime_error(formatMessage(message, line, column)),
          line_(line),
          column_(column) {}

    int line() const { return line_; }
    int column() const { return column_; }

private:
    static std::string formatMessage(const std::string& message, int line, int column);

    int line_;
    int column_;
};

class Lexer {
public:
    explicit Lexer(std::string source);
    std::vector<Token> tokenize();
    Token nextToken();

private:
    char peek(int offset = 0) const;
    char advance();
    bool match(char expected);
    bool atEnd() const;

    void skipWhitespaceAndComments();

    Token scanIdentifierOrKeyword();
    Token scanNumber();
    Token scanDotOrRange();

    Token makeToken(TokenKind kind) const;
    Token makeToken(TokenKind kind, const std::string& lexeme) const;
    [[noreturn]] void error(const std::string& message) const;

    std::string source_;
    size_t pos_ = 0;
    int line_ = 1;
    int column_ = 1;

    int startLine_ = 1;
    int startColumn_ = 1;
};

}
