#pragma once

#include <iosfwd>
#include <string>

#include "Analysis.hpp"

namespace ct {

enum class Status {
    Ok = 0, Syntax = 1, Semantic = 2, Usage = 3, Runtime = 4, Link = 5, Lexical = 6, Codegen = 7
};

struct RunResult {
    Status status = Status::Ok;
    int mainReturn = 0;
    int line = 0;
    std::string message;
    std::string image;
};

// optimizeCode runs the peephole pass (codegen/Optimize) between emission and linking.
RunResult runAnalyzed(const Analysis& analysis, std::ostream& output, bool executeProgram, bool showImage,
                      bool optimizeCode = true);
std::string diagnostic(const RunResult& result);
std::string runToJson(const std::string& source, bool fullTree = true);

} // namespace ct
