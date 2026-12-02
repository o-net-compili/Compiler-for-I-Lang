#include "WasmGenerator.h"
#include "WasmBinary.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <set>
#include <stdexcept>

namespace imp {
namespace {
using namespace wasm;

enum class Kind { Void, Integer, Real, Boolean, Array, Record };
struct Type;
using TypePtr = std::shared_ptr<Type>;
struct Binding {
    TypePtr type;
    std::uint32_t index = 0;
    bool global = false;
    bool typeName = false;
    bool readOnly = false;
    bool recordField = false;
};
struct Field {
    const Stmt *declaration;
    TypePtr type;
};
struct Type {
    Kind kind;
    TypePtr element;
    const Expr *size = nullptr;
    std::vector<Field> fields;
    std::vector<std::map<std::string, Binding>> definitionScopes;
    explicit Type(Kind value) : kind(value) {}
    std::uint8_t machine() const {
        if (kind == Kind::Void)
            return Void;
        if (kind == Kind::Integer)
            return I64;
        if (kind == Kind::Real)
            return F64;
        return I32;
    }
};
struct Routine {
    const Stmt *declaration;
    const Stmt *definition;
    std::vector<TypePtr> params;
    TypePtr result;
    std::uint32_t index;
};

constexpr std::uint32_t PrintInteger = 0, PrintReal = 1, PrintBoolean = 2;
constexpr std::uint32_t PrintEnd = 3, Fail = 4, Allocate = 5, Index = 6, Round = 7;
constexpr std::uint32_t FirstRoutine = 8;
constexpr std::int64_t MaxHeap = 256 * 1024 * 1024;

template <class Node> [[noreturn]] void error(const Node *node, const std::string &message) {
    throw std::runtime_error("code generation error at " + std::to_string(node->line) + ":" +
                             std::to_string(node->column) + ": " + message);
}

bool aggregate(const TypePtr &type) {
    return type->kind == Kind::Array || type->kind == Kind::Record;
}
bool sameType(const TypePtr &left, const TypePtr &right) {
    if (left->kind != right->kind)
        return false;
    if (left->kind == Kind::Array)
        return sameType(left->element, right->element);
    if (left->kind == Kind::Record) {
        if (left->fields.size() != right->fields.size())
            return false;
        for (std::size_t i = 0; i < left->fields.size(); ++i) {
            if (left->fields[i].declaration->name != right->fields[i].declaration->name ||
                !sameType(left->fields[i].type, right->fields[i].type))
                return false;
        }
    }
    return true;
}
bool sameSignature(const TypePtr &left, const TypePtr &right) {
    if (!sameType(left, right))
        return false;
    if (left->kind == Kind::Array) {
        if (bool(left->size) != bool(right->size))
            return false;
        if (left->size && left->size->kind == ExprKind::IntLiteral &&
            right->size->kind == ExprKind::IntLiteral &&
            left->size->intValue != right->size->intValue)
            return false;
        return sameSignature(left->element, right->element);
    }
    if (left->kind == Kind::Record) {
        for (std::size_t i = 0; i < left->fields.size(); ++i)
            if (!sameSignature(left->fields[i].type, right->fields[i].type))
                return false;
    }
    return true;
}
const char *typeName(const TypePtr &type) {
    switch (type->kind) {
    case Kind::Void:
        return "void";
    case Kind::Integer:
        return "integer";
    case Kind::Real:
        return "real";
    case Kind::Boolean:
        return "boolean";
    case Kind::Array:
        return "array";
    case Kind::Record:
        return "record";
    }
    return "?";
}

class Generator {
  public:
    std::vector<std::uint8_t> generate(const Program &program);

  private:
    TypePtr integer_ = std::make_shared<Type>(Kind::Integer);
    TypePtr real_ = std::make_shared<Type>(Kind::Real);
    TypePtr boolean_ = std::make_shared<Type>(Kind::Boolean);
    TypePtr void_ = std::make_shared<Type>(Kind::Void);
    std::vector<std::map<std::string, Binding>> scopes_{1};
    std::map<const TypeNode *, TypePtr> recordTypes_;
    std::map<std::string, Routine> routines_;
    std::map<std::string, const Stmt *> routineDeclarations_;
    std::set<const Stmt *> registeredDeclarations_;
    std::vector<std::string> routineOrder_;
    std::vector<Function> functions_;
    std::vector<TypePtr> globals_;
    Function *function_ = nullptr;
    TypePtr returnType_;
    Bytes &code() {
        return function_->code;
    }
    Binding lookup(const std::string &name, const Expr *at);
    void define(const std::string &name, Binding value, const Stmt *at);
    TypePtr resolve(const TypeNode *node);
    TypePtr typeOf(const Expr *expr);
    TypePtr binaryType(const Expr *expr);
    std::pair<std::uint32_t, TypePtr> field(const Expr *expr);
    void expression(const Expr *expr);
    void converted(const Expr *expr, const TypePtr &target, bool checkSize = true);
    void convert(const TypePtr &source, const TypePtr &target, const Expr *at, bool checkSize);
    void address(const Expr *expr);
    void load(const TypePtr &type);
    void store(const TypePtr &type);
    void defaultValue(const TypePtr &type, const Stmt *at);
    void inDefinition(const TypePtr &type, const std::function<void()> &emit);
    void statement(const Stmt *stmt, bool global = false);
    void body(const std::vector<StmtPtr> &statements);
    void forLoop(const Stmt *stmt);
    void registerRoutine(const Stmt *stmt);
    void compileRoutine(const Routine &routine);
    void runtime();
    void failIf(int reason);
    void checkInitialized(const Binding &binding);
    Bytes module(std::uint32_t startIndex);
};

Binding Generator::lookup(const std::string &name, const Expr *at) {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        auto found = scope->find(name);
        if (found != scope->end())
            return found->second;
    }
    error(at, "undeclared name '" + name + "'");
}
void Generator::define(const std::string &name, Binding value, const Stmt *at) {
    if (!scopes_.back().emplace(name, std::move(value)).second)
        error(at, "duplicate declaration '" + name + "'");
}
TypePtr Generator::resolve(const TypeNode *node) {
    if (!node)
        return void_;
    if (node->kind == TypeKind::Primitive) {
        if (node->primitiveKind == TokenKind::KwInteger)
            return integer_;
        if (node->primitiveKind == TokenKind::KwReal)
            return real_;
        return boolean_;
    }
    if (node->kind == TypeKind::Named) {
        for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
            auto found = scope->find(node->name);
            if (found != scope->end()) {
                if (!found->second.typeName)
                    error(node, "expected type '" + node->name + "'");
                return found->second.type;
            }
        }
        error(node, "undeclared type '" + node->name + "'");
    }
    if (node->kind == TypeKind::Array) {
        auto type = std::make_shared<Type>(Kind::Array);
        type->element = resolve(node->elementType.get());
        type->size = node->arraySize.get();
        type->definitionScopes.assign(scopes_.begin() + 1, scopes_.end());
        return type;
    }
    auto cached = recordTypes_.find(node);
    if (cached != recordTypes_.end())
        return cached->second;
    auto type = std::make_shared<Type>(Kind::Record);
    type->definitionScopes.assign(scopes_.begin() + 1, scopes_.end());
    std::map<std::string, bool> names;
    scopes_.emplace_back();
    for (const auto &member : node->fields) {
        if (!names.emplace(member->name, true).second)
            error(member.get(), "duplicate record field");
        auto memberType = member->declaredType ? resolve(member->declaredType.get())
                                               : typeOf(member->initOrValue.get());
        if (memberType->kind == Kind::Void)
            error(member.get(), "void record field");
        type->fields.push_back({member.get(), memberType});
        define(member->name, {memberType, 0, false, false, false, true}, member.get());
    }
    scopes_.pop_back();
    recordTypes_[node] = type;
    return type;
}
std::pair<std::uint32_t, TypePtr> Generator::field(const Expr *expr) {
    auto type = typeOf(expr->base.get());
    if (type->kind == Kind::Array && expr->name == "size")
        return {0, integer_};
    if (type->kind != Kind::Record)
        error(expr, "field access requires a record or array.size");
    for (std::size_t i = 0; i < type->fields.size(); ++i) {
        if (type->fields[i].declaration->name == expr->name)
            return {static_cast<std::uint32_t>(i * 8), type->fields[i].type};
    }
    error(expr, "unknown record field '" + expr->name + "'");
}
TypePtr Generator::typeOf(const Expr *expr) {
    if (!expr)
        return void_;
    switch (expr->kind) {
    case ExprKind::IntLiteral:
        return integer_;
    case ExprKind::RealLiteral:
        return real_;
    case ExprKind::BoolLiteral:
        return boolean_;
    case ExprKind::Variable: {
        auto binding = lookup(expr->name, expr);
        if (binding.typeName)
            error(expr, "type name used as value");
        return binding.type;
    }
    case ExprKind::FieldAccess:
        return field(expr).second;
    case ExprKind::IndexAccess: {
        auto type = typeOf(expr->base.get());
        if (type->kind != Kind::Array)
            error(expr, "indexing requires an array");
        if (typeOf(expr->index.get())->kind != Kind::Integer)
            error(expr, "array index must be integer");
        return type->element;
    }
    case ExprKind::Call: {
        // A local variable/type shadows a global routine name.
        for (const auto &scope : scopes_)
            if (scope.count(expr->name))
                error(expr, "name '" + expr->name + "' is not a routine");
        auto found = routines_.find(expr->name);
        if (found == routines_.end()) {
            auto declaration = routineDeclarations_.find(expr->name);
            if (declaration == routineDeclarations_.end())
                error(expr, "undeclared routine '" + expr->name + "'");
            registerRoutine(declaration->second);
            found = routines_.find(expr->name);
        }
        if (found->second.params.size() != expr->args.size())
            error(expr, "wrong argument count");
        return found->second.result;
    }
    case ExprKind::Unary: {
        auto operand = typeOf(expr->operand.get());
        if (expr->op == TokenKind::KwNot) {
            if (operand->kind != Kind::Boolean)
                error(expr, "not requires boolean");
            return boolean_;
        }
        if (operand->kind != Kind::Integer && operand->kind != Kind::Real)
            error(expr, "unary sign requires a number");
        return operand;
    }
    case ExprKind::Binary:
        return binaryType(expr);
    }
    error(expr, "unsupported expression");
}
TypePtr Generator::binaryType(const Expr *expr) {
    auto left = typeOf(expr->lhs.get()), right = typeOf(expr->rhs.get());
    switch (expr->op) {
    case TokenKind::KwAnd:
    case TokenKind::KwOr:
    case TokenKind::KwXor:
        if (left->kind != Kind::Boolean || right->kind != Kind::Boolean)
            error(expr, "logical operators require booleans");
        return boolean_;
    case TokenKind::Equal:
    case TokenKind::NotEqual:
        if (sameType(left, right) && left->kind != Kind::Void)
            return boolean_;
        break;
    default:
        break;
    }
    bool numeric = (left->kind == Kind::Integer || left->kind == Kind::Real) &&
                   (right->kind == Kind::Integer || right->kind == Kind::Real);
    if (!numeric)
        error(expr, "operator requires compatible operands");
    if (expr->op == TokenKind::Percent &&
        (left->kind != Kind::Integer || right->kind != Kind::Integer))
        error(expr, "% requires integers");
    switch (expr->op) {
    case TokenKind::Less:
    case TokenKind::LessEq:
    case TokenKind::Greater:
    case TokenKind::GreaterEq:
    case TokenKind::Equal:
    case TokenKind::NotEqual:
        return boolean_;
    default:
        return left->kind == Kind::Real || right->kind == Kind::Real ? real_ : integer_;
    }
}

void Generator::load(const TypePtr &type) {
    auto machine = type->machine();
    code().memory(machine == I64 ? 0x29 : machine == F64 ? 0x2b : 0x28, machine == I32 ? 2 : 3);
}
void Generator::store(const TypePtr &type) {
    auto machine = type->machine();
    code().memory(machine == I64 ? 0x37 : machine == F64 ? 0x39 : 0x36, machine == I32 ? 2 : 3);
}
void Generator::address(const Expr *expr) {
    if (expr->kind == ExprKind::FieldAccess) {
        if (typeOf(expr->base.get())->kind == Kind::Array)
            error(expr, "array.size is read-only");
        auto offset = field(expr).first;
        expression(expr->base.get());
        code().i32(offset);
        code().byte(0x6a);
    } else if (expr->kind == ExprKind::IndexAccess) {
        typeOf(expr);
        expression(expr->base.get());
        expression(expr->index.get());
        code().call(Index);
    } else
        error(expr, "expected assignable field or array element");
}
void Generator::converted(const Expr *expr, const TypePtr &target, bool checkSize) {
    auto source = typeOf(expr);
    expression(expr);
    convert(source, target, expr, checkSize);
}
void Generator::convert(const TypePtr &source, const TypePtr &target, const Expr *at,
                        bool checkSize) {
    if (source->kind == Kind::Void || target->kind == Kind::Void)
        error(at, "void value in expression");
    if (aggregate(source) || aggregate(target)) {
        if (!sameType(source, target))
            error(at, "incompatible reference types");
        // Sized destinations require the same runtime array length.
        if (checkSize && target->kind == Kind::Array && target->size) {
            auto pointer = function_->local(I32);
            code().tee(pointer);
            load(integer_);
            inDefinition(target, [&] {
                if (typeOf(target->size)->kind != Kind::Integer)
                    error(target->size, "array size must be integer");
                expression(target->size);
            });
            code().byte(0x52);
            failIf(4);
            code().get(pointer);
        }
        return;
    }
    if (source->kind == target->kind)
        return;
    if (target->kind == Kind::Real) {
        code().byte(source->kind == Kind::Integer ? 0xb9 : 0xb7);
    } else if (target->kind == Kind::Integer) {
        if (source->kind == Kind::Real)
            code().call(Round);
        else
            code().byte(0xad);
    } else {
        // Language conversion to boolean is defined only for integer 0 or 1.
        if (source->kind != Kind::Integer)
            error(at, "real cannot be converted to boolean");
        auto value = function_->local(I64);
        code().tee(value);
        code().i64(1);
        code().byte(0x56);
        failIf(6);
        code().get(value);
        code().byte(0xa7);
    }
}

void Generator::expression(const Expr *expr) {
    auto type = typeOf(expr);
    switch (expr->kind) {
    case ExprKind::IntLiteral:
        code().i64(expr->intValue);
        return;
    case ExprKind::RealLiteral:
        code().f64(expr->realValue);
        return;
    case ExprKind::BoolLiteral:
        code().i32(expr->boolValue);
        return;
    case ExprKind::Variable: {
        auto binding = lookup(expr->name, expr);
        checkInitialized(binding);
        code().indexed(binding.global ? 0x23 : 0x20, binding.index);
        return;
    }
    case ExprKind::FieldAccess:
        if (typeOf(expr->base.get())->kind == Kind::Array)
            expression(expr->base.get());
        else
            address(expr);
        load(type);
        return;
    case ExprKind::IndexAccess:
        address(expr);
        load(type);
        return;
    case ExprKind::Call: {
        const auto &routine = routines_.at(expr->name);
        for (std::size_t i = 0; i < expr->args.size(); ++i)
            converted(expr->args[i].get(), routine.params[i], false);
        code().call(routine.index);
        return;
    }
    case ExprKind::Unary:
        if (expr->op == TokenKind::Minus && type->kind == Kind::Integer)
            code().i64(0);
        expression(expr->operand.get());
        if (expr->op == TokenKind::KwNot)
            code().byte(0x45);
        else if (expr->op == TokenKind::Minus)
            code().byte(type->kind == Kind::Real ? 0x9a : 0x7d);
        return;
    case ExprKind::Binary:
        break;
    }
    auto left = typeOf(expr->lhs.get()), right = typeOf(expr->rhs.get());
    auto operandType = left;
    if (left->kind == Kind::Real || right->kind == Kind::Real)
        operandType = real_;
    if (aggregate(operandType)) {
        expression(expr->lhs.get());
        expression(expr->rhs.get());
    } else {
        converted(expr->lhs.get(), operandType);
        converted(expr->rhs.get(), operandType);
    }
    const bool real = operandType->kind == Kind::Real;
    const bool wide = operandType->machine() == I64;
    std::uint8_t opcode = 0;
    switch (expr->op) {
    case TokenKind::Plus:
        opcode = real ? 0xa0 : 0x7c;
        break;
    case TokenKind::Minus:
        opcode = real ? 0xa1 : 0x7d;
        break;
    case TokenKind::Star:
        opcode = real ? 0xa2 : 0x7e;
        break;
    case TokenKind::Slash:
        opcode = real ? 0xa3 : 0x7f;
        break;
    case TokenKind::Percent:
        opcode = 0x81;
        break;
    case TokenKind::Equal:
        opcode = real ? 0x61 : wide ? 0x51 : 0x46;
        break;
    case TokenKind::NotEqual:
        opcode = real ? 0x62 : wide ? 0x52 : 0x47;
        break;
    case TokenKind::Less:
        opcode = real ? 0x63 : 0x53;
        break;
    case TokenKind::Greater:
        opcode = real ? 0x64 : 0x55;
        break;
    case TokenKind::LessEq:
        opcode = real ? 0x65 : 0x57;
        break;
    case TokenKind::GreaterEq:
        opcode = real ? 0x66 : 0x59;
        break;
    case TokenKind::KwAnd:
        opcode = 0x71;
        break;
    case TokenKind::KwOr:
        opcode = 0x72;
        break;
    case TokenKind::KwXor:
        opcode = 0x73;
        break;
    default:
        error(expr, "unsupported binary operator");
    }
    code().byte(opcode);
}

void Generator::failIf(int reason) {
    code().block(0x04);
    code().i32(reason);
    code().call(Fail);
    code().byte(0x00);
    code().endBlock();
}

void Generator::checkInitialized(const Binding &binding) {
    if (binding.global) {
        code().indexed(0x23, static_cast<std::uint32_t>(globals_.size()) + binding.index);
        code().byte(0x45);
        failIf(7);
    }
}

void Generator::inDefinition(const TypePtr &type, const std::function<void()> &emit) {
    auto saved = scopes_;
    auto locals = type->definitionScopes;
    for (auto &scope : locals) {
        for (auto &item : scope) {
            if (item.second.recordField)
                item.second = lookup(item.first, type->size);
        }
    }
    scopes_.resize(1);
    scopes_.insert(scopes_.end(), locals.begin(), locals.end());
    emit();
    scopes_ = std::move(saved);
}

void Generator::defaultValue(const TypePtr &type, const Stmt *at) {
    if (!aggregate(type)) {
        if (type->kind == Kind::Real)
            code().f64(0);
        else if (type->kind == Kind::Integer)
            code().i64(0);
        else
            code().i32(0);
        return;
    }
    auto pointer = function_->local(I32);
    if (type->kind == Kind::Record) {
        code().i64(std::max<std::int64_t>(8, type->fields.size() * 8));
        code().call(Allocate);
        code().set(pointer);
        inDefinition(type, [&] {
            scopes_.emplace_back();
            for (std::size_t i = 0; i < type->fields.size(); ++i) {
                const auto &member = type->fields[i];
                code().get(pointer);
                code().i32(static_cast<std::int32_t>(i * 8));
                code().byte(0x6a);
                if (member.declaration->hasValue)
                    converted(member.declaration->initOrValue.get(), member.type);
                else
                    defaultValue(member.type, member.declaration);
                auto value = function_->local(member.type->machine());
                code().tee(value);
                store(member.type);
                define(member.declaration->name, {member.type, value, false, false, false, true},
                       member.declaration);
            }
            scopes_.pop_back();
        });
    } else {
        if (!type->size)
            error(at, "sizeless array requires an initializer or parameter value");
        auto length = function_->local(I64);
        inDefinition(type, [&] {
            if (typeOf(type->size)->kind != Kind::Integer)
                error(type->size, "array size must be integer");
            expression(type->size);
        });
        code().set(length);
        code().get(length);
        code().i64(0);
        code().byte(0x53);
        failIf(5);
        code().get(length);
        code().i64(MaxHeap / 8 - 1);
        code().byte(0x55);
        failIf(5);
        code().get(length);
        code().i64(1);
        code().byte(0x7c);
        code().i64(8);
        code().byte(0x7e);
        code().call(Allocate);
        code().set(pointer);
        code().get(pointer);
        code().get(length);
        store(integer_);
        auto index = function_->local(I64);
        code().i64(1);
        code().set(index);
        code().block();
        code().block(0x03);
        code().get(index);
        code().get(length);
        code().byte(0x55);
        code().indexed(0x0d, 1);
        code().get(pointer);
        code().get(index);
        code().call(Index);
        defaultValue(type->element, at);
        store(type->element);
        code().get(index);
        code().i64(1);
        code().byte(0x7c);
        code().set(index);
        code().indexed(0x0c, 0);
        code().endBlock();
        code().endBlock();
    }
    code().get(pointer);
}

void Generator::body(const std::vector<StmtPtr> &statements) {
    scopes_.emplace_back();
    for (const auto &stmt : statements)
        statement(stmt.get());
    scopes_.pop_back();
}
void Generator::statement(const Stmt *stmt, bool global) {
    switch (stmt->kind) {
    case StmtKind::TypeDecl:
        define(stmt->name, {resolve(stmt->typeDeclType.get()), 0, false, true}, stmt);
        return;
    case StmtKind::VarDecl: {
        auto type = stmt->declaredType ? resolve(stmt->declaredType.get())
                                       : typeOf(stmt->initOrValue.get());
        if (type->kind == Kind::Void)
            error(stmt, "variable cannot contain void");
        if (stmt->hasValue && !stmt->declaredType)
            expression(stmt->initOrValue.get());
        else if (stmt->hasValue)
            converted(stmt->initOrValue.get(), type);
        else
            defaultValue(type, stmt);
        auto index = global ? scopes_[0].at(stmt->name).index : function_->local(type->machine());
        code().indexed(global ? 0x24 : 0x21, index);
        if (global) {
            code().i32(1);
            code().indexed(0x24, static_cast<std::uint32_t>(globals_.size()) + index);
        }
        if (!global)
            define(stmt->name, {type, index, false}, stmt);
        return;
    }
    case StmtKind::Assign: {
        auto target = stmt->assignTarget.get();
        auto type = typeOf(target);
        if (target->kind == ExprKind::Variable) {
            auto binding = lookup(target->name, target);
            if (binding.readOnly)
                error(target, "loop variable is read-only");
            checkInitialized(binding);
            converted(stmt->assignValue.get(), type, false);
            if (type->kind == Kind::Array && type->size) {
                auto pointer = function_->local(I32);
                code().tee(pointer);
                load(integer_);
                code().indexed(binding.global ? 0x23 : 0x20, binding.index);
                load(integer_);
                code().byte(0x52);
                failIf(4);
                code().get(pointer);
            }
            code().indexed(binding.global ? 0x24 : 0x21, binding.index);
        } else {
            auto slot = function_->local(I32);
            address(target);
            code().tee(slot);
            converted(stmt->assignValue.get(), type, false);
            if (type->kind == Kind::Array && type->size) {
                auto pointer = function_->local(I32);
                code().tee(pointer);
                load(integer_);
                code().get(slot);
                load(type);
                load(integer_);
                code().byte(0x52);
                failIf(4);
                code().get(pointer);
            }
            store(type);
        }
        return;
    }
    case StmtKind::CallStatement:
        expression(stmt->callExpr.get());
        if (typeOf(stmt->callExpr.get())->kind != Kind::Void)
            code().byte(0x1a);
        return;
    case StmtKind::Print:
        // Evaluate every operand before calling the host, so nested prints
        // during argument evaluation cannot split this output line.
        {
            std::vector<std::pair<std::uint32_t, TypePtr>> values;
            for (const auto &arg : stmt->printArgs) {
                auto type = typeOf(arg.get());
                if (aggregate(type) || type->kind == Kind::Void)
                    error(arg.get(), "print requires a primitive value");
                auto local = function_->local(type->machine());
                expression(arg.get());
                code().set(local);
                values.emplace_back(local, type);
            }
            for (const auto &value : values) {
                code().get(value.first);
                code().call(value.second->kind == Kind::Real      ? PrintReal
                            : value.second->kind == Kind::Integer ? PrintInteger
                                                                  : PrintBoolean);
            }
            code().call(PrintEnd);
        }
        return;
    case StmtKind::Return:
        if (stmt->hasValue) {
            if (returnType_->kind == Kind::Void)
                error(stmt, "value returned from void routine");
            converted(stmt->initOrValue.get(), returnType_);
        } else if (returnType_->kind != Kind::Void)
            error(stmt, "missing return value");
        code().byte(0x0f);
        return;
    case StmtKind::If:
        if (typeOf(stmt->condition.get())->kind != Kind::Boolean)
            error(stmt, "if condition must be boolean");
        expression(stmt->condition.get());
        code().block(0x04);
        body(stmt->body);
        if (stmt->hasElse) {
            code().byte(0x05);
            body(stmt->elseBody);
        }
        code().endBlock();
        return;
    case StmtKind::While:
        if (typeOf(stmt->condition.get())->kind != Kind::Boolean)
            error(stmt, "while condition must be boolean");
        code().block();
        code().block(0x03);
        expression(stmt->condition.get());
        code().byte(0x45);
        code().indexed(0x0d, 1);
        body(stmt->body);
        code().indexed(0x0c, 0);
        code().endBlock();
        code().endBlock();
        return;
    case StmtKind::For:
        forLoop(stmt);
        return;
    case StmtKind::RoutineDecl:
        error(stmt, "nested routines are unsupported by the parser grammar");
    }
}

void Generator::forLoop(const Stmt *stmt) {
    auto index = function_->local(I64), low = function_->local(I64), high = function_->local(I64);
    auto elementType = integer_;
    std::uint32_t array = 0;
    if (stmt->rangeEnd) {
        if (typeOf(stmt->rangeStart.get())->kind != Kind::Integer ||
            typeOf(stmt->rangeEnd.get())->kind != Kind::Integer)
            error(stmt, "range bounds must be integers");
        expression(stmt->rangeStart.get());
        code().set(low);
        expression(stmt->rangeEnd.get());
        code().set(high);
    } else {
        auto type = typeOf(stmt->rangeStart.get());
        if (type->kind != Kind::Array)
            error(stmt, "for-in requires a range or array");
        elementType = type->element;
        array = function_->local(I32);
        expression(stmt->rangeStart.get());
        code().set(array);
        code().i64(1);
        code().set(low);
        code().get(array);
        load(integer_);
        code().set(high);
    }
    code().get(stmt->reverse ? high : low);
    code().set(index);
    auto loopValue = stmt->rangeEnd ? index : function_->local(elementType->machine());
    scopes_.emplace_back();
    define(stmt->name, {elementType, loopValue, false, false, true}, stmt);
    code().block();
    code().block(0x03);
    code().get(low);
    code().get(high);
    code().byte(0x55);
    code().indexed(0x0d, 1);
    if (!stmt->rangeEnd) {
        code().get(array);
        code().get(index);
        code().call(Index);
        load(elementType);
        code().set(loopValue);
    }
    body(stmt->body);
    // Test the inclusive endpoint before incrementing, avoiding i64 overflow.
    code().get(index);
    code().get(stmt->reverse ? low : high);
    code().byte(0x51);
    code().indexed(0x0d, 1);
    code().get(index);
    code().i64(1);
    code().byte(stmt->reverse ? 0x7d : 0x7c);
    code().set(index);
    code().indexed(0x0c, 0);
    code().endBlock();
    code().endBlock();
    scopes_.pop_back();
}

void Generator::registerRoutine(const Stmt *stmt) {
    if (!registeredDeclarations_.insert(stmt).second)
        return;
    if (scopes_[0].count(stmt->name))
        error(stmt, "routine conflicts with another declaration");
    std::vector<TypePtr> params;
    scopes_.emplace_back();
    for (const auto &param : stmt->params) {
        auto type = resolve(param.type.get());
        define(param.name, {type, static_cast<std::uint32_t>(params.size())}, stmt);
        params.push_back(type);
    }
    auto result = resolve(stmt->declaredType.get());
    scopes_.pop_back();
    bool defined = stmt->routineBodyKind != RoutineBodyKind::ForwardDeclaration;
    auto existing = routines_.find(stmt->name);
    if (existing != routines_.end()) {
        auto &routine = existing->second;
        if (routine.params.size() != params.size() || !sameSignature(routine.result, result))
            error(stmt, "forward declaration signature mismatch");
        for (std::size_t i = 0; i < params.size(); ++i)
            if (!sameSignature(routine.params[i], params[i]))
                error(stmt, "forward declaration parameter mismatch");
        if (defined) {
            if (routine.definition)
                error(stmt, "routine already defined");
            routine.definition = stmt;
            routine.params = std::move(params);
            routine.result = result;
        }
        return;
    }
    auto index = FirstRoutine + static_cast<std::uint32_t>(routineOrder_.size());
    routines_.emplace(stmt->name,
                      Routine{stmt, defined ? stmt : nullptr, std::move(params), result, index});
    routineOrder_.push_back(stmt->name);
}
void Generator::compileRoutine(const Routine &routine) {
    auto stmt = routine.definition;
    if (!stmt)
        error(routine.declaration, "forward declaration has no definition");
    Function function;
    for (const auto &type : routine.params)
        function.params.push_back(type->machine());
    function.result = routine.result->machine();
    function_ = &function;
    returnType_ = routine.result;
    scopes_.emplace_back();
    for (std::size_t i = 0; i < stmt->params.size(); ++i)
        define(stmt->params[i].name, {routine.params[i], static_cast<std::uint32_t>(i)}, stmt);
    // Check sized parameters in the callee's lexical environment, where names
    // used by a dynamic size expression refer to this call's parameters.
    for (std::size_t i = 0; i < routine.params.size(); ++i) {
        const auto &type = routine.params[i];
        if (type->kind == Kind::Array && type->size) {
            code().get(static_cast<std::uint32_t>(i));
            load(integer_);
            inDefinition(type, [&] {
                if (typeOf(type->size)->kind != Kind::Integer)
                    error(type->size, "array size must be integer");
                expression(type->size);
            });
            code().byte(0x52);
            failIf(4);
        }
    }
    if (stmt->routineBodyKind == RoutineBodyKind::ExpressionBody) {
        if (returnType_->kind == Kind::Void) {
            expression(stmt->exprBody.get());
            if (typeOf(stmt->exprBody.get())->kind != Kind::Void)
                code().byte(0x1a);
        } else
            converted(stmt->exprBody.get(), returnType_);
        code().byte(0x0f);
    } else {
        // Parameters and outer routine declarations share one lexical scope.
        for (const auto &item : stmt->body)
            statement(item.get());
    }
    if (returnType_->kind != Kind::Void) {
        code().i32(3);
        code().call(Fail);
        code().byte(0x00);
    }
    scopes_.pop_back();
    functions_.push_back(std::move(function));
}

void Generator::runtime() {
    Function alloc;
    alloc.params = {I64};
    alloc.result = I32;
    function_ = &alloc;
    auto end = alloc.local(I64), pages = alloc.local(I32), pointer = alloc.local(I32);
    code().indexed(0x23, 0);
    code().tee(pointer);
    code().byte(0xad);
    code().get(0);
    code().byte(0x7c);
    code().tee(end);
    code().i64(MaxHeap);
    code().byte(0x56);
    failIf(2);
    code().get(end);
    code().i64(65535);
    code().byte(0x7c);
    code().i64(16);
    code().byte(0x88);
    code().byte(0xa7);
    code().set(pages);
    code().get(pages);
    code().byte(0x3f);
    code().byte(0);
    code().byte(0x4b);
    code().block(0x04);
    code().get(pages);
    code().byte(0x3f);
    code().byte(0);
    code().byte(0x6b);
    code().byte(0x40);
    code().byte(0);
    code().i32(-1);
    code().byte(0x46);
    failIf(2);
    code().endBlock();
    code().get(end);
    code().byte(0xa7);
    code().indexed(0x24, 0);
    code().get(pointer);
    functions_.push_back(std::move(alloc));

    Function index;
    index.params = {I32, I64};
    index.result = I32;
    function_ = &index;
    code().get(1);
    code().i64(1);
    code().byte(0x53);
    failIf(1);
    code().get(1);
    code().get(0);
    load(integer_);
    code().byte(0x55);
    failIf(1);
    code().get(0);
    code().get(1);
    code().byte(0xa7);
    code().i32(8);
    code().byte(0x6c);
    code().byte(0x6a);
    functions_.push_back(std::move(index));

    Function round;
    round.params = {F64};
    round.result = I64;
    function_ = &round;
    // Separate the fractional part so adding 0.5 cannot perturb large
    // already-integral doubles. Ties round away from zero.
    auto truncated = round.local(F64);
    code().get(0);
    code().byte(0x9d);
    code().set(truncated);
    code().get(0);
    code().get(truncated);
    code().byte(0xa1);
    code().byte(0x99);
    code().f64(0.5);
    code().byte(0x66);
    code().byte(0x04);
    code().byte(F64);
    code().get(truncated);
    code().f64(1);
    code().get(0);
    code().byte(0xa6);
    code().byte(0xa0);
    code().byte(0x05);
    code().get(truncated);
    code().endBlock();
    code().byte(0xb0);
    functions_.push_back(std::move(round));
}

Bytes Generator::module(std::uint32_t startIndex) {
    // Imports precede defined functions in the WebAssembly function index space.
    std::vector<Function> imports(5);
    imports[0].params = {I64};
    imports[1].params = {F64};
    imports[2].params = {I32};
    imports[4].params = {I32};
    Bytes result;
    for (auto value : {0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00})
        result.byte(value);
    Bytes types;
    types.u32(static_cast<std::uint32_t>(imports.size() + functions_.size()));
    auto signature = [&](const Function &function) {
        types.byte(0x60);
        types.u32(static_cast<std::uint32_t>(function.params.size()));
        for (auto param : function.params)
            types.byte(param);
        types.u32(function.result == Void ? 0 : 1);
        if (function.result != Void)
            types.byte(function.result);
    };
    for (const auto &function : imports)
        signature(function);
    for (const auto &function : functions_)
        signature(function);
    result.section(1, types);
    Bytes importSection;
    importSection.u32(5);
    const char *names[] = {"print_integer", "print_real", "print_boolean", "print_end", "fail"};
    for (std::uint32_t i = 0; i < 5; ++i) {
        importSection.name("env");
        importSection.name(names[i]);
        importSection.byte(0);
        importSection.u32(i);
    }
    result.section(2, importSection);
    Bytes functions;
    functions.u32(static_cast<std::uint32_t>(functions_.size()));
    for (std::uint32_t i = 0; i < functions_.size(); ++i)
        functions.u32(5 + i);
    result.section(3, functions);
    Bytes memory;
    memory.u32(1);
    memory.byte(1);
    memory.u32(1);
    memory.u32(MaxHeap / 65536);
    result.section(5, memory);
    Bytes globals;
    globals.u32(static_cast<std::uint32_t>(globals_.size() * 2 + 1));
    auto global = [&](std::uint8_t type, int initial) {
        globals.byte(type);
        globals.byte(1);
        if (type == I64)
            globals.i64(initial);
        else if (type == F64)
            globals.f64(initial);
        else
            globals.i32(initial);
        globals.endBlock();
    };
    global(I32, 8);
    for (const auto &type : globals_)
        global(type->machine(), 0);
    for (std::size_t i = 0; i < globals_.size(); ++i)
        global(I32, 0);
    result.section(6, globals);
    Bytes exports;
    exports.u32(static_cast<std::uint32_t>(routineOrder_.size()));
    for (const auto &name : routineOrder_) {
        exports.name(name);
        exports.byte(0);
        exports.u32(routines_.at(name).index);
    }
    result.section(7, exports);
    Bytes start;
    start.u32(startIndex);
    result.section(8, start);
    Bytes bodies;
    bodies.u32(static_cast<std::uint32_t>(functions_.size()));
    for (const auto &function : functions_)
        bodies.append(function.body());
    result.section(10, bodies);
    std::ostringstream metadata;
    metadata << '{';
    bool first = true;
    for (const auto &name : routineOrder_) {
        if (!first)
            metadata << ',';
        first = false;
        const auto &routine = routines_.at(name);
        metadata << '"' << name << "\":{\"params\":[";
        for (std::size_t i = 0; i < routine.params.size(); ++i) {
            if (i)
                metadata << ',';
            metadata << '"' << typeName(routine.params[i]) << '"';
        }
        metadata << "],\"result\":\"" << typeName(routine.result) << "\"}";
    }
    metadata << '}';
    Bytes custom;
    custom.name("imp.signatures");
    const auto json = metadata.str();
    custom.insert(custom.end(), json.begin(), json.end());
    result.section(0, custom);
    return result;
}

std::vector<std::uint8_t> Generator::generate(const Program &program) {
    runtime();
    for (const auto &decl : program.decls)
        if (decl->kind == StmtKind::RoutineDecl)
            routineDeclarations_.emplace(decl->name, decl.get());
    // Bind globals in declaration order. Routine signatures can be registered
    // lazily when a global initializer calls a routine defined later.
    for (const auto &decl : program.decls) {
        if (decl->kind == StmtKind::TypeDecl)
            define(decl->name, {resolve(decl->typeDeclType.get()), 0, false, true}, decl.get());
        else if (decl->kind == StmtKind::RoutineDecl)
            registerRoutine(decl.get());
        else if (decl->kind == StmtKind::VarDecl) {
            if (routineDeclarations_.count(decl->name))
                error(decl.get(), "variable conflicts with routine");
            auto type = decl->declaredType ? resolve(decl->declaredType.get())
                                           : typeOf(decl->initOrValue.get());
            if (type->kind == Kind::Void)
                error(decl.get(), "variable cannot contain void");
            auto index = static_cast<std::uint32_t>(globals_.size() + 1);
            globals_.push_back(type);
            define(decl->name, {type, index, true}, decl.get());
        }
    }
    Function initialize;
    function_ = &initialize;
    for (const auto &decl : program.decls) {
        if (decl->kind == StmtKind::VarDecl) {
            statement(decl.get(), true);
        }
    }
    for (const auto &name : routineOrder_)
        compileRoutine(routines_.at(name));
    auto startIndex = static_cast<std::uint32_t>(5 + functions_.size());
    functions_.push_back(std::move(initialize));
    return module(startIndex);
}

} // namespace
std::vector<std::uint8_t> generateWasm(const Program &program) {
    return Generator().generate(program);
}
} // namespace imp
