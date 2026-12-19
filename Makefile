# TinyCC builds langc and its command-line gate.
TCC ?= tcc
CFLAGS = -std=c99 -Wall -Werror
BUILD = build
SOURCES = $(wildcard src/*.c)
HEADERS = $(wildcard src/*.h)

.PHONY: all check clean

all: $(BUILD)/langc

$(BUILD):
	mkdir -p $@

$(BUILD)/langc: $(SOURCES) $(HEADERS) | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ $(SOURCES)

$(BUILD)/gate: test/gate.c Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(BUILD)"' -o $@ $<

$(BUILD)/ast: test/ast.c src/lex.c src/parse.c $(HEADERS) | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/ast.c src/lex.c src/parse.c

check: $(BUILD)/langc $(BUILD)/gate $(BUILD)/ast
	$(BUILD)/langc --version
	$(BUILD)/ast
	$(BUILD)/gate

clean:
	rm -rf $(BUILD)
