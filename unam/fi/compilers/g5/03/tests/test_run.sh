#!/usr/bin/env bash
# Pruebas del compilador por su CLI. --gcc compara los casos de C común con GCC.
set -eu
project="$(cd "$(dirname "$0")/.." && pwd)"
run="$project/build/run"
examples="$project/examples/run"
expected="$project/tests/expected/run"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

reference=0
case "$#:${1:-}" in
    0:) ;;
    1:--gcc) reference=1 ;;
    *) echo 'Usage: bash tests/test_run.sh [--gcc]' >&2; exit 2 ;;
esac
passed=0

fail() {
    echo "FAIL $1" >&2
    cat "$tmp/stderr" >&2
    exit 1
}

# Los archivos preservan la separación de canales y los saltos finales.
capture() {
    status=0
    timeout 10s "$@" >"$tmp/stdout" 2>"$tmp/stderr" </dev/null || status=$?
}

check_output() {
    local name="$1"
    # C++ nativo en Windows usa CRLF para texto, Unix usa LF.
    sed 's/\r$//' "$expected/$name.txt" >"$tmp/expected-lf"
    sed 's/\r$//' "$tmp/stdout" >"$tmp/actual-lf"
    diff -u "$tmp/expected-lf" "$tmp/actual-lf" || fail "$name stdout"
    [ ! -s "$tmp/stderr" ] || fail "$name stderr"
}

ok() {
    echo "ok    $1"
    passed=$((passed + 1))
}

for src in "$examples"/*.c; do
    name="$(basename "$src" .c)"
    capture "$run" "$src"
    [ "$status" -eq 0 ] || fail "$name returned $status"
    check_output "$name"
    if [ "$reference" -eq 1 ]; then
        capture gcc -std=c17 -include stdio.h "$src" -o "$tmp/reference"
        [ "$status" -eq 0 ] || fail "gcc $name returned $status"
        capture "$tmp/reference"
        native_status=0
        [ "$name" != 04_expresiones ] || native_status=7
        [ "$status" -eq "$native_status" ] || fail "native $name returned $status"
        check_output "$name"
    fi
    ok "$name"
done

capture "$run" --image "$examples/01_incrementa.c"
[ "$status" -eq 0 ] && [ ! -s "$tmp/stderr" ] || fail 'linked image'
grep -Eq 'CALL[[:space:]]+incrementa, 1 -> [0-9]+' "$tmp/stdout" || fail 'missing resolved call'
if grep -Eq '^5\r?$' "$tmp/stdout"; then fail '--image executed program'; fi
ok 'linked image'

capture "$run" --image "$examples/errors/division.c"
[ "$status" -eq 0 ] && [ -s "$tmp/stdout" ] && [ ! -s "$tmp/stderr" ] || fail '--image must stop after linking'
ok 'image without execution'

# Un error por entrada. El diagnóstico debe explicar el fallo y conservar la fase.
check_error() {
    local name="$1" code="$2" diagnostic="$3"
    shift 3
    capture "$run" "$@"
    [ "$status" -eq "$code" ] || fail "$name returned $status (expected $code)"
    [ ! -s "$tmp/stdout" ] || fail "$name unexpected stdout"
    grep -Eq "$diagnostic" "$tmp/stderr" || fail "$name missing diagnostic"
    ok "$name"
}

check_error lexical 6 '^lexical error at line 2: .+' "$examples/errors/lexical.c"
check_error syntax 1 '^syntax error at line 2: .+' "$examples/errors/syntax.c"
check_error semantic 2 '^semantic error at line 2: .*no_declarada' "$examples/errors/semantic.c"
check_error unsupported 7 '^codegen error at line 3: .+' "$examples/errors/unsupported.c"
check_error 'missing main' 5 '^link error( at line [0-9]+)?: .*main' "$examples/errors/missing_main.c"
check_error division 4 '^runtime error at line 3: .*division by zero' "$examples/errors/division.c"
check_error 'step limit' 4 '^runtime error at line [0-9]+: .*step limit' "$examples/errors/step_limit.c"
check_error 'call depth' 4 '^runtime error at line 2: .*depth limit' "$examples/errors/depth_limit.c"
check_error 'no arguments' 3 '^usage error'
check_error 'missing file' 3 '^usage error' "$tmp/missing.c"

printf 'int main() { return 0; }\n/* comment\nstill open\n' >"$tmp/comment.c"
check_error 'unterminated comment' 6 '^lexical error at line 2: .*unterminated block comment' "$tmp/comment.c"

printf 'int main() { return 0; }\n\000int after() { return 1; }\n' >"$tmp/embedded-nul.c"
check_error 'NUL byte' 6 '^lexical error at line 2: .*NUL byte' "$tmp/embedded-nul.c"
printf 'int main() {\n/* comment\n\000 */\nreturn 0; }\n' >"$tmp/nul-block.c"
check_error 'NUL in block comment' 6 '^lexical error at line 3: .*NUL byte' "$tmp/nul-block.c"
printf 'int main() {\n// comment \000 here\nreturn 0; }\n' >"$tmp/nul-line.c"
check_error 'NUL in line comment' 6 '^lexical error at line 2: .*NUL byte' "$tmp/nul-line.c"
printf 'int main() {\nprintf("abc\000xyz");\nreturn 0; }\n' >"$tmp/nul-string.c"
check_error 'NUL in string literal' 6 '^lexical error at line 2: .*NUL byte' "$tmp/nul-string.c"

# Un carácter de UTF-8 se reporta completo, no como un byte suelto.
printf 'int main() {\nint a\303\261o = 1;\nreturn 0; }\n' >"$tmp/utf8.c"
check_error 'UTF-8 character' 6 "^lexical error at line 2: unrecognized character '"$'\303\261'"'\$" "$tmp/utf8.c"

# Programas pequeños escritos aquí mismo: fuente, salida esperada.
check_program() {
    local name="$1" source="$2" output="$3"
    printf '%s' "$source" >"$tmp/program.c"
    capture "$run" "$tmp/program.c"
    [ "$status" -eq 0 ] || fail "$name returned $status"
    [ ! -s "$tmp/stderr" ] || fail "$name stderr"
    [ "$(cat "$tmp/stdout")" = "$output" ] || { echo "got: $(cat "$tmp/stdout")" >"$tmp/stderr"; fail "$name stdout"; }
    ok "$name"
}

# Programas generados: el tamaño no debe agotar la pila (listas y cadenas de
# operadores se recorren con ciclos) ni el tiempo (con un optimizador cuadrático
# la suma constante de 40 000 términos rebasa el timeout), y el anidamiento tiene un límite.
{
    echo 'int main() {'
    echo '    int a = 0;'
    for _ in $(seq 20000); do echo '    a = a + 1;'; done
    printf '    printf("%%d\\n", a + (0%s));\n' "$(printf ' + 1%.0s' $(seq 40000))"
    echo '    return 0;'
    echo '}'
} >"$tmp/long.c"
capture "$run" "$tmp/long.c"
[ "$status" -eq 0 ] && [ "$(cat "$tmp/stdout")" = 60000 ] || fail 'long program'
ok 'long program'

printf 'int main() {\nreturn %s1%s;\n}\n' "$(printf '(%.0s' $(seq 300))" "$(printf ')%.0s' $(seq 300))" >"$tmp/deep.c"
check_error 'nesting limit' 1 '^syntax error at line 2: .*nested too deeply' "$tmp/deep.c"

# El optimizador no cambia lo que imprime ningún ejemplo, y pliega constantes.
for src in "$examples"/*.c; do
    capture "$run" "$src"
    cp "$tmp/stdout" "$tmp/optimized"
    capture "$run" --no-opt "$src"
    cmp -s "$tmp/stdout" "$tmp/optimized" || fail "--no-opt changed $(basename "$src")"
done
ok 'optimizer keeps outputs'

printf 'int main() {\nint a = 2 * (3 + 4) - 1;\nwhile (1) { return a; }\n}\n' >"$tmp/fold.c"
capture "$run" --image "$tmp/fold.c"
grep -Eq '^ +0  PUSH 13 ' "$tmp/stdout" || fail 'constant folding'
if grep -Eq 'JUMP_FALSE|MUL' "$tmp/stdout"; then fail 'constant folding left work for the VM'; fi
ok 'constant folding'

capture "$run" --image --no-opt "$tmp/fold.c"
grep -q 'MUL' "$tmp/stdout" || fail '--no-opt'
ok 'no-opt image'

check_program 'underscore identifiers' \
    'int _doble(int _x) { return _x * 2; }
int main() { int total_ = _doble(21); printf("%d\n", total_); return 0; }
' '42'
echo "$passed execution checks passed."
