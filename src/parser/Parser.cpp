#include "Parser.h"

#include <sstream>

namespace imp {

std::string ParserError::formatMessage(const std::string& message, int line, int column) {
    std::ostringstream oss;
    oss << "syntax error at " << line << ":" << column << ": " << message;
    return oss.str();
}

namespace {

ExprPtr makeExpr(ExprKind kind, const Token& at) {
    auto e = std::make_unique<Expr>();
    e->kind = kind;
    e->line = at.line;
    e->column = at.column;
    return e;
}

StmtPtr makeStmt(StmtKind kind, const Token& at) {
    auto s = std::make_unique<Stmt>();
    s->kind = kind;
    s->line = at.line;
    s->column = at.column;
    return s;
}

TypeNodePtr makeType(TypeKind kind, const Token& at) {
    auto t = std::make_unique<TypeNode>();
    t->kind = kind;
    t->line = at.line;
    t->column = at.column;
    return t;
}

bool isRelOp(TokenKind kind) {
    switch (kind) {
        case TokenKind::Less:
        case TokenKind::LessEq:
        case TokenKind::Greater:
        case TokenKind::GreaterEq:
        case TokenKind::Equal:
        case TokenKind::NotEqual:
            return true;
        default:
            return false;
    }
}

} 

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

const Token& Parser::current() const {
    return peek(0);
}

const Token& Parser::peek(int offset) const {
    size_t i = pos_ + static_cast<size_t>(offset);
    if (i >= tokens_.size()) return tokens_.back();  // tokens_ always ends with Eof
    return tokens_[i];
}

bool Parser::check(TokenKind kind) const {
    return current().kind == kind;
}

bool Parser::checkAny(std::initializer_list<TokenKind> kinds) const {
    for (TokenKind k : kinds) {
        if (check(k)) return true;
    }
    return false;
}

Token Parser::advance() {
    Token t = current();
    if (pos_ + 1 < tokens_.size()) pos_++;
    return t;
}

Token Parser::expect(TokenKind kind, const char* what) {
    if (!check(kind)) {
        errorAt(current(), std::string("expected ") + what + ", got '" +
                                tokenKindToString(current().kind) + "'");
    }
    return advance();
}

void Parser::error(const std::string& message) const {
    errorAt(current(), message);
}

void Parser::errorAt(const Token& at, const std::string& message) const {
    throw ParserError(message, at.line, at.column);
}

void Parser::skipSeparators() {
    while (check(TokenKind::Newline) || check(TokenKind::Semicolon)) advance();
}

// After a declaration/statement the next token must be a separator (Newline or ';'), 
// or one of the tokens that close the enclosing list (e.g. 'end'/'else'), or EOF 
// This is what rejects two statements glued
// onto one line (`x := 1 y := 2`) and turns leftovers like the second '<'
// in `a < b < c` into a clear "expected a new line or ';'" error

void Parser::expectItemEnd(std::initializer_list<TokenKind> terminators, const char* what) {
    if (checkAny({TokenKind::Newline, TokenKind::Semicolon, TokenKind::Eof})) return;
    if (checkAny(terminators)) return;
    error(std::string("expected a new line or ';' after ") + what + ", got '" +
          tokenKindToString(current().kind) + "'");
}

bool Parser::startsExpression() const {
    switch (current().kind) {
        case TokenKind::IntegerLiteral:
        case TokenKind::RealLiteral:
        case TokenKind::KwTrue:
        case TokenKind::KwFalse:
        case TokenKind::KwNot:
        case TokenKind::Identifier:
        case TokenKind::LParen:
        case TokenKind::Plus:
        case TokenKind::Minus:
            return true;
        default:
            return false;
    }
}

Program Parser::parseProgram() {
    Program program;
    skipSeparators();
    while (!check(TokenKind::Eof)) {
        program.decls.push_back(parseTopLevelDeclaration());
        expectItemEnd({}, "declaration");
        skipSeparators();
    }
    return program;
}

StmtPtr Parser::parseTopLevelDeclaration() {
    if (check(TokenKind::KwVar)) return parseVarDecl();
    if (check(TokenKind::KwType)) return parseTypeDecl();
    if (check(TokenKind::KwRoutine)) return parseRoutineDecl();
    error("expected a declaration ('var', 'type' or 'routine')");
}

StmtPtr Parser::parseVarDecl() {
    Token varTok = expect(TokenKind::KwVar, "'var'");
    Token nameTok = expect(TokenKind::Identifier, "variable name");

    auto stmt = makeStmt(StmtKind::VarDecl, varTok);
    stmt->name = nameTok.lexeme;

    if (check(TokenKind::Colon)) {
        advance();
        stmt->declaredType = parseType();
        if (check(TokenKind::KwIs)) {
            advance();
            stmt->initOrValue = parseExpression();
            stmt->hasValue = true;
        }
    } else if (check(TokenKind::KwIs)) {
        advance();
        stmt->initOrValue = parseExpression();
        stmt->hasValue = true;
    } else {
        error("expected ':' (type) or 'is' (initializer) after variable name");
    }

    return stmt;
}

// TypeDecl : "type" Identifier "is" Type
StmtPtr Parser::parseTypeDecl() {
    Token typeTok = expect(TokenKind::KwType, "'type'");
    Token nameTok = expect(TokenKind::Identifier, "type name");
    expect(TokenKind::KwIs, "'is'");

    auto stmt = makeStmt(StmtKind::TypeDecl, typeTok);
    stmt->name = nameTok.lexeme;
    stmt->typeDeclType = parseType();
    return stmt;
}

// RoutineDecl : "routine" Identifier "(" [Parameters] ")" [":" Type] RoutineTail
// RoutineTail : "is" Body "end" | "=>" Expression | <empty> (forward decl)
StmtPtr Parser::parseRoutineDecl() {
    Token routineTok = expect(TokenKind::KwRoutine, "'routine'");
    Token nameTok = expect(TokenKind::Identifier, "routine name");

    auto stmt = makeStmt(StmtKind::RoutineDecl, routineTok);
    stmt->name = nameTok.lexeme;

    expect(TokenKind::LParen, "'('");
    if (!check(TokenKind::RParen)) {
        stmt->params = parseParameters();
    }
    expect(TokenKind::RParen, "')'");

    if (check(TokenKind::Colon)) {
        advance();
        stmt->declaredType = parseType();
    }

    if (check(TokenKind::KwIs)) {
        advance();
        stmt->routineBodyKind = RoutineBodyKind::Block;
        stmt->body = parseBody({TokenKind::KwEnd});
        expect(TokenKind::KwEnd, "'end'");
    } else if (check(TokenKind::Arrow)) {
        advance();
        stmt->routineBodyKind = RoutineBodyKind::ExpressionBody;
        stmt->exprBody = parseExpression();
    } else {
        stmt->routineBodyKind = RoutineBodyKind::ForwardDeclaration;
        if (!checkAny({TokenKind::Newline, TokenKind::Semicolon, TokenKind::Eof})) {
            error("expected 'is', '=>' or end of the declaration (forward declaration)");
        }
    }

    return stmt;
}

std::vector<Param> Parser::parseParameters() {
    std::vector<Param> params;
    params.push_back(parseParameter());
    while (check(TokenKind::Comma)) {
        advance();
        params.push_back(parseParameter());
    }
    return params;
}

// ParameterDecl : Identifier ":" Type
Param Parser::parseParameter() {
    Token nameTok = expect(TokenKind::Identifier, "parameter name");
    expect(TokenKind::Colon, "':'");
    Param p;
    p.name = nameTok.lexeme;
    p.type = parseType();
    return p;
}

TypeNodePtr Parser::parseType() {
    switch (current().kind) {
        case TokenKind::KwInteger:
        case TokenKind::KwReal:
        case TokenKind::KwBoolean: {
            Token t = advance();
            auto node = makeType(TypeKind::Primitive, t);
            node->primitiveKind = t.kind;
            return node;
        }
        case TokenKind::KwArray:
            return parseArrayType();
        case TokenKind::KwRecord:
            return parseRecordType();
        case TokenKind::Identifier: {
            Token t = advance();
            auto node = makeType(TypeKind::Named, t);
            node->name = t.lexeme;
            return node;
        }
        default:
            error("expected a type ('integer', 'real', 'boolean', 'array', 'record' or a type name)");
    }
}

// ArrayType : "array" "[" [Expression] "]" Type
TypeNodePtr Parser::parseArrayType() {
    Token arrayTok = expect(TokenKind::KwArray, "'array'");
    auto node = makeType(TypeKind::Array, arrayTok);

    expect(TokenKind::LBracket, "'['");
    if (!check(TokenKind::RBracket)) {
        node->arraySize = parseExpression();
    }
    expect(TokenKind::RBracket, "']'");

    node->elementType = parseType();
    return node;
}

// RecordType : "record" { VariableDecl Separator } "end"
TypeNodePtr Parser::parseRecordType() {
    Token recordTok = expect(TokenKind::KwRecord, "'record'");
    auto node = makeType(TypeKind::Record, recordTok);

    skipSeparators();
    while (!check(TokenKind::KwEnd)) {
        node->fields.push_back(parseVarDecl());
        expectItemEnd({TokenKind::KwEnd}, "record field");
        skipSeparators();
    }
    expect(TokenKind::KwEnd, "'end'");
    return node;
}

std::vector<StmtPtr> Parser::parseBody(std::initializer_list<TokenKind> terminators) {
    std::vector<StmtPtr> items;
    skipSeparators();
    while (!checkAny(terminators) && !check(TokenKind::Eof)) {
        items.push_back(parseBodyItem());
        expectItemEnd(terminators, "statement");
        skipSeparators();
    }
    return items;
}

StmtPtr Parser::parseBodyItem() {
    if (check(TokenKind::KwVar)) return parseVarDecl();
    if (check(TokenKind::KwType)) return parseTypeDecl();
    return parseStatement();
}

StmtPtr Parser::parseStatement() {
    switch (current().kind) {
        case TokenKind::KwIf:     return parseIfStatement();
        case TokenKind::KwWhile:  return parseWhileStatement();
        case TokenKind::KwFor:    return parseForStatement();
        case TokenKind::KwReturn: return parseReturnStatement();
        case TokenKind::KwPrint:  return parsePrintStatement();
        case TokenKind::Identifier: return parseAssignmentOrCallStatement();
        default:
            error("expected a statement");
    }
}

// Assignment : ModifiablePrimary ":=" Expression
// RoutineCallStmt : Identifier "(" [Expression {"," Expression}] ")"
StmtPtr Parser::parseAssignmentOrCallStatement() {
    ExprPtr e = parseIdentifierExpr();

    if (e->kind == ExprKind::Call) {
        auto stmt = makeStmt(StmtKind::CallStatement, current());
        stmt->line = e->line;
        stmt->column = e->column;
        stmt->callExpr = std::move(e);
        return stmt;
    }

    Token assignTok = expect(TokenKind::Assign, "':=' (only calls and assignments are valid statements)");
    auto stmt = makeStmt(StmtKind::Assign, assignTok);
    stmt->line = e->line;
    stmt->column = e->column;
    stmt->assignTarget = std::move(e);
    stmt->assignValue = parseExpression();
    return stmt;
}

// IfStatement : "if" Expression "then" Body ["else" Body] "end"
StmtPtr Parser::parseIfStatement() {
    Token ifTok = expect(TokenKind::KwIf, "'if'");
    auto stmt = makeStmt(StmtKind::If, ifTok);
    stmt->condition = parseExpression();
    expect(TokenKind::KwThen, "'then'");
    stmt->body = parseBody({TokenKind::KwElse, TokenKind::KwEnd});
    if (check(TokenKind::KwElse)) {
        advance();
        stmt->hasElse = true;
        stmt->elseBody = parseBody({TokenKind::KwEnd});
    }
    expect(TokenKind::KwEnd, "'end'");
    return stmt;
}

// WhileLoop : "while" Expression "loop" Body "end"
StmtPtr Parser::parseWhileStatement() {
    Token whileTok = expect(TokenKind::KwWhile, "'while'");
    auto stmt = makeStmt(StmtKind::While, whileTok);
    stmt->condition = parseExpression();
    expect(TokenKind::KwLoop, "'loop'");
    stmt->body = parseBody({TokenKind::KwEnd});
    expect(TokenKind::KwEnd, "'end'");
    return stmt;
}

// ForLoop : "for" Identifier "in" Range ["reverse"] "loop" Body "end"
// Range   : Expression [".." Expression]
StmtPtr Parser::parseForStatement() {
    Token forTok = expect(TokenKind::KwFor, "'for'");
    auto stmt = makeStmt(StmtKind::For, forTok);

    Token nameTok = expect(TokenKind::Identifier, "loop variable name");
    stmt->name = nameTok.lexeme;

    expect(TokenKind::KwIn, "'in'");
    stmt->rangeStart = parseExpression();
    if (check(TokenKind::DotDot)) {
        advance();
        stmt->rangeEnd = parseExpression();
    }
    if (check(TokenKind::KwReverse)) {
        advance();
        stmt->reverse = true;
    }

    expect(TokenKind::KwLoop, "'loop'");
    stmt->body = parseBody({TokenKind::KwEnd});
    expect(TokenKind::KwEnd, "'end'");
    return stmt;
}

// ReturnStmt : "return" [Expression]
StmtPtr Parser::parseReturnStatement() {
    Token returnTok = expect(TokenKind::KwReturn, "'return'");
    auto stmt = makeStmt(StmtKind::Return, returnTok);
    if (startsExpression()) {
        stmt->initOrValue = parseExpression();
        stmt->hasValue = true;
    }
    return stmt;
}

// PrintStmt : "print" Expression {"," Expression}
StmtPtr Parser::parsePrintStatement() {
    Token printTok = expect(TokenKind::KwPrint, "'print'");
    auto stmt = makeStmt(StmtKind::Print, printTok);
    stmt->printArgs.push_back(parseExpression());
    while (check(TokenKind::Comma)) {
        advance();
        stmt->printArgs.push_back(parseExpression());
    }
    return stmt;
}

// Expression : Relation { ("and"|"or"|"xor") Relation }
ExprPtr Parser::parseExpression() {
    ExprPtr left = parseRelation();
    while (checkAny({TokenKind::KwAnd, TokenKind::KwOr, TokenKind::KwXor})) {
        Token op = advance();
        ExprPtr right = parseRelation();
        auto bin = makeExpr(ExprKind::Binary, op);
        bin->op = op.kind;
        bin->lhs = std::move(left);
        bin->rhs = std::move(right);
        left = std::move(bin);
    }
    return left;
}

// Relation : ["not"] Simple [RelOp Simple]
ExprPtr Parser::parseRelation() {
    bool negate = false;
    Token notTok = current();
    if (check(TokenKind::KwNot)) {
        advance();
        negate = true;
    }

    ExprPtr left = parseSimple();
    if (isRelOp(current().kind)) {
        Token op = advance();
        ExprPtr right = parseSimple();
        auto bin = makeExpr(ExprKind::Binary, op);
        bin->op = op.kind;
        bin->lhs = std::move(left);
        bin->rhs = std::move(right);
        left = std::move(bin);
    }

    if (negate) {
        auto un = makeExpr(ExprKind::Unary, notTok);
        un->op = TokenKind::KwNot;
        un->operand = std::move(left);
        left = std::move(un);
    }
    return left;
}

// Simple : Factor { ("+"|"-") Factor }
ExprPtr Parser::parseSimple() {
    ExprPtr left = parseFactor();
    while (checkAny({TokenKind::Plus, TokenKind::Minus})) {
        Token op = advance();
        ExprPtr right = parseFactor();
        auto bin = makeExpr(ExprKind::Binary, op);
        bin->op = op.kind;
        bin->lhs = std::move(left);
        bin->rhs = std::move(right);
        left = std::move(bin);
    }
    return left;
}

// Factor : Summand { ("*"|"/"|"%") Summand }
ExprPtr Parser::parseFactor() {
    ExprPtr left = parseSummand();
    while (checkAny({TokenKind::Star, TokenKind::Slash, TokenKind::Percent})) {
        Token op = advance();
        ExprPtr right = parseSummand();
        auto bin = makeExpr(ExprKind::Binary, op);
        bin->op = op.kind;
        bin->lhs = std::move(left);
        bin->rhs = std::move(right);
        left = std::move(bin);
    }
    return left;
}

// Summand : [Sign] ( "(" Expression ")" | Primary )
ExprPtr Parser::parseSummand() {
    if (checkAny({TokenKind::Plus, TokenKind::Minus})) {
        Token op = advance();
        ExprPtr operand = parseSummandInner();
        auto un = makeExpr(ExprKind::Unary, op);
        un->op = op.kind;
        un->operand = std::move(operand);
        return un;
    }
    return parseSummandInner();
}

ExprPtr Parser::parseSummandInner() {
    if (check(TokenKind::LParen)) {
        advance();
        ExprPtr e = parseExpression();
        expect(TokenKind::RParen, "')'");
        return e;
    }
    return parsePrimary();
}

// Primary : IntegerLiteral | RealLiteral | "true" | "false" | ModifiablePrimary | RoutineCall
ExprPtr Parser::parsePrimary() {
    switch (current().kind) {
        case TokenKind::IntegerLiteral: {
            Token t = advance();
            auto e = makeExpr(ExprKind::IntLiteral, t);
            e->intValue = t.intValue;
            return e;
        }
        case TokenKind::RealLiteral: {
            Token t = advance();
            auto e = makeExpr(ExprKind::RealLiteral, t);
            e->realValue = t.realValue;
            return e;
        }
        case TokenKind::KwTrue: {
            Token t = advance();
            auto e = makeExpr(ExprKind::BoolLiteral, t);
            e->boolValue = true;
            return e;
        }
        case TokenKind::KwFalse: {
            Token t = advance();
            auto e = makeExpr(ExprKind::BoolLiteral, t);
            e->boolValue = false;
            return e;
        }
        case TokenKind::Identifier:
            return parseIdentifierExpr();
        default:
            error("expected an expression");
    }
}

// Identifier -> either a RoutineCall (Identifier immediately followed by
// '(') or a ModifiablePrimary chain (Identifier { '.' Identifier | '['
// Expression ']' })
ExprPtr Parser::parseIdentifierExpr() {
    Token nameTok = expect(TokenKind::Identifier, "identifier");
    if (check(TokenKind::LParen)) {
        return finishCall(nameTok);
    }
    return finishModifiablePrimaryChain(nameTok);
}

// RoutineCall : Identifier "(" [Expression {"," Expression}] ")"
ExprPtr Parser::finishCall(const Token& nameTok) {
    auto e = makeExpr(ExprKind::Call, nameTok);
    e->name = nameTok.lexeme;

    expect(TokenKind::LParen, "'('");
    if (!check(TokenKind::RParen)) {
        e->args.push_back(parseExpression());
        while (check(TokenKind::Comma)) {
            advance();
            e->args.push_back(parseExpression());
        }
    }
    expect(TokenKind::RParen, "')'");
    return e;
}

// ModifiablePrimary : Identifier { "." Identifier | "[" Expression "]" }
ExprPtr Parser::finishModifiablePrimaryChain(const Token& nameTok) {
    auto base = makeExpr(ExprKind::Variable, nameTok);
    base->name = nameTok.lexeme;
    ExprPtr chain = std::move(base);

    while (checkAny({TokenKind::Dot, TokenKind::LBracket})) {
        if (check(TokenKind::Dot)) {
            Token dotTok = advance();
            Token fieldTok = expect(TokenKind::Identifier, "field name");
            auto access = makeExpr(ExprKind::FieldAccess, dotTok);
            access->name = fieldTok.lexeme;
            access->base = std::move(chain);
            chain = std::move(access);
        } else {
            Token bracketTok = advance();
            ExprPtr indexExpr = parseExpression();
            expect(TokenKind::RBracket, "']'");
            auto access = makeExpr(ExprKind::IndexAccess, bracketTok);
            access->base = std::move(chain);
            access->index = std::move(indexExpr);
            chain = std::move(access);
        }
    }
    return chain;
}

}
