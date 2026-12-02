#include "Ast.h"

namespace imp {

const char* exprKindToString(ExprKind kind) {
    switch (kind) {
        case ExprKind::IntLiteral:   return "IntLiteral";
        case ExprKind::RealLiteral:  return "RealLiteral";
        case ExprKind::BoolLiteral:  return "BoolLiteral";
        case ExprKind::Variable:     return "Variable";
        case ExprKind::FieldAccess:  return "FieldAccess";
        case ExprKind::IndexAccess:  return "IndexAccess";
        case ExprKind::Call:         return "Call";
        case ExprKind::Unary:        return "Unary";
        case ExprKind::Binary:       return "Binary";
    }
    return "?";
}

const char* typeKindToString(TypeKind kind) {
    switch (kind) {
        case TypeKind::Primitive: return "Primitive";
        case TypeKind::Named:     return "Named";
        case TypeKind::Array:     return "Array";
        case TypeKind::Record:    return "Record";
    }
    return "?";
}

const char* stmtKindToString(StmtKind kind) {
    switch (kind) {
        case StmtKind::VarDecl:       return "VarDecl";
        case StmtKind::TypeDecl:      return "TypeDecl";
        case StmtKind::RoutineDecl:   return "RoutineDecl";
        case StmtKind::Assign:        return "Assign";
        case StmtKind::CallStatement: return "CallStatement";
        case StmtKind::If:            return "If";
        case StmtKind::While:         return "While";
        case StmtKind::For:           return "For";
        case StmtKind::Return:        return "Return";
        case StmtKind::Print:         return "Print";
    }
    return "?";
}

}
