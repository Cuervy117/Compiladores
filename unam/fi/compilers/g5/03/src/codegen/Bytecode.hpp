#pragma once

#include <string>
#include <vector>

namespace ct {

enum class Op {
    Push, Load, Store, Pop, Add, Sub, Mul, Div, Mod, Neg, Not,
    Eq, Ne, Lt, Le, Gt, Ge, Label, Jump, JumpFalse, JumpTrue, Call, Print, Return
};

struct Instruction {
    Op op = Op::Push;
    int operand = 0;
    std::string text;
    int line = 0;
};

struct Function {
    std::string name;
    int params = 0;
    int slots = 0;
    int line = 0;
    std::vector<Instruction> code;
};

using Module = std::vector<Function>;

struct Error {
    int line = 0;
    std::string message;
};

} // namespace ct
