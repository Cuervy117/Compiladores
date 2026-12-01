ifeq ($(origin CXX),default)
CXX = g++
endif
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pedantic

LEXER = lexer Token TokenTable
FRONTEND = $(LEXER) parser/Grammar parser/CGrammar parser/ParseTree parser/Parser \
           semantic/SymbolTable semantic/Semantic app/Analysis
VM = vm/Linker vm/Machine
COMPILER = $(FRONTEND) codegen/Emit codegen/Optimize $(VM) app/Run
objects = $(addprefix build/obj/,$(addsuffix .o,$(1)))

ifeq ($(OS),Windows_NT)
EXEEXT = .exe
LDFLAGS ?= -static
build/lexer build/parser build/run build/test_linker: %: %.exe
endif

.DEFAULT_GOAL := all
all: build/lexer$(EXEEXT) build/parser$(EXEEXT) build/run$(EXEEXT)

build/lexer$(EXEEXT): $(call objects,$(LEXER) main)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/parser$(EXEEXT): $(call objects,$(FRONTEND) main_parser)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/run$(EXEEXT): $(call objects,$(COMPILER) main_run)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/obj/%.o: src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Isrc -MMD -MP -c $< -o $@

build/test_linker$(EXEEXT): tests/test_linker.cpp $(call objects,vm/Linker)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Isrc $(LDFLAGS) $^ $(LDLIBS) -o $@

test: build/parser$(EXEEXT) build/run$(EXEEXT) build/test_linker$(EXEEXT)
	bash tests/run_tests.sh
	bash tests/test_run.sh
	./build/test_linker

clean:
	rm -rf build

-include $(patsubst %.o,%.d,$(call objects,$(COMPILER) main main_parser main_run))
.PHONY: all test clean
