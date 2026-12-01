#include "Emit.hpp"

#include <charconv>
#include <unordered_map>
#include <utility>

#include "../parser/ParseTree.hpp"

namespace ct {
namespace {

// && and || evaluate their operands left to right and stop at the first one
// that decides the result.
enum class Logic { None, And, Or };

// All value expressions in this AST have type int. A bound local is represented
// by its slot, and an expression emits its operands before its own instruction.
// A run of left-associative operators (a + b - c) is one node whose chain holds
// the operator between each pair of operands, so a long sum does not nest.
struct Expression {
    Instruction instruction;
    std::vector<Expression> operands;
    std::vector<Instruction> chain; // when not empty: operands[i] chain[i] operands[i + 1]
    Logic logic = Logic::None;      // when set: operands joined by && or ||
};

Expression makeExpression(Instruction instruction, std::vector<Expression> operands = {}) {
    Expression result;
    result.instruction = std::move(instruction);
    result.operands = std::move(operands);
    return result;
}

enum class StatementKind { Block, Discard, If, Loop, Print, Return, Break, Continue };

struct Statement {
    StatementKind kind;
    int line;
    std::vector<Expression> expressions; // condition, discarded value, return value or printf arguments
    std::vector<Statement> statements;   // block items, then/else branches or loop body
    std::string format;                  // Print
    std::vector<Expression> step;        // Loop: third clause of a for, discarded after each pass
    bool testFirst = true;               // Loop: false for do-while

    Statement(StatementKind kind, int line) : kind(kind), line(line) {}
};

struct FunctionAst {
    Function function;
    Statement body;
};

[[noreturn]] void unsupported(const Node* node, const std::string& feature) {
    throw Error{node->line, "not supported in this compiler: " + feature};
}

const Node* onlyLeaf(const Node* node, const std::string& symbol) {
    const auto terminals = leaves(node);
    if (terminals.size() == 1 && terminals.front()->symbol == symbol) {
        return terminals.front();
    }
    return nullptr;
}

void requireInt(const Node* type) {
    const Node* keyword = type->child(0);
    if (keyword->symbol != "int") unsupported(keyword, "type '" + keyword->symbol + "'");
}

// symbol is the operator's lexeme; at gives the line for a diagnostic
Op binaryOp(const std::string& symbol, const Node* at) {
    static const std::unordered_map<std::string, Op> operators = {
        {"+", Op::Add}, {"-", Op::Sub}, {"*", Op::Mul}, {"/", Op::Div}, {"%", Op::Mod},
        {"==", Op::Eq}, {"!=", Op::Ne}, {"<", Op::Lt}, {"<=", Op::Le},
        {">", Op::Gt}, {">=", Op::Ge},
    };
    const auto found = operators.find(symbol);
    if (found == operators.end()) unsupported(at, "operator '" + symbol + "'");
    return found->second;
}

// The VM prints %d, %c and %%. Escapes are decoded here and %i becomes %d.
std::string printfFormat(const Node* literal) {
    const std::string& raw = literal->token.value;
    std::string format;
    for (std::size_t i = 1; i + 1 < raw.size(); ++i) {
        const char current = raw[i];
        if (current == '\\') {
            const char escaped = i + 2 < raw.size() ? raw[i + 1] : '\0';
            switch (escaped) {
            case 'n': format += '\n'; break;
            case 't': format += '\t'; break;
            case 'r': format += '\r'; break;
            case '\\': format += '\\'; break;
            case '"': format += '"'; break;
            case '\'': format += '\''; break;
            default:
                unsupported(literal, "printf escape sequence (supported: \\n \\t \\r \\\\ \\\" \\')");
            }
            ++i;
        } else if (current == '%') {
            const char conversion = i + 2 < raw.size() ? raw[i + 1] : '\0';
            if (conversion != 'd' && conversion != 'i' && conversion != 'c' && conversion != '%') {
                unsupported(literal, "printf format (supported: %d, %i, %c and %%)");
            }
            format += '%';
            format += conversion == 'i' ? 'd' : conversion;
            ++i;
        } else {
            format += current;
        }
    }
    return format;
}

class AstBuilder {
public:
    std::vector<FunctionAst> build(const Node* root);

private:
    std::vector<std::unordered_map<std::string, int>> scopes;
    int nextSlot = 0;

    int declare(const Node* id);
    int lookup(const Node* id) const;
    FunctionAst function(const Node* type, const Node* id, const Node* tail);
    Statement block(const Node* node);
    void declarations(Statement& block, const Node* type, const Node* id, const Node* tail);
    void declaration(Statement& block, const Node* id, const Node* init);
    Statement statement(const Node* node);
    Statement forLoop(const Node* node);
    Statement io(const Node* node);
    Expression expression(const Node* node);
    Expression binary(const Node* node);
    Expression unary(const Node* node);
    Expression primary(const Node* node);
    std::vector<Expression> arguments(const Node* list);
};

std::vector<FunctionAst> AstBuilder::build(const Node* root) {
    std::vector<FunctionAst> functions;
    for (const Node* list = root->child(0); !list->derivesEmpty(); list = list->child(1)) {
        const Node* item = list->child(0);
        if (item->child(0)->symbol == "Stmt") unsupported(item, "top-level statement");

        const Node* tail = item->child(2);
        if (tail->child(0)->symbol != "(") unsupported(item, "global variable");
        functions.push_back(function(item->child(0), item->child(1), tail));
    }
    return functions;
}

int AstBuilder::declare(const Node* id) {
    const int slot = nextSlot++;
    scopes.back().emplace(id->token.value, slot);
    return slot;
}

int AstBuilder::lookup(const Node* id) const {
    for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
        const auto found = scope->find(id->token.value);
        if (found != scope->end()) return found->second;
    }
    throw Error{id->line, "no local slot for '" + id->token.value + "'"};
}

FunctionAst AstBuilder::function(const Node* type, const Node* id, const Node* tail) {
    requireInt(type);
    nextSlot = 0;
    scopes.emplace_back();

    const Node* params = tail->child(1);
    if (!params->derivesEmpty()) {
        const Node* param = params->child(0);
        requireInt(param->child(0));
        declare(param->child(1));
        for (const Node* more = params->child(1); !more->derivesEmpty(); more = more->child(2)) {
            param = more->child(1);
            requireInt(param->child(0));
            declare(param->child(1));
        }
    }

    const int paramCount = nextSlot;
    Statement body = block(tail->child(3));
    scopes.pop_back();
    return {{id->token.value, paramCount, nextSlot, id->line, {}}, std::move(body)};
}

Statement AstBuilder::block(const Node* node) {
    Statement result(StatementKind::Block, node->line);
    for (const Node* list = node->child(1); !list->derivesEmpty(); list = list->child(1)) {
        const Node* item = list->child(0);
        const Node* first = item->child(0);
        if (first->symbol == "Type") {
            declarations(result, first, item->child(1), item->child(2));
        } else {
            result.statements.push_back(statement(first));
        }
    }
    return result;
}

void AstBuilder::declarations(Statement& block, const Node* type, const Node* id, const Node* tail) {
    requireInt(type);
    declaration(block, id, tail->child(0));
    for (const Node* more = tail->child(1); !more->derivesEmpty(); more = more->child(3)) {
        declaration(block, more->child(1), more->child(2));
    }
}

// C leaves a local without an initializer indeterminate. This compiler stores
// zero each time the declaration runs, so the program behaves the same on
// every run and every iteration of a loop.
void AstBuilder::declaration(Statement& block, const Node* id, const Node* init) {
    Expression value = init->derivesEmpty() ? makeExpression({Op::Push, 0, {}, id->line})
                                            : expression(init->child(1));
    Expression store = makeExpression({Op::Store, declare(id), {}, id->line});
    store.operands.push_back(std::move(value));
    Statement result(StatementKind::Discard, id->line);
    result.expressions.push_back(std::move(store));
    block.statements.push_back(std::move(result));
}

Statement AstBuilder::statement(const Node* node) {
    const Node* body = node->child(0);
    const std::string& kind = body->symbol;
    if (kind == "Block") {
        scopes.emplace_back();
        Statement result = block(body);
        scopes.pop_back();
        return result;
    }
    if (kind == "ExprStmt") {
        if (body->child(0)->symbol == ";") return Statement(StatementKind::Block, body->line);
        Statement result(StatementKind::Discard, body->line);
        result.expressions.push_back(expression(body->child(0)));
        return result;
    }
    if (kind == "IfStmt" || kind == "WhileStmt") {
        // IfStmt -> if ( Expr ) Stmt ElsePart      WhileStmt -> while ( Expr ) Stmt
        const bool isIf = kind == "IfStmt";
        Statement result(isIf ? StatementKind::If : StatementKind::Loop, body->line);
        result.expressions.push_back(expression(body->child(2)));
        result.statements.push_back(statement(body->child(4)));
        if (isIf && !body->child(5)->derivesEmpty()) {
            result.statements.push_back(statement(body->child(5)->child(1)));
        }
        return result;
    }
    if (kind == "DoStmt") {
        // DoStmt -> do Stmt while ( Expr ) ;
        Statement result(StatementKind::Loop, body->line);
        result.testFirst = false;
        result.statements.push_back(statement(body->child(1)));
        result.expressions.push_back(expression(body->child(4)));
        return result;
    }
    if (kind == "ForStmt") return forLoop(body);
    if (kind == "ReturnStmt") {
        // ReturnStmt -> return OptExpr ;   (the SDT rejects 'return;' in an int function)
        const Node* value = body->child(1);
        if (value->derivesEmpty()) unsupported(body, "'return' without a value");
        Statement result(StatementKind::Return, body->line);
        result.expressions.push_back(expression(value->child(0)));
        return result;
    }
    if (kind == "break") return Statement(StatementKind::Break, body->line);
    if (kind == "continue") return Statement(StatementKind::Continue, body->line);
    if (kind == "IoStmt") return io(body);
    unsupported(body, "'" + kind + "' statement");
}

// ForStmt -> for ( ForInit OptExpr ; OptExpr ) Stmt
// ForInit -> Type id VarTail | ExprStmt
// The control variable lives in a scope of its own that ends with the loop.
Statement AstBuilder::forLoop(const Node* node) {
    scopes.emplace_back();
    Statement result(StatementKind::Block, node->line);

    const Node* init = node->child(2);
    if (init->child(0)->symbol == "Type") {
        declarations(result, init->child(0), init->child(1), init->child(2));
    } else if (init->child(0)->child(0)->symbol == "Expr") {
        Statement discard(StatementKind::Discard, init->line);
        discard.expressions.push_back(expression(init->child(0)->child(0)));
        result.statements.push_back(std::move(discard));
    }

    Statement loop(StatementKind::Loop, node->line);
    const Node* condition = node->child(3);
    if (!condition->derivesEmpty()) loop.expressions.push_back(expression(condition->child(0)));
    const Node* step = node->child(5);
    if (!step->derivesEmpty()) loop.step.push_back(expression(step->child(0)));
    loop.statements.push_back(statement(node->child(7)));
    result.statements.push_back(std::move(loop));

    scopes.pop_back();
    return result;
}

Statement AstBuilder::io(const Node* node) {
    const Node* name = node->child(0)->child(0);
    if (name->symbol != "printf") unsupported(name, "'" + name->symbol + "'");

    const Node* args = node->child(2);
    const Node* format = onlyLeaf(args->child(0), "string_lit");
    if (format == nullptr) unsupported(args, "printf without a literal format");

    Statement result(StatementKind::Print, name->line);
    result.format = printfFormat(format);
    for (const Node* more = args->child(1); !more->derivesEmpty(); more = more->child(2)) {
        result.expressions.push_back(expression(more->child(1)));
    }
    return result;
}

// Expr -> OrExpr AssignTail      AssignTail -> AssignOp Expr | ε
// a op= b is lowered to a = a op b, as the SDT checks it.
Expression AstBuilder::expression(const Node* node) {
    const Node* left = node->child(0);
    const Node* tail = node->child(1);
    if (tail->derivesEmpty()) return binary(left);

    const Node* op = tail->child(0)->child(0);
    const Node* id = onlyLeaf(left, "id");
    if (id == nullptr) unsupported(op, "assignment without a local variable");
    const int slot = lookup(id);

    Expression value = expression(tail->child(1));
    if (op->symbol != "=") {
        Expression combined;
        combined.operands.push_back(makeExpression({Op::Load, slot, {}, op->line}));
        combined.operands.push_back(std::move(value));
        const std::string arithmetic = op->symbol.substr(0, op->symbol.size() - 1); // "+=" -> "+"
        combined.chain.push_back({binaryOp(arithmetic, op), 0, {}, op->line});
        value = std::move(combined);
    }

    Expression result = makeExpression({Op::Store, slot, {}, op->line});
    result.operands.push_back(std::move(value));
    return result;
}

Expression AstBuilder::binary(const Node* node) {
    if (node->symbol == "Unary") return unary(node);

    Expression first = binary(node->child(0));
    const Node* tail = node->child(1);
    if (tail->derivesEmpty()) return first;

    // OrTail -> || AndExpr OrTail and AndTail -> && EqExpr AndTail are terminals;
    // the other tails reach their operator through AddOp, MulOp, ...
    const Node* firstOp = tail->child(0);
    Expression chain;
    if (firstOp->terminal && (firstOp->symbol == "&&" || firstOp->symbol == "||")) {
        chain.logic = firstOp->symbol == "&&" ? Logic::And : Logic::Or;
        chain.instruction.line = firstOp->line;
    }
    chain.operands.push_back(std::move(first));
    for (; !tail->derivesEmpty(); tail = tail->child(2)) {
        const Node* token = tail->child(0);
        if (!token->terminal) token = token->child(0);
        if (chain.logic == Logic::None) chain.chain.push_back({binaryOp(token->symbol, token), 0, {}, token->line});
        chain.operands.push_back(binary(tail->child(1)));
    }
    return chain;
}

// Unary -> UnaryOp Unary | Primary      UnaryOp -> - | + | ! | &
Expression AstBuilder::unary(const Node* node) {
    if (node->child(0)->symbol == "Primary") return primary(node->child(0));

    const Node* op = node->child(0)->child(0);
    if (op->symbol == "+") return unary(node->child(1));
    Op instruction = Op::Neg;
    if (op->symbol == "!") instruction = Op::Not;
    else if (op->symbol != "-") unsupported(op, "unary operator '" + op->symbol + "'");

    Expression result = makeExpression({instruction, 0, {}, op->line});
    result.operands.push_back(unary(node->child(1)));
    return result;
}

Expression AstBuilder::primary(const Node* node) {
    const Node* first = node->child(0);
    if (first->symbol == "(") return expression(node->child(1));
    if (first->symbol == "id") {
        const Node* tail = node->child(1);
        if (tail->derivesEmpty()) return makeExpression({Op::Load, lookup(first), {}, first->line});

        auto args = arguments(tail->child(1));
        const int count = static_cast<int>(args.size());
        return makeExpression({Op::Call, count, first->token.value, first->line}, std::move(args));
    }
    if (first->symbol == "int_const") {
        const auto& literal = first->token.value;
        const char* end = literal.data() + literal.size();
        int value = 0;
        const auto parsed = std::from_chars(literal.data(), end, value, 10);
        if (parsed.ec != std::errc{} || parsed.ptr != end) {
            throw Error{first->line, "integer literal outside the supported decimal int range: " + literal};
        }
        return makeExpression({Op::Push, value, {}, first->line});
    }
    unsupported(first, "literal '" + first->token.value + "' in an integer expression");
}

std::vector<Expression> AstBuilder::arguments(const Node* list) {
    std::vector<Expression> args;
    if (list->derivesEmpty()) return args;

    args.push_back(expression(list->child(0)));
    for (const Node* more = list->child(1); !more->derivesEmpty(); more = more->child(2)) {
        args.push_back(expression(more->child(1)));
    }
    return args;
}

class Emitter {
public:
    explicit Emitter(std::vector<Instruction>& code) : code(code) {}
    void statement(const Statement& node);

private:
    // Where break and continue jump inside the innermost loop
    struct LoopLabels {
        std::string next;
        std::string exit;
    };

    std::vector<Instruction>& code;
    std::vector<LoopLabels> loops;
    int nextLabel = 0;

    std::string label() { return "L" + std::to_string(nextLabel++); }
    void expression(const Expression& node);
    void logical(const Expression& node);
    void branch(const Statement& node);
    void loop(const Statement& node);
    void jumpOut(const Statement& node);
};

void Emitter::expression(const Expression& node) {
    if (node.logic != Logic::None) {
        logical(node);
        return;
    }
    if (!node.chain.empty()) {
        expression(node.operands.front());
        for (std::size_t i = 0; i < node.chain.size(); ++i) {
            expression(node.operands[i + 1]);
            code.push_back(node.chain[i]);
        }
        return;
    }
    for (const auto& operand : node.operands) expression(operand);
    code.push_back(node.instruction);
}

// a && b && c                     a || b || c
//      a, JUMP_FALSE decided           a, JUMP_TRUE decided
//      b, JUMP_FALSE decided           b, JUMP_TRUE decided
//      c, JUMP_FALSE decided           c, JUMP_TRUE decided
//      PUSH 1, JUMP end                PUSH 0, JUMP end
// decided: PUSH 0                 decided: PUSH 1
// end:                            end:
void Emitter::logical(const Expression& node) {
    const bool isAnd = node.logic == Logic::And;
    const int line = node.instruction.line;
    const std::string decided = label();
    const std::string end = label();
    for (const auto& operand : node.operands) {
        expression(operand);
        code.push_back({isAnd ? Op::JumpFalse : Op::JumpTrue, 0, decided, line});
    }
    code.push_back({Op::Push, isAnd ? 1 : 0, {}, line});
    code.push_back({Op::Jump, 0, end, line});
    code.push_back({Op::Label, 0, decided, line});
    code.push_back({Op::Push, isAnd ? 0 : 1, {}, line});
    code.push_back({Op::Label, 0, end, line});
}

void Emitter::branch(const Statement& node) {
    const std::string otherwise = label();
    expression(node.expressions.front());
    code.push_back({Op::JumpFalse, 0, otherwise, node.line});
    statement(node.statements.front());
    if (node.statements.size() == 1) {
        code.push_back({Op::Label, 0, otherwise, node.line});
        return;
    }

    const std::string end = label();
    code.push_back({Op::Jump, 0, end, node.line});
    code.push_back({Op::Label, 0, otherwise, node.line});
    statement(node.statements.back());
    code.push_back({Op::Label, 0, end, node.line});
}

// while / for                     do-while
// start: condition, JUMP_FALSE end   start: body
//        body                        next:  condition, JUMP_TRUE start
// next:  step, POP                   end:
//        JUMP start
// end:
// continue jumps to next (start in a while), break jumps to end. A for
// without a condition omits the test.
void Emitter::loop(const Statement& node) {
    const std::string start = label();
    const std::string end = label();
    const bool hasStep = !node.step.empty();
    const std::string next = (hasStep || !node.testFirst) ? label() : start;

    code.push_back({Op::Label, 0, start, node.line});
    if (node.testFirst && !node.expressions.empty()) {
        expression(node.expressions.front());
        code.push_back({Op::JumpFalse, 0, end, node.line});
    }

    loops.push_back({next, end});
    statement(node.statements.front());
    loops.pop_back();

    if (next != start) code.push_back({Op::Label, 0, next, node.line});
    if (hasStep) {
        expression(node.step.front());
        code.push_back({Op::Pop, 0, {}, node.line});
    }
    if (node.testFirst) {
        code.push_back({Op::Jump, 0, start, node.line});
    } else {
        expression(node.expressions.front());
        code.push_back({Op::JumpTrue, 0, start, node.line});
    }
    code.push_back({Op::Label, 0, end, node.line});
}

void Emitter::jumpOut(const Statement& node) {
    const bool isBreak = node.kind == StatementKind::Break;
    if (loops.empty()) throw Error{node.line, std::string(isBreak ? "'break'" : "'continue'") + " outside of a loop"};
    code.push_back({Op::Jump, 0, isBreak ? loops.back().exit : loops.back().next, node.line});
}

void Emitter::statement(const Statement& node) {
    switch (node.kind) {
    case StatementKind::Block:
        for (const auto& child : node.statements) statement(child);
        break;
    case StatementKind::Discard:
        expression(node.expressions.front());
        code.push_back({Op::Pop, 0, {}, node.line});
        break;
    case StatementKind::If:
        branch(node);
        break;
    case StatementKind::Loop:
        loop(node);
        break;
    case StatementKind::Print:
        for (const auto& argument : node.expressions) expression(argument);
        code.push_back({Op::Print, static_cast<int>(node.expressions.size()), node.format, node.line});
        break;
    case StatementKind::Return:
        expression(node.expressions.front());
        code.push_back({Op::Return, 0, {}, node.line});
        break;
    case StatementKind::Break:
    case StatementKind::Continue:
        jumpOut(node);
        break;
    }
}

}

bool emitProgram(const Node* root, Module& out, Error& error) {
    if (root == nullptr || root->symbol != "Program") {
        error = {0, "no parsed program to compile"};
        return false;
    }

    try {
        Module module;
        for (auto& ast : AstBuilder().build(root)) {
            Function& function = ast.function;
            Emitter(function.code).statement(ast.body);
            if (function.name == "main") {
                function.code.push_back({Op::Push, 0, {}, ast.body.line});
                function.code.push_back({Op::Return, 0, {}, ast.body.line});
            }
            module.push_back(std::move(function));
        }
        out = std::move(module);
        error = {};
        return true;
    } catch (const Error& caught) {
        error = caught;
        return false;
    }
}

}
