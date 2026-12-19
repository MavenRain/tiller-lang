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

int main(void) {
  CASE("test/s1/laws", "test/s1/laws.tl", "NOT_YET_TYPED 2:1");
  CASE("test/s0/empty", "test/s0/empty.tl", "");
  CASE("test/s0/later", "test/s0/later.fmt", "NOT_YET_TYPED 2:3");
  CASE("test/s1/syntax", "test/s1/syntax.fmt", "NOT_YET_TYPED 2:1");
  CASE("test/s1/comments", "test/s1/comments.fmt", "");
  CASE("test/s1/trivia", "test/s1/trivia.fmt", "NOT_YET_TYPED 2:3");
  CASE("test/s1/lex", NULL, "LEX_CHAR 2:21");
  CASE("test/s1/parse", NULL, "PARSE_EXPECT 2:36");
  CASE("test/s1/short-path", NULL, "PARSE_EXPECT 3:1");
  CASE("test/s1/field", NULL, "PARSE_EXPECT 1:40");
  CASE("test/s1/depth", NULL, "PARSE_DEPTH 10:1");
  boundaries();
  puts("s1 gate: ok");
  return 0;
}
