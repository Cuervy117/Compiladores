#include <fstream>
#include <iostream>
#include <string>

#include "app/Run.hpp"

int main(int argc, char** argv) {
    std::string file;
    bool showImage = false;
    bool optimizeCode = true;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--image" && !showImage) showImage = true;
        else if (arg == "--no-opt" && optimizeCode) optimizeCode = false;
        else if (!arg.empty() && arg[0] != '-' && file.empty()) file = arg;
        else {
            std::cerr << "usage error: run [--image] [--no-opt] file.c\n";
            return static_cast<int>(ct::Status::Usage);
        }
    }
    if (file.empty()) {
        std::cerr << "usage error: run [--image] [--no-opt] file.c\n";
        return static_cast<int>(ct::Status::Usage);
    }
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        std::cerr << "usage error: cannot open " << file << "\n";
        return static_cast<int>(ct::Status::Usage);
    }
    std::string source;
    char chunk[8192];
    while (input) {
        input.read(chunk, sizeof chunk);
        source.append(chunk, static_cast<std::size_t>(input.gcount()));
    }
    if (input.bad()) {
        std::cerr << "usage error: cannot read " << file << "\n";
        return static_cast<int>(ct::Status::Usage);
    }
    const Analysis analysis(source, false);
    const ct::RunResult result = ct::runAnalyzed(analysis, std::cout, !showImage, showImage, optimizeCode);
    if (result.status != ct::Status::Ok) std::cerr << ct::diagnostic(result) << '\n';
    else if (showImage) std::cout << result.image;
    return static_cast<int>(result.status);
}
