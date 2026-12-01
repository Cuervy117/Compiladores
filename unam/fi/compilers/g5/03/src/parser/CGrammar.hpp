#pragma once

#include "Grammar.hpp"
#include "Parser.hpp"

// Gramática que acepta el parser.
// Se construye una sola vez.
const Grammar& cGrammar();

// Texto de la gramática 
const char* cGrammarText();

// Cada Expr, Stmt o Unary dentro de otro cuenta un nivel: un paréntesis suma
// dos (Expr y Unary), un '-' o una sentencia anidada suman uno. El estándar
// de C (5.2.4.1) garantiza 63 paréntesis y 127 bloques anidados; 256 niveles
// cubren eso y mantienen acotada la pila de las fases recursivas.
NestingLimit cNestingLimit();
