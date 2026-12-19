# tiller-lang Makefile (S0). TinyCC builds and gates langc.
TCC ?= tcc
CFLAGS = -std=c99 -Wall -Werror
BUILD = build

.PHONY: all check clean

all: $(BUILD)/langc

$(BUILD)/langc: src/main.c
	mkdir -p $(BUILD)
	$(TCC) $(CFLAGS) -o $@ src/main.c

# S0 gate: version, accept the empty program, refuse a later program with
# NOT_YET at 2:3, fault on a missing file, and the text form.
check: $(BUILD)/langc
	$(BUILD)/langc --version
	$(BUILD)/langc check --json test/s0/empty.tl > $(BUILD)/empty.out
	cmp $(BUILD)/empty.out test/s0/empty.expected
	$(BUILD)/langc check --json test/s0/later.tl > $(BUILD)/later.out 2> $(BUILD)/later.err; test $$? -eq 1
	cmp $(BUILD)/later.out test/s0/later.expected
	$(BUILD)/langc check --json test/s0/missing.tl > $(BUILD)/missing.out 2> $(BUILD)/missing.err; test $$? -eq 2
	$(BUILD)/langc check test/s0/empty.tl
	@echo "s0 gate: ok"

clean:
	rm -rf $(BUILD)
