#pragma once

#include "Bytecode.hpp"

namespace ct {

// Peephole optimization over the symbolic bytecode of each function, before
// linking. It only rewrites runs of adjacent instructions, and a LABEL is an
// instruction of its own, so no rewrite crosses a jump target:
//
//   PUSH a, PUSH b, op        ->  PUSH (a op b)     constant folding
//   PUSH a, NEG | NOT         ->  PUSH (-a | !a)
//   PUSH c, JUMP_FALSE L      ->  JUMP L, or nothing when c != 0
//   PUSH c, JUMP_TRUE L       ->  JUMP L, or nothing when c == 0
//   PUSH c | LOAD n, POP      ->  nothing
//   STORE n, POP, LOAD n      ->  STORE n            (the value is already on the stack)
//   JUMP L, LABEL L           ->  LABEL L
//   LABEL L (no jump to L)    ->  removed
//   JUMP / RETURN, dead code  ->  removed up to the next LABEL
//
// A fold that would divide by zero or overflow is left for the VM, so the
// program still stops with the same runtime error and line.
// Returns the number of instructions removed.
int optimize(Module& module);

}
