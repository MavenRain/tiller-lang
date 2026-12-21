/* Exercise the real CLI, including its exit status and both output streams. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __APPLE__
extern char *mkdtemp(char *);
#endif

#define LANGC TEST_BUILD "/langc"
#define OUT TEST_BUILD "/out"
#define ERR TEST_BUILD "/err"
#define ONCE TEST_BUILD "/once.tl"
#define SAMPLE TEST_BUILD "/sample.tl"

static const char *current, *model, *prelude, *extension;

static void require(int ok, const char *what) {
  if (!ok) {
    fprintf(stderr, "gate: %s: %s (see " OUT " and " ERR ")\n", current, what);
    exit(1);
  }
}

static void same(const char *actual, const char *expected) {
  FILE *a = fopen(actual, "rb");
  FILE *e = fopen(expected, "rb");
  int c;
  require(a != NULL, actual);
  require(e != NULL, expected);
  do {
    c = fgetc(a);
    require(c == fgetc(e), expected);
  } while (c != EOF);
  require(!ferror(a) && !ferror(e), "comparison read failed");
  fclose(a);
  fclose(e);
}

static void output(const char *path, const char *fragment) {
  FILE *f = fopen(path, "rb");
  char buf[2048];
  size_t n;
  require(f != NULL, path);
  n = fread(buf, 1, sizeof(buf) - 1, f);
  require(!ferror(f), path);
  buf[n] = 0;
  require(*fragment ? strstr(buf, fragment) != NULL : n == 0,
          *fragment ? fragment : "expected empty stream");
  fclose(f);
}

/* Locate the verb after any --gguf or --prelude pair, as run() did. */
static unsigned verb_index(const char *const *args) {
  unsigned i = 1;
  while (args[i] && args[i + 1] &&
         (!strcmp(args[i], "--gguf") || !strcmp(args[i], "--prelude"))) i += 2;
  return i;
}

static const char *verb_of(const char *const *args) {
  unsigned i = verb_index(args);
  return args[i] ? args[i] : "langc";
}

static void command(const char *const *args, int want, const char *out, const char *diagnostic) {
  int status;
  pid_t child;
  require(!fflush(stdout), "flush before fork");
  child = fork();
  require(child >= 0, "fork");
  if (child == 0) {
    /* A read-only descriptor lets us exercise failed writes on POSIX. */
    if (!freopen(out ? out : "/dev/null", out ? "wb" : "rb", stdout) ||
        !freopen(ERR, "wb", stderr)) _exit(126);
    execv(LANGC, (char *const *)args);
    _exit(127);
  }
  require(waitpid(child, &status, 0) == child, "waitpid");
  require(WIFEXITED(status) && WEXITSTATUS(status) == want, verb_of(args));
  output(ERR, diagnostic);
}

static void run(const char *verb, const char *flag, const char *file, int want,
                const char *out, const char *diagnostic) {
  const char *args[11] = {"langc"};
  int n = 1;
  if (!strcmp(verb, "check")) {
    if (model) {
      args[n++] = "--gguf";
      args[n++] = model;
    }
    if (prelude) {
      args[n++] = "--prelude";
      args[n++] = prelude;
    }
    if (extension) {
      args[n++] = "--prelude";
      args[n++] = extension;
    }
  }
  args[n++] = verb;
  if (flag) args[n++] = flag;
  args[n++] = file;
  args[n] = NULL;
  command(args, want, out, diagnostic);
}

/* Count successful declarations only after exact JSON comparison. An
 * update fragment with an intentionally missing store name is a refusal. */
typedef struct { unsigned ok, typed, laws, tests, refused; } Totals;
static Totals totals;

static void record(int refused) {
  char line[512], *counts;
  unsigned parsed = 0, typed = 0, laws = 0, tests = 0;
  FILE *f;
  if (refused) {
    totals.refused++;
    return;
  }
  f = fopen(OUT, "rb");
  require(f && fgets(line, sizeof(line), f) && !fclose(f), "read counts");
  counts = strstr(line, "\"parsed\":");
  require(counts && sscanf(counts, "\"parsed\":%u,\"typed\":%u,\"laws_discharged\":%u,"
                           "\"tests_passed\":%u", &parsed, &typed, &laws, &tests) == 4,
          "successful counts");
  require(parsed == typed, "fully typed success");
  totals.ok++;
  totals.typed += typed;
  totals.laws += laws;
  totals.tests += tests;
}

static void verify_totals(const char *group, unsigned ok, unsigned typed, unsigned laws,
                          unsigned tests, unsigned refused) {
  printf("%s: %u files, %u success%s, %u typed, %u law%s, %u test%s, %u refusal%s\n", group,
         totals.ok + totals.refused, totals.ok, totals.ok == 1 ? "" : "es", totals.typed,
         totals.laws, totals.laws == 1 ? "" : "s", totals.tests, totals.tests == 1 ? "" : "s",
         totals.refused, totals.refused == 1 ? "" : "s");
  require(!fflush(stdout), "case totals");
  require(totals.ok == ok && totals.typed == typed && totals.laws == laws &&
          totals.tests == tests && totals.refused == refused, group);
  totals = (Totals){0};
}

static void fixture(const char *file, const char *json, const char *formatted,
                    const char *diagnostic) {
  int refused = *diagnostic != 0;
  current = file;
  run("check", "--json", file, refused, OUT, diagnostic);
  same(OUT, json);
  record(refused);
  run("check", NULL, file, refused, OUT, diagnostic);
  output(OUT, refused ? "" : "ok\n");

  if (!formatted) {
    /* Malformed input has no canonical rendering. Both modes must refuse it. */
    run("fmt", NULL, file, 1, ONCE, diagnostic);
    output(ONCE, "");
    run("fmt", "--check", file, 1, OUT, diagnostic);
    output(OUT, "");
    return;
  }
  if (strcmp(file, formatted) == 0) run("fmt", "--check", file, 0, OUT, "");
  else run("fmt", "--check", file, 1, OUT, "FMT_DIFF");
  output(OUT, "");
  run("fmt", NULL, file, 0, ONCE, "");
  same(ONCE, formatted);
  run("fmt", "--check", ONCE, 0, OUT, "");
  output(OUT, "");
  run("fmt", NULL, ONCE, 0, OUT, "");
  same(OUT, ONCE);
  if (!refused || strcmp(file, formatted) == 0) {
    run("check", "--json", ONCE, refused, OUT, diagnostic);
    same(OUT, json);
  }
}

static void boundaries(void) {
  FILE *f;
  size_t i;
  current = SAMPLE;
  model = TEST_BUILD "/too-large.gguf";
  f = fopen(model, "wb");
  require(f && !fseek(f, 16L * 1024L * 1024L, SEEK_SET) && fputc(0, f) == 0 &&
          !fclose(f), "oversized model");
  run("check", "--json", "test/s5/direct.tl", 2, OUT, "IO_SIZE 0:0");
  output(OUT, "\"code\":\"IO_SIZE\"");
  require(!remove(model), "remove oversized model");
  run("check", "--json", "test/s5/direct.tl", 2, OUT, "IO 0:0");
  output(OUT, "\"code\":\"IO\"");
  model = NULL;
  run("fmt", NULL, "test/s1/laws.tl", 2, NULL, "IO 0:0");
  run("check", "--json", "test/s0/empty.tl", 2, NULL, "IO 0:0");
  run("--version", NULL, NULL, 2, NULL, "IO 0:0");
  run("check", "--json", "test/s0/missing.tl", 2, OUT, "IO ");
  output(OUT, "\"code\":\"IO\"");
  run("fmt", NULL, "test/s0/missing.tl", 2, OUT, "IO ");
  output(OUT, "");
  f = fopen(SAMPLE, "wb");
  require(f != NULL, SAMPLE);
  for (i = 0; i < 1048576; ++i) fputc(' ', f);
  require(fclose(f) == 0, SAMPLE);
  run("check", "--json", SAMPLE, 0, OUT, "");
  same(OUT, "test/s0/empty.expected");
  prelude = SAMPLE;
  run("check", "--json", "test/s0/empty.tl", 2, OUT, "IO_SIZE");
  f = fopen(SAMPLE, "r+b");
  require(f && !fseek(f, -1, SEEK_END) && fputc('\n', f) == '\n' && !fclose(f), SAMPLE);
  run("check", "--json", "test/s0/empty.tl", 0, OUT, "");
  same(OUT, "test/s0/empty.expected");
  prelude = "test/s6/open.tl";
  run("check", "--json", SAMPLE, 2, OUT, "IO_SIZE");
  prelude = "test/s0/missing.tl";
  run("check", "--json", "test/s0/empty.tl", 2, OUT, "IO 0:0");
  prelude = NULL;
  f = fopen(SAMPLE, "ab");
  require(f != NULL, SAMPLE);
  fputc(' ', f);
  require(fclose(f) == 0, SAMPLE);
  run("check", "--json", SAMPLE, 2, OUT, "IO_SIZE ");
  output(OUT, "\"code\":\"IO_SIZE\"");
  run("fmt", "--check", SAMPLE, 2, OUT, "IO_SIZE ");
  output(OUT, "");
  f = fopen(SAMPLE, "wb");
  require(f != NULL, SAMPLE);
  fputs("-- hello\r\n\tdef f : T := x\r\ndef g : T := ", f);
  fputc(0, f);
  fputs("more", f);
  require(fclose(f) == 0, SAMPLE);
  run("check", "--json", SAMPLE, 1, OUT, "LEX_CHAR 3:14");
  output(OUT, "\"parsed\":1,");
  run("fmt", NULL, SAMPLE, 1, OUT, "LEX_CHAR 3:14");
  output(OUT, "");
  f = fopen(SAMPLE, "wb");
  require(f != NULL, SAMPLE);
  fputs("-- header\r\ndef f : T := a", f);
  for (i = 0; i < 40000; ++i) fputs(" b", f);
  require(fclose(f) == 0, SAMPLE);
  run("fmt", "--check", SAMPLE, 1, OUT, "FMT_DIFF 1:10");
  run("fmt", NULL, SAMPLE, 0, ONCE, "");
  run("fmt", "--check", ONCE, 0, OUT, "");
  run("fmt", NULL, ONCE, 0, OUT, "");
  same(OUT, ONCE);
  /* The parser and printer iterate over long spines. The checker
   * must stop safely even before reaching the head of an application. */
  f = fopen(SAMPLE, "wb");
  require(f != NULL, SAMPLE);
  fputs("def flat : I := i0", f);
  for (i = 0; i < 40000; i++) fputs(" i1", f);
  require(fclose(f) == 0, SAMPLE);
  run("check", "--json", SAMPLE, 1, OUT, "CHECK_FUEL 1:1");
  output(OUT, "\"typed\":0,\"laws_discharged\":0,");
  /* Total work exceeds one definition's fuel. Independent definitions
   * must receive independent budgets. */
  f = fopen(SAMPLE, "wb");
  require(f != NULL, SAMPLE);
  for (i = 0; i < 12000; i++)
    fprintf(f, "def law%zu : Path I (meet i0 i1) i0 := refl\n", i);
  require(fclose(f) == 0, SAMPLE);
  run("check", "--json", SAMPLE, 0, OUT, "");
  output(OUT, "\"parsed\":12000,\"typed\":12000,\"laws_discharged\":12000,");
  /* A compact program may expand past the source bound. Never emit a
   * truncated program or an output that langc cannot read back. */
  f = fopen(SAMPLE, "wb");
  require(f != NULL, SAMPLE);
  for (i = 0; i < 70000; ++i) fputs("def a:T:=b\n", f);
  require(fclose(f) == 0, SAMPLE);
  run("fmt", NULL, SAMPLE, 2, OUT, "IO_SIZE ");
  output(OUT, "");
}

#define CASE(base, canonical, code) fixture(base ".tl", base ".expected", canonical, code)
#define KERNEL(name, code) CASE("test/s2/" name, "test/s2/" name ".tl", code)

static void kernel(void) {
  KERNEL("basic", "");
  CASE("test/s2/grouping", "test/s2/grouping.fmt", "");
  KERNEL("diagonal", "");
  KERNEL("distinct", "PATH_BOUNDARY 4:1");
  KERNEL("pi", "");
  KERNEL("interval", "");
  KERNEL("paths", "");
  KERNEL("transport", "");
  KERNEL("comp", "");
  KERNEL("tubes", "");
  CASE("test/s2/binders", "test/s2/binders.fmt", "");
  KERNEL("progress", "PATH_BOUNDARY 3:27");
  KERNEL("recursive", "CHECK_CYCLE 1:37");
  KERNEL("forward", "NAME_UNKNOWN 1:14");
  KERNEL("reserved", "NAME_RESERVED 1:5");
  KERNEL("duplicate", "NAME_DUPLICATE 2:5");
  KERNEL("scope", "NAME_UNKNOWN 1:19");
  KERNEL("fuel", "CHECK_FUEL 2:1");
  KERNEL("face-fuel", "CHECK_FUEL 2:1");
  KERNEL("proof-result", "TYPE_MISMATCH 8:34");
  KERNEL("argument", "TYPE_MISMATCH 1:35");
  KERNEL("pi-level", "TYPE_MISMATCH 1:19");
  KERNEL("universe", "TYPE_MISMATCH 1:19");
  KERNEL("level", "TYPE_LEVEL 1:11");
  KERNEL("not-type", "TYPE_EXPECTED 1:11");
  KERNEL("application", "TYPE_APPLY 1:16");
  KERNEL("domain", "TYPE_MISMATCH 1:30");
  KERNEL("refl", "TYPE_REFL 1:16");
  KERNEL("family", "TYPE_FAMILY 1:17");
  KERNEL("wrong-fiber", "TYPE_MISMATCH 1:54");
  KERNEL("transport-source", "TYPE_MISMATCH 2:13");
  KERNEL("boundary", "PATH_BOUNDARY 1:27");
  KERNEL("middle", "PATH_BOUNDARY 3:1");
  KERNEL("family-refl", "PATH_FAMILY 2:1");
  KERNEL("kan", "KAN_TYPE 1:22");
  KERNEL("face", "FACE_ENDPOINT 2:14");
  KERNEL("opaque", "FACE_DIM 2:10");
  KERNEL("base", "COMP_BASE 2:20");
  KERNEL("overlap", "COMP_OVERLAP 3:11");
  KERNEL("loop-overlap", "COMP_OVERLAP 3:11");
  KERNEL("all-walls", "COMP_BASE 3:12");
  KERNEL("no-cover", "PATH_BOUNDARY 2:1");
  KERNEL("unreachable", "NAME_UNKNOWN 2:21");
  CASE("test/s2/malformed", NULL, "PARSE_EXPECT 3:1");
  CASE("test/s2/bad-pi", NULL, "PARSE_EXPECT 1:26");
  CASE("test/s2/bad-face", NULL, "PARSE_EXPECT 1:34");
}

#define DATA(name, code) CASE("test/s3/" name, "test/s3/" name ".tl", code)

static void finite_cases(void) {
  DATA("boolean", "");
  DATA("image", "");
  DATA("branch", "");
  DATA("base", "");
  DATA("finite", "");
  DATA("modular", "");
  DATA("saturating", "");
  DATA("suffix", "");
  DATA("sum", "");
  DATA("table", "");
  DATA("stream", "");
  DATA("record", "");
  DATA("tw2", "");
  CASE("test/s3/layout", "test/s3/layout.fmt", "");
  DATA("ragged", "MONOID_TABLE 1:8");
  DATA("range", "MONOID_TABLE 1:23");
  DATA("unit", "MONOID_LAW 1:8");
  DATA("associativity", "MONOID_LAW 1:8");
  DATA("empty-monoid", "MONOID_TABLE 1:8");
  DATA("template", "OBSERVATION 2:19");
  DATA("missing", "NAME_UNKNOWN 1:38");
  DATA("unknown-label", "QUOT_EQUATION 1:45");
  DATA("equation", "QUOT_EQUATION 1:44");
  DATA("mixed-observer", "OBSERVATION 1:38");
  DATA("bad-images", "OBSERVATION 1:36");
  DATA("missing-image", "OBSERVATION 1:31");
  DATA("duplicate-label", "SIGNATURE 1:34");
  DATA("empty-signature", "SIGNATURE 1:25");
  DATA("no-base", "SIGNATURE 1:25");
  DATA("arity", "FINITE_BOUND 1:42");
  DATA("nondata", "FINITE_TYPE 1:39");
  DATA("open-type", "FINITE_TYPE 1:64");
  DATA("zero-size", "FINITE_BOUND 1:50");
  DATA("oversize", "FINITE_BOUND 1:50");
  DATA("sat-limit", "FINITE_BOUND 1:47");
  DATA("overflow", "FINITE_BOUND 1:50");
  DATA("raw-number", "STATIC_NUMBER 1:19");
  DATA("suffix-limit", "FINITE_BOUND 4:63");
  DATA("suffix-shape", "OBSERVATION 1:51");
  DATA("open-image", "QUOT_OPERATION 5:27");
  DATA("not-closed", "QUOT_OPERATION 2:32");
  DATA("wrong-bool", "PATH_BOUNDARY 4:28");
  DATA("wrong-side", "PATH_BOUNDARY 12:61");
  DATA("wrong-index", "TYPE_MISMATCH 11:52");
  DATA("wrong-branch", "TYPE_MISMATCH 13:22");
  DATA("different-quot", "TYPE_MISMATCH 5:20");
  DATA("incompatible", "TYPE_MISMATCH 8:21");
  DATA("fold-kind", "QUOT_OPERATION 8:27");
  DATA("fold-target", "FINITE_TYPE 4:37");
  DATA("fold-missing", "QUOT_OPERATION 4:27");
  DATA("fold-wrong", "TYPE_MISMATCH 4:59");
  DATA("fold-alias", "FOLD_RESPECT 5:27");
  DATA("fold-loop", "FOLD_RESPECT 8:27");
  DATA("fold-open", "FOLD_RESPECT 4:53");
  DATA("missing-answer", "COCELL_TYPE 1:33");
  DATA("not-finite", "FINITE_TYPE 4:47");
  DATA("dual-eq", "QUOT_EQUATION 8:60");
  DATA("alias-conflict", "COCELL_ANSWER 5:36");
  DATA("bad-unfold", "COCELL_ANSWER 10:86");
  DATA("observe-depth", "OBSERVE_DEPTH 8:46");
  DATA("wrong-label", "QUOT_OPERATION 8:41");
  DATA("observe-kind", "QUOT_OPERATION 4:27");
  DATA("bad-pack", "QUOT_OPERATION 8:40");
  DATA("wrong-pack", "TYPE_MISMATCH 8:47");
  DATA("test-count", "FINITE_BOUND 4:53");
  DATA("test-overflow", "FINITE_BOUND 4:63");
  DATA("table-bound", "FINITE_BOUND 8:88");
  DATA("record-bound", "FINITE_BOUND 8:103");
  DATA("arity-fuel", "CHECK_FUEL 1:1");
  CASE("test/s3/malformed", NULL, "PARSE_EXPECT 2:23");
  CASE("test/s3/no-arity", NULL, "PARSE_EXPECT 1:39");
  CASE("test/s3/incomplete", NULL, "PARSE_EXPECT 2:35");
  DATA("symbolic-index", "");
  DATA("query-tree", "");
  DATA("query-distinct", "PATH_BOUNDARY 11:64");
  DATA("neutral-index", "PATH_BOUNDARY 11:128");
  DATA("query-equality", "");
  DATA("context-laws", "");
  DATA("saturation-law", "");
  DATA("false-cycle", "PATH_BOUNDARY 5:68");
  DATA("extremes", "");
  DATA("parameter", "");
  DATA("bisimulation", "");
  DATA("bisimulation-limit", "PATH_BOUNDARY 11:45");
  DATA("parameter-index", "QUOT_EQUATION 4:63");
  DATA("parameter-collapse", "FOLD_RESPECT 5:27");
  DATA("fold-progress", "QUOT_OPERATION 5:27");
  DATA("frontier", "");
  CASE("test/s3/monoid-name", NULL, "PARSE_EXPECT 1:8");
  CASE("test/s3/monoid-end", NULL, "PARSE_EXPECT 1:20");
  DATA("table-eta", "");
  DATA("table-loss", "PATH_BOUNDARY 8:70");
  CASE("test/s3/declaration", NULL, "PARSE_EXPECT 1:1");
  DATA("sum-bound", "FINITE_BOUND 2:68");
  DATA("distinct-product", "TYPE_MISMATCH 4:86");
  DATA("query-bound", "FINITE_BOUND 3:85");
  DATA("depth-bound", "FINITE_BOUND 2:60");
  DATA("empty-test", "OBSERVE_DEPTH 3:26");
  DATA("deep", "");
}

#define NUMERIC(name, code) CASE("test/s5/" name, "test/s5/" name ".tl", code)

static void numeric_cases(void) {
  NUMERIC("max-shape", "");
  NUMERIC("q8-width", "TENSOR_SHAPE 1:19");
  NUMERIC("bad-axis", "TENSOR_SHAPE 1:19");
  NUMERIC("wide-input", "FINITE_ENUM 2:35");
  NUMERIC("wide-state", "FINITE_ENUM 4:21");
  NUMERIC("bad-fold", "FOLD_RESPECT 3:41");
  NUMERIC("wrong-origin", "PATH_BOUNDARY 4:139");
  NUMERIC("false-eta", "PATH_BOUNDARY 6:59");
  NUMERIC("arithmetic", "");
  NUMERIC("rounding", "");
  NUMERIC("compare", "");
  NUMERIC("table", "");
  NUMERIC("shape", "");
  NUMERIC("open", "");
  NUMERIC("compact-eta", "");
  NUMERIC("rigid-false", "PATH_BOUNDARY 2:76");
  NUMERIC("scale", "FX_SCALE 1:19");
  NUMERIC("width", "FX_SCALE 1:19");
  NUMERIC("overflow", "FX_LITERAL 2:23");
  NUMERIC("underflow", "FX_LITERAL 2:23");
  NUMERIC("huge", "FX_LITERAL 2:23");
  NUMERIC("minus-zero", "FX_LITERAL 2:23");
  NUMERIC("zero-divisor", "DIV_LITERAL 2:31");
  NUMERIC("runtime-divisor", "DIV_LITERAL 2:51");
  NUMERIC("named-divisor", "DIV_LITERAL 3:31");
  NUMERIC("mixed-scale", "TYPE_MISMATCH 3:40");
  NUMERIC("mixed-width", "TYPE_MISMATCH 3:16");
  NUMERIC("bad-scalar", "FX_TYPE 2:20");
  NUMERIC("bad-truth", "FX_TRUTH 3:35");
  NUMERIC("wrong-round", "PATH_BOUNDARY 2:70");
  NUMERIC("different-open", "PATH_BOUNDARY 2:83");
  NUMERIC("bad-table", "FX_TABLE 2:26");
  NUMERIC("zero-step", "FX_TABLE 4:26");
  NUMERIC("wrong-table", "PATH_BOUNDARY 5:68");
  NUMERIC("wide-key", "FINITE_ENUM 2:38");
  NUMERIC("wide-param", "FINITE_ENUM 2:39");
  NUMERIC("wide-depth", "FINITE_ENUM 2:54");
  NUMERIC("axis-zero", "TENSOR_SHAPE 1:19");
  NUMERIC("index-range", "COORD_RANGE 1:33");
  NUMERIC("rank", "TENSOR_SHAPE 2:19");
  NUMERIC("zero-axis", "TENSOR_SHAPE 2:19");
  NUMERIC("product", "TENSOR_SHAPE 2:19");
  NUMERIC("too-few", "TENSOR_SIZE 3:16");
  NUMERIC("too-many", "TENSOR_SIZE 3:16");
  NUMERIC("axis-mismatch", "TYPE_MISMATCH 3:54");
  NUMERIC("transposed", "TYPE_MISMATCH 4:36");
  NUMERIC("different-tensor", "PATH_BOUNDARY 3:101");
  NUMERIC("storage", "TENSOR_TYPE 2:24");
  NUMERIC("not-storage", "STORAGE_TYPE 3:48");
  CASE("test/s5/syntax", NULL, "PARSE_EXPECT 2:30");
  NUMERIC("need-model", "MODEL_REQUIRED 1:34");
  NUMERIC("unknown-tag", "UNSUPPORTED_GGML_TYPE 1:30");
  NUMERIC("update", "NAME_UNKNOWN 1:23");
  NUMERIC("reopen", "NAME_UNKNOWN 1:13");
  NUMERIC("weight-changed", "NAME_UNKNOWN 1:11");
  NUMERIC("wrong-store-shape", "");
  NUMERIC("wrong-store-encoding", "");
  CASE("test/s5/unclosed", NULL, "LEX_CHAR 1:39");
  model = TEST_BUILD "/changed.gguf";
  NUMERIC("changed", "PATH_BOUNDARY 9:55");
  model = TEST_BUILD "/nonfinite.gguf";
  NUMERIC("nonfinite", "GGUF_NONFINITE 0:0");
  model = TEST_BUILD "/tiny.gguf";
  NUMERIC("source-type", "");
  NUMERIC("floats", "");
  NUMERIC("blocks", "");
  NUMERIC("missing", "TENSOR_MISSING 1:39");
  NUMERIC("shape-mismatch", "WEIGHT_SHAPE 1:42");
  NUMERIC("encoding", "WEIGHT_ENCODING 1:42");
  NUMERIC("no-encoding", "WEIGHT_TYPE 2:30");
  NUMERIC("empty-name", "WEIGHT_NAME 1:39");
  NUMERIC("model", "");
  NUMERIC("direct", "");
  NUMERIC("storage-distinct", "PATH_BOUNDARY 2:71");
  NUMERIC("bad-name", "WEIGHT_NAME 1:39");
  model = TEST_BUILD "/truncated.gguf";
  NUMERIC("broken", "GGUF_FORMAT 0:0");
  model = TEST_BUILD "/metadata-limit.gguf";
  NUMERIC("metadata-limit", "GGUF_FORMAT 0:0");
  model = TEST_BUILD "/unknown.gguf";
  NUMERIC("unknown-type", "UNSUPPORTED_GGML_TYPE 0:0");
  model = TEST_BUILD "/unsupported.gguf";
  NUMERIC("unsupported", "UNSUPPORTED_GGML_TYPE 0:0");
  model = NULL;
}

#define LLAMA TEST_BUILD "/llama.gguf"
#define LIB "prelude/llama.tl"
#define S6(name) CASE("test/s6/" name, "test/s6/" name ".tl", "")

static void trace_cases(void) {
  static const char *const names[] = {
    "langc", "--gguf", LLAMA, "--prelude", LIB, "run", "test/s6/forward.tl",
    "prefix", "redId", "goldId", "blueId", "inkId", "grayId",
    "firstEmbedding", "firstNorm", "firstKey", "firstValue", "firstHidden", "firstLogits",
    "redEmbedding", "redNorm", "redQuery", "redKey", "redValue", "redScores", "redMass",
    "redContext", "redResidual", "redFfnNorm", "redGate", "redUp", "redProduct", "redOutput",
    "redHidden", "redLogits", "goldHidden", "goldLogits", "blueHidden", "blueLogits",
    "inkHidden", "inkLogits", "alternateHidden", "alternateLogits",
    "positiveMean", "negativeMean", "delta", "center", "variance", "seed", "stepOne", "axis",
    "scores", "cut", "redLabel", "goldLabel", "blueLabel", "inkLabel", "accuracy",
    "pcScores", "pcCut", "redPC", "goldPC", "bluePC", "inkPC", "pcAccuracy", NULL
  };
  const char *shapes[] = {"langc", "run", "test/s5/shape.tl", "m", "cube", NULL};
  const char *empty[] = {"langc", "run", "test/s0/empty.tl", "unknown", NULL};
  const char *failed[] = {"langc", "run", "test/s6/unequal.tl", "distinct", NULL};
  const char *encoded[] = {"langc", "--gguf", LLAMA, "run", LIB, "embeddingWeights", NULL};
  const char *invalid[] = {"langc", "--gguf", TEST_BUILD "/truncated.gguf", "run", LIB, "one", NULL};
  const char *many[69] = {"langc", "run", "test/s5/shape.tl"};
  const char *pairs[72] = {"langc", "--gguf", LLAMA, "--prelude", LIB, "run", "test/s6/pairs.tl"};
  char ids[64][4];
  unsigned i;
  current = "S6 execution";
  command(names, 0, OUT, "");
  same(OUT, "test/s6/forward.run.json");
  for (i = 0; i < 64; i++) {
    snprintf(ids[i], sizeof(ids[i]), "p%u%u", i / 8, i % 8);
    pairs[7+i] = ids[i];
  }
  command(pairs, 0, OUT, "");
  same(OUT, "test/s6/pairs.run.json");
  command(shapes, 0, OUT, "");
  output(OUT, "\"shape\":[2,3],\"raw\":[-1,1,2,3,4,-1]");
  output(OUT, "\"shape\":[1,1,2,1],\"raw\":[-8,8]");
  command(shapes, 2, NULL, "IO 0:0");
  /* Validate the last name before publishing the first observation. */
  shapes[4] = "project";
  command(shapes, 1, OUT, "RUN_OUTPUT 12:5");
  output(OUT, "\"trace\":[],\"diagnostics\":[{\"code\":\"RUN_OUTPUT\"");
  output(OUT, "\"observation\":2");
  shapes[4] = "missing";
  command(shapes, 1, OUT, "RUN_NAME 0:0");
  output(OUT, "\"trace\":[],\"diagnostics\":[{\"code\":\"RUN_NAME\"");
  output(OUT, "\"observation\":2");
  command(empty, 1, OUT, "RUN_NAME 0:0");
  output(OUT, "\"observation\":1");
  command(failed, 1, OUT, "PATH_BOUNDARY 6:128");
  output(OUT, "\"trace\":[]");
  command(encoded, 1, OUT, "RUN_OUTPUT");
  command(invalid, 1, OUT, "GGUF_FORMAT");
  output(OUT, "\"trace\":[]");
  command(many, 1, OUT, "RUN_COUNT");
  for (i = 3; i < 67; i++) many[i] = "m";
  command(many, 0, OUT, "");
  many[67] = "m";
  command(many, 1, OUT, "RUN_COUNT");
  output(OUT, "\"trace\":[]");
}

static void prelude_cases(void) {
  S6("open");
  S6("zero");
  S6("shared");
  CASE("test/s6/unequal", "test/s6/unequal.tl", "PATH_BOUNDARY 6:128");
  model = LLAMA;
  CASE("prelude/llama", LIB, "");
  prelude = LIB;
  S6("forward");
  S6("pairs");
  CASE("examples/read", "examples/read.tl", "");
  S6("tables");
  S6("limits");
  S6("range");
  S6("stress");
  S6("store");
  S6("revised");
  verify_totals("s6", 13, 1697, 27, 25, 1);
  model = TEST_BUILD "/llama-edit.gguf";
  run("check", "--json", "test/s6/store.tl", 1, OUT, "PATH_BOUNDARY");
  output(OUT, "\"def\":\"headMatches\"");
  model = TEST_BUILD "/tiny.gguf";
  run("check", "--json", "test/s6/forward.tl", 1, OUT, "TENSOR_MISSING");
  output(OUT, "\"def\":\"embeddingWeights\"");
  model = NULL;
  run("check", "--json", "test/s6/forward.tl", 1, OUT, "MODEL_REQUIRED");
  prelude = NULL;
  /* Reuse a real comment without its LF as the complete prelude. */
  {
    char line[256], *lf;
    FILE *src = fopen("test/s6/forward.tl", "rb"), *out = fopen(SAMPLE, "wb");
    require(src && out && fgets(line, sizeof(line), src) && !fclose(src), "read comment");
    lf = strchr(line, '\n');
    require(lf && line[0] == '-' && line[1] == '-', "expected initial comment");
    *lf = 0;
    require(fputs(line, out) >= 0 && !fclose(out), "write comment");
    prelude = SAMPLE;
    run("check", "--json", "test/s6/zero.tl", 0, OUT, "");
    same(OUT, "test/s6/zero.expected");
    prelude = NULL;
  }
  trace_cases();
}

#define CONTROL "prelude/control.tl"
#define S7(name) CASE("test/s7/" name, "test/s7/" name ".tl", "")
#define CONTROL_RUN "langc", "--gguf", LLAMA, "--prelude", LIB, "--prelude", CONTROL, "run"

static void control_cases(void) {
  char dir[] = TEST_BUILD "/bind-XXXXXX";
  char vector[sizeof(dir)+20];
  const char *compile[] = {"langc", "--gguf", LLAMA, "--prelude", LIB, "--prelude", CONTROL,
    "compile", "--control", "examples/control.tl", vector, "direction", NULL};
  const char *replay[] = {"langc", "--gguf", LLAMA, "run", "--artifact", vector, NULL};
  const char *example[] = {CONTROL_RUN, "examples/control.tl", "direction", "beforeBlock",
    "afterBlock", "baseline", "earlyScores", "steered", "beforeToken", "afterToken",
    "nextPiece", "following", "outputLength", NULL};
  const char *edges[] = {CONTROL_RUN, "test/s7/control.tl", "added", "onPositive",
    "onNegative", "onTie", "along", "removed", "clipped", NULL};
  const char *unit[] = {CONTROL_RUN, "test/s7/unit.tl", "projection", "residual",
    "remaining", "cleanMix", "cleanDown", NULL};
  const char *one[] = {CONTROL_RUN, "test/s7/one.tl", "before", "after", NULL};
  const char *prompts[74] = {CONTROL_RUN, "test/s7/prompts.tl"};
  char ids[64][4];
  int i, pairs;
  model = prelude = NULL;
  S7("open");
  CASE("test/s7/distinct", "test/s7/distinct.tl", "PATH_BOUNDARY 6:152");
  model = TEST_BUILD "/tiny.gguf";
  S7("portable");
  model = LLAMA;
  prelude = LIB;
  CASE("prelude/control", CONTROL, "");
  extension = CONTROL;
  S7("control");
  S7("zero");
  S7("unit");
  S7("one");
  S7("greedy");
  S7("prompts");
  CASE("examples/control", "examples/control.tl", "");
  require(mkdtemp(dir) != NULL, "make control directory");
  snprintf(vector, sizeof(vector), "%s/vector.gguf", dir);
  command(compile, 0, OUT, "");
  command(replay, 0, OUT, "");
  output(OUT, "\"raw\":[3190,1566,-1559,899]");
  model = vector;
  prelude = extension = NULL;
  S7("direction");
  require(!remove(vector) && !rmdir(dir), "remove control fixture");
  verify_totals("s7", 11, 1668, 23, 23, 1);
  model = prelude = extension = NULL;
  command(example, 0, OUT, "");
  same(OUT, "examples/control.run.json");
  command(edges, 0, OUT, "");
  same(OUT, "test/s7/control.run.json");
  command(unit, 0, OUT, "");
  same(OUT, "test/s7/unit.run.json");
  command(one, 0, OUT, "");
  same(OUT, "test/s7/one.run.json");
  for (pairs = 0; pairs <= 1; pairs++) {
    for (i = 0; i < (pairs ? 64 : 8); i++) {
      if (pairs) snprintf(ids[i], 4, "g%d%d", i / 8, i % 8);
      else snprintf(ids[i], 4, "g%d", i);
      prompts[9+i] = ids[i];
    }
    command(prompts, 0, OUT, "");
    same(OUT, pairs ? "test/s7/pairs.run.json" : "test/s7/single.run.json");
  }
}

#define S8(name, code) CASE("test/s8/" name, "test/s8/" name ".tl", code)

static void gradient_cases(void) {
  const char *analytic[] = {"langc", "run", "test/s8/analytic.tl", "result", NULL};
  const char *finite[] = {"langc", "run", "test/s8/finite.tl", "atPoint", "derivative",
                          "aroundX", "aroundY", NULL};
  const char *tables[] = {"langc", "run", "test/s8/tables.tl", "pull", NULL};
  model = prelude = extension = NULL;
  S8("analytic", "");
  S8("edges", "");
  S8("cancel", "");
  S8("cancel-lookup", "");
  S8("order", "");
  S8("axes", "");
  S8("distinct", "");
  S8("tables", "");
  S8("finite", "");
  S8("domain", "GRAD_TYPE 3:22");
  S8("codomain", "GRAD_FUNCTION 4:35");
  S8("layout", "GRAD_SCALE 5:35");
  S8("slope", "GRAD_TABLE 6:35");
  S8("dependent", "GRAD_TABLE 6:35");
  S8("dynamic", "GRAD_INDEX 7:35");
  S8("opaque", "GRAD_BODY 2:67");
  S8("outer", "GRAD_BODY 3:55");
  S8("wrong-slopes", "NAME_UNKNOWN 1:18");
  S8("seed", "TYPE_MISMATCH 6:31");
  S8("slope-type", "TYPE_MISMATCH 6:48");
  command(analytic, 0, OUT, "");
  same(OUT, "test/s8/analytic.run.json");
  command(finite, 0, OUT, "");
  same(OUT, "test/s8/finite.run.json");
  command(tables, 0, OUT, "");
  same(OUT, "test/s8/tables.run.json");
}

static void training_cases(void) {
  const char *trace[] = {"langc", "--gguf", LLAMA, "--prelude", LIB,
    "--prelude", "prelude/train.tl", "run", "examples/train.tl", "probeLosses",
    "firstProbeGradient", "probeWeights", "targetShift", "representationLosses",
    "firstBGradient", "adapterA", "adapterB", "redContext", "redUpdate", "adaptedRed",
    "adaptedLogits", "probabilities", "predictions", "adaptedProbabilities",
    "adaptedPredictions", NULL};
  model = LLAMA;
  prelude = LIB;
  S8("adapter", "");
  CASE("prelude/train", "prelude/train.tl", "");
  extension = "prelude/train.tl";
  S8("training", "");
  CASE("examples/train", "examples/train.tl", "");
  command(trace, 0, OUT, "");
  same(OUT, "examples/train.run.json");
  model = prelude = extension = NULL;
}

/* Exercise proof files through the actual CLI. All paths below are private
 * to this test. A verified output line is also a standalone run claim. */
static void flip(const char *file, long at) {
  FILE *f = fopen(file, "r+b");
  int old;
  require(f && !fseek(f, at, SEEK_SET) && (old = fgetc(f)) != EOF, "read mutation byte");
  require(!fseek(f, at, SEEK_SET) && fputc(old ^ 1, f) != EOF && !fclose(f),
          "write mutation byte");
}

static void receipt_field(const char *field, char value[65]) {
  char line[2048], *pos;
  FILE *f = fopen(OUT, "rb");
  require(f && fgets(line, sizeof(line), f) && !fclose(f), "read proof receipt");
  pos = strstr(line, field);
  require(pos != NULL, field);
  pos += strlen(field);
  require(strspn(pos, "0123456789abcdef") == 64 && pos[64] == '"', "digest format");
  memcpy(value, pos, 64);
  value[64] = 0;
}

#define READ_ARGS "--gguf", LLAMA, "--prelude", LIB
#define READ_NAMES "hidden", "score", "threshold", "vote"
#define READ_ENTRY "examples/read.tl"
#define TINY_ARGS "--gguf", TEST_BUILD "/tiny.gguf"

/* Change one byte in a small copy, keeping the JSON or GGUF valid. */
static void edited_copy(const char *from, const char *to, const char *word, char initial) {
  unsigned char buf[2048];
  size_t i, n, length = strlen(word);
  FILE *f = fopen(from, "rb");
  require(f != NULL, from);
  n = fread(buf, 1, sizeof(buf), f);
  require(n < sizeof(buf) && !ferror(f) && !fclose(f), "read fixture");
  for (i = 0; i+length <= n; i++) if (!memcmp(buf+i, word, length)) break;
  require(i+length <= n && buf[i] != (unsigned char)initial, "find fixture byte");
  buf[i] = (unsigned char)initial;
  f = fopen(to, "wb");
  require(f && fwrite(buf, 1, n, f) == n && !fclose(f), "write changed fixture");
}

/* Exercise the identical proof cases with both explicit protocol choices. */
static void proof_command(int whir, const char *const *args, int want,
                          const char *out, const char *diagnostic) {
  const char *with_flag[80];
  unsigned i, n = 0, at = verb_index(args);
  const char *verb = args[at] ? args[at] : "langc";
  require(!strcmp(verb, "prove") || !strcmp(verb, "verify"), "proof verb");
  for (i = 0; args[i]; i++) {
    require(n + 2 < sizeof(with_flag)/sizeof(*with_flag), "proof arguments");
    with_flag[n++] = args[i];
    if (whir && i == at) {
      with_flag[n++] = "--whir";
      whir = 0;
    }
  }
  with_flag[n] = NULL;
  command(with_flag, want, out, diagnostic);
}

/* The selected result depends on 128 * 8 * 256 divisions and a final
 * negation. No dead definitions can disappear from this graph to move
 * it below the proof limit. */
static void proof_limits(void) {
  char dir[] = TEST_BUILD "/row-limit-XXXXXX";
  char image[sizeof(dir)+16], proof[sizeof(dir)+16];
  const char *file = "test/s10/above.tl";
  const char *source[] = {"langc", TINY_ARGS, "run", file, "answer", NULL};
  const char *compile[] = {"langc", TINY_ARGS, "compile", file, image, "answer", NULL};
  const char *replay[] = {"langc", TINY_ARGS, "run", "--artifact", image, NULL};
  const char *args[] = {"langc", TINY_ARGS, "prove", file, proof, "answer", NULL};
  const char *shared[] = {"langc", "run", "test/s10/shared.tl",
                          "lanes", "changed", "half", "lanes", NULL};
  const char *doubled[] = {"langc", "prove", "--whir", "--whir", file, proof, "answer", NULL};
  const char *late[] = {"langc", "verify", "--claim", "test/s10/above.run.json",
                        "--whir", file, proof, "answer", NULL};
  const char *flag_out[] = {"langc", "prove", "test/s9/edges.tl", "--whir", "operations", NULL};
  const char *flag_claim[] = {"langc", "verify", "--claim", "--whir", file, proof, "answer", NULL};
  const char *flag_bundle[] = {"langc", TINY_ARGS, "compile", file, "--bundle", "answer", NULL};
  const char *flag_gguf[] = {"langc", "--gguf", "--prelude", "prelude/llama.tl",
                             "check", "test/s10/shared.tl", NULL};
  int format;
  current = "S10 observations and row limit";
  require(mkdtemp(dir) != NULL, "fresh row-limit directory");
  snprintf(image, sizeof(image), "%s/over.gguf", dir);
  snprintf(proof, sizeof(proof), "%s/no-proof", dir);
  command(shared, 0, OUT, "");
  same(OUT, "test/s10/shared.run.json");
  command(source, 0, OUT, "");
  same(OUT, "test/s10/above.run.json");
  command(compile, 0, OUT, "");
  command(replay, 0, OUT, "");
  same(OUT, "test/s10/above.run.json");
  command(doubled, 2, OUT, "usage: langc");
  command(late, 2, OUT, "usage: langc");
  command(flag_out, 2, OUT, "usage: langc");
  command(flag_claim, 2, OUT, "usage: langc");
  command(flag_bundle, 2, OUT, "usage: langc");
  command(flag_gguf, 2, OUT, "usage: langc");
  for (format = 0; format < 2; format++) {
    args[3] = "prove";
    proof_command(format, args, 1, OUT, "PROOF_LIMIT");
    output(OUT, "\"code\":\"PROOF_LIMIT\"");
    args[3] = "verify";
    proof_command(format, args, 1, OUT, "PROOF_LIMIT");
    output(OUT, "\"code\":\"PROOF_LIMIT\"");
  }
  require(!remove(image) && !rmdir(dir), "replay complete and no proof written");
  puts("s10 gate: 262145 reachable rows replay, both proof formats refuse");
}

static void fixture_bindings(int whir, const char *proof, const char *claim, const char *caption) {
  const char *bad_claim[] = {"langc", TINY_ARGS, "verify", "--claim", claim, "test/s9/model.tl",
                            proof, "product", "score", "vote", NULL};
  const char *run_other[] = {"langc", "--gguf", caption, "run", "test/s9/model.tl",
                            "product", "score", "vote", NULL};
  const char *check_other[] = {"langc", "--gguf", caption, "verify", "--claim",
                              "test/s9/model.run.json", "test/s9/model.tl", proof,
                              "product", "score", "vote", NULL};
  edited_copy("test/s9/model.run.json", claim, "864]", '7');
  proof_command(whir, bad_claim, 1, OUT, "PROOF_CLAIM");
  edited_copy(TEST_BUILD "/tiny.gguf", caption, "tiller ", 'T');
  command(run_other, 0, OUT, "");
  same(OUT, "test/s9/model.run.json");
  proof_command(whir, check_other, 1, OUT, "PROOF_STATEMENT");
  require(!remove(caption), "remove adjusted model");
}

static void repeated_names(int whir, const char *proof) {
  const char *args[70] = {"langc", "prove", "test/s9/edges.tl", proof};
  unsigned i;
  for (i = 4; i < 68; i++) args[i] = "operations";
  proof_command(whir, args, 0, OUT, "");
  args[1] = "verify";
  proof_command(whir, args, 0, OUT, "");
  output(OUT, "\"outputs\":64,");
  args[68] = "operations";
  proof_command(whir, args, 1, OUT, "RUN_COUNT");
  args[67] = NULL;
  proof_command(whir, args, 1, OUT, "PROOF_STATEMENT");
  require(!remove(proof), "remove proof of repeated observations");
}

/* Use the proof while it is still owned by the CLI fixture. The client
 * independently builds an HTTP request and checks the entire receipt. */
static void http_proof(const char *subject, int whir, const char *path) {
  int status;
  pid_t child;
  require(!fflush(stdout), "flush before HTTP client");
  child = fork();
  require(child >= 0, "fork HTTP client");
  if (!child) {
    execl(TEST_BUILD "/http-client", "http-client", subject, whir ? "TPW1" : "TPF1",
          path, (char *)NULL);
    _exit(127);
  }
  require(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
          "HTTP proof fixture");
}

static void proof_cases(int whir) {
  char dir[] = TEST_BUILD "/proof-XXXXXX";
  char proof[sizeof(dir)+24], second[sizeof(proof)], claim[sizeof(proof)], image[sizeof(proof)];
  char caption[sizeof(proof)];
  char root[65], manifest[65], statement[65], output_hash[65];
  const char *read[] = {"langc", READ_ARGS, "run", READ_ENTRY, READ_NAMES, NULL};
  const char *compile[] = {"langc", READ_ARGS, "compile", READ_ENTRY, image, READ_NAMES, NULL};
  const char *prove[] = {"langc", READ_ARGS, "prove", READ_ENTRY, proof, READ_NAMES, NULL};
  const char *verify[] = {"langc", READ_ARGS, "verify", "--claim", claim,
                          READ_ENTRY, proof, READ_NAMES, NULL};
  const char *other[] = {"langc", "--gguf", TEST_BUILD "/llama-edit.gguf", "--prelude", LIB,
                         "verify", READ_ENTRY, proof, READ_NAMES, NULL};
  const char *reordered[] = {"langc", READ_ARGS, "verify", READ_ENTRY, proof,
                             "hidden", "threshold", "score", "vote", NULL};
  const char *extra[] = {"langc", READ_ARGS, "--prelude", "test/s1/comments.tl",
                         "verify", READ_ENTRY, proof, READ_NAMES, NULL};
  const char *verify_edges[] = {"langc", "verify", "test/s9/edges.tl", second, "operations", NULL};
  const char *bad_entry[] = {"langc", "prove", "test/s9/edges.tl", second, "F", NULL};
  const char *bad_name[] = {"langc", "verify", "test/s9/edges.tl", second, "nop", NULL};
  const char *bad_law[] = {"langc", "prove", "test/s9/wrong.tl", second, "half", NULL};
  const char *none[] = {"langc", "prove", "test/s9/edges.tl", second, NULL};
  const char *edges[] = {"langc", "prove", "test/s9/edges.tl", second, "operations", NULL};
  const char *slopes[] = {"langc", "prove", "test/s8/tables.tl", second, "pull", NULL};
  const char *check_slopes[] = {"langc", "verify", "--claim", "test/s8/tables.run.json",
                                "test/s8/tables.tl", second, "pull", NULL};
  const char *fixture[] = {"langc", TINY_ARGS, "prove", "test/s9/model.tl", second,
                           "product", "score", "vote", NULL};
  const char *check_fixture[] = {"langc", TINY_ARGS, "verify", "--claim", "test/s9/model.run.json",
                                 "test/s9/model.tl", second, "product", "score", "vote", NULL};
  const char *q8[] = {"langc", TINY_ARGS, "prove", "test/s5/blocks.tl", second, "decoded", NULL};
  const char *check_q8[] = {"langc", TINY_ARGS, "verify", "test/s5/blocks.tl", second, "decoded", NULL};
  FILE *f;
  current = whir ? "S10 proof CLI" : "S9 proof CLI";
  require(mkdtemp(dir) != NULL, "fresh proof directory");
  snprintf(caption, sizeof(caption), "%s/caption.gguf", dir);
  snprintf(proof, sizeof(proof), "%s/reading.tpf", dir);
  snprintf(second, sizeof(second), "%s/other.tpf", dir);
  snprintf(claim, sizeof(claim), "%s/run.json", dir);
  snprintf(image, sizeof(image), "%s/reading.gguf", dir);
  command(read, 0, claim, "");
  command(compile, 0, OUT, "");
  receipt_field("\"program_root\":\"", root);
  receipt_field("\"weights_commitment\":\"", manifest);
  proof_command(whir, prove, 0, OUT, "");
  output(OUT, whir ? "\"schema\":\"tiller-prove-v2\",\"ok\":true" :
                     "\"schema\":\"tiller-prove-v1\",\"ok\":true");
  output(OUT, root);
  output(OUT, manifest);
  output(OUT, whir ? "\"circuit_rows\":8627,\"domain_rows\":16384,\"queries\":96,\"bytes\":189876" :
                     "\"circuit_rows\":8627,\"domain_rows\":16384,\"queries\":96,\"bytes\":706324");
  receipt_field("\"statement\":\"", statement);
  receipt_field("\"output_sha3_256\":\"", output_hash);
  proof_command(whir, verify, 0, OUT, "");
  output(OUT, whir ? "\"schema\":\"tiller-verify-v2\",\"ok\":true" :
                     "\"schema\":\"tiller-verify-v1\",\"ok\":true");
  output(OUT, statement);
  output(OUT, output_hash);
  proof_command(whir, other, 1, OUT, "PROOF_STATEMENT");
  proof_command(whir, reordered, 1, OUT, "PROOF_STATEMENT");
  proof_command(whir, extra, 1, OUT, "PROOF_STATEMENT");
  flip(claim, 4);
  proof_command(whir, verify, 1, OUT, "PROOF_CLAIM");
  flip(claim, 4);
  flip(proof, 37);
  proof_command(whir, verify, 1, OUT, "PROOF_INVALID");
  flip(proof, 37);
  flip(proof, whir ? 189875 : 706323);
  proof_command(whir, verify, 1, OUT, "PROOF_INVALID");
  flip(proof, whir ? 189875 : 706323);
  proof_command(whir, verify, 0, OUT, "");
  proof_command(whir, bad_entry, 1, OUT, "RUN_OUTPUT");
  proof_command(whir, bad_name, 1, OUT, "RUN_NAME");
  output(OUT, "\"observation\":1");
  proof_command(whir, bad_law, 1, OUT, "PATH_BOUNDARY");
  proof_command(whir, none, 1, OUT, "RUN_COUNT");
  proof_command(whir, verify_edges, 2, OUT, "IO 0:0");
  output(OUT, "\"code\":\"IO\"");
  proof_command(whir, edges, 0, OUT, "");
  output(OUT, whir ? "\"circuit_rows\":8,\"domain_rows\":512,\"queries\":96,\"bytes\":189876" :
                     "\"circuit_rows\":8,\"domain_rows\":512,\"queries\":96,\"bytes\":406644");
  proof_command(whir, edges, 2, OUT, "IO 0:0");
  output(OUT, "\"code\":\"IO\"");
  proof_command(whir, verify_edges, 0, OUT, "");
  f = fopen(second, "ab");
  require(f && fputc(0, f) != EOF && !fclose(f), "append to proof");
  proof_command(whir, verify_edges, 1, OUT, "PROOF_INVALID");
  f = fopen(second, "wb");
  require(f && !fseek(f, 4L*1024*1024, SEEK_SET) && fputc(0, f) != EOF && !fclose(f),
          "oversized proof");
  proof_command(whir, verify_edges, 2, OUT, "IO_SIZE");
  require(!remove(second), "remove oversized proof");
  proof_command(whir, fixture, 0, OUT, "");
  proof_command(whir, check_fixture, 0, OUT, "");
  same(OUT, whir ? "test/s10/model.verify.json" : "test/s9/model.verify.json");
  http_proof("model", whir, second);
  proof_command(!whir, check_fixture, 1, OUT, "PROOF_INVALID");
  fixture_bindings(whir, second, claim, caption);
  require(!remove(second), "remove model proof");
  repeated_names(whir, second);
  proof_command(whir, slopes, 0, OUT, "");
  proof_command(whir, check_slopes, 0, OUT, "");
  require(!remove(second), "remove slope proof");
  proof_command(whir, q8, 0, OUT, "");
  proof_command(whir, check_q8, 0, OUT, "");
  require(!remove(second) && !remove(image) && !remove(claim) && !remove(proof) && !rmdir(dir),
          "remove proof fixtures");
  printf("%s CLI: reading, claim, model, source, order, Q8_0, slopes, clipping and proof files ok\n",
         whir ? "s10" : "s9");
}

#define S11(name, code) CASE("test/s11/" name, "test/s11/" name ".tl", code)

static void cubical_cases(void) {
  const char *category[] = {"langc", "--prelude", "test/s3/tw2.tl", "run",
                            "test/s11/category.tl", "swapped", NULL};
  const char *cycle[] = {"langc", "run", "test/s11/cycle.tl", "next", "previous", "peak", NULL};
  prelude = "test/s3/tw2.tl";
  S11("category", "");
  prelude = NULL;
  command(category, 0, OUT, "");
  same(OUT, "test/s11/category.run.json");
  S11("twisted", "");
  S11("open-tw", "");
  S11("tw-apex", "");
  S11("tw-apply", "");
  S11("tw-cover", "");
  S11("tw-spine", "");
  S11("tw-outer", "");
  S11("tw-constant", "");
  S11("tw-kan", "");
  S11("glue", "");
  S11("univalence", "");
  S11("kan", "");
  S11("tensor-eta", "");
  S11("fiber", "");
  S11("derived", "");
  S11("specialize", "");
  S11("compose", "");
  S11("project", "");
  S11("coherence", "");
  S11("local", "");
  CASE("test/s11/group", "test/s11/group.fmt", "");
  S11("cycle", "");
  command(cycle, 0, OUT, "");
  same(OUT, "test/s11/cycle.run.json");
  prelude = "test/s11/cycle.tl";
  S11("links", "");
  prelude = NULL;
  CASE("examples/layout", "examples/layout.tl", "");
  S11("tw-size", "TW_SIZE 1:17");
  S11("tw-sort", "TYPE_MISMATCH 1:24");
  S11("tw-face", "TYPE_MISMATCH 1:79");
  S11("tw-middle", "PATH_BOUNDARY 1:51");
  S11("tw-end", "PATH_BOUNDARY 1:34");
  S11("tw-refl", "PATH_BOUNDARY 1:31");
  S11("tw-bad-family", "PATH_FAMILY 2:92");
  S11("tw-swap", "TW_SWAP 1:47");
  S11("tw-neutral", "PATH_BOUNDARY 1:208");
  S11("tw-peak", "PATH_BOUNDARY 1:155");
  S11("tw-goal", "TW_GOAL 1:20");
  S11("tw-family", "TYPE_FAMILY 1:134");
  S11("tw-result", "TYPE_FAMILY 1:74");
  S11("tw-transport", "TYPE_FAMILY 1:26");
  S11("bad-leg", "PATH_BOUNDARY 1:111");
  S11("tw-interior", "PATH_BOUNDARY 2:122");
  S11("tensor-order", "PATH_BOUNDARY 3:103");
  S11("bad-level", "EQUIV_LEVEL 1:45");
  S11("bad-domain", "KAN_TYPE 1:26");
  S11("bad-witness", "EQUIV_TYPE 1:65");
  S11("bad-map", "TYPE_MISMATCH 1:121");
  S11("bad-inverse", "PATH_BOUNDARY 4:69");
  S11("bad-retract", "PATH_BOUNDARY 5:87");
  S11("bad-triangle", "PATH_BOUNDARY 1:213");
  S11("bad-ua", "PATH_BOUNDARY 1:156");
  S11("bad-target", "GLUE_TARGET 1:123");
  S11("bad-overlap", "GLUE_OVERLAP 1:166");
  S11("bad-base", "GLUE_BASE 1:123");
  S11("bad-empty", "NAME_UNKNOWN 1:131");
  S11("bad-hidden", "GLUE_TARGET 1:115");
  S11("bad-family", "PATH_FAMILY 1:101");
  S11("bad-part", "GLUE_PART 2:243");
  S11("bad-erase", "PATH_BOUNDARY 1:225");
  S11("bad-coherence", "PATH_BOUNDARY 4:166");
  S11("bad-trunc", "PATH_BOUNDARY 2:68");
  S11("bad-prop", "PATH_BOUNDARY 1:153");
  S11("bad-proof", "TYPE_MISMATCH 1:81");
  S11("cover-fuel", "CHECK_FUEL 2:1");
  S11("change", "NAME_UNKNOWN 1:14");
  S11("reject", "NAME_UNKNOWN 1:14");
  CASE("test/s11/bad-syntax", NULL, "PARSE_EXPECT 1:57");
  verify_totals("s11", 25, 317, 174, 83, 41);
}

#define MATRIX "examples/layout.tl"
#define LAYOUT_OUTPUTS "moved", "recovered", "score"

static void layout_execution(void) {
  char dir[] = TEST_BUILD "/layout-XXXXXX";
  char image[sizeof(dir)+16], proof[sizeof(dir)+16], claim[sizeof(dir)+16];
  char root[65], manifest[65];
  const char *run_matrix[] = {"langc", TINY_ARGS, "run", MATRIX, LAYOUT_OUTPUTS, NULL};
  const char *compile[] = {"langc", TINY_ARGS, "compile", MATRIX, image, LAYOUT_OUTPUTS, NULL};
  const char *replay[] = {"langc", TINY_ARGS, "run", "--artifact", image, NULL};
  const char *prove[] = {"langc", TINY_ARGS, "prove", MATRIX, proof, LAYOUT_OUTPUTS, NULL};
  const char *verify[] = {"langc", TINY_ARGS, "verify", "--claim", claim,
                          MATRIX, proof, LAYOUT_OUTPUTS, NULL};
  const char *witness[] = {"langc", "run", MATRIX, "layout", NULL};
  int whir;
  current = "S11 layout";
  require(mkdtemp(dir) != NULL, "fresh layout directory");
  snprintf(image, sizeof(image), "%s/matrix.gguf", dir);
  snprintf(claim, sizeof(claim), "%s/run.json", dir);
  command(witness, 1, OUT, "RUN_OUTPUT");
  command(run_matrix, 0, OUT, "");
  same(OUT, "examples/layout.run.json");
  command(compile, 0, OUT, "");
  receipt_field("\"program_root\":\"", root);
  receipt_field("\"weights_commitment\":\"", manifest);
  command(replay, 0, claim, "");
  same(claim, "examples/layout.run.json");
  for (whir = 0; whir <= 1; whir++) {
    snprintf(proof, sizeof(proof), "%s/matrix.%s", dir, whir ? "tpw" : "tpf");
    proof_command(whir, prove, 0, OUT, "");
    proof_command(whir, verify, 0, OUT, "");
    same(OUT, whir ? "test/s11/layout.tpw.verify.json" : "test/s11/layout.tpf.verify.json");
    output(OUT, root);
    output(OUT, manifest);
    output(OUT, "\"circuit_rows\":7,\"domain_rows\":512");
    output(OUT, whir ? "\"bytes\":189876" : "\"bytes\":406644");
    http_proof("layout", whir, proof);
    require(!remove(proof), "remove layout proof");
  }
  require(!remove(image) && !remove(claim) && !rmdir(dir), "remove layout outputs");
  puts("s11 layout: source, overlay replay, TPF1 and TPW1 agree");
}

/* Each grade uses exactly the sources a reader will load from SKILL.md.
 * The formatter sees just the file, while checking sees its prerequisites. */
static void skill_cases(void) {
  const char *g1[] = {"langc", READ_ARGS, "run", "examples/skill/g1.tl", "direction", NULL};
  const char *g2[] = {"langc", READ_ARGS, "--prelude", "examples/skill/g1.tl",
    "run", "examples/skill/g2.tl", "hidden", "score", "threshold", "vote", NULL};
  const char *g3[] = {CONTROL_RUN, "examples/skill/g3.tl", "shifted", "original", "changed", NULL};
  const char *g4[] = {CONTROL_RUN, "examples/skill/g4.tl", "residual", "remaining", NULL};
  const char *g5[] = {CONTROL_RUN, "examples/skill/g5.tl", "clean", "leakage", NULL};

  model = LLAMA;
  prelude = LIB;
  extension = NULL;
  CASE("examples/skill/g1", "examples/skill/g1.tl", "");
  extension = "examples/skill/g1.tl";
  CASE("examples/skill/g2", "examples/skill/g2.tl", "");
  extension = CONTROL;
  CASE("examples/skill/g3", "examples/skill/g3.tl", "");
  CASE("examples/skill/g4", "examples/skill/g4.tl", "");
  CASE("examples/skill/g5", "examples/skill/g5.tl", "");
  CASE("test/s12/exact-zero", "test/s12/exact-zero.tl", "PATH_BOUNDARY 210:47");
  model = prelude = extension = NULL;
  verify_totals("s12", 5, 883, 6, 6, 1);
  command(g1, 0, OUT, "");
  same(OUT, "examples/skill/g1.run.json");
  command(g2, 0, OUT, "");
  same(OUT, "examples/skill/g2.run.json");
  command(g3, 0, OUT, "");
  same(OUT, "examples/skill/g3.run.json");
  command(g4, 0, OUT, "");
  same(OUT, "examples/skill/g4.run.json");
  command(g5, 0, OUT, "");
  same(OUT, "examples/skill/g5.run.json");
  puts("s12 examples: five ordered traces, canonical files and rounded ablation ok");
}

static void retry_cases(void) {
  const char *trace[] = {"langc", "run", "examples/retry.tl",
                         "initial", "duplicate", "changed", "total", NULL};
  CASE("examples/retry", "examples/retry.tl", "");
  prelude = "examples/retry.tl";
  CASE("test/s13/duplicate", "test/s13/duplicate.tl", "PATH_BOUNDARY 12:125");
  prelude = NULL;
  verify_totals("s13", 1, 11, 1, 1, 1);
  command(trace, 0, OUT, "");
  same(OUT, "examples/retry.run.json");
}

int main(void) {
  CASE("test/s1/laws", "test/s1/laws.tl", "NAME_UNKNOWN 2:16");
  CASE("test/s0/empty", "test/s0/empty.tl", "");
  CASE("test/s0/later", "test/s0/later.fmt", "NAME_UNKNOWN 2:14");
  CASE("test/s1/syntax", "test/s1/syntax.fmt", "NAME_UNKNOWN 2:42");
  CASE("test/s1/comments", "test/s1/comments.fmt", "");
  CASE("test/s1/trivia", "test/s1/trivia.fmt", "NAME_UNKNOWN 3:4");
  CASE("test/s1/lex", NULL, "LEX_CHAR 2:21");
  CASE("test/s1/parse", NULL, "PARSE_EXPECT 2:36");
  CASE("test/s1/short-path", NULL, "PARSE_EXPECT 3:1");
  CASE("test/s1/field", NULL, "PARSE_EXPECT 1:40");
  CASE("test/s1/depth", NULL, "PARSE_DEPTH 10:1");
  kernel();
  totals = (Totals){0};
  finite_cases();
  verify_totals("s3", 25, 338, 59, 0, 74);
  CASE("test/s4/ledger", "test/s4/ledger.tl", "");
  CASE("test/s4/not-path", "test/s4/not-path.tl", "OBLIGATION_TYPE 1:20");
  CASE("test/s4/contract", "test/s4/contract.tl", "");
  CASE("test/s4/proof", "test/s4/proof.tl", "");
  CASE("test/s4/test", "test/s4/test.tl", "");
  CASE("test/s4/roles", "test/s4/roles.tl", "");
  CASE("test/s4/more", "test/s4/more.tl", "NAME_UNKNOWN 1:14");
  CASE("test/s4/same", "test/s4/same.tl", "NAME_UNKNOWN 1:14");
  CASE("test/s4/fail", "test/s4/fail.tl", "NAME_UNKNOWN 1:14");
  CASE("test/s4/type", "test/s4/type.tl", "NAME_UNKNOWN 1:12");
  CASE("test/s4/break", "test/s4/break.tl", "");
  CASE("test/s4/cycle", "test/s4/cycle.tl", "NAME_UNKNOWN 1:14");
  CASE("test/s4/unknown", "test/s4/unknown.tl", "NAME_UNKNOWN 1:14");
  CASE("test/s4/later", "test/s4/later.tl", "NAME_UNKNOWN 1:13");
  CASE("test/s4/reorder", "test/s4/reorder.tl", "NAME_UNKNOWN 1:12");
  CASE("test/s4/rebind", "test/s4/rebind.tl", "NAME_UNKNOWN 1:16");
  CASE("test/s4/changed", "test/s4/changed.tl", "NAME_UNKNOWN 1:15");
  CASE("test/s4/partial", "test/s4/partial.tl", "NAME_UNKNOWN 1:12");
  CASE("test/s4/ill", "test/s4/ill.tl", "NAME_UNKNOWN 1:13");
  CASE("test/s4/material", "test/s4/material.tl", "NAME_UNKNOWN 1:22");
  CASE("test/s4/narrow", "test/s4/narrow.tl", "NAME_UNKNOWN 1:22");
  CASE("test/s4/body", "test/s4/body.tl", "");
  CASE("test/s4/turn", "test/s4/turn.tl", "");
  CASE("test/s4/test-rollback", "test/s4/test-rollback.tl", "");
  CASE("test/s4/proof-rollback", "test/s4/proof-rollback.tl", "");
  CASE("test/s4/reshape", "test/s4/reshape.tl", "");
  CASE("test/s4/invalid-binder", "test/s4/invalid-binder.tl", "NAME_UNKNOWN 1:15");
  CASE("test/s4/shadow", "test/s4/shadow.tl", "NAME_UNKNOWN 2:15");
  CASE("test/s4/order", "test/s4/order.tl", "");
  CASE("test/s4/switch-order", "test/s4/switch-order.tl", "NAME_UNKNOWN 1:25");
  verify_totals("s4", 12, 38, 13, 3, 18);
  boundaries();
  puts("s3 gate: ok");
  require(!fflush(stdout), "gate progress");
  numeric_cases();
  verify_totals("s5", 15, 150, 37, 6, 61);
  puts("s5 gate: numeric, tensor and weight fixtures ok");
  require(!fflush(stdout), "gate progress");
  prelude_cases();
  puts("s6 gate: forward trace, reading, limits and output refusals ok");
  control_cases();
  puts("s7 gate: control, clipping and all 72 greedy prompts ok");
  gradient_cases();
  training_cases();
  verify_totals("s8", 13, 895, 25, 21, 11);
  CASE("test/s9/edges", "test/s9/edges.tl", "");
  CASE("test/s9/wrong", "test/s9/wrong.tl", "PATH_BOUNDARY 3:44");
  model = TEST_BUILD "/tiny.gguf";
  CASE("test/s9/model", "test/s9/model.tl", "");
  verify_totals("s9", 2, 18, 2, 2, 1);
  model = NULL;
  CASE("test/s10/shared", "test/s10/shared.tl", "");
  CASE("test/s10/above", "test/s10/above.tl", "");
  CASE("test/s10/odd", "test/s10/odd.tl", "PATH_BOUNDARY 3:43");
  verify_totals("s10", 2, 150, 2, 2, 1);
  cubical_cases();
  layout_execution();
  skill_cases();
  retry_cases();
  proof_limits();
  proof_cases(0);
  proof_cases(1);
  return 0;
}
