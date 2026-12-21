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
KERNEL = src/check.c src/value.c src/face.c src/kan.c src/cubical.c src/equiv.c src/glue.c \
         src/monoid.c src/finite.c src/data.c \
         src/fx.c src/numeric.c src/grad.c src/gguf.c src/circuit.c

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
	$(TCC) $(CFLAGS) -I$(SQLDIR) -o $@ $(SOURCES) $(SQLITE) -lpthread

HTTP = http/mock.c http/wire.c http/request.c http/payment.c http/compiler.c http/ledger.c \
       src/mcp_json.c src/sha3.c
HTTPFLAGS = -Isrc -I$(SQLDIR) -DHTTP_BUILD='"$(abspath $(BUILD))"'

$(BUILD)/http-mock: $(HTTP) http/http.h $(HEADERS) $(SQLITE) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) $(HTTPFLAGS) -o $@ $(SQLITE) $(HTTP) -lpthread

$(BUILD)/http-client: test/http.c src/sha3.c src/sha3.h src/cli.h $(SQLITE) Makefile | $(BUILD) $(BUILD)/http-mock
	$(TCC) $(CFLAGS) -Isrc -I$(SQLDIR) -DTEST_BUILD='"$(abspath $(BUILD))"' -o $@ $(SQLITE) test/http.c src/sha3.c -lpthread

$(BUILD)/discovery: test/discovery.c src/cli.h $(SQLITE) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -Isrc -I$(SQLDIR) -o $@ $(SQLITE) test/discovery.c -lpthread

PROOF = src/field.c src/sha3.c src/commitment.c src/air.c src/polynomial.c src/fri.c src/protocol.c
INNER = src/poseidon.c src/parallel.c src/inner.c src/inner_tree.c src/recursive.c
WHIR = $(INNER) src/sumcheck.c src/whir_tree.c src/whir.c
FIXTURE = test/proof_fixture.h src/lex.c src/parse.c src/run.c $(KERNEL) $(PROOF) $(HEADERS) Makefile

$(BUILD)/field: test/field.c src/field.c src/field.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/field.c src/field.c

$(BUILD)/constraints: test/constraints.c src/circuit.c src/gguf.c src/fx.c $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/constraints.c src/circuit.c src/gguf.c src/fx.c -lm

$(BUILD)/proof: test/proof.c test/proof_statement.h $(FIXTURE) | $(BUILD)
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(BUILD)"' -o $@ test/proof.c src/lex.c src/parse.c src/run.c $(KERNEL) $(PROOF)

$(BUILD)/poseidon: test/poseidon.c src/poseidon.c src/poseidon.h src/field.c src/field.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/poseidon.c src/field.c src/poseidon.c

$(BUILD)/inner: test/inner.c $(FIXTURE) $(INNER) | $(BUILD)
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(BUILD)"' -o $@ test/inner.c src/lex.c src/parse.c src/run.c $(KERNEL) $(PROOF) $(INNER) -lpthread

$(BUILD)/sumcheck: test/sumcheck.c $(HEADERS) src/field.c src/sha3.c src/commitment.c src/sumcheck.c src/whir_tree.c src/parallel.c Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/sumcheck.c src/field.c src/sha3.c src/commitment.c src/sumcheck.c src/whir_tree.c src/parallel.c -lpthread

$(BUILD)/whir: test/whir.c test/proof_statement.h $(FIXTURE) $(WHIR) | $(BUILD)
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(BUILD)"' -o $@ test/whir.c src/lex.c src/parse.c src/run.c $(KERNEL) $(PROOF) $(WHIR) -lpthread

$(BUILD)/sha3: test/sha3.c src/sha3.c src/sha3.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/sha3.c src/sha3.c

$(BUILD)/store: test/store.c src/gguf.c src/gguf.h src/fx.c src/fx.h src/sha3.c src/sha3.h $(SQLITE) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -I$(SQLDIR) -DTEST_BUILD='"$(abspath $(BUILD))"' -DTEST_ROOT='"$(CURDIR)"' -o $@ test/store.c src/gguf.c src/fx.c src/sha3.c $(SQLITE)

$(BUILD)/mcp: test/mcp.c $(SQLITE) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -I$(SQLDIR) -DTEST_BUILD='"$(abspath $(BUILD))"' -DTEST_ROOT='"$(CURDIR)"' -o $@ $(SQLITE) test/mcp.c

$(BUILD)/gate: test/gate.c Makefile | $(BUILD) $(BUILD)/http-client
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(BUILD)"' -o $@ $<

$(BUILD)/artifact: test/artifact.c test/coefficients.h src/gguf.c src/gguf.h src/fx.c src/fx.h src/sha3.c src/sha3.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(abspath $(BUILD))"' -DTEST_ROOT='"$(CURDIR)"' -o $@ test/artifact.c src/gguf.c src/fx.c src/sha3.c -lm

$(BUILD)/ast: test/ast.c src/lex.c src/parse.c $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/ast.c src/lex.c src/parse.c

$(BUILD)/face: test/face.c $(KERNEL) $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/face.c $(KERNEL)

$(BUILD)/finite: test/finite.c src/lex.c src/parse.c $(KERNEL) $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/finite.c src/lex.c src/parse.c $(KERNEL)

$(BUILD)/cubical: test/cubical.c src/lex.c src/parse.c $(KERNEL) $(HEADERS) Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/cubical.c src/lex.c src/parse.c $(KERNEL)

$(BUILD)/fx: test/fx.c src/fx.c src/fx.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/fx.c src/fx.c

$(BUILD)/gguf: test/gguf.c test/writer.c test/writer.h src/gguf.c src/gguf.h src/fx.c src/fx.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/gguf.c test/writer.c src/gguf.c src/fx.c -lm

# Optional local CPU comparison. Supply the installed include and library paths.
LLAMA_LIBS ?= -lllama -lggml
$(BUILD)/libcheck: test/libcheck.c Makefile | $(BUILD)
	$(TCC) $(CFLAGS) $(LLAMA_CFLAGS) -o $@ test/libcheck.c $(LLAMA_LIBS) -lm

$(BUILD)/reference: test/reference.c test/coefficients.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/reference.c -lm

$(BUILD)/gradient: test/gradient.c Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -o $@ test/gradient.c -lm

$(BUILD)/writer: test/writer.c test/writer.h test/coefficients.h Makefile | $(BUILD)
	$(TCC) $(CFLAGS) -DTEST_BUILD='"$(BUILD)"' -o $@ test/writer.c

check: $(BUILD)/langc $(BUILD)/sha3 $(BUILD)/store $(BUILD)/gate $(BUILD)/ast $(BUILD)/face $(BUILD)/finite $(BUILD)/writer \
       $(BUILD)/fx $(BUILD)/gguf $(BUILD)/reference $(BUILD)/gradient $(BUILD)/artifact \
       $(BUILD)/field $(BUILD)/constraints $(BUILD)/proof $(BUILD)/cubical \
       $(BUILD)/poseidon $(BUILD)/inner $(BUILD)/sumcheck $(BUILD)/whir $(BUILD)/mcp \
       $(BUILD)/discovery $(BUILD)/http-mock $(BUILD)/http-client
	$(BUILD)/langc --version
	$(BUILD)/discovery
	$(BUILD)/sha3
	$(BUILD)/field
	$(BUILD)/constraints
	$(BUILD)/ast
	$(BUILD)/face
	$(BUILD)/finite
	$(BUILD)/cubical
	$(BUILD)/fx
	$(BUILD)/gguf
	$(BUILD)/writer
	$(BUILD)/reference
	$(BUILD)/gradient
	$(BUILD)/gate
	$(BUILD)/proof
	$(BUILD)/poseidon
	$(BUILD)/inner
	$(BUILD)/sumcheck
	$(BUILD)/whir
	$(BUILD)/artifact
	$(BUILD)/store
	$(BUILD)/mcp
	$(BUILD)/http-client

clean:
	rm -rf $(BUILD)
