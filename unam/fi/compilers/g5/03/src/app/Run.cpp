#include "Run.hpp"

#include <sstream>
#include "../codegen/Emit.hpp"
#include "../codegen/Optimize.hpp"
#include "../vm/VM.hpp"

namespace ct {

RunResult runAnalyzed(const Analysis& analysis, std::ostream& output, bool executeProgram, bool showImage,
                      bool optimizeCode) {
    RunResult result;
    if (!analysis.parse.ok) {
        result.status = analysis.parse.lexicalError ? Status::Lexical : Status::Syntax;
        result.line = analysis.parse.errorLine;
        result.message = analysis.parse.errorMessage;
        const std::string prefix = "lexical error, ";
        if (analysis.parse.lexicalError && result.message.compare(0, prefix.size(), prefix) == 0) {
            result.message.erase(0, prefix.size());
        }
        return result;
    }
    if (!analysis.verified) {
        const Diagnostic& error = analysis.semantic.errors().front();
        result.status = Status::Semantic;
        result.line = error.line;
        result.message = error.message;
        return result;
    }

    Module module;
    Image image;
    Error error;
    if (!emitProgram(analysis.parse.tree.get(), module, error)) {
        result.status = Status::Codegen;
    } else {
        if (optimizeCode) optimize(module);
        if (!link(module, image, error)) {
            result.status = Status::Link;
        } else {
            if (showImage) result.image = dumpImage(image);
            if (executeProgram && !execute(image, output, result.mainReturn, error)) result.status = Status::Runtime;
        }
    }
    result.line = error.line;
    result.message = error.message;
    return result;
}

std::string diagnostic(const RunResult& result) {
    const char* phase = "";
    switch (result.status) {
        case Status::Ok: return {};
        case Status::Syntax:   phase = "syntax"; break;
        case Status::Semantic: phase = "semantic"; break;
        case Status::Usage:    phase = "usage"; break;
        case Status::Runtime:  phase = "runtime"; break;
        case Status::Link:     phase = "link"; break;
        case Status::Lexical:  phase = "lexical"; break;
        case Status::Codegen:  phase = "codegen"; break;
    }
    std::string text = std::string(phase) + " error";
    if (result.line > 0) text += " at line " + std::to_string(result.line);
    return text + ": " + result.message;
}

std::string runToJson(const std::string& source, bool fullTree) {
    const Analysis analysis(source, true);
    std::ostringstream output;
    const RunResult result = runAnalyzed(analysis, output, true, true);
    std::string json = analysisToJson(analysis, fullTree);
    json.pop_back(); // Extend the analysis object consumed by the existing page.
    json += ",\"execution\":{\"status\":" + std::to_string(static_cast<int>(result.status));
    json += ",\"mainReturn\":" + (result.status == Status::Ok ? std::to_string(result.mainReturn) : "null");
    json += ",\"output\":" + jsonQuote(output.str()) + ",\"image\":" + jsonQuote(result.image);
    return json + ",\"diagnostic\":" + jsonQuote(diagnostic(result)) + "}}";
}

} // namespace ct
