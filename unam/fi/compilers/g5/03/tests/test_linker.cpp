#include "vm/VM.hpp"

#include <iostream>
#include <string>

namespace {

bool expectFailure(const ct::Module& module, int line, const std::string& text) {
    ct::Image image;
    ct::Error error;
    if (!ct::link(module, image, error) && error.line == line &&
        error.message.find(text) != std::string::npos) {
        return true;
    }
    std::cerr << "Expected link diagnostic containing '" << text << "' at line " << line
              << ", got '" << error.message << "' at line " << error.line << '\n';
    return false;
}

}

int main() {
    // El frontend rechaza una llamada desconocida. Inyectarla aquí prueba el
    // enlace independientemente del orden de validación del lenguaje fuente.
    ct::Function caller{"main", 0, 0, 1,
                        {{ct::Op::Call, 0, "ausente", 8}, {ct::Op::Return, 0, {}, 8}}};
    if (!expectFailure({caller}, 8, "ausente")) return 1;

    // Las etiquetas son locales a cada función.
    ct::Function other{"otra", 0, 0, 3, {{ct::Op::Label, 0, "destino", 4},
                                        {ct::Op::Push, 1, {}, 4}, {ct::Op::Return, 0, {}, 4}}};
    caller.code.front() = {ct::Op::Jump, 0, "destino", 8};
    if (!expectFailure({other, caller}, 8, "destino")) return 1;

    std::cout << "ok    unresolved function and nonlocal jump\n";
}
