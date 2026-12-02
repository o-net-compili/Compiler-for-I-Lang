#pragma once

#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

#include "../lexer/Token.h"
#include "Ast.h"

namespace imp {

class ParserError : public std::runtime_error {
public:
    ParserError(const std::string& message, int line, int column)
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

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);

    // Parses the whole token stream as a Program
    Program parseProgram();

private:
    const Token& current() const;
    const Token& peek(int offset) const;
    bool check(TokenKind kind) const;
    bool checkAny(std::initializer_list<TokenKind> kinds) const;
    Token advance();
    Token expect(TokenKind kind, const char* what);
    [[noreturn]] void error(const std::string& message) const;
    [[noreturn]] void errorAt(const Token& at, const std::string& message) const;

    void skipSeparators();
    void expectItemEnd(std::initializer_list<TokenKind> terminators, const char* what);

    bool startsExpression() const;

    StmtPtr parseTopLevelDeclaration();
    StmtPtr parseVarDecl();
    StmtPtr parseTypeDecl();
    StmtPtr parseRoutineDecl();
    std::vector<Param> parseParameters();
    Param parseParameter();

    TypeNodePtr parseType();
    TypeNodePtr parseArrayType();
    TypeNodePtr parseRecordType();

    std::vector<StmtPtr> parseBody(std::initializer_list<TokenKind> terminators);
    StmtPtr parseBodyItem();
    StmtPtr parseStatement();
    StmtPtr parseAssignmentOrCallStatement();
    StmtPtr parseIfStatement();
    StmtPtr parseWhileStatement();
    StmtPtr parseForStatement();
    StmtPtr parseReturnStatement();
    StmtPtr parsePrintStatement();
    
    ExprPtr parseExpression();
    ExprPtr parseRelation();
    ExprPtr parseSimple();
    ExprPtr parseFactor();
    ExprPtr parseSummand();
    ExprPtr parseSummandInner();
    ExprPtr parsePrimary();
    ExprPtr parseIdentifierExpr();       // Identifier -> Call | ModifiablePrimary
    ExprPtr finishCall(const Token& nameTok);
    ExprPtr finishModifiablePrimaryChain(const Token& nameTok);

    std::vector<Token> tokens_;
    size_t pos_ = 0;
};

}
