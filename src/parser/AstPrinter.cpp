#include "AstPrinter.h"

#include <sstream>

namespace imp {

namespace {

// Real literals always keep a decimal point (`1.0`, not `1`) so they can't
// be confused with integer literals in the printed tree.
std::string formatReal(double value) {
    std::ostringstream oss;
    oss.precision(15);
    oss << value;
    std::string s = oss.str();
    if (s.find_first_of(".eEni") == std::string::npos) s += ".0";
    return s;
}

void indent(std::ostream& out, int depth) {
    for (int i = 0; i < depth; i++) out << "  ";
}

void printExpr(const Expr* e, std::ostream& out, int depth);

void printExprChild(const char* label, const Expr* e, std::ostream& out, int depth) {
    if (!e) return;
    indent(out, depth);
    out << label << ":\n";
    printExpr(e, out, depth + 1);
}

void printExpr(const Expr* e, std::ostream& out, int depth) {
    indent(out, depth);
    if (!e) {
        out << "<null>\n";
        return;
    }
    out << exprKindToString(e->kind);
    switch (e->kind) {
        case ExprKind::IntLiteral:
            out << " " << e->intValue << "\n";
            return;
        case ExprKind::RealLiteral:
            out << " " << formatReal(e->realValue) << "\n";
            return;
        case ExprKind::BoolLiteral:
            out << " " << (e->boolValue ? "true" : "false") << "\n";
            return;
        case ExprKind::Variable:
            out << " " << e->name << "\n";
            return;
        case ExprKind::FieldAccess:
            out << " ." << e->name << "\n";
            printExprChild("base", e->base.get(), out, depth + 1);
            return;
        case ExprKind::IndexAccess:
            out << "\n";
            printExprChild("base", e->base.get(), out, depth + 1);
            printExprChild("index", e->index.get(), out, depth + 1);
            return;
        case ExprKind::Call:
            out << " " << e->name << "(" << e->args.size() << " arg(s))\n";
            for (const auto& a : e->args) printExpr(a.get(), out, depth + 1);
            return;
        case ExprKind::Unary:
            out << " " << tokenKindToString(e->op) << "\n";
            printExprChild("operand", e->operand.get(), out, depth + 1);
            return;
        case ExprKind::Binary:
            out << " " << tokenKindToString(e->op) << "\n";
            printExprChild("lhs", e->lhs.get(), out, depth + 1);
            printExprChild("rhs", e->rhs.get(), out, depth + 1);
            return;
    }
}

void printType(const TypeNode* t, std::ostream& out, int depth) {
    indent(out, depth);
    if (!t) {
        out << "<null type>\n";
        return;
    }
    switch (t->kind) {
        case TypeKind::Primitive:
            out << "Type " << tokenKindToString(t->primitiveKind) << "\n";
            return;
        case TypeKind::Named:
            out << "Type " << t->name << "\n";
            return;
        case TypeKind::Array:
            out << "Type array" << (t->arraySize ? "" : " [] (sizeless)") << "\n";
            if (t->arraySize) printExprChild("size", t->arraySize.get(), out, depth + 1);
            indent(out, depth + 1);
            out << "elementType:\n";
            printType(t->elementType.get(), out, depth + 2);
            return;
        case TypeKind::Record:
            out << "Type record (" << t->fields.size() << " field(s))\n";
            for (const auto& f : t->fields) {
                indent(out, depth + 1);
                out << "field " << f->name << ":\n";
                if (f->declaredType) printType(f->declaredType.get(), out, depth + 2);
            }
            return;
    }
}

void printStmt(const Stmt* s, std::ostream& out, int depth);

void printStmtList(const std::vector<StmtPtr>& list, std::ostream& out, int depth) {
    for (const auto& s : list) printStmt(s.get(), out, depth);
}

void printStmt(const Stmt* s, std::ostream& out, int depth) {
    indent(out, depth);
    if (!s) {
        out << "<null stmt>\n";
        return;
    }
    out << stmtKindToString(s->kind);

    switch (s->kind) {
        case StmtKind::VarDecl:
            out << " " << s->name << "\n";
            if (s->declaredType) printType(s->declaredType.get(), out, depth + 1);
            if (s->hasValue) printExprChild("init", s->initOrValue.get(), out, depth + 1);
            return;

        case StmtKind::TypeDecl:
            out << " " << s->name << "\n";
            printType(s->typeDeclType.get(), out, depth + 1);
            return;

        case StmtKind::RoutineDecl: {
            out << " " << s->name << "(";
            for (size_t i = 0; i < s->params.size(); i++) {
                if (i) out << ", ";
                out << s->params[i].name;
            }
            out << ")\n";
            for (const auto& p : s->params) {
                indent(out, depth + 1);
                out << "param " << p.name << ":\n";
                printType(p.type.get(), out, depth + 2);
            }
            if (s->declaredType) {
                indent(out, depth + 1);
                out << "returnType:\n";
                printType(s->declaredType.get(), out, depth + 2);
            }
            switch (s->routineBodyKind) {
                case RoutineBodyKind::Block:
                    indent(out, depth + 1);
                    out << "body:\n";
                    printStmtList(s->body, out, depth + 2);
                    return;
                case RoutineBodyKind::ExpressionBody:
                    printExprChild("exprBody", s->exprBody.get(), out, depth + 1);
                    return;
                case RoutineBodyKind::ForwardDeclaration:
                    indent(out, depth + 1);
                    out << "(forward declaration)\n";
                    return;
            }
            return;
        }

        case StmtKind::Assign:
            out << "\n";
            printExprChild("target", s->assignTarget.get(), out, depth + 1);
            printExprChild("value", s->assignValue.get(), out, depth + 1);
            return;

        case StmtKind::CallStatement:
            out << "\n";
            printExpr(s->callExpr.get(), out, depth + 1);
            return;

        case StmtKind::If:
            out << "\n";
            printExprChild("condition", s->condition.get(), out, depth + 1);
            indent(out, depth + 1);
            out << "then:\n";
            printStmtList(s->body, out, depth + 2);
            if (s->hasElse) {
                indent(out, depth + 1);
                out << "else:\n";
                printStmtList(s->elseBody, out, depth + 2);
            }
            return;

        case StmtKind::While:
            out << "\n";
            printExprChild("condition", s->condition.get(), out, depth + 1);
            indent(out, depth + 1);
            out << "body:\n";
            printStmtList(s->body, out, depth + 2);
            return;

        case StmtKind::For:
            out << " " << s->name << (s->reverse ? " (reverse)" : "") << "\n";
            printExprChild("rangeStart", s->rangeStart.get(), out, depth + 1);
            if (s->rangeEnd) printExprChild("rangeEnd", s->rangeEnd.get(), out, depth + 1);
            indent(out, depth + 1);
            out << "body:\n";
            printStmtList(s->body, out, depth + 2);
            return;

        case StmtKind::Return:
            out << "\n";
            if (s->hasValue) printExprChild("value", s->initOrValue.get(), out, depth + 1);
            return;

        case StmtKind::Print:
            out << " (" << s->printArgs.size() << " arg(s))\n";
            for (const auto& a : s->printArgs) printExpr(a.get(), out, depth + 1);
            return;
    }
}

} 

void printProgram(const Program& program, std::ostream& out) {
    out << "Program (" << program.decls.size() << " top-level declaration(s))\n";
    printStmtList(program.decls, out, 1);
}

}
