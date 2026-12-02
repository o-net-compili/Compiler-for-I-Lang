#include "SemanticAnalyzer.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <sstream>

namespace imp {

// DiagnosticMessage

std::string DiagnosticMessage::format() const {
    std::ostringstream oss;
    oss << (severity == Error ? "error" : "warning")
        << " at " << line << ":" << column << ": " << message;
    return oss.str();
}

// Scopе

void Scope::define(const std::string& name, Symbol symbol) {
    symbols_[name] = std::move(symbol);
}

Symbol* Scope::lookup(const std::string& name) {
    auto it = symbols_.find(name);
    if (it != symbols_.end()) {
        return &it->second;
    }
    if (parent_) {
        return parent_->lookup(name);
    }
    return nullptr;
}

Symbol* Scope::lookupLocal(const std::string& name) {
    auto it = symbols_.find(name);
    return it != symbols_.end() ? &it->second : nullptr;
}

// SemanticAnalyzer 

SemanticAnalyzer::SemanticAnalyzer() {
    scopes_.push_back(std::make_unique<Scope>());
    currentScope_ = scopes_.back().get();
}

void SemanticAnalyzer::analyze(Program& program, bool enableOptimizations) {
    diagnostics_.clear();
    stats_ = {};
    scopes_.clear();
    scopes_.push_back(std::make_unique<Scope>());
    currentScope_ = scopes_.back().get();
    currentRoutine_ = nullptr;
    enableOptimizations_ = enableOptimizations;

    // Phase 1: Build symbol table
    buildSymbolTable(program);

    // Phase 2: Semantic checks
    if (!hasErrors()) {
        checkSemantics(program);
    }

    // Phase 3: Optimizations (only if no errors and enabled)
    if (!hasErrors() && enableOptimizations_) {
        optimize(program);
    }
}

bool SemanticAnalyzer::hasErrors() const {
    for (const auto& diag : diagnostics_) {
        if (diag.severity == DiagnosticMessage::Error) {
            return true;
        }
    }
    return false;
}

void SemanticAnalyzer::enterScope() {
    auto newScope = std::make_unique<Scope>(currentScope_);
    currentScope_ = newScope.get();
    scopes_.push_back(std::move(newScope));
}

void SemanticAnalyzer::exitScope() {
    if (currentScope_->parent()) {
        currentScope_ = currentScope_->parent();
    }
}

void SemanticAnalyzer::addError(const std::string& message, int line, int column) {
    diagnostics_.push_back({DiagnosticMessage::Error, message, line, column});
}

void SemanticAnalyzer::addWarning(const std::string& message, int line, int column) {
    diagnostics_.push_back({DiagnosticMessage::Warning, message, line, column});
}

// Phase 1: Symbol Table Construction

void SemanticAnalyzer::buildSymbolTable(Program& program) {
    for (auto& decl : program.decls) {
        if (!decl) continue;

        Symbol symbol;
        symbol.declLine = decl->line;
        symbol.declColumn = decl->column;

        if (decl->kind == StmtKind::VarDecl) {
            symbol.kind = Symbol::Variable;
            symbol.name = decl->name;
            symbol.varType = cloneType(decl->declaredType.get());
            symbol.isInitialized = true; // Storage receives the language's default value.

            if (currentScope_->lookupLocal(decl->name)) {
                addError("variable '" + decl->name + "' is already declared in this scope",
                        decl->line, decl->column);
            } else {
                currentScope_->define(decl->name, std::move(symbol));
            }
        }
        else if (decl->kind == StmtKind::TypeDecl) {
            symbol.kind = Symbol::Type;
            symbol.name = decl->name;
            symbol.typeDefinition = cloneType(decl->typeDeclType.get());

            if (currentScope_->lookupLocal(decl->name)) {
                addError("type '" + decl->name + "' is already declared in this scope",
                        decl->line, decl->column);
            } else {
                currentScope_->define(decl->name, std::move(symbol));
            }
        }
        else if (decl->kind == StmtKind::RoutineDecl) {
            symbol.kind = Symbol::Routine;
            symbol.name = decl->name;
            symbol.returnType = cloneType(decl->declaredType.get());

            for (const auto& param : decl->params) {
                symbol.paramTypes.push_back(cloneType(param.type.get()));
            }

            // Check for duplicate routine names
            Symbol* existing = currentScope_->lookupLocal(decl->name);
            if (existing && existing->kind == Symbol::Routine) {
                // Forward declaration is OK, full redefinition is not
                if (decl->routineBodyKind != RoutineBodyKind::ForwardDeclaration &&
                    existing->routineBody) {
                    addError("routine '" + decl->name + "' is already defined",
                            decl->line, decl->column);
                }
            }

            if (decl->routineBodyKind != RoutineBodyKind::ForwardDeclaration) {
                symbol.routineBody = decl.get();
            }

            currentScope_->define(decl->name, std::move(symbol));
        }
    }

    // Second pass: process routine bodies
    for (auto& decl : program.decls) {
        if (decl && decl->kind == StmtKind::RoutineDecl) {
            processRoutineBody(decl.get());
        }
    }
}

void SemanticAnalyzer::processRoutineBody(Stmt* routine) {
    if (routine->routineBodyKind == RoutineBodyKind::ForwardDeclaration) {
        return;  // No body to process
    }

    Stmt* oldRoutine = currentRoutine_;
    currentRoutine_ = routine;

    enterScope();

    // Add parameters to scope
    for (const auto& param : routine->params) {
        Symbol symbol;
        symbol.kind = Symbol::Variable;
        symbol.name = param.name;
        symbol.varType = cloneType(param.type.get());
        symbol.isInitialized = true;  // Parameters are always initialized
        symbol.declLine = routine->line;
        symbol.declColumn = routine->column;

        if (currentScope_->lookupLocal(param.name)) {
            addError("parameter '" + param.name + "' is already declared",
                    routine->line, routine->column);
        } else {
            currentScope_->define(param.name, std::move(symbol));
        }
    }

    // Process body statements
    std::vector<StmtPtr>* bodyToProcess = nullptr;
    if (routine->routineBodyKind == RoutineBodyKind::Block) {
        bodyToProcess = &routine->body;
    }

    if (bodyToProcess) {
        for (auto& stmt : *bodyToProcess) {
            processDeclaration(stmt.get());
        }
    }

    exitScope();
    currentRoutine_ = oldRoutine;
}

void SemanticAnalyzer::processDeclaration(Stmt* decl) {
    if (!decl) return;

    if (decl->kind == StmtKind::VarDecl) {
        Symbol symbol;
        symbol.kind = Symbol::Variable;
        symbol.name = decl->name;
        symbol.varType = decl->declaredType ? cloneType(decl->declaredType.get())
                                            : inferType(decl->initOrValue.get());
        symbol.isInitialized = true;
        symbol.declLine = decl->line;
        symbol.declColumn = decl->column;

        if (currentScope_->lookupLocal(decl->name)) {
            addError("variable '" + decl->name + "' is already declared in this scope",
                    decl->line, decl->column);
        } else {
            currentScope_->define(decl->name, std::move(symbol));
        }
    }
    else if (decl->kind == StmtKind::TypeDecl) {
        Symbol symbol;
        symbol.kind = Symbol::Type;
        symbol.name = decl->name;
        symbol.typeDefinition = cloneType(decl->typeDeclType.get());
        symbol.declLine = decl->line;
        symbol.declColumn = decl->column;

        if (currentScope_->lookupLocal(decl->name)) {
            addError("type '" + decl->name + "' is already declared in this scope",
                    decl->line, decl->column);
        } else {
            currentScope_->define(decl->name, std::move(symbol));
        }
    }
}

// Phase 2: Semantic Checks

void SemanticAnalyzer::checkSemantics(Program& program) {
    for (auto& decl : program.decls) {
        if (decl->kind == StmtKind::VarDecl) {
            checkExpression(decl->initOrValue.get());
            auto* symbol = currentScope_->lookupLocal(decl->name);
            if (symbol && !symbol->varType) symbol->varType = inferType(decl->initOrValue.get());
        }
    }
    //сheck all top-level declarations
    for (auto& decl : program.decls) {
        if (decl && decl->kind == StmtKind::RoutineDecl) {
            //сheck routine body
            Stmt* oldRoutine = currentRoutine_;
            currentRoutine_ = decl.get();

            enterScope();

            //add parameters to scope
            for (const auto& param : decl->params) {
                Symbol symbol;
                symbol.kind = Symbol::Variable;
                symbol.name = param.name;
                symbol.varType = cloneType(param.type.get());
                symbol.isInitialized = true;
                currentScope_->define(param.name, std::move(symbol));
            }

            //check body
            if (decl->routineBodyKind == RoutineBodyKind::Block) {
                for (auto& stmt : decl->body) {
                    checkStatement(stmt.get());
                }
            } else if (decl->routineBodyKind == RoutineBodyKind::ExpressionBody) {
                checkExpression(decl->exprBody.get());
            }

            //check that non-void routines have return statements
            if (decl->declaredType && decl->routineBodyKind == RoutineBodyKind::Block) {
                checkReturnStatements(decl.get());
            }

            exitScope();
            currentRoutine_ = oldRoutine;
        }
    }
}

void SemanticAnalyzer::checkStatement(Stmt* stmt) {
    if (!stmt) return;

    switch (stmt->kind) {
        case StmtKind::VarDecl:
            if (stmt->declaredType) {
                checkType(stmt->declaredType.get());
            }
            if (stmt->initOrValue) {
                checkExpression(stmt->initOrValue.get());

                //declared type vs initializer type
                if (stmt->declaredType) {
                    TypeNodePtr initType = inferType(stmt->initOrValue.get());
                    if (initType && !checkTypesCompatible(stmt->declaredType.get(), initType.get())) {
                        addError("type mismatch in variable initialization", stmt->line, stmt->column);
                    }
                }
            }
            //register variable in current scope
            processDeclaration(stmt);
            break;

        case StmtKind::TypeDecl:
            checkType(stmt->typeDeclType.get());
            processDeclaration(stmt);
            break;

        case StmtKind::Assign:
            checkExpression(stmt->assignTarget.get());
            checkExpression(stmt->assignValue.get());

            // Check type compatibility
            {
                TypeNodePtr targetType = inferType(stmt->assignTarget.get());
                TypeNodePtr valueType = inferType(stmt->assignValue.get());
                if (targetType && valueType && !checkTypesCompatible(targetType.get(), valueType.get())) {
                    addWarning("type mismatch in assignment", stmt->line, stmt->column);
                }
            }
            break;

        case StmtKind::CallStatement:
            checkExpression(stmt->callExpr.get());
            break;

        case StmtKind::If:
            checkExpression(stmt->condition.get());

            enterScope();
            for (auto& s : stmt->body) {
                checkStatement(s.get());
            }
            exitScope();

            if (stmt->hasElse) {
                enterScope();
                for (auto& s : stmt->elseBody) {
                    checkStatement(s.get());
                }
                exitScope();
            }
            break;

        case StmtKind::While:
            checkExpression(stmt->condition.get());

            loopDepth_++;
            enterScope();
            for (auto& s : stmt->body) {
                checkStatement(s.get());
            }
            exitScope();
            loopDepth_--;
            break;

        case StmtKind::For: {
            if (stmt->rangeStart) {
                checkExpression(stmt->rangeStart.get());
            }
            if (stmt->rangeEnd) {
                checkExpression(stmt->rangeEnd.get());
            }

            loopDepth_++;
            enterScope();

            // Add loop variable to scope
            Symbol loopVar;
            loopVar.kind = Symbol::Variable;
            loopVar.name = stmt->name;
            loopVar.isInitialized = true;
            loopVar.declLine = stmt->line;
            loopVar.declColumn = stmt->column;
            currentScope_->define(stmt->name, std::move(loopVar));

            for (auto& s : stmt->body) {
                checkStatement(s.get());
            }
            exitScope();
            loopDepth_--;
            break;
        }

        case StmtKind::Return:
            // Check: return must be inside a routine
            if (!currentRoutine_) {
                addError("'return' statement outside of routine", stmt->line, stmt->column);
            } else {
                // Check: return value type matches routine return type
                if (stmt->hasValue) {
                    checkExpression(stmt->initOrValue.get());

                    if (!currentRoutine_->declaredType) {
                        addError("'return' with value in void routine", stmt->line, stmt->column);
                    } else {
                        TypeNodePtr returnType = inferType(stmt->initOrValue.get());
                        if (returnType && !checkTypesCompatible(currentRoutine_->declaredType.get(), returnType.get())) {
                            addError("return type mismatch", stmt->line, stmt->column);
                        }
                    }
                } else {
                    if (currentRoutine_->declaredType) {
                        addError("'return' without value in non-void routine", stmt->line, stmt->column);
                    }
                }
            }
            break;

        case StmtKind::Print:
            for (auto& arg : stmt->printArgs) {
                checkExpression(arg.get());
            }
            break;

        default:
            break;
    }
}

void SemanticAnalyzer::checkExpression(Expr* expr) {
    if (!expr) return;

    switch (expr->kind) {
        case ExprKind::Variable: {
            Symbol* sym = currentScope_->lookup(expr->name);
            if (!sym) {
                addError("undeclared variable '" + expr->name + "'", expr->line, expr->column);
            } else if (sym->kind != Symbol::Variable) {
                addError("'" + expr->name + "' is not a variable", expr->line, expr->column);
            } else {
                sym->isUsed = true;
                if (!sym->isInitialized) {
                    addWarning("variable '" + expr->name + "' may be used before initialization",
                              expr->line, expr->column);
                }
            }
            break;
        }

        case ExprKind::FieldAccess:
            checkExpression(expr->base.get());
            // Note: Full field checking requires type resolution
            break;

        case ExprKind::IndexAccess:
            checkExpression(expr->base.get());
            checkExpression(expr->index.get());
            checkArrayBounds(expr->index.get(), expr->base.get());
            break;

        case ExprKind::Call: {
            Symbol* sym = currentScope_->lookup(expr->name);
            if (!sym) {
                addError("undeclared routine '" + expr->name + "'", expr->line, expr->column);
            } else if (sym->kind != Symbol::Routine) {
                addError("'" + expr->name + "' is not a routine", expr->line, expr->column);
            } else {
                sym->isUsed = true;

                // Check argument count
                if (expr->args.size() != sym->paramTypes.size()) {
                    addError("routine '" + expr->name + "' expects " +
                            std::to_string(sym->paramTypes.size()) + " arguments, got " +
                            std::to_string(expr->args.size()), expr->line, expr->column);
                } else {
                    // Check argument types
                    for (size_t i = 0; i < expr->args.size(); ++i) {
                        checkExpression(expr->args[i].get());
                        TypeNodePtr argType = inferType(expr->args[i].get());
                        if (argType && !checkTypesCompatible(sym->paramTypes[i].get(), argType.get())) {
                            addWarning("type mismatch in argument " + std::to_string(i + 1) +
                                      " of routine '" + expr->name + "'", expr->line, expr->column);
                        }
                    }
                }
            }
            break;
        }

        case ExprKind::Unary:
            checkExpression(expr->operand.get());
            break;

        case ExprKind::Binary:
            checkExpression(expr->lhs.get());
            checkExpression(expr->rhs.get());
            break;

        default:
            break;
    }
}

void SemanticAnalyzer::checkType(TypeNode* type) {
    if (!type) return;

    switch (type->kind) {
        case TypeKind::Named: {
            Symbol* sym = currentScope_->lookup(type->name);
            if (!sym) {
                addError("undeclared type '" + type->name + "'", type->line, type->column);
            } else if (sym->kind != Symbol::Type) {
                addError("'" + type->name + "' is not a type", type->line, type->column);
            }
            break;
        }

        case TypeKind::Array:
            if (type->arraySize) {
                checkExpression(type->arraySize.get());
            }
            checkType(type->elementType.get());
            break;

        case TypeKind::Record:
            enterScope();
            for (auto& field : type->fields) {
                checkStatement(field.get());
            }
            exitScope();
            break;

        default:
            break;
    }
}

void SemanticAnalyzer::checkReturnStatements(Stmt* routine) {
    // Simplified check: just warn if non-void routine has no return in body
    // A complete check would need control-flow analysis
    if (!routine->declaredType) return;

    bool hasReturn = false;
    for (const auto& stmt : routine->body) {
        if (stmt && stmt->kind == StmtKind::Return && stmt->hasValue) {
            hasReturn = true;
            break;
        }
    }

    if (!hasReturn && routine->routineBodyKind == RoutineBodyKind::Block) {
        addWarning("non-void routine '" + routine->name + "' may not return a value on all paths",
                  routine->line, routine->column);
    }
}

bool SemanticAnalyzer::checkTypesCompatible(TypeNode* t1, TypeNode* t2) {
    if (!t1 || !t2) return true;  // Can't check if types unknown

    auto resolveNamed = [&](TypeNode* type) {
        std::set<std::string> visited;
        while (type && type->kind == TypeKind::Named && visited.insert(type->name).second) {
            auto* symbol = currentScope_->lookup(type->name);
            if (!symbol || symbol->kind != Symbol::Type) break;
            type = symbol->typeDefinition.get();
        }
        return type;
    };
    t1 = resolveNamed(t1);
    t2 = resolveNamed(t2);

    if (t1->kind != t2->kind) return false;

    switch (t1->kind) {
        case TypeKind::Primitive:
            return !(t1->primitiveKind == TokenKind::KwBoolean &&
                     t2->primitiveKind == TokenKind::KwReal);

        case TypeKind::Named:
            return t1->name == t2->name;

        case TypeKind::Array:
            return checkTypesCompatible(t1->elementType.get(), t2->elementType.get());

        case TypeKind::Record:
            // Simplified: exact field match required
            if (t1->fields.size() != t2->fields.size()) return false;
            for (size_t i = 0; i < t1->fields.size(); ++i) {
                if (t1->fields[i]->name != t2->fields[i]->name) return false;
                if (!checkTypesCompatible(t1->fields[i]->declaredType.get(),
                                         t2->fields[i]->declaredType.get())) {
                    return false;
                }
            }
            return true;

        default:
            return true;
    }
}

void SemanticAnalyzer::checkArrayBounds(Expr* indexExpr, Expr* arrayExpr) {
    // Check if index is a constant and array size is known
    if (!indexExpr || !arrayExpr) return;

    if (indexExpr->kind == ExprKind::IntLiteral) {
        long long index = indexExpr->intValue;

        if (index < 0) {
            addError("array index cannot be negative", indexExpr->line, indexExpr->column);
        }
    }
}

TypeNodePtr SemanticAnalyzer::inferType(Expr* expr) {
    if (!expr) return nullptr;

    switch (expr->kind) {
        case ExprKind::IntLiteral: {
            auto type = std::make_unique<TypeNode>();
            type->kind = TypeKind::Primitive;
            type->primitiveKind = TokenKind::KwInteger;
            return type;
        }

        case ExprKind::RealLiteral: {
            auto type = std::make_unique<TypeNode>();
            type->kind = TypeKind::Primitive;
            type->primitiveKind = TokenKind::KwReal;
            return type;
        }

        case ExprKind::BoolLiteral: {
            auto type = std::make_unique<TypeNode>();
            type->kind = TypeKind::Primitive;
            type->primitiveKind = TokenKind::KwBoolean;
            return type;
        }

        case ExprKind::Variable: {
            Symbol* sym = currentScope_->lookup(expr->name);
            if (sym && sym->kind == Symbol::Variable) {
                return cloneType(sym->varType.get());
            }
            return nullptr;
        }

        case ExprKind::Call: {
            Symbol* sym = currentScope_->lookup(expr->name);
            if (sym && sym->kind == Symbol::Routine) {
                return cloneType(sym->returnType.get());
            }
            return nullptr;
        }

        case ExprKind::Binary:
            // Comparison operators produce boolean
            if (expr->op == TokenKind::Less ||
                expr->op == TokenKind::LessEq ||
                expr->op == TokenKind::Greater ||
                expr->op == TokenKind::GreaterEq ||
                expr->op == TokenKind::Equal ||
                expr->op == TokenKind::NotEqual) {
                auto type = std::make_unique<TypeNode>();
                type->kind = TypeKind::Primitive;
                type->primitiveKind = TokenKind::KwBoolean;
                return type;
            }
            // Boolean operators (and/or/xor) produce boolean
            if (expr->op == TokenKind::KwAnd ||
                expr->op == TokenKind::KwOr ||
                expr->op == TokenKind::KwXor) {
                auto type = std::make_unique<TypeNode>();
                type->kind = TypeKind::Primitive;
                type->primitiveKind = TokenKind::KwBoolean;
                return type;
            }
            // Arithmetic: result type matches operand type (prefer real over integer)
            {
                auto lhsType = inferType(expr->lhs.get());
                auto rhsType = inferType(expr->rhs.get());
                if (lhsType && rhsType &&
                    lhsType->kind == TypeKind::Primitive &&
                    rhsType->kind == TypeKind::Primitive &&
                    lhsType->primitiveKind == rhsType->primitiveKind) {
                    return lhsType;
                }
                // If either operand is real, result is real
                if ((lhsType && lhsType->kind == TypeKind::Primitive &&
                     lhsType->primitiveKind == TokenKind::KwReal) ||
                    (rhsType && rhsType->kind == TypeKind::Primitive &&
                     rhsType->primitiveKind == TokenKind::KwReal)) {
                    auto type = std::make_unique<TypeNode>();
                    type->kind = TypeKind::Primitive;
                    type->primitiveKind = TokenKind::KwReal;
                    return type;
                }
                return lhsType ? std::move(lhsType) : std::move(rhsType);
            }

        case ExprKind::Unary:
            if (expr->op == TokenKind::KwNot) {
                auto type = std::make_unique<TypeNode>();
                type->kind = TypeKind::Primitive;
                type->primitiveKind = TokenKind::KwBoolean;
                return type;
            }
            return inferType(expr->operand.get());

        default:
            return nullptr;
    }
}

//Phase 3

void SemanticAnalyzer::optimize(Program& program) {
    // Optimize all routine bodies
    for (auto& decl : program.decls) {
        if (decl && decl->kind == StmtKind::RoutineDecl) {
            if (decl->routineBodyKind == RoutineBodyKind::Block) {
                optimizeRoutineBody(decl->body);
            } else if (decl->routineBodyKind == RoutineBodyKind::ExpressionBody) {
                optimizeExpression(decl->exprBody);
            }
        }
    }

    // Remove unused top-level variables
    removeUnusedVariables(program.decls);
}

void SemanticAnalyzer::optimizeRoutineBody(std::vector<StmtPtr>& body) {
    // 1. Constant folding and expression simplification
    for (auto& stmt : body) {
        if (stmt) {
            optimizeStatement(stmt, body, 0);
        }
    }

    // 2. Remove unreachable code
    removeUnreachableCode(body);

    // 3. Remove unused local variables
    removeUnusedVariables(body);
}

void SemanticAnalyzer::optimizeStatement(StmtPtr& stmt, std::vector<StmtPtr>&, size_t) {
    if (!stmt) return;

    switch (stmt->kind) {
        case StmtKind::VarDecl:
            if (stmt->initOrValue) {
                optimizeExpression(stmt->initOrValue);
            }
            break;

        case StmtKind::Assign:
            optimizeExpression(stmt->assignValue);
            break;

        case StmtKind::If:
            // Simplify branches
            optimizeExpression(stmt->condition);
            simplifyBranches(stmt);

            for (auto& s : stmt->body) {
                optimizeStatement(s, stmt->body, 0);
            }
            if (stmt->hasElse) {
                for (auto& s : stmt->elseBody) {
                    optimizeStatement(s, stmt->elseBody, 0);
                }
            }
            break;

        case StmtKind::While:
            optimizeExpression(stmt->condition);
            for (auto& s : stmt->body) {
                optimizeStatement(s, stmt->body, 0);
            }
            break;

        case StmtKind::For:
            if (stmt->rangeStart) optimizeExpression(stmt->rangeStart);
            if (stmt->rangeEnd) optimizeExpression(stmt->rangeEnd);
            for (auto& s : stmt->body) {
                optimizeStatement(s, stmt->body, 0);
            }
            break;

        case StmtKind::Return:
            if (stmt->initOrValue) {
                optimizeExpression(stmt->initOrValue);
            }
            break;

        case StmtKind::Print:
            for (auto& arg : stmt->printArgs) {
                optimizeExpression(arg);
            }
            break;

        case StmtKind::CallStatement:
            optimizeExpression(stmt->callExpr);
            break;

        default:
            break;
    }
}

void SemanticAnalyzer::optimizeExpression(ExprPtr& expr) {
    if (!expr) return;

    // First recursively optimize children
    switch (expr->kind) {
        case ExprKind::Binary:
            optimizeExpression(expr->lhs);
            optimizeExpression(expr->rhs);
            break;
        case ExprKind::Unary:
            optimizeExpression(expr->operand);
            break;
        case ExprKind::Call:
            for (auto& arg : expr->args) {
                optimizeExpression(arg);
            }
            break;
        case ExprKind::FieldAccess:
            optimizeExpression(expr->base);
            break;
        case ExprKind::IndexAccess:
            optimizeExpression(expr->base);
            optimizeExpression(expr->index);
            break;
        default:
            break;
    }

    if (isConstantExpression(expr.get())) {
        ExprPtr simplified = simplifyConstantExpression(expr.get());
        if (simplified) {
            expr = std::move(simplified);
            stats_.constantsSimplified++;
        }
    }
}

bool SemanticAnalyzer::isConstantExpression(Expr* expr) {
    if (!expr) return false;

    switch (expr->kind) {
        case ExprKind::IntLiteral:
        case ExprKind::RealLiteral:
        case ExprKind::BoolLiteral:
            return true;

        case ExprKind::Binary:
            return isConstantExpression(expr->lhs.get()) &&
                   isConstantExpression(expr->rhs.get());

        case ExprKind::Unary:
            return isConstantExpression(expr->operand.get());

        default:
            return false;
    }
}

ExprPtr SemanticAnalyzer::simplifyConstantExpression(Expr* expr) {
    if (!expr || !isConstantExpression(expr)) return nullptr;

    if (expr->kind == ExprKind::Binary) {
        // Both operands are constants
        Expr* lhs = expr->lhs.get();
        Expr* rhs = expr->rhs.get();

        // Simplify integer operations
        if (lhs->kind == ExprKind::IntLiteral && rhs->kind == ExprKind::IntLiteral) {
            auto result = std::make_unique<Expr>();
            result->line = expr->line;
            result->column = expr->column;

            long long lval = lhs->intValue;
            long long rval = rhs->intValue;
            auto wrapped = [](std::uint64_t bits) {
                long long value;
                static_assert(sizeof(value) == sizeof(bits), "64-bit integer required");
                std::memcpy(&value, &bits, sizeof(value));
                return value;
            };

            switch (expr->op) {
                case TokenKind::Plus:
                    result->kind = ExprKind::IntLiteral;
                    result->intValue = wrapped(std::uint64_t(lval) + std::uint64_t(rval));
                    return result;
                case TokenKind::Minus:
                    result->kind = ExprKind::IntLiteral;
                    result->intValue = wrapped(std::uint64_t(lval) - std::uint64_t(rval));
                    return result;
                case TokenKind::Star:
                    result->kind = ExprKind::IntLiteral;
                    result->intValue = wrapped(std::uint64_t(lval) * std::uint64_t(rval));
                    return result;
                case TokenKind::Slash:
                    if (rval != 0 && !(lval == std::numeric_limits<long long>::min() && rval == -1)) {
                        result->kind = ExprKind::IntLiteral;
                        result->intValue = lval / rval;
                        return result;
                    }
                    break;
                case TokenKind::Percent:
                    if (rval != 0 && !(lval == std::numeric_limits<long long>::min() && rval == -1)) {
                        result->kind = ExprKind::IntLiteral;
                        result->intValue = lval % rval;
                        return result;
                    }
                    break;
                case TokenKind::Less:
                    result->kind = ExprKind::BoolLiteral;
                    result->boolValue = lval < rval;
                    return result;
                case TokenKind::LessEq:
                    result->kind = ExprKind::BoolLiteral;
                    result->boolValue = lval <= rval;
                    return result;
                case TokenKind::Greater:
                    result->kind = ExprKind::BoolLiteral;
                    result->boolValue = lval > rval;
                    return result;
                case TokenKind::GreaterEq:
                    result->kind = ExprKind::BoolLiteral;
                    result->boolValue = lval >= rval;
                    return result;
                case TokenKind::Equal:
                    result->kind = ExprKind::BoolLiteral;
                    result->boolValue = lval == rval;
                    return result;
                case TokenKind::NotEqual:
                    result->kind = ExprKind::BoolLiteral;
                    result->boolValue = lval != rval;
                    return result;
                default:
                    break;
            }
        }

        // Simplify boolean operations
        if (lhs->kind == ExprKind::BoolLiteral && rhs->kind == ExprKind::BoolLiteral) {
            auto result = std::make_unique<Expr>();
            result->kind = ExprKind::BoolLiteral;
            result->line = expr->line;
            result->column = expr->column;

            bool lval = lhs->boolValue;
            bool rval = rhs->boolValue;

            switch (expr->op) {
                case TokenKind::KwAnd:
                    result->boolValue = lval && rval;
                    return result;
                case TokenKind::KwOr:
                    result->boolValue = lval || rval;
                    return result;
                case TokenKind::KwXor:
                    result->boolValue = lval != rval;
                    return result;
                default:
                    break;
            }
        }
    }
    else if (expr->kind == ExprKind::Unary) {
        Expr* operand = expr->operand.get();

        if (expr->op == TokenKind::KwNot && operand->kind == ExprKind::BoolLiteral) {
            auto result = std::make_unique<Expr>();
            result->kind = ExprKind::BoolLiteral;
            result->line = expr->line;
            result->column = expr->column;
            result->boolValue = !operand->boolValue;
            return result;
        }

        if ((expr->op == TokenKind::Plus || expr->op == TokenKind::Minus) &&
            operand->kind == ExprKind::IntLiteral) {
            if (operand->intValue == std::numeric_limits<long long>::min() && expr->op == TokenKind::Minus)
                return nullptr;
            auto result = std::make_unique<Expr>();
            result->kind = ExprKind::IntLiteral;
            result->line = expr->line;
            result->column = expr->column;
            result->intValue = (expr->op == TokenKind::Minus) ? -operand->intValue : operand->intValue;
            return result;
        }
    }

    return nullptr;
}

void SemanticAnalyzer::simplifyBranches(StmtPtr& stmt) {
    if (!stmt || stmt->kind != StmtKind::If) return;

    Expr* cond = stmt->condition.get();
    if (!cond || cond->kind != ExprKind::BoolLiteral) return;

    if (cond->boolValue) {

        stmt->hasElse = false;
        stmt->elseBody.clear();
        stats_.branchesSimplified++;
    } else {
        if (stmt->hasElse) {
            stmt->body = std::move(stmt->elseBody);
            stmt->hasElse = false;
        } else {
            stmt->body.clear();
        }
        cond->boolValue = true;
        stats_.branchesSimplified++;
    }
}

void SemanticAnalyzer::removeUnreachableCode(std::vector<StmtPtr>& body) {
    for (size_t i = 0; i < body.size(); ++i) {
        if (body[i] && body[i]->kind == StmtKind::Return) {
            if (i + 1 < body.size()) {
                size_t removed = body.size() - i - 1;
                body.erase(body.begin() + i + 1, body.end());
                stats_.unreachableCodeRemoved += removed;
                break;
            }
        }
    }
}

void SemanticAnalyzer::removeUnusedVariables(std::vector<StmtPtr>& body) {
    // Conservatively collect names from this complete subtree. The checking
    // pass has already left the routine scopes, so currentScope_ is global.
    std::set<std::string> used;
    std::function<void(const Expr*)> expression = [&](const Expr* expr) {
        if (!expr) return;
        if (expr->kind == ExprKind::Variable) used.insert(expr->name);
        expression(expr->base.get()); expression(expr->index.get());
        expression(expr->lhs.get()); expression(expr->rhs.get()); expression(expr->operand.get());
        for (const auto& arg : expr->args) expression(arg.get());
    };
    std::function<void(const TypeNode*)> type;
    std::function<void(const Stmt*)> statement;
    type = [&](const TypeNode* node) {
        if (!node) return;
        expression(node->arraySize.get()); type(node->elementType.get());
        for (const auto& field : node->fields) statement(field.get());
    };
    statement = [&](const Stmt* stmt) {
        if (!stmt) return;
        expression(stmt->initOrValue.get()); expression(stmt->exprBody.get());
        expression(stmt->assignTarget.get()); expression(stmt->assignValue.get());
        expression(stmt->condition.get()); expression(stmt->callExpr.get());
        expression(stmt->rangeStart.get()); expression(stmt->rangeEnd.get());
        for (const auto& arg : stmt->printArgs) expression(arg.get());
        type(stmt->declaredType.get()); type(stmt->typeDeclType.get());
        for (const auto& param : stmt->params) type(param.type.get());
        for (const auto& item : stmt->body) statement(item.get());
        for (const auto& item : stmt->elseBody) statement(item.get());
    };
    for (const auto& stmt : body) statement(stmt.get());
    auto it = std::remove_if(body.begin(), body.end(), [&](const StmtPtr& stmt) {
        if (stmt && stmt->kind == StmtKind::VarDecl && !used.count(stmt->name)) {
            // Only literal initializers are proven free of calls, traps and
            // allocations. Keep all other declarations even when unread.
            const Expr* init = stmt->initOrValue.get();
            bool literal = init && (init->kind == ExprKind::IntLiteral || init->kind == ExprKind::RealLiteral ||
                                    init->kind == ExprKind::BoolLiteral);
            bool samePrimitive = !stmt->declaredType || (stmt->declaredType->kind == TypeKind::Primitive &&
                ((init && init->kind == ExprKind::IntLiteral && stmt->declaredType->primitiveKind == TokenKind::KwInteger) ||
                 (init && init->kind == ExprKind::RealLiteral && stmt->declaredType->primitiveKind == TokenKind::KwReal) ||
                 (init && init->kind == ExprKind::BoolLiteral && stmt->declaredType->primitiveKind == TokenKind::KwBoolean)));
            if (literal && samePrimitive) {
                stats_.unusedVariablesRemoved++;
                return true;
            }
        }
        return false;
    });
    body.erase(it, body.end());
}

// Utility Methods

ExprPtr SemanticAnalyzer::cloneExpr(Expr* expr) {
    if (!expr) return nullptr;

    auto cloned = std::make_unique<Expr>();
    cloned->kind = expr->kind;
    cloned->line = expr->line;
    cloned->column = expr->column;
    cloned->intValue = expr->intValue;
    cloned->realValue = expr->realValue;
    cloned->boolValue = expr->boolValue;
    cloned->name = expr->name;
    cloned->op = expr->op;

    if (expr->base) cloned->base = cloneExpr(expr->base.get());
    if (expr->index) cloned->index = cloneExpr(expr->index.get());
    if (expr->operand) cloned->operand = cloneExpr(expr->operand.get());
    if (expr->lhs) cloned->lhs = cloneExpr(expr->lhs.get());
    if (expr->rhs) cloned->rhs = cloneExpr(expr->rhs.get());

    for (const auto& arg : expr->args) {
        cloned->args.push_back(cloneExpr(arg.get()));
    }

    return cloned;
}

TypeNodePtr SemanticAnalyzer::cloneType(TypeNode* type) {
    if (!type) return nullptr;

    auto cloned = std::make_unique<TypeNode>();
    cloned->kind = type->kind;
    cloned->line = type->line;
    cloned->column = type->column;
    cloned->primitiveKind = type->primitiveKind;
    cloned->name = type->name;

    if (type->arraySize) {
        cloned->arraySize = cloneExpr(type->arraySize.get());
    }
    if (type->elementType) {
        cloned->elementType = cloneType(type->elementType.get());
    }
    for (const auto& field : type->fields) {
        auto copy = std::make_unique<Stmt>();
        copy->kind = field->kind;
        copy->name = field->name;
        copy->line = field->line;
        copy->column = field->column;
        copy->declaredType = cloneType(field->declaredType.get());
        copy->hasValue = field->hasValue;
        copy->initOrValue = cloneExpr(field->initOrValue.get());
        cloned->fields.push_back(std::move(copy));
    }

    return cloned;
}

}

