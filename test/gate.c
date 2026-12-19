/* Exercise the real CLI, including its exit status and both output streams. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define LANGC TEST_BUILD "/langc"
#define OUT TEST_BUILD "/out"
#define ERR TEST_BUILD "/err"
#define ONCE TEST_BUILD "/once.tl"
#define SAMPLE TEST_BUILD "/sample.tl"

static const char *current;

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
  char buf[1024];
  size_t n;
  require(f != NULL, path);
  n = fread(buf, 1, sizeof(buf) - 1, f);
  require(!ferror(f), path);
  buf[n] = 0;
  require(*fragment ? strstr(buf, fragment) != NULL : n == 0,
          *fragment ? fragment : "expected empty stream");
  fclose(f);
}

static void run(const char *verb, const char *flag, const char *file, int want,
                const char *out, const char *diagnostic) {
  int status;
  pid_t child = fork();
  require(child >= 0, "fork");
  if (child == 0) {
    /* A read-only descriptor lets us exercise failed writes on POSIX. */
    if (!freopen(out ? out : "/dev/null", out ? "wb" : "rb", stdout) ||
        !freopen(ERR, "wb", stderr)) _exit(126);
    if (flag) execl(LANGC, "langc", verb, flag, file, (char *)NULL);
    else execl(LANGC, "langc", verb, file, (char *)NULL);
    _exit(127);
  }
  require(waitpid(child, &status, 0) == child, "waitpid");
  require(WIFEXITED(status) && WEXITSTATUS(status) == want, verb);
  output(ERR, diagnostic);
}

static void fixture(const char *file, const char *json, const char *formatted,
                    const char *diagnostic) {
  int refused = *diagnostic != 0;
  current = file;
  run("check", "--json", file, refused, OUT, diagnostic);
  same(OUT, json);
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
  finite_cases();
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
  boundaries();
  puts("s3 gate: ok");
  return 0;
}
