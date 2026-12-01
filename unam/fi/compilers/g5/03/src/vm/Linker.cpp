#include "VM.hpp"

#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace ct {
namespace {

using Addresses = std::unordered_map<std::string, std::size_t>;

const char* opName(Op op) {
    switch (op) {
    case Op::Push: return "PUSH";
    case Op::Load: return "LOAD";
    case Op::Store: return "STORE";
    case Op::Pop: return "POP";
    case Op::Add: return "ADD";
    case Op::Sub: return "SUB";
    case Op::Mul: return "MUL";
    case Op::Div: return "DIV";
    case Op::Mod: return "MOD";
    case Op::Neg: return "NEG";
    case Op::Not: return "NOT";
    case Op::Eq: return "EQ";
    case Op::Ne: return "NE";
    case Op::Lt: return "LT";
    case Op::Le: return "LE";
    case Op::Gt: return "GT";
    case Op::Ge: return "GE";
    case Op::Label: return "LABEL";
    case Op::Jump: return "JUMP";
    case Op::JumpFalse: return "JUMP_FALSE";
    case Op::JumpTrue: return "JUMP_TRUE";
    case Op::Call: return "CALL";
    case Op::Print: return "PRINT";
    case Op::Return: return "RETURN";
    }
    return "UNKNOWN";
}

std::string escapeForImage(const std::string& text) {
    std::string escaped;
    for (char ch : text) {
        switch (ch) {
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        case '\0': escaped += "\\0"; break;
        case '\\': escaped += "\\\\"; break;
        case '"': escaped += "\\\""; break;
        default: escaped += ch; break;
        }
    }
    return escaped;
}

} // namespace

bool link(const Module& module, Image& image, Error& error) {
    image = {};
    error = {};
    Image linked;
    Addresses functions;

    // Register every function before resolving any of the call sites.
    for (const Function& function : module) {
        if (!functions.emplace(function.name, linked.functions.size()).second) {
            error = {function.line, "duplicate function '" + function.name + "'"};
            return false;
        }
        if (function.params < 0 || function.slots < function.params) {
            error = {function.line, "invalid slot count for function '" + function.name + "'"};
            return false;
        }
        linked.functions.push_back({function.name, function.params, function.slots, function.line, 0, 0});
    }

    const auto main = functions.find("main");
    if (main == functions.end()) {
        error = {0, "missing entry point 'int main()'"};
        return false;
    }
    linked.entry = main->second;
    if (linked.functions[linked.entry].params != 0) {
        error = {linked.functions[linked.entry].line, "entry point must be 'int main()'"};
        return false;
    }

    for (std::size_t index = 0; index < module.size(); ++index) {
        const Function& function = module[index];
        LinkedFunction& metadata = linked.functions[index];
        metadata.begin = linked.code.size();

        // Labels have no executable instruction of their own.
        Addresses labels;
        std::size_t address = metadata.begin;
        for (const Instruction& instruction : function.code) {
            if (instruction.op == Op::Label) {
                if (!labels.emplace(instruction.text, address).second) {
                    error = {instruction.line, "duplicate label '" + instruction.text +
                                               "' in function '" + function.name + "'"};
                    return false;
                }
            } else {
                ++address;
            }
        }
        metadata.end = address;

        for (const Instruction& instruction : function.code) {
            if (instruction.op == Op::Label) continue;
            LinkedInstruction resolved{instruction.op, instruction.operand, instruction.text, instruction.line};
            switch (instruction.op) {
            case Op::Jump:
            case Op::JumpFalse:
            case Op::JumpTrue: {
                const auto label = labels.find(instruction.text);
                if (label == labels.end()) {
                    error = {instruction.line, "undefined label '" + instruction.text +
                                               "' in function '" + function.name + "'"};
                    return false;
                }
                resolved.target = label->second;
                break;
            }
            case Op::Call: {
                const auto callee = functions.find(instruction.text);
                if (callee == functions.end()) {
                    error = {instruction.line, "undefined function '" + instruction.text + "'"};
                    return false;
                }
                if (instruction.operand != linked.functions[callee->second].params) {
                    error = {instruction.line, "wrong argument count for function '" + instruction.text + "'"};
                    return false;
                }
                resolved.target = callee->second;
                break;
            }
            case Op::Load:
            case Op::Store:
                if (instruction.operand < 0 || instruction.operand >= function.slots) {
                    error = {instruction.line, "invalid local slot in function '" + function.name + "'"};
                    return false;
                }
                break;
            case Op::Print:
                if (instruction.operand < 0) {
                    error = {instruction.line, "invalid argument count for PRINT"};
                    return false;
                }
                break;
            default:
                break;
            }
            linked.code.push_back(std::move(resolved));
        }
    }

    image = std::move(linked);
    return true;
}

std::string dumpImage(const Image& image) {
    std::ostringstream output;
    if (image.functions.empty()) return {};
    const LinkedFunction& entry = image.functions[image.entry];
    output << "entry " << entry.name << " -> " << entry.begin << '\n';
    for (const LinkedFunction& function : image.functions) {
        output << '\n' << function.name << " (params=" << function.params << ", slots=" << function.slots << "):\n";
        for (std::size_t address = function.begin; address < function.end; ++address) {
            const LinkedInstruction& instruction = image.code[address];
            output << std::setw(4) << address << "  " << opName(instruction.op);
            switch (instruction.op) {
            case Op::Push:
            case Op::Load:
            case Op::Store:
                output << ' ' << instruction.operand;
                break;
            case Op::Call:
                output << ' ' << instruction.text << ", " << instruction.operand << " -> "
                       << image.functions[instruction.target].begin;
                break;
            case Op::Jump:
            case Op::JumpFalse:
            case Op::JumpTrue:
                output << ' ' << instruction.text << " -> " << instruction.target;
                break;
            case Op::Print:
                output << " \"" << escapeForImage(instruction.text) << "\", " << instruction.operand;
                break;
            default:
                break;
            }
            if (instruction.line > 0) output << "  [line " << instruction.line << ']';
            output << '\n';
        }
    }
    return output.str();
}

} // namespace ct
