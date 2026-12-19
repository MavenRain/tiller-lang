# TinyCC builds langc and its command-line gate.
TCC ?= tcc
CFLAGS = -std=c99 -Wall -Werror
BUILD = build
SQLDIR = $(BUILD)/sqlite
SQLITE = $(SQLDIR)/sqlite3.o
SQLFLAGS = -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DQS=0 \
           -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_DISABLE_INTRINSIC -DSQLITE_WITHOUT_ZONEMALLOC
SOURCES = $(wildcard src/*.c)
HEADERS = $(wildcard src/*.h)
KERNEL = src/check.c src/value.c src/face.c src/kan.c src/monoid.c src/finite.c src/data.c

.PHONY: all check clean

all: $(BUILD)/langc

$(BUILD):
	mkdir -p $@

$(SQLDIR): | $(BUILD)
	mkdir -p $@

$(SQLDIR)/sqlite3.c $(SQLDIR)/sqlite3.h: vendor/sqlite-3540100.zip | $(SQLDIR)
	unzip -oq $< $(notdir $@) -d $(SQLDIR)
	touch $@

$(SQLITE): $(SQLDIR)/sqlite3.c $(SQLDIR)/sqlite3.h Makefile
	$(TCC) $(CFLAGS) $(SQLFLAGS) -c -o $@ $<

$(BUILD)/langc: $(SOURCES) $(HEADERS) $(SQLITE) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -I$(SQLDIR) -o $@ $(SOURCES) $(SQLITE)

$(BUILD)/sha3: test/sha3.c src/sha3.c src/sha3.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/sha3.c src/sha3.c

$(BUILD)/store: test/store.c src/sha3.c src/sha3.h $(SQLITE) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -I$(SQLDIR) -DTEST_BUILD='"$(abspath $(BUILD))"' -DTEST_ROOT='"$(CURDIR)"' -o $@ test/store.c src/sha3.c $(SQLITE)

$(BUILD)/gate: test/gate.c Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(BUILD)"' -o $@ $<

$(BUILD)/ast: test/ast.c src/lex.c src/parse.c $(HEADERS) | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/ast.c src/lex.c src/parse.c

$(BUILD)/face: test/face.c $(KERNEL) $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/face.c $(KERNEL)

$(BUILD)/finite: test/finite.c src/lex.c src/parse.c $(KERNEL) $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/finite.c src/lex.c src/parse.c $(KERNEL)

check: $(BUILD)/langc $(BUILD)/sha3 $(BUILD)/store $(BUILD)/gate $(BUILD)/ast $(BUILD)/face $(BUILD)/finite
	$(BUILD)/langc --version
	$(BUILD)/sha3
	$(BUILD)/ast
	$(BUILD)/face
	$(BUILD)/finite
	$(BUILD)/gate
	$(BUILD)/store

clean:
	rm -rf $(BUILD)
