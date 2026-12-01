#include "Analysis.hpp"

#include <map>
#include <set>
#include <sstream>
#include <vector>

#include "../Lexer.hpp"
#include "../parser/CGrammar.hpp"
#include "../parser/Parser.hpp"
#include "../semantic/Semantic.hpp"

std::string jsonQuote(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[c >> 4];
                    out += hex[c & 15];
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out + "\"";
}

namespace {

constexpr TraceLimits WEB_TRACE_LIMITS{3000, 24};

std::string withoutBom(const std::string& source) {
    return source.compare(0, 3, "\xEF\xBB\xBF") == 0 ? source.substr(3) : source;
}

std::string stringList(const std::vector<std::string>& items) {
    std::string out = "[";
    for (std::size_t i = 0; i < items.size(); ++i) out += (i ? "," : "") + jsonQuote(items[i]);
    return out + "]";
}

std::string diagnostics(const std::vector<Diagnostic>& list) {
    std::string out = "[";
    for (std::size_t i = 0; i < list.size(); ++i) {
        out += (i ? "," : "");
        out += "{\"line\":" + std::to_string(list[i].line) + ",\"message\":" + jsonQuote(list[i].message) + "}";
    }
    return out + "]";
}

std::string categoryOf(const Token& t) {
    return t.type == TokenType::Unknown ? "unknown" : getCategoryName(t.type);
}

} 

Analysis::Analysis(const std::string& source, bool withTrace)
    : tokens(scan(withoutBom(source))),
      parse(Parser(cGrammar(), cNestingLimit()).parse(tokens, withTrace, WEB_TRACE_LIMITS)),
      verified(parse.ok && semantic.check(parse.tree.get())) {}

std::string analyzeToJson(const std::string& source, bool fullTree) {
    return analysisToJson(Analysis(source, true), fullTree);
}

std::string treeToMermaid(const std::string& source, bool compact) {
    const ParseResult result = Parser(cGrammar(), cNestingLimit()).parse(scan(withoutBom(source)));
    return toMermaid(result.tree.get(), compact);
}

std::string analysisToJson(const Analysis& analysis, bool fullTree) {
    std::ostringstream json;
    const auto& tokens = analysis.tokens;

    // Tokens y conteo por categoría (igual que la tabla del lexer)
    std::map<std::string, int> counts = {
        {"keyword", 0}, {"identifier", 0}, {"operator", 0}, {"constant", 0}, {"punctuation", 0}, {"unknown", 0}};
    json << "{\"tokens\":[";
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const Token& t = tokens[i];
        const std::string category = categoryOf(t);
        ++counts[category];
        json << (i ? "," : "") << "{\"n\":" << i + 1 << ",\"lexeme\":" << jsonQuote(t.value)
             << ",\"category\":" << jsonQuote(category) << ",\"line\":" << t.line
             << ",\"terminal\":" << jsonQuote(terminalFor(t)) << "}";
    }
    json << "],\"total\":" << tokens.size() << ",\"counts\":{";
    const char* order[] = {"keyword", "identifier", "operator", "constant", "punctuation", "unknown"};
    for (int i = 0; i < 6; ++i) json << (i ? "," : "") << jsonQuote(order[i]) << ":" << counts[order[i]];
    json << "}";

    // Parser
    const ParseResult& result = analysis.parse;
    json << ",\"parse\":{\"ok\":" << (result.ok ? "true" : "false")
         << ",\"line\":" << result.errorLine << ",\"message\":" << jsonQuote(result.errorMessage) << "}";

    // SDT (solo si el árbol está completo)
    const Semantic& sdt = analysis.semantic;
    const bool evaluated = result.ok;
    const bool verified = analysis.verified;
    json << ",\"sdt\":{\"evaluated\":" << (evaluated ? "true" : "false")
         << ",\"ok\":" << (verified ? "true" : "false")
         << ",\"errors\":" << diagnostics(sdt.errors())
         << ",\"warnings\":" << diagnostics(sdt.warnings()) << "}";

    json << ",\"symbols\":[";
    const std::vector<SymbolRecord>& log = sdt.symbolLog();
    for (std::size_t i = 0; i < log.size(); ++i) {
        const SymbolRecord& s = log[i];
        json << (i ? "," : "") << "{\"name\":" << jsonQuote(s.name) << ",\"kind\":" << jsonQuote(s.kind)
             << ",\"type\":" << jsonQuote(s.type) << ",\"params\":" << jsonQuote(s.params)
             << ",\"line\":" << s.line << ",\"scope\":" << jsonQuote(s.scope) << ",\"depth\":" << s.depth << "}";
    }
    json << "]";

    // Lo mismo que imprime el CLI en sus primeras líneas
    std::vector<std::string> summary;
    summary.push_back(result.ok ? "Parsing Success!" : "Parsing error...");
    summary.push_back(verified ? "SDT Verified!" : "SDT error...");
    json << ",\"summary\":" << stringList(summary);

    json << ",\"tree\":{\"full\":" << (fullTree ? jsonQuote(toMermaid(result.tree.get(), false)) : "null")
         << ",\"compact\":" << jsonQuote(toMermaid(result.tree.get(), true)) << "}";

    json << ",\"trace\":[";
    for (std::size_t i = 0; i < result.trace.size(); ++i) {
        const TraceStep& s = result.trace[i];
        json << (i ? "," : "") << "[" << jsonQuote(s.stack) << "," << jsonQuote(s.input) << "," << jsonQuote(s.action) << "]";
    }
    json << "],\"traceTruncated\":" << (result.traceTruncated ? "true" : "false") << "}";
    return json.str();
}

std::string grammarToJson() {
    const Grammar& g = cGrammar();
    std::ostringstream json;

    json << "{\"start\":" << jsonQuote(g.start()) << ",\"productions\":[";
    const std::vector<Production>& prods = g.productions();
    for (std::size_t i = 0; i < prods.size(); ++i) {
        json << (i ? "," : "") << "{\"n\":" << prods[i].number << ",\"lhs\":" << jsonQuote(prods[i].lhs)
             << ",\"rhs\":" << stringList(prods[i].rhs) << "}";
    }

    std::vector<std::string> terminals(g.terminals().begin(), g.terminals().end());
    terminals.push_back(END_MARK);
    json << "],\"nonterminals\":" << stringList(g.nonterminals()) << ",\"terminals\":" << stringList(terminals);

    json << ",\"first\":{";
    for (std::size_t i = 0; i < g.nonterminals().size(); ++i) {
        const std::string& a = g.nonterminals()[i];
        const std::set<std::string>& f = g.first(a);
        json << (i ? "," : "") << jsonQuote(a) << ":" << stringList(std::vector<std::string>(f.begin(), f.end()));
    }
    json << "},\"follow\":{";
    for (std::size_t i = 0; i < g.nonterminals().size(); ++i) {
        const std::string& a = g.nonterminals()[i];
        const std::set<std::string>& f = g.follow(a);
        json << (i ? "," : "") << jsonQuote(a) << ":" << stringList(std::vector<std::string>(f.begin(), f.end()));
    }

    // Tabla como {A: {a: número de producción}}, solo celdas con entrada
    json << "},\"table\":{";
    for (std::size_t i = 0; i < g.nonterminals().size(); ++i) {
        const std::string& a = g.nonterminals()[i];
        json << (i ? "," : "") << jsonQuote(a) << ":{";
        bool first = true;
        for (const std::string& t : terminals) {
            const Production* p = g.predict(a, t);
            if (p == nullptr) continue;
            json << (first ? "" : ",") << jsonQuote(t) << ":" << p->number;
            first = false;
        }
        json << "}";
    }

    json << "},\"conflicts\":[";
    for (std::size_t i = 0; i < g.conflicts().size(); ++i) {
        const Conflict& c = g.conflicts()[i];
        json << (i ? "," : "") << "{\"nonterminal\":" << jsonQuote(c.nonterminal) << ",\"terminal\":" << jsonQuote(c.terminal)
             << ",\"kept\":" << c.kept << ",\"dropped\":" << c.dropped << "}";
    }
    json << "]}";
    return json.str();
}
