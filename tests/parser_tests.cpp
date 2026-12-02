#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "../src/lexer/Lexer.h"
#include "../src/parser/Ast.h"
#include "../src/parser/Parser.h"

#ifndef SAMPLES_DIR
#define SAMPLES_DIR "samples"
#endif

using namespace imp;

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const std::string& description) {
    g_checks++;
    if (!condition) {
        g_failures++;
        std::fprintf(stderr, "FAIL: %s\n", description.c_str());
    }
}

Program parseSource(const std::string& source) {
    Lexer lexer(source);
    Parser parser(lexer.tokenize());
    return parser.parseProgram();
}

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}


void testVarDeclInferredAndTyped() {
    {
        Program p = parseSource("var globalCounter is 0");
        check(p.decls.size() == 1, "inferred var: one top-level decl");
        const Stmt& d = *p.decls[0];
        check(d.kind == StmtKind::VarDecl, "inferred var: kind is VarDecl");
        check(d.name == "globalCounter", "inferred var: name");
        check(d.declaredType == nullptr, "inferred var: no declared type");
        check(d.hasValue && d.initOrValue->kind == ExprKind::IntLiteral &&
                  d.initOrValue->intValue == 0,
              "inferred var: init value 0");
    }
    {
        Program p = parseSource("var x: integer is 10");
        const Stmt& d = *p.decls[0];
        check(d.declaredType != nullptr && d.declaredType->kind == TypeKind::Primitive &&
                  d.declaredType->primitiveKind == TokenKind::KwInteger,
              "typed var: declared type integer");
        check(d.hasValue && d.initOrValue->intValue == 10, "typed var: init value 10");
    }
    {
        Program p = parseSource("var y: real");
        const Stmt& d = *p.decls[0];
        check(d.declaredType != nullptr && d.declaredType->primitiveKind == TokenKind::KwReal,
              "type-only var: declared type real");
        check(!d.hasValue, "type-only var: no initializer");
    }
    {
        bool threw = false;
        try {
            parseSource("var z");
        } catch (const ParserError&) {
            threw = true;
        }
        check(threw, "var with neither type nor initializer is a syntax error");
    }
}

// --- type declarations --------------------------------------------------

void testTypeDeclRecordAndArray() {
    {
        Program p = parseSource(
            "type Point is record\n"
            "    var x: real\n"
            "    var y: real\n"
            "end");
        const Stmt& d = *p.decls[0];
        check(d.kind == StmtKind::TypeDecl && d.name == "Point", "record type: name");
        check(d.typeDeclType->kind == TypeKind::Record, "record type: kind Record");
        check(d.typeDeclType->fields.size() == 2, "record type: two fields");
        check(d.typeDeclType->fields[0]->name == "x" && d.typeDeclType->fields[1]->name == "y",
              "record type: field names in order");
    }
    {
        Program p = parseSource("type IntArray is array [10] integer");
        const TypeNode& t = *p.decls[0]->typeDeclType;
        check(t.kind == TypeKind::Array, "array type: kind Array");
        check(t.arraySize != nullptr && t.arraySize->intValue == 10, "array type: size 10");
        check(t.elementType->primitiveKind == TokenKind::KwInteger, "array type: element integer");
    }
    {
        Program p = parseSource("routine sumArray(arr: array [] integer): integer => 0");
        const Param& param = p.decls[0]->params[0];
        check(param.type->kind == TypeKind::Array && param.type->arraySize == nullptr,
              "sizeless array parameter type has a null size");
    }
}

// --- routine declarations -----------------------------------------------

void testRoutineDeclForms() {
    {
        Program p = parseSource("routine multiply(a: integer, b: integer): integer => a * b");
        const Stmt& d = *p.decls[0];
        check(d.kind == StmtKind::RoutineDecl && d.name == "multiply", "expr-bodied routine: name");
        check(d.params.size() == 2, "expr-bodied routine: two params");
        check(d.routineBodyKind == RoutineBodyKind::ExpressionBody,
              "expr-bodied routine: body kind ExpressionBody");
        check(d.exprBody != nullptr && d.exprBody->kind == ExprKind::Binary,
              "expr-bodied routine: body is a binary expression");
    }
    {
        Program p = parseSource(
            "routine findMax(a: integer, b: integer): integer is\n"
            "    if a > b then\n"
            "        return a\n"
            "    else\n"
            "        return b\n"
            "    end\n"
            "end");
        const Stmt& d = *p.decls[0];
        check(d.routineBodyKind == RoutineBodyKind::Block, "block routine: body kind Block");
        check(d.body.size() == 1 && d.body[0]->kind == StmtKind::If, "block routine: one if-stmt");
    }
    {
        Program p = parseSource("routine isEven(n: integer): boolean\n");
        const Stmt& d = *p.decls[0];
        check(d.routineBodyKind == RoutineBodyKind::ForwardDeclaration,
              "forward declaration: recognized with no body");
        check(d.declaredType != nullptr && d.declaredType->primitiveKind == TokenKind::KwBoolean,
              "forward declaration: return type still parsed");
    }
    {
        Program p = parseSource("routine main() is\nend");
        const Stmt& d = *p.decls[0];
        check(d.declaredType == nullptr, "void routine: no return type");
        check(d.body.empty(), "void routine: empty body parses");
    }
}

// --- statements: if / while / for ----------------------------------------

void testControlFlowStatements() {
    {
        Program p = parseSource(
            "routine r() is\n"
            "    while i > 0 loop\n"
            "        i := i - 1\n"
            "    end\n"
            "end");
        const Stmt& w = *p.decls[0]->body[0];
        check(w.kind == StmtKind::While, "while: kind");
        check(w.condition->kind == ExprKind::Binary, "while: condition parsed");
        check(w.body.size() == 1 && w.body[0]->kind == StmtKind::Assign, "while: body has assignment");
    }
    {
        Program p = parseSource(
            "routine r() is\n"
            "    for i in 1 .. 10 reverse loop\n"
            "        print i\n"
            "    end\n"
            "end");
        const Stmt& f = *p.decls[0]->body[0];
        check(f.kind == StmtKind::For && f.name == "i", "for-range: loop var name");
        check(f.rangeStart->intValue == 1, "for-range: range start");
        check(f.rangeEnd != nullptr && f.rangeEnd->intValue == 10, "for-range: range end");
        check(f.reverse, "for-range: reverse flag set (reverse appears after the range)");
    }
    {
        Program p = parseSource(
            "routine r(arr: array [] integer) is\n"
            "    for element in arr loop\n"
            "        print element\n"
            "    end\n"
            "end");
        const Stmt& f = *p.decls[0]->body[0];
        check(f.rangeEnd == nullptr,
              "for-over-array: no '..' means rangeEnd is null (array-iteration form)");
        check(f.rangeStart->kind == ExprKind::Variable && f.rangeStart->name == "arr",
              "for-over-array: rangeStart holds the array expression");
    }
}

// --- expression precedence -----------------------------------------------

void testExpressionPrecedence() {
    {
        // "1 + 2 * 3" must parse as 1 + (2 * 3): '*' binds tighter than '+'.
        Program p = parseSource("routine r() => 1 + 2 * 3");
        const Expr& e = *p.decls[0]->exprBody;
        check(e.kind == ExprKind::Binary && e.op == TokenKind::Plus,
              "precedence: outermost node is '+'");
        check(e.lhs->kind == ExprKind::IntLiteral && e.lhs->intValue == 1,
              "precedence: '+' left operand is the literal 1");
        check(e.rhs->kind == ExprKind::Binary && e.rhs->op == TokenKind::Star,
              "precedence: '+' right operand is the '2 * 3' subtree");
    }
    {
        // Relational operators bind looser than +/-/*.
        Program p = parseSource("routine r() => a + 1 > b * 2");
        const Expr& e = *p.decls[0]->exprBody;
        check(e.kind == ExprKind::Binary && e.op == TokenKind::Greater,
              "precedence: relation is the outermost node");
        check(e.lhs->op == TokenKind::Plus && e.rhs->op == TokenKind::Star,
              "precedence: both relation operands are arithmetic subtrees");
    }
    {
        // and/or/xor bind looser than relations.
        Program p = parseSource("routine r() => a > b and c > d");
        const Expr& e = *p.decls[0]->exprBody;
        check(e.kind == ExprKind::Binary && e.op == TokenKind::KwAnd,
              "precedence: 'and' is the outermost node above two relations");
    }
    {
        // Parentheses override precedence.
        Program p = parseSource("routine r() => (1 + 2) * 3");
        const Expr& e = *p.decls[0]->exprBody;
        check(e.op == TokenKind::Star && e.lhs->op == TokenKind::Plus,
              "precedence: parentheses force '+' to bind before '*'");
    }
}

// --- unary 'not' and unary sign -------------------------------------------

void testUnaryNotAndSign() {
    {
        Program p = parseSource("routine r() is\n    var c is not a\nend");
        const Stmt& v = *p.decls[0]->body[0];
        check(v.initOrValue->kind == ExprKind::Unary && v.initOrValue->op == TokenKind::KwNot,
              "unary not: wraps the operand");
        check(v.initOrValue->operand->name == "a", "unary not: operand is the variable a");
    }
    {
        Program p = parseSource("routine r() => -x");
        const Expr& e = *p.decls[0]->exprBody;
        check(e.kind == ExprKind::Unary && e.op == TokenKind::Minus, "unary minus on a variable");
    }
    {
        Program p = parseSource("routine r() => -(a + b)");
        const Expr& e = *p.decls[0]->exprBody;
        check(e.kind == ExprKind::Unary && e.op == TokenKind::Minus &&
                  e.operand->kind == ExprKind::Binary,
              "unary minus on a parenthesized expression");
    }
}

// --- ModifiablePrimary chains & assignment/call disambiguation -----------

void testModifiablePrimaryAndCallDisambiguation() {
    {
        Program p = parseSource(
            "routine r() is\n"
            "    r.topLeft.x := 0.0\n"
            "end");
        const Stmt& a = *p.decls[0]->body[0];
        check(a.kind == StmtKind::Assign, "chained field access: still an assignment");
        const Expr& target = *a.assignTarget;
        check(target.kind == ExprKind::FieldAccess && target.name == "x",
              "chained field access: outermost is '.x'");
        check(target.base->kind == ExprKind::FieldAccess && target.base->name == "topLeft",
              "chained field access: middle is '.topLeft'");
        check(target.base->base->kind == ExprKind::Variable && target.base->base->name == "r",
              "chained field access: innermost is the variable");
    }
    {
        Program p = parseSource(
            "routine r() is\n"
            "    pts[1].x := 1.0\n"
            "end");
        const Expr& target = *p.decls[0]->body[0]->assignTarget;
        check(target.kind == ExprKind::FieldAccess && target.base->kind == ExprKind::IndexAccess,
              "index then field access: pts[1].x parses as FieldAccess(IndexAccess(pts, 1), x)");
    }
    {
        Program p = parseSource(
            "routine r() is\n"
            "    printArrayReverse(data)\n"
            "end");
        const Stmt& s = *p.decls[0]->body[0];
        check(s.kind == StmtKind::CallStatement, "bare call is a CallStatement, not an assignment");
        check(s.callExpr->name == "printArrayReverse" && s.callExpr->args.size() == 1,
              "bare call: name and argument count");
    }
    {
        bool threw = false;
        try {
            parseSource("routine r() is\n    p.x\nend");
        } catch (const ParserError&) {
            threw = true;
        }
        check(threw, "a bare ModifiablePrimary with no ':=' and no call is a syntax error");
    }
}

// --- print / return --------------------------------------------------------

void testPrintAndReturn() {
    {
        Program p = parseSource("routine r() is\n    print true, 42\nend");
        const Stmt& pr = *p.decls[0]->body[0];
        check(pr.kind == StmtKind::Print && pr.printArgs.size() == 2, "print: two arguments");
        check(pr.printArgs[0]->kind == ExprKind::BoolLiteral && pr.printArgs[0]->boolValue,
              "print: first argument true");
    }
    {
        Program p = parseSource("routine r(): integer is\n    return\nend");
        const Stmt& ret = *p.decls[0]->body[0];
        check(ret.kind == StmtKind::Return && !ret.hasValue, "bare return has no value");
    }
    {
        Program p = parseSource("routine r(): integer is\n    return n * factorial(n - 1)\nend");
        const Stmt& ret = *p.decls[0]->body[0];
        check(ret.hasValue && ret.initOrValue->kind == ExprKind::Binary,
              "return with an expression value");
    }
}

// --- separators between items ---------------------------------------------

bool throwsParserError(const std::string& source, int* line = nullptr) {
    try {
        parseSource(source);
    } catch (const ParserError& e) {
        if (line) *line = e.line();
        return true;
    }
    return false;
}

void testSeparatorsAreRequired() {
    check(throwsParserError("routine r() is x := 1 y := 2 end"),
          "two statements on one line without ';' are rejected");
    check(!throwsParserError("routine r() is x := 1; y := 2 end"),
          "two statements on one line separated by ';' are accepted");
    check(!throwsParserError("routine r() is\n    if a then x := 1 else x := 2 end\nend"),
          "one-line if: the statement may be followed directly by 'else'/'end'");
    check(throwsParserError("var a is 1 var b is 2"),
          "two top-level declarations on one line without ';' are rejected");
    check(!throwsParserError("type T is record var x: integer; var y: integer end"),
          "record fields separated by ';' on one line are accepted");
    int line = -1;
    check(throwsParserError("routine r() => a < b < c", &line) && line == 1,
          "chained relation 'a < b < c' is a syntax error");
}

// --- full sample programs --------------------------------------------------

void testAllSampleProgramsParseCleanly() {
    static const char* files[] = {
        "02_variables_type_inference.imp",
        "03_expression_bodied_routine.imp",
        "04_if_else_return.imp",
        "05_while_loop.imp",
        "06_for_loop_range_reverse.imp",
        "07_record_dotted_access.imp",
        "08_array_1based_indexing.imp",
        "09_for_loop_over_array.imp",
        "10_forward_declaration_mutual_recursion.imp",
        "11_boolean_operators_extended_not.imp",
        "12_assignment_conversion_table.imp",
        "13_reference_semantics_user_types.imp",
        "14_sizeless_array_parameter.imp",
        "15_recursion_factorial.imp",
        "16_nested_records.imp",
        "17_array_of_records.imp",
        "18_structures_as_parameters.imp",
        "demo_lexer_highlights.imp",
    };

    for (const char* name : files) {
        std::string path = std::string(SAMPLES_DIR) + "/" + name;
        std::string source = readFile(path);
        check(!source.empty(), std::string("sample file readable: ") + path);
        if (source.empty()) continue;

        try {
            Program program = parseSource(source);
            check(!program.decls.empty(), std::string(name) + ": produced a non-empty program");
        } catch (const std::exception& e) {
            check(false, std::string(name) + ": threw while parsing: " + e.what());
        }
    }

    {
        std::string path = std::string(SAMPLES_DIR) + "/01_routine_call_print.imp";
        std::string source = readFile(path);
        Program program = parseSource(source);
        check(program.decls.size() == 1, "01_routine_call_print.imp: current file parses as one routine");
        check(throwsParserError("a.b.c.d"), "bare expression at top level is rejected");
    }
}

}  // namespace

int main() {
    testVarDeclInferredAndTyped();
    testTypeDeclRecordAndArray();
    testRoutineDeclForms();
    testControlFlowStatements();
    testExpressionPrecedence();
    testUnaryNotAndSign();
    testModifiablePrimaryAndCallDisambiguation();
    testPrintAndReturn();
    testSeparatorsAreRequired();
    testAllSampleProgramsParseCleanly();

    std::printf("%d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures == 0 ? 0 : 1;
}
