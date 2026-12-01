#include <emscripten/bind.h>

#include <string>

#include "Lexer.hpp"
#include "app/Analysis.hpp"
#include "app/Run.hpp"

std::string analyzeTable(const std::string& source) {
    return formatTable(scan(source));
}

// embind no usa argumentos por defecto: cada función exportada tiene la aridad
// que ve JavaScript. run() y analyze() siguen regresando el árbol completo.
std::string run(const std::string& source) {
    return ct::runToJson(source, true);
}

std::string analyze(const std::string& source) {
    return analyzeToJson(source, true);
}

// El JSON sin el árbol completo pesa una fracción; app.js pide ese árbol con
// fullTree() solo cuando el usuario desmarca "Compact tree".
std::string runCompact(const std::string& source) {
    return ct::runToJson(source, false);
}

std::string analyzeCompact(const std::string& source) {
    return analyzeToJson(source, false);
}

std::string fullTree(const std::string& source) {
    return treeToMermaid(source, false);
}

// analyze() y grammar() regresan JSON; app.js lo convierte con JSON.parse.
// Las dos funciones del lexer se dejan igual que en la primera entrega.
EMSCRIPTEN_BINDINGS(compiler) {
    emscripten::function("run", &run);
    emscripten::function("analyze", &analyze);
    emscripten::function("runCompact", &runCompact);
    emscripten::function("analyzeCompact", &analyzeCompact);
    emscripten::function("fullTree", &fullTree);
    emscripten::function("grammar", &grammarToJson);
    emscripten::function("analyzeTable", &analyzeTable);
    emscripten::function("analyzeRubric", &runLexer);
}
