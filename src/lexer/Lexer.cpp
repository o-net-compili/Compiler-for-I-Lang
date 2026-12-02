#include "Lexer.h"

#include <cctype>
#include <cstdio>
#include <sstream>

#include "Keywords.h"

namespace imp {

std::string LexerError::formatMessage(const std::string& message, int line, int column) {
    std::ostringstream oss;
    oss << "lexical error at " << line << ":" << column << ": " << message;
    return oss.str();
}

namespace {
bool isIdentifierStart(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}
bool isIdentifierPart(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}
bool isDigit(char c) {
    return c >= '0' && c <= '9';
}
}

Lexer::Lexer(std::string source) : source_(std::move(source)) {}

char Lexer::peek(int offset) const {
    size_t i = pos_ + static_cast<size_t>(offset);
    if (i >= source_.size()) return '\0';
    return source_[i];
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        line_++;
        column_ = 1;
    } else {
        column_++;
    }
    return c;
}

bool Lexer::match(char expected) {
    if (atEnd() || peek() != expected) return false;
    advance();
    return true;
}

bool Lexer::atEnd() const {
    return pos_ >= source_.size();
}

void Lexer::skipWhitespaceAndComments() {
    for (;;) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!atEnd() && peek() != '\n') advance();
        } else {
            return;
        }
    }
}

Token Lexer::makeToken(TokenKind kind) const {
    Token t;
    t.kind = kind;
    t.line = startLine_;
    t.column = startColumn_;
    return t;
}

Token Lexer::makeToken(TokenKind kind, const std::string& lexeme) const {
    Token t = makeToken(kind);
    t.lexeme = lexeme;
    return t;
}

void Lexer::error(const std::string& message) const {
    throw LexerError(message, startLine_, startColumn_);
}

Token Lexer::scanIdentifierOrKeyword() {
    size_t begin = pos_ - 1;
    while (isIdentifierPart(peek())) advance();
    std::string text = source_.substr(begin, pos_ - begin);

    if (auto kw = lookupKeyword(text)) {
        return makeToken(*kw, text);
    }
    return makeToken(TokenKind::Identifier, text);
}

Token Lexer::scanNumber() {
    size_t begin = pos_ - 1;
    while (isDigit(peek())) advance();

    bool isReal = false;
    if (peek() == '.' && isDigit(peek(1))) {
        advance();
        while (isDigit(peek())) advance();
        isReal = true;
    }

    // `123abc` / `1.5x`: a letter glued to a number is never two valid
    // tokens in this language, so report it here instead of letting the
    // parser fail later with a confusing message.
    if (isIdentifierStart(peek())) {
        while (isIdentifierPart(peek())) advance();
        error("invalid numeric literal '" + source_.substr(begin, pos_ - begin) + "'");
    }

    std::string text = source_.substr(begin, pos_ - begin);
    if (isReal) {
        Token t = makeToken(TokenKind::RealLiteral, text);
        try {
            t.realValue = std::stod(text);
        } catch (const std::out_of_range&) {
            error("real literal '" + text + "' is out of range");
        }
        return t;
    }

    Token t = makeToken(TokenKind::IntegerLiteral, text);
    try {
        t.intValue = std::stoll(text);
    } catch (const std::out_of_range&) {
        error("integer literal '" + text + "' is too large (max 9223372036854775807)");
    }
    return t;
}

Token Lexer::scanDotOrRange() {
    if (match('.')) return makeToken(TokenKind::DotDot, "..");
    return makeToken(TokenKind::Dot, ".");
}

Token Lexer::nextToken() {
    skipWhitespaceAndComments();

    startLine_ = line_;
    startColumn_ = column_;

    if (atEnd()) return makeToken(TokenKind::Eof);

    char c = advance();

    if (c == '\n') return makeToken(TokenKind::Newline);
    if (isIdentifierStart(c)) return scanIdentifierOrKeyword();
    if (isDigit(c)) return scanNumber();

    switch (c) {
        case '.': return scanDotOrRange();
        case ':': return match('=') ? makeToken(TokenKind::Assign, ":=")
                                     : makeToken(TokenKind::Colon, ":");
        case ',': return makeToken(TokenKind::Comma, ",");
        case '(': return makeToken(TokenKind::LParen, "(");
        case ')': return makeToken(TokenKind::RParen, ")");
        case '[': return makeToken(TokenKind::LBracket, "[");
        case ']': return makeToken(TokenKind::RBracket, "]");
        case '+': return makeToken(TokenKind::Plus, "+");
        case '-': return makeToken(TokenKind::Minus, "-");
        case '*': return makeToken(TokenKind::Star, "*");
        case '%': return makeToken(TokenKind::Percent, "%");
        case ';': return makeToken(TokenKind::Semicolon, ";");
        case '/':
            return match('=') ? makeToken(TokenKind::NotEqual, "/=")
                               : makeToken(TokenKind::Slash, "/");
        case '<':
            return match('=') ? makeToken(TokenKind::LessEq, "<=")
                               : makeToken(TokenKind::Less, "<");
        case '>':
            return match('=') ? makeToken(TokenKind::GreaterEq, ">=")
                               : makeToken(TokenKind::Greater, ">");
        case '=':
            return match('>') ? makeToken(TokenKind::Arrow, "=>")
                               : makeToken(TokenKind::Equal, "=");
        default: {
            unsigned char uc = static_cast<unsigned char>(c);
            if (uc < 0x20 || uc >= 0x7F) {
                // Non-printable or a byte of a multi-byte UTF-8 sequence:
                // printing it raw would show garbage, so show its code.
                char buf[8];
                std::snprintf(buf, sizeof buf, "0x%02X", uc);
                error(std::string("unexpected character with code ") + buf +
                      " (non-ASCII text is only allowed inside // comments)");
            }
            error(std::string("unexpected character '") + c + "'");
        }
    }
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    for (;;) {
        Token t = nextToken();
        bool isEof = t.kind == TokenKind::Eof;
        tokens.push_back(std::move(t));
        if (isEof) break;
    }
    return tokens;
}

}
