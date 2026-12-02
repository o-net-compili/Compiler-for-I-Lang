#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../lexer/Token.h"

namespace imp {

struct Expr;
struct TypeNode;
struct Stmt;

using ExprPtr = std::unique_ptr<Expr>;
using TypeNodePtr = std::unique_ptr<TypeNode>;
using StmtPtr = std::unique_ptr<Stmt>;

enum class ExprKind {
    IntLiteral,
    RealLiteral,
    BoolLiteral,
    Variable,     // bare Identifier
    FieldAccess,  // base . name
    IndexAccess,  // base [ index ]
    Call,         // name ( args... )
    Unary,        // op operand
    Binary,       // lhs op rhs
};

const char* exprKindToString(ExprKind kind);

struct Expr {
    ExprKind kind;
    int line = 0;
    int column = 0;

    // IntLiteral / RealLiteral / BoolLiteral
    long long intValue = 0;
    double realValue = 0.0;
    bool boolValue = false;

    // Variable: variable name, fieldAccess: field name, call: routine name
    std::string name;

    // FieldAccess/IndexAccess
    ExprPtr base;

    // IndexAccess: the index expression
    ExprPtr index;

    // Call: argument list
    std::vector<ExprPtr> args;

    // Unary: operator + operand. Binary: operator + operands
    TokenKind op = TokenKind::Eof;
    ExprPtr operand;
    ExprPtr lhs;
    ExprPtr rhs;
};

enum class TypeKind {
    Primitive,  // integer|real|boolean
    Named,      // reference to a `type ... is ...` declaration
    Array,
    Record,
};

const char* typeKindToString(TypeKind kind);

struct TypeNode {
    TypeKind kind;
    int line = 0;
    int column = 0;

    TokenKind primitiveKind = TokenKind::Eof;  // Primitive: KwInteger/KwReal/KwBoolean
    std::string name;

    ExprPtr arraySize; 
    TypeNodePtr elementType;

    std::vector<StmtPtr> fields;  // Record: each entry has Stmt::kind == VarDecl
};

enum class StmtKind {
    VarDecl,
    TypeDecl,
    RoutineDecl,
    Assign,
    CallStatement,
    If,
    While,
    For,
    Return,
    Print,
};

const char* stmtKindToString(StmtKind kind);

enum class RoutineBodyKind {
    Block, // routine ... is Body end
    ExpressionBody, // routine ... => Expression
    ForwardDeclaration, //header only, no body
};

struct Param {
    std::string name;
    TypeNodePtr type;
};

struct Stmt {
    StmtKind kind;
    int line = 0;
    int column = 0;

    // VarDecl / TypeDecl / RoutineDecl / For: the declared/loop-variable name
    std::string name;

    // VarDecl: declared type (null => inferred from initializer)
    // RoutineDecl: return type (null => void)
    TypeNodePtr declaredType;

    // VarDecl: initializer expression (see `hasValue`).
    // Return: return value expression (see `hasValue`).
    ExprPtr initOrValue;
    bool hasValue = false;

    // TypeDecl: the type being named.
    TypeNodePtr typeDeclType;

    // RoutineDecl
    std::vector<Param> params;
    RoutineBodyKind routineBodyKind = RoutineBodyKind::ForwardDeclaration;
    ExprPtr exprBody;  // used when routineBodyKind == ExpressionBody

    // Assign
    ExprPtr assignTarget;
    ExprPtr assignValue;

    // CallStatement: a routine call used as a whole statement
    ExprPtr callExpr;

    // If / While: condition. For: loop-variable range
    ExprPtr condition;

    // While / For / RoutineDecl(Block) / If(then-branch): statement list
    std::vector<StmtPtr> body;
    // If: else-branch statement list (see `hasElse`)
    std::vector<StmtPtr> elseBody;
    bool hasElse = false;

    ExprPtr rangeStart;
    ExprPtr rangeEnd;
    bool reverse = false;

    // Print: comma-separated argument list.
    std::vector<ExprPtr> printArgs;
};

struct Program {
    std::vector<StmtPtr> decls;  // each Stmt::kind is VarDecl, TypeDecl or RoutineDecl
};

}
