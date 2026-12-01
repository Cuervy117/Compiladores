#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>
#include <vector>

#include "../codegen/Bytecode.hpp"

namespace ct {

struct LinkedInstruction {
    Op op;
    int operand;
    std::string text;
    int line;
    std::size_t target = 0; // instruction index for a jump, function index for a call
};

struct LinkedFunction {
    std::string name;
    int params;
    int slots;
    int line;
    std::size_t begin;
    std::size_t end;
};

struct Image {
    std::vector<LinkedFunction> functions;
    std::vector<LinkedInstruction> code;
    std::size_t entry = 0;
};

bool link(const Module& module, Image& image, Error& error);
std::string dumpImage(const Image& image);
bool execute(const Image& image, std::ostream& output, int& mainReturn, Error& error);

} // namespace ct
