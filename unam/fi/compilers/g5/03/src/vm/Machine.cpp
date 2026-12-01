#include "VM.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <ostream>
#include <utility>

namespace ct {
namespace {

using Value = std::int32_t;

constexpr std::size_t stepLimit = 1'000'000;
constexpr std::size_t depthLimit = 1'024;
constexpr std::size_t outputLimit = 1'048'576;

struct Frame {
    const LinkedFunction& function;
    std::size_t returnAddress;
    std::size_t stackBase;
    std::vector<Value> locals;
};

bool fail(Error& error, int line, const std::string& message) {
    error = {line, message};
    return false;
}

bool fitsInt(std::int64_t value) {
    return value >= std::numeric_limits<Value>::min() && value <= std::numeric_limits<Value>::max();
}

std::int64_t binaryResult(Op op, std::int64_t left, std::int64_t right) {
    switch (op) {
    case Op::Add: return left + right;
    case Op::Sub: return left - right;
    case Op::Mul: return left * right;
    case Op::Div: return left / right;
    case Op::Mod: return left % right; // same sign as the dividend, as in C
    case Op::Eq: return left == right;
    case Op::Ne: return left != right;
    case Op::Lt: return left < right;
    case Op::Le: return left <= right;
    case Op::Gt: return left > right;
    case Op::Ge: return left >= right;
    default: return 0;
    }
}

bool print(const LinkedInstruction& instruction, const std::vector<Value>& stack,
           std::size_t argsBegin, std::ostream& output, std::size_t& remaining, Error& error) {
    std::string rendered;
    std::size_t arg = argsBegin;
    for (std::size_t n = 0; n < instruction.text.size(); ++n) {
        const char ch = instruction.text[n];
        if (ch != '%') {
            rendered += ch;
        } else {
            if (++n == instruction.text.size()) return fail(error, instruction.line, "incomplete printf format");
            switch (instruction.text[n]) {
            case '%':
                rendered += '%';
                break;
            case 'd':
                if (arg == stack.size()) return fail(error, instruction.line, "too few arguments for printf");
                rendered += std::to_string(stack[arg++]);
                break;
            case 'c':
                if (arg == stack.size()) return fail(error, instruction.line, "too few arguments for printf");
                rendered += static_cast<char>(stack[arg++]); // printf converts to unsigned char
                break;
            default:
                return fail(error, instruction.line, "unsupported printf format");
            }
        }
        if (rendered.size() > remaining) return fail(error, instruction.line, "output limit exceeded (1 MiB)");
    }
    if (arg != stack.size()) return fail(error, instruction.line, "too many arguments for printf");
    output << rendered;
    if (!output) return fail(error, instruction.line, "could not write program output");
    remaining -= rendered.size();
    return true;
}

} // namespace

bool execute(const Image& image, std::ostream& output, int& mainReturn, Error& error) {
    mainReturn = 0;
    error = {};
    if (image.entry >= image.functions.size()) return fail(error, 0, "invalid entry point");

    const LinkedFunction& main = image.functions[image.entry];
    std::size_t pc = main.begin;
    std::size_t steps = 0;
    std::size_t remainingOutput = outputLimit;
    std::vector<Value> stack;
    std::vector<Frame> frames;
    frames.push_back({main, 0, 0, std::vector<Value>(main.slots)});

    while (true) {
        Frame& frame = frames.back();
        if (pc == frame.function.end) {
            return fail(error, frame.function.line, "function '" + frame.function.name + "' ended without returning a value");
        }
        const LinkedInstruction& instruction = image.code[pc];
        if (steps == stepLimit) return fail(error, instruction.line, "execution step limit exceeded");
        ++steps;
        ++pc;

        const std::size_t available = stack.size() - frame.stackBase;
        switch (instruction.op) {
        case Op::Push:
            stack.push_back(instruction.operand);
            break;
        case Op::Load:
            stack.push_back(frame.locals[instruction.operand]);
            break;
        case Op::Store:
            if (available < 1) return fail(error, instruction.line, "operand stack underflow");
            frame.locals[instruction.operand] = stack.back();
            break;
        case Op::Pop:
            if (available < 1) return fail(error, instruction.line, "operand stack underflow");
            stack.pop_back();
            break;
        case Op::Add:
        case Op::Sub:
        case Op::Mul:
        case Op::Div:
        case Op::Mod:
        case Op::Eq:
        case Op::Ne:
        case Op::Lt:
        case Op::Le:
        case Op::Gt:
        case Op::Ge: {
            if (available < 2) return fail(error, instruction.line, "operand stack underflow");
            const Value right = stack.back();
            stack.pop_back();
            if ((instruction.op == Op::Div || instruction.op == Op::Mod) && right == 0) {
                return fail(error, instruction.line, "division by zero");
            }
            const std::int64_t result = binaryResult(instruction.op, stack.back(), right);
            if (!fitsInt(result)) return fail(error, instruction.line, "integer overflow");
            stack.back() = static_cast<Value>(result);
            break;
        }
        case Op::Neg: {
            if (available < 1) return fail(error, instruction.line, "operand stack underflow");
            const std::int64_t result = -static_cast<std::int64_t>(stack.back());
            if (!fitsInt(result)) return fail(error, instruction.line, "integer overflow");
            stack.back() = static_cast<Value>(result);
            break;
        }
        case Op::Not:
            if (available < 1) return fail(error, instruction.line, "operand stack underflow");
            stack.back() = stack.back() == 0;
            break;
        case Op::Jump:
            pc = instruction.target;
            break;
        case Op::JumpFalse:
        case Op::JumpTrue:
            if (available < 1) return fail(error, instruction.line, "operand stack underflow");
            if ((stack.back() != 0) == (instruction.op == Op::JumpTrue)) pc = instruction.target;
            stack.pop_back();
            break;
        case Op::Call: {
            const auto args = static_cast<std::size_t>(instruction.operand);
            if (available < args) return fail(error, instruction.line, "operand stack underflow");
            if (frames.size() == depthLimit) return fail(error, instruction.line, "call depth limit exceeded");
            const std::size_t argsBegin = stack.size() - args;
            const LinkedFunction& callee = image.functions[instruction.target];
            Frame called{callee, pc, argsBegin, std::vector<Value>(callee.slots)};
            std::copy_n(stack.end() - args, args, called.locals.begin());
            stack.resize(argsBegin);
            frames.push_back(std::move(called));
            pc = callee.begin;
            break;
        }
        case Op::Print: {
            const auto args = static_cast<std::size_t>(instruction.operand);
            if (available < args) return fail(error, instruction.line, "operand stack underflow");
            const std::size_t argsBegin = stack.size() - args;
            if (!print(instruction, stack, argsBegin, output, remainingOutput, error)) return false;
            stack.resize(argsBegin);
            break;
        }
        case Op::Return: {
            if (available < 1) return fail(error, instruction.line, "operand stack underflow");
            const Value value = stack.back();
            if (frames.size() == 1) {
                mainReturn = value;
                return true;
            }
            pc = frame.returnAddress;
            stack.resize(frame.stackBase);
            frames.pop_back();
            stack.push_back(value);
            break;
        }
        case Op::Label:
            return fail(error, instruction.line, "unresolved label in executable image");
        }
    }
}

} // namespace ct
