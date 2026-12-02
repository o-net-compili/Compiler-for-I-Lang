#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../parser/Ast.h"

namespace imp {

// Symbol table entry for variables, types, and routines
struct Symbol {
    enum Kind { Variable, Type, Routine };
    Kind kind;
    std::string name;

    //for variables
    TypeNodePtr varType;
    bool isInitialized = false;
    bool isUsed = false;
    int declLine = 0;
    int declColumn = 0;

    TypeNodePtr typeDefinition;

    //for routines
    std::vector<TypeNodePtr> paramTypes;
    TypeNodePtr returnType;  //nullptr means void
    Stmt* routineBody = nullptr;  // для возможной вставки inline
};

class Scope {
public:
    explicit Scope(Scope* parent = nullptr) : parent_(parent) {}

    void define(const std::string& name, Symbol symbol);
    Symbol* lookup(const std::string& name);
    Symbol* lookupLocal(const std::string& name);
    Scope* parent() const { return parent_; }

    const std::map<std::string, Symbol>& symbols() const { return symbols_; }

private:
    Scope* parent_;
    std::map<std::string, Symbol> symbols_;
};

struct DiagnosticMessage {
    enum Severity { Error, Warning };
    Severity severity;
    std::string message;
    int line;
    int column;

    std::string format() const;
};

class SemanticAnalyzer {
public:
    SemanticAnalyzer();

    void analyze(Program& program, bool enableOptimizations = true);

    //diagnostic messages
    const std::vector<DiagnosticMessage>& diagnostics() const { return diagnostics_; }
    bool hasErrors() const;

    // Statistics about optimizations performed
    struct OptimizationStats {
        int constantsSimplified = 0;
        int unusedVariablesRemoved = 0;
        int functionsInlined = 0;
        int branchesSimplified = 0;
        int unreachableCodeRemoved = 0;
    };

    const OptimizationStats& stats() const { return stats_; }

private:
    // Phase 1
    void buildSymbolTable(Program& program);
    void processDeclaration(Stmt* decl);
    void processRoutineBody(Stmt* routine);

    // Phase 2: Semantic checks
    void checkSemantics(Program& program);
    void checkStatement(Stmt* stmt);
    void checkExpression(Expr* expr);
    void checkType(TypeNode* type);

    // Specific semantic checks
    void checkDeclarationsBeforeUse();
    void checkReturnStatements(Stmt* routine);
    bool checkTypesCompatible(TypeNode* t1, TypeNode* t2);
    void checkArrayBounds(Expr* indexExpr, Expr* arrayExpr);

    // Phase 3: AST-modifying
    void optimize(Program& program);
    void optimizeStatement(StmtPtr& stmt, std::vector<StmtPtr>& stmtList, size_t index);
    void optimizeExpression(ExprPtr& expr);
    void optimizeRoutineBody(std::vector<StmtPtr>& body);

    // Specific optimizations
    ExprPtr simplifyConstantExpression(Expr* expr);
    bool isConstantExpression(Expr* expr);
    void removeUnusedVariables(std::vector<StmtPtr>& body);
    bool tryInlineFunction(Stmt* callStmt, StmtPtr& replacement);
    void simplifyBranches(StmtPtr& stmt);
    void removeUnreachableCode(std::vector<StmtPtr>& body);

    // Utility methods
    void enterScope();
    void exitScope();
    void addError(const std::string& message, int line, int column);
    void addWarning(const std::string& message, int line, int column);
    TypeNodePtr inferType(Expr* expr);
    ExprPtr cloneExpr(Expr* expr);
    TypeNodePtr cloneType(TypeNode* type);

    // Context tracking
    Scope* currentScope_;
    std::vector<std::unique_ptr<Scope>> scopes_;

    Stmt* currentRoutine_ = nullptr;  // Track current routine for return checks
    int loopDepth_ = 0;  // Track loop nesting for break checks

    std::vector<DiagnosticMessage> diagnostics_;
    OptimizationStats stats_;
    bool enableOptimizations_;
};

}
