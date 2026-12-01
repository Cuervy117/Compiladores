#pragma once

#include <string>
#include "../parser/Parser.hpp"
#include "../semantic/Semantic.hpp"

struct Analysis {
    Analysis(const std::string& source, bool withTrace);
    std::vector<Token> tokens;
    ParseResult parse;
    Semantic semantic;
    bool verified;
};

std::string analysisToJson(const Analysis& analysis);
std::string jsonQuote(const std::string& s);

// Une las tres fases (lexer -> parser -> SDT) y regresa todo en JSON.
// La página web llama a estas funciones desde WebAssembly y el CLI las
// usa con --json, así las dos salidas siempre son las mismas.

// Tokens, conteos, resultado del parser y del SDT, tabla de símbolos,
// parse tree en Mermaid (completo y compacto) y la traza del LL(1).
std::string analyzeToJson(const std::string& source);

// Producciones, FIRST, FOLLOW, tabla LL(1) y conflictos. No depende de la entrada.
std::string grammarToJson();
