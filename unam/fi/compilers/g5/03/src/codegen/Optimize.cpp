#include "Optimize.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <unordered_set>

namespace ct {
namespace {

using Code = std::vector<Instruction>;

bool isPush(const Instruction& instruction) {
    return instruction.op == Op::Push;
}

// Same arithmetic as the VM. Empty when the VM would stop with an error.
std::optional<int> fold(Op op, std::int64_t a, std::int64_t b) {
    std::int64_t result = 0;
    switch (op) {
    case Op::Add: result = a + b; break;
    case Op::Sub: result = a - b; break;
    case Op::Mul: result = a * b; break;
    case Op::Div:
        if (b == 0) return std::nullopt;
        result = a / b;
        break;
    case Op::Mod:
        if (b == 0) return std::nullopt;
        result = a % b;
        break;
    case Op::Eq: result = a == b; break;
    case Op::Ne: result = a != b; break;
    case Op::Lt: result = a < b; break;
    case Op::Le: result = a <= b; break;
    case Op::Gt: result = a > b; break;
    case Op::Ge: result = a >= b; break;
    default: return std::nullopt;
    }
    if (result < std::numeric_limits<int>::min() || result > std::numeric_limits<int>::max()) {
        return std::nullopt;
    }
    return static_cast<int>(result);
}

// Rewrites the end of out while it matches a pattern. Working on the output,
// a fold can feed the next one: 0 + 1 + 1 + ... collapses in a single pass.
bool reduceTail(Code& out) {
    bool changed = false;
    while (true) {
        const std::size_t n = out.size();

        // PUSH a, PUSH b, op
        if (n >= 3 && isPush(out[n - 3]) && isPush(out[n - 2])) {
            if (const auto value = fold(out[n - 1].op, out[n - 3].operand, out[n - 2].operand)) {
                const int line = out[n - 1].line;
                out.resize(n - 3);
                out.push_back({Op::Push, *value, {}, line});
                changed = true;
                continue;
            }
        }

        // PUSH a followed by NEG, NOT, a conditional jump or POP
        if (n >= 2 && isPush(out[n - 2])) {
            const int value = out[n - 2].operand;
            const Instruction last = out[n - 1];
            bool rewritten = true;
            switch (last.op) {
            case Op::Neg:
                if (value == std::numeric_limits<int>::min()) {
                    rewritten = false; // the VM reports the overflow
                    break;
                }
                out.resize(n - 2);
                out.push_back({Op::Push, -value, {}, last.line});
                break;
            case Op::Not:
                out.resize(n - 2);
                out.push_back({Op::Push, value == 0, {}, last.line});
                break;
            case Op::JumpFalse:
            case Op::JumpTrue:
                // The branch is decided at compile time
                out.resize(n - 2);
                if ((value != 0) == (last.op == Op::JumpTrue)) out.push_back({Op::Jump, 0, last.text, last.line});
                break;
            case Op::Pop:
                out.resize(n - 2);
                break;
            default:
                rewritten = false;
            }
            if (rewritten) {
                changed = true;
                continue;
            }
        }

        // LOAD n, POP
        if (n >= 2 && out[n - 2].op == Op::Load && out[n - 1].op == Op::Pop) {
            out.resize(n - 2);
            changed = true;
            continue;
        }

        // STORE n, POP, LOAD n: STORE leaves the value it wrote on the stack
        if (n >= 3 && out[n - 3].op == Op::Store && out[n - 2].op == Op::Pop && out[n - 1].op == Op::Load &&
            out[n - 1].operand == out[n - 3].operand) {
            out.resize(n - 2);
            changed = true;
            continue;
        }

        // JUMP L, LABEL L
        if (n >= 2 && out[n - 2].op == Op::Jump && out[n - 1].op == Op::Label && out[n - 2].text == out[n - 1].text) {
            out.erase(out.end() - 2);
            changed = true;
            continue;
        }
        return changed;
    }
}

// One left-to-right pass. Returns true if something changed. Removing a jump
// can leave its label unreferenced, which the next pass then drops.
bool pass(Code& code) {
    std::unordered_set<std::string> targets;
    for (const Instruction& instruction : code) {
        if (instruction.op == Op::Jump || instruction.op == Op::JumpFalse || instruction.op == Op::JumpTrue) {
            targets.insert(instruction.text);
        }
    }

    Code out;
    out.reserve(code.size());
    bool changed = false;
    for (const Instruction& current : code) {
        // A label nothing jumps to only splits the straight-line code
        if (current.op == Op::Label && targets.count(current.text) == 0) {
            changed = true;
            continue;
        }
        // Nothing after an unconditional transfer runs until the next label
        if (!out.empty() && (out.back().op == Op::Jump || out.back().op == Op::Return) && current.op != Op::Label) {
            changed = true;
            continue;
        }
        out.push_back(current);
        if (reduceTail(out)) changed = true;
    }

    code = std::move(out);
    return changed;
}

}

int optimize(Module& module) {
    int removed = 0;
    for (Function& function : module) {
        const std::size_t before = function.code.size();
        while (pass(function.code)) {
        }
        removed += static_cast<int>(before - function.code.size());
    }
    return removed;
}

}
