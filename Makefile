# TinyCC builds langc and its command-line gate.
TCC ?= tcc
CFLAGS = -std=c99 -Wall -Werror
BUILD = build
SOURCES = $(wildcard src/*.c)
HEADERS = $(wildcard src/*.h)
KERNEL = src/check.c src/value.c src/face.c src/kan.c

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

$(BUILD)/face: test/face.c $(KERNEL) $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/face.c $(KERNEL)

check: $(BUILD)/langc $(BUILD)/gate $(BUILD)/ast $(BUILD)/face
	$(BUILD)/langc --version
	$(BUILD)/ast
	$(BUILD)/face
	$(BUILD)/gate

clean:
	rm -rf $(BUILD)
