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

// fullTree = false deja "full": null; la página lo pide aparte con treeToMermaid
// solo si el usuario desmarca el árbol compacto (es la parte más pesada del JSON).
std::string analysisToJson(const Analysis& analysis, bool fullTree = true);
std::string jsonQuote(const std::string& s);

// Une las tres fases (lexer -> parser -> SDT) y regresa todo en JSON.
// La página web llama a estas funciones desde WebAssembly y el CLI las
// usa con --json, así las dos salidas siempre son las mismas.

// Tokens, conteos, resultado del parser y del SDT, tabla de símbolos,
// parse tree en Mermaid (completo y compacto) y la traza del LL(1).
std::string analyzeToJson(const std::string& source, bool fullTree = true);

// Solo el parse tree en Mermaid (completo o compacto), sin SDT ni JSON.
std::string treeToMermaid(const std::string& source, bool compact);

// Producciones, FIRST, FOLLOW, tabla LL(1) y conflictos. No depende de la entrada.
std::string grammarToJson();
