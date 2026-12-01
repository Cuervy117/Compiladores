# C-Through: a compiler for a subset of C

**Final project of Compilers · Facultad de Ingeniería, UNAM · Group 5 · Team 03**

Application `unam.fi.compilers.g5.03` · Due date: December 1st, 2026.

| Member | Role |
| --- | --- |
| Díaz Antúnez David | Project Manager |
| Galicia Rodríguez Sofia | Documentation |
| López López Carlos Daniel | Grammar design |
| López Morales Fernando Samuel | Presenter / Deploy |
| Quezada Olivares Emir | Programmer |

**Web version:** https://cuervy117.github.io/Compiladores/ · [Presentation (PDF)](unam/fi/compilers/g5/03/design/presentacion-final.pdf) · [Speaker notes](unam/fi/compilers/g5/03/design/pitch-speaker-notes.pdf) · [Beamer source](unam/fi/compilers/g5/03/design/presentacion-final.tex)

This README is also our final report.

## What is C-Through?

C-Through is a small compiler for a subset of C that we wrote in C++17 during the semester. You give it a `.c` file and it does the whole trip: it reads the source, checks the syntax and the types, generates bytecode for a stack machine, optimizes it, links the calls and jumps, and runs the program. The command line tool and the web page use the same compiler code (the page runs it through WebAssembly).

We built every phase ourselves from what we saw in class. There are no parser generators or other "black box" tools: the FIRST and FOLLOW sets, the LL(1) table, the semantic rules, the code generator, the linker and the virtual machine are all our own code.

We present it as a teaching tool. A student can write a short program, run it, and then look at the tokens, the parse tree, the symbol table and the exact instructions the machine executed to get the result.

## Quick start

You need a C++17 compiler and GNU Make. The test scripts need Bash and GNU coreutils (we use `timeout`). On Windows you can use Git Bash with MinGW-w64 and write `mingw32-make` instead of `make`.

```bash
cd unam/fi/compilers/g5/03
make
build/run examples/run/01_incrementa.c
build/run --image examples/run/01_incrementa.c
build/run --image --no-opt examples/run/04_expresiones.c
make test
```

- `build/run file.c` compiles and runs the program. Whatever the program prints goes to standard output.
- `--image` stops after linking and prints the linked instructions instead of running them.
- `--no-opt` skips the optimization pass, so you can compare the image with and without it.
- `build/lexer` and `build/parser` are the tools from our previous deliverables and still work. For example, `build/parser examples/run/01_incrementa.c --symbols` prints the symbol table, and `build/parser --trace file.c` prints every step of the LL(1) parser.

## The example from the assignment

The project statement uses this function as the compiler example. We added a `main` that calls it:

```c
int incrementa(int a) {
    return a = a + 1;
}

int main() {
    printf("%d\n", incrementa(4));
    return 0;
}
```

Running it prints `5`. With `--image` you can see why:

```text
entry main -> 5

incrementa (params=1, slots=1):
   0  LOAD 0  [line 2]
   1  PUSH 1  [line 2]
   2  ADD  [line 2]
   3  STORE 0  [line 2]
   4  RETURN  [line 2]

main (params=0, slots=0):
   5  PUSH 4  [line 6]
   6  CALL incrementa, 1 -> 0  [line 6]
   7  PRINT "%d\n", 1  [line 6]
```

`main` starts at address 5. The linker resolved the call at address 6 to address 0, where `incrementa` starts. The parameter `a` lives in slot 0 of the new frame. `STORE` writes the new value into that slot and leaves it on the stack, and that is the value `RETURN` gives back. Every instruction keeps the source line it came from.

## How it works

All paths below start at `unam/fi/compilers/g5/03/`.

| Phase | Where | What it does |
| --- | --- | --- |
| Lexer | `src/lexer.cpp`, `Token`, `TokenTable` | Splits the source into tokens and remembers the line of each one. |
| LL(1) parser | `src/parser/` | Computes FIRST, FOLLOW and the predictive table from the grammar. A stack drives the parse and builds the parse tree. |
| Semantic analysis (SDT) | `src/semantic/` | Checks declarations, types, parameters, returns and `printf` formats with a symbol table that has nested scopes. |
| Code generation | `src/codegen/Emit.cpp`, `Bytecode.hpp` | Builds an AST of integer expressions and statements, gives every local variable a slot, and emits instructions in postorder. `a + b + c` is one n-ary node, and `&&` / `\|\|` use short-circuit jumps. |
| Optimization | `src/codegen/Optimize.cpp` | A peephole pass over each function: constant folding, jumps with a constant condition, dead code after `JUMP` / `RETURN`, and `STORE n; POP; LOAD n` → `STORE n`. It never crosses a label, and it leaves to the VM any fold that would divide by zero or overflow, so the error and its line stay the same. It runs in linear time. |
| Linker | `src/vm/Linker.cpp` | Registers the functions, computes the address of every label, and checks the entry point, the number of arguments of every call and every jump target. The result is an image with resolved addresses. |
| Stack machine | `src/vm/Machine.cpp` | Runs the image with an operand stack and one frame per call. Each frame has its locals, the base of its operands and its return address. |
| Interfaces | `src/app/`, `src/main_run.cpp`, `wasm/` | The CLI and the WebAssembly module share the same analysis and diagnostics. |

### Data structures and OOP

The main pieces are classes that hide their data behind a small set of operations: `Lexer`, `Grammar`, `Parser`, `SymbolTable`, `Semantic`, the AST builder and the `Emitter`. Inside them we use vectors for the instructions, the operand stack and the call frames, maps and sets for the grammar, function names, labels and variables, a stack of scopes for the symbol table, and an explicit stack for the parser.

## The language

- The program starts at `int main()`. Functions return `int`, take `int` parameters and can be recursive. A function has to be declared before it is used. Reaching the end of `main` returns 0. Reaching the end of any other function is a runtime error.
- Every local declaration gets its own slot, even if an inner block reuses a name. `int x;` without an initializer stores 0 every time it runs (in real C the value would be indeterminate).
- Expressions: decimal literals, parentheses, `=`, `+=`, `-=`, `*=`, `/=`, `%=`, unary `+` and `-`, `!`, `+`, `-`, `*`, `/`, `%`, the six comparisons, and `&&` / `||` with short circuit. Comparisons and logical operators give 0 or 1. Values are 32-bit integers, and the VM detects overflow and division or remainder by zero.
- Statements: blocks, calls, `if` / `else`, `while`, `for` (with or without a condition), `do-while`, `break`, `continue` and `return`.
- `printf` takes a literal format with text, `%d`, `%i`, `%c`, `%%` and the escapes `\n`, `\t`, `\r`, `\\`, `\"` and `\'`.

The front end accepts more than the back end can run. For example, a program with `double` passes the parser and the SDT but gets a code generation error. Global variables, statements outside functions, `scanf` and `print` are also outside the part we can execute. The whole file is checked before the VM starts.

## Error handling

Errors go to `stderr` with the phase and, when we know it, the line. The exit code tells you which phase failed:

| Exit code | Phase | Example |
| --- | --- | --- |
| 0 | Success | The program finished, or the image was linked |
| 1 | Syntax | A missing `;`, or more than 256 levels of nesting |
| 2 | Semantic | Using a variable that was never declared |
| 3 | Usage or file | The file does not exist |
| 4 | Runtime | Division by zero, overflow or the step limit |
| 5 | Link | There is no `main` |
| 6 | Lexical | An unknown character |
| 7 | Code generation | Something outside the subset we can run |

The exit code is about the tool, not the program: if a program ends with `return 7`, `build/run` still exits with 0 (the web page shows the 7 as the return value of `main`).

Limits:

- The VM stops after 10,000,000 instructions, 1024 nested calls or 1 MiB of output. When there is a runtime error, everything printed before it is kept.
- The parser allows up to 256 levels of nesting. Each parenthesis counts two (`Expr` and `Unary`), and each unary operator or nested statement counts one. That is more than the minimum the C standard asks for (63 parentheses and 127 blocks) and keeps the recursive phases from running out of stack. The length of the program does not matter, because lists and chains of operators are handled with loops instead of recursion.
- The lexer reports unclosed block comments, NUL bytes inside the file and UTF-8 characters such as `ñ` (it shows the whole character in the message, not half of it).

To see an error, run `build/run examples/run/errors/division.c`. It exits with 4 and the message points to the division on line 3.

## Tests

`make test` runs three things:

1. The 16 cases from the parser and SDT deliverable.
2. 31 checks of `build/run`: the seven programs below with their expected output, one example per error type with its exit code, lexer corner cases, a generated program with 20,000 lines, the nesting limit, a long constant sum for the optimizer, and a check that the output is the same with and without optimization.
3. Two broken references (a call to a missing function and a jump to a missing label) that we give directly to the linker.

| File in `examples/run/` | What it shows |
| --- | --- |
| `01_incrementa.c` | A call returns the value of an assignment and prints `5`. |
| `02_control.c` | A loop goes through both branches of an `if` and prints `total=22`. |
| `03_ambitos.c` | The inner block prints `interno=9` and the outer one keeps `externo=4`. |
| `04_expresiones.c` | Nested calls, argument order, precedence, integer division, comparisons, formats and the return value of `main`. |
| `05_recursion.c` | Each call has its own frame, so the recursive factorial prints `120`. |
| `06_operadores.c` | `%`, `!`, compound assignments, `%c` and short circuit: `avisa(1)` is never called in `avisa(0) && avisa(1)`. |
| `07_ciclos.c` | `for` with `continue`, `do-while`, a `for` without a condition that ends with `break`, and nested loops. |

To compare the seven programs with GCC, run `bash tests/test_run.sh --gcc` after `make`.

## Web page

Open [docs/index.html](docs/index.html) with a double click, no server needed. It loads the increment example and shows `5` under **Bytecode, linking & execution**, right below the editor. The three stages show what the compiler managed to generate, link and run. If you edit the code or load a file, **Compile & run** updates the output, and **Linked bytecode** shows the instructions. **Analyze** shows the tokens, the parse tree, the symbol table, the grammar and the LL(1) trace.

The trace view keeps up to 3000 steps and shows up to 24 symbols per stack or input column. Use `build/parser --trace` if you need all of them. The page only asks for the full parse tree when you uncheck **Compact tree**, and if the WebAssembly module crashes it creates a new one without reloading the page.

The page is published with GitHub Pages from the `docs/` folder: https://cuervy117.github.io/Compiladores/. To serve it yourself, run this from the root of the repository and open http://127.0.0.1:8000/:

```bash
python -m http.server 8000 --bind 127.0.0.1 --directory docs
```

`docs/compiler.js` already has the WebAssembly module inside. To build it again, activate Emscripten (we used 6.0.11), go to `unam/fi/compilers/g5/03/` and run `bash wasm/build_wasm.sh`. The script reserves a 4 MB stack for the module and accepts an output folder as an optional argument.

If you have Node.js, Playwright and Chromium, `node tests/test_web.cjs` (from `unam/fi/compilers/g5/03/`) opens the HTML file directly and checks the buttons and the execution section. You can set `CHROMIUM_PATH` to use a Chrome or Edge you already have.

## Project requirements

| Requirement | Where we cover it |
| --- | --- |
| The input is a source code file | `build/run file.c`, or loading a file on the web page |
| The input goes through analyzers | Lexer, LL(1) parser and SDT |
| A linker builds and executes the program and shows the results | `src/vm/Linker.cpp` and `src/vm/Machine.cpp`; the output appears in the terminal or on the page |
| Built only with the theory from class (extra points) | No parser generators or parsing libraries |
| Data structures (extra) | Stacks, symbol table with scopes, maps, call frames |
| Error handler (extra) | One diagnostic and exit code per phase, with the line |
| OOP TDAs (extra) | `Lexer`, `Parser`, `SymbolTable`, `Semantic`, `Emitter`, etc. |
| Package named `unam.fi.compilers.g5.03` | `unam/fi/compilers/g5/03/` |
| Presentation | [`design/presentacion-final.pdf`](unam/fi/compilers/g5/03/design/presentacion-final.pdf) (Beamer) |
| Report | This README |

## Previous deliverables

[Lexer report](archive/01-lexer/README.md) · [Parser and SDT report](archive/02-parser-sdt/README.md) · [Grammar and semantic rules (in Spanish)](unam/fi/compilers/g5/03/design/gramatica_LL1.pdf)
