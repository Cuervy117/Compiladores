#!/usr/bin/env bash
# Empaqueta el compilador y su módulo WebAssembly en un script que funciona también desde file://.
# Necesita Emscripten activo en la terminal (source ~/emsdk/emsdk_env.sh).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project="$(dirname "$here")"
root="$(cd "$project/../../../../.." && pwd)"
src="$project/src"
out="${1:-$root/docs}"
mkdir -p "$out"

# La pila por defecto de Emscripten es de 64 KiB. El SDT y la generación son
# recursivos hasta el límite de anidamiento del parser (cNestingLimit), así que
# se reserva una pila más grande para que ese límite se alcance antes.
em++ -std=c++17 -O2 -fexceptions -lembind -I"$src" \
  -sSTACK_SIZE=4MB -sALLOW_MEMORY_GROWTH=1 -sMODULARIZE=1 -sEXPORT_NAME=createCompilerModule -sENVIRONMENT=web \
  -sSINGLE_FILE=1 -sSINGLE_FILE_BINARY_ENCODE=0 \
  -o "$out/compiler.js" \
  "$src/lexer.cpp" "$src/Token.cpp" "$src/TokenTable.cpp" \
  "$src/parser/Grammar.cpp" "$src/parser/CGrammar.cpp" "$src/parser/ParseTree.cpp" "$src/parser/Parser.cpp" \
  "$src/semantic/SymbolTable.cpp" "$src/semantic/Semantic.cpp" \
  "$src/codegen/Emit.cpp" "$src/codegen/Optimize.cpp" "$src/vm/Linker.cpp" "$src/vm/Machine.cpp" \
  "$src/app/Run.cpp" "$src/app/Analysis.cpp" \
  "$here/wasm_bindings.cpp"

echo "Listo: $out/compiler.js (WebAssembly incluido)"
