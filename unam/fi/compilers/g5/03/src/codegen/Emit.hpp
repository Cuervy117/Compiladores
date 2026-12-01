#pragma once

#include "Bytecode.hpp"

struct Node;

namespace ct {

// Lowers a successfully parsed and semantically checked tree to symbolic bytecode.
bool emitProgram(const Node* root, Module& out, Error& error);

}
