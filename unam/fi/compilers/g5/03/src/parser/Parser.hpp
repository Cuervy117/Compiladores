#pragma once

#include <cstddef>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../Token.hpp"
#include "Grammar.hpp"
#include "ParseTree.hpp"

// Una fila de la traza: así estaban la pila y la entrada, y qué se hizo
struct TraceStep {
    std::string stack;
    std::string input;
    std::string action;
};

struct TraceLimits {
    // Cero conserva todas las filas o todos los símbolos de cada vista.
    std::size_t rows = 0;
    std::size_t symbols = 0;
};

struct ParseResult {
    bool ok = false;
    std::unique_ptr<Node> tree; // Si hubo error queda incompleto (nodos pendientes)
    bool lexicalError = false;
    int errorLine = 0;
    std::string errorMessage;
    std::vector<TraceStep> trace;
    bool traceTruncated = false;
};

// Terminal de la gramática que le corresponde a un token del lexer.
// Keywords, operadores y puntuación usan su lexema; identificadores y
// constantes se agrupan en id, int_const, float_const, char_const y string_lit.
std::string terminalFor(const Token& token);

// Límite de anidamiento. Las fases que recorren el árbol (SDT, generación)
// son recursivas en paréntesis, bloques y sentencias anidadas; sin un límite,
// un archivo con miles de '(' desborda la pila del proceso o de WebAssembly.
struct NestingLimit {
    std::set<std::string> symbols; // no terminales que cuentan un nivel
    int max = 0;                   // cero = sin límite
};

// Parser predictivo no recursivo: una pila, la tabla M y un token de lookahead.
class Parser {
public:
    explicit Parser(const Grammar& grammar, NestingLimit nesting = {})
        : grammar(grammar), nesting(std::move(nesting)) {}

    ParseResult parse(const std::vector<Token>& tokens, bool withTrace = false, TraceLimits limits = {}) const;

private:
    const Grammar& grammar;
    NestingLimit nesting;
};
