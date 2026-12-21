/* Black-box stdio client. Parse replies with the vendored SQLite JSON
 * implementation and run the public CLI separately on the same files. */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __APPLE__
extern char *mkdtemp(char *);
#endif

#define BINARY TEST_BUILD "/langc"
#define VERSION "2026-07-28"
#define VKEY "io.modelcontextprotocol/protocolVersion"
#define CKEY "io.modelcontextprotocol/clientCapabilities"
#define META "\"_meta\":{\"" VKEY "\":\"" VERSION "\",\"" CKEY "\":{}}"
#define START "{\"jsonrpc\":\"2.0\","
#define REQUEST START "\"id\":7,\"method\":"
#define CALL REQUEST "\"tools/call\",\"params\":{" META ",\"name\":"
#define INIT REQUEST "\"initialize\",\"params\":{\"protocolVersion\":\"2025-11-25\"," \
             "\"capabilities\":{},\"clientInfo\":{\"name\":\"gate\",\"version\":\"1\"}}}"
#define MODEL "\"file\":\"model.tl\",\"gguf\":\"tiny.gguf\""
#define NAMES "\"names\":[\"product\",\"score\",\"vote\"]"
#define SOURCE MODEL "," NAMES
#define MODEL_ARGS "--gguf", "tiny.gguf"
#define OUTPUTS "product", "score", "vote"
#define CAP (1024 * 1024)

static char dir[] = TEST_BUILD "/mcp-XXXXXX";
static char response[2 * CAP], actual[CAP], expected[CAP];
static const char *phase = "setup";
static FILE *to_server, *from_server;
static pid_t server;
static sqlite3 *db;

static void insist(int good, const char *what) {
  if (good) return;
  fprintf(stderr, "mcp: %s, %s (%s)\n%.512s\n", phase, what, dir, response);
  exit(1);
}

static size_t read_bytes(const char *path, char *buf) {
  FILE *f = fopen(path, "rb");
  size_t size;
  insist(f != NULL, path);
  size = fread(buf, 1, CAP - 1, f);
  insist(feof(f) && !ferror(f) && !fclose(f), path);
  buf[size] = 0;
  return size;
}

static void copy(const char *src, const char *dst, int trim_lf) {
  size_t n = read_bytes(src, actual);
  FILE *f = fopen(dst, "wb");
  if (trim_lf) {
    insist(n && actual[n-1] == '\n', "expected LF");
    n--;
  }
  insist(f && fwrite(actual, 1, n, f) == n && !fclose(f), dst);
}

static void identical(const char *a, const char *b) {
  size_t n = read_bytes(a, actual);
  insist(n == read_bytes(b, expected) && !memcmp(actual, expected, n), a);
}

static void setup(void) {
  insist(mkdtemp(dir) && !chdir(dir), "new directory");
  copy(TEST_ROOT "/test/s9/model.tl", "model.tl", 0);
  copy(TEST_ROOT "/test/s9/model.run.json", "claim.json", 0);
  copy("claim.json", "short.json", 1);
  copy(TEST_ROOT "/test/s10/above.tl", "above.tl", 0);
  copy(TEST_ROOT "/test/s1/syntax.tl", "syntax.tl", 0);
  copy(TEST_ROOT "/test/s1/parse.tl", "bad.tl", 0);
  copy(TEST_ROOT "/test/s4/ledger.tl", "ledger.tl", 0);
  copy(TEST_ROOT "/test/s4/same.tl", "same.tl", 0);
  copy(TEST_ROOT "/test/s4/fail.tl", "fail.tl", 0);
  copy(TEST_ROOT "/test/s6/store.tl", "store.tl", 0);
  copy(TEST_ROOT "/test/s6/revised.tl", "revised.tl", 0);
  copy(TEST_ROOT "/test/s0/empty.tl", "empty.tl", 0);
  copy(TEST_BUILD "/llama-edit.gguf", "edit.gguf", 0);
  copy(TEST_ROOT "/prelude/llama.tl", "llama.tl", 0);
  copy(TEST_ROOT "/prelude/control.tl", "control.tl", 1);
  copy(TEST_ROOT "/examples/skill/g1.tl", "g1.tl", 0);
  copy(TEST_ROOT "/examples/skill/g3.tl", "g3.tl", 0);
  copy(TEST_ROOT "/examples/skill/g3.run.json", "g3.json", 0);
  copy(TEST_ROOT "/test/s8/adapter.tl", "adapter.tl", 0);
  copy(TEST_BUILD "/tiny.gguf", "tiny.gguf", 0);
  copy(TEST_BUILD "/llama.gguf", "llama.gguf", 0);
  insist(!symlink("ledger.tl", "alias.tl") && !mkfifo("fifo.tl", 0600) &&
         !mkdir("sub", 0700), "path fixtures");
  insist(sqlite3_open(":memory:", &db) == SQLITE_OK, "SQLite JSON");
}

static void cleanup(void) {
  DIR *here = opendir(".");
  struct dirent *e;
  insist(here != NULL, "open fixture directory");
  while ((e = readdir(here)) != NULL)
    if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
      if (unlink(e->d_name)) insist(!rmdir(e->d_name), e->d_name);
  insist(!closedir(here) && !chdir(TEST_ROOT) && !rmdir(dir), "fixture cleanup");
  insist(sqlite3_close(db) == SQLITE_OK, "close SQLite");
}

static void start(const char *database, int restricted) {
  int input[2], output[2];
  insist(!pipe(input) && !pipe(output), "pipes");
  server = fork();
  insist(server >= 0, "server fork");
  if (!server) {
    struct rlimit bounds = {96, 96};
    if (setpgid(0, 0)) _exit(124);
    if (dup2(input[0], 0) < 0 || dup2(output[1], 1) < 0 ||
        !freopen("/dev/null", "w", stderr)) _exit(125);
    close(input[0]); close(input[1]); close(output[0]); close(output[1]);
    if (restricted && setrlimit(RLIMIT_FSIZE, &bounds)) _exit(126);
    if (database) execl(BINARY, "langc", "--db", database, "mcp", (char *)NULL);
    else execl(BINARY, "langc", "mcp", (char *)NULL);
    _exit(127);
  }
  close(input[0]);
  close(output[1]);
  to_server = fdopen(input[1], "w");
  from_server = fdopen(output[0], "r");
  insist(to_server && from_server, "open protocol streams");
}

static void close_input(void) {
  insist(!fclose(to_server), "close stdin");
  to_server = NULL;
}

static void finish(int want) {
  int status;
  if (to_server) close_input();
  insist(fgetc(from_server) == EOF && !ferror(from_server) && !fclose(from_server), "clean EOF");
  insist(waitpid(server, &status, 0) == server && WIFEXITED(status) && WEXITSTATUS(status) == want,
         "clean shutdown");
}

static void cli(int want, const char *const *args) {
  int status;
  pid_t child = fork();
  insist(child >= 0, "CLI fork");
  if (!child) {
    if (!freopen("cli.out", "wb", stdout) || !freopen("cli.err", "wb", stderr)) _exit(126);
    execv(BINARY, (char *const *)args);
    _exit(127);
  }
  insist(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == want,
         "CLI status");
}

#define CLI(code, ...) cli(code, (const char *const[]){"langc", __VA_ARGS__, NULL})

static void assert_json(const char *test) {
  sqlite3_stmt *s = NULL;
  char query[2048];
  int n = snprintf(query, sizeof query, "SELECT %s", test);
  insist(n > 0 && (size_t)n < sizeof query &&
         sqlite3_prepare_v2(db, query, -1, &s, NULL) == SQLITE_OK, query);
  sqlite3_bind_text(s, 1, response, -1, SQLITE_STATIC);
  if (sqlite3_bind_parameter_count(s) == 2) sqlite3_bind_text(s, 2, expected, -1, SQLITE_STATIC);
  insist(sqlite3_step(s) == SQLITE_ROW && sqlite3_column_int(s, 0) == 1, query);
  insist(sqlite3_finalize(s) == SQLITE_OK, "finalize");
}

static void receive(void) {
  insist((!to_server || !fflush(to_server)) && fgets(response, sizeof response, from_server) &&
         strchr(response, '\n'), "complete LF-delimited reply");
  assert_json("json_valid(?1) AND json_extract(?1,'$.jsonrpc')='2.0' AND "
              "(json_type(?1,'$.result') IS NULL) != (json_type(?1,'$.error') IS NULL)");
}

static void exchange(const char *line) {
  insist(fprintf(to_server, "%s\n", line) > 0, "send");
  receive();
}

static void modern(void) {
  assert_json("json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=7 AND "
              "json_extract(?1,'$.result.resultType')='complete' AND "
              "json_extract(?1,'$.result._meta.\"io.modelcontextprotocol/serverInfo\".name')='tiller'");
}

static void problem(int code) {
  char q[200];
  snprintf(q, sizeof q, "json_extract(?1,'$.error.code')=%d AND "
           "json_type(?1,'$.error.message')='text'", code);
  assert_json(q);
}

static void call(const char *tool, const char *fields, int fail) {
  phase = tool;
  fprintf(to_server, CALL "\"%s\",\"arguments\":{%s}}}\n", tool, fields);
  receive();
  modern();
  assert_json("json_extract(?1,'$.result.content[0].type')='text' AND "
              "json_type(?1,'$.result.content[0].text')='text' AND "
              "json_type(?1,'$.result.structuredContent')='object'");
  assert_json(fail ? "json_type(?1,'$.result.isError')='true'" :
                     "json_type(?1,'$.result.isError')='false'");
}

/* Machine replies carry both the exact CLI line and its JSON object. */
static void matches(const char *file) {
  read_bytes(file, expected);
  assert_json("json_extract(?1,'$.result.content[0].text')=?2 AND "
              "json_extract(?1,'$.result.structuredContent')=json(?2)");
}

static void bad_arg(const char *tool, const char *fields) {
  call(tool, fields, 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='MCP_ARGUMENT'");
}

static void plain(const char *file, int status) {
  char q[320];
  read_bytes(file, expected);
  snprintf(q, sizeof q,
           "json_extract(?1,'$.result.content[0].text')=?2 AND "
           "json_type(?1,'$.result.structuredContent.ok')='%s' AND "
           "json_type(?1,'$.result.structuredContent.status')='integer' AND "
           "json_extract(?1,'$.result.structuredContent.status')=%d AND "
           "json_extract(?1,'$.result.structuredContent.text')=?2",
           status ? "false" : "true", status);
  assert_json(q);
}

static void lifecycle(void) {
  static const char *tools[] = {"check", "check_json", "fmt", "name", "hash", "type",
    "refs", "callers", "dependents", "find-by-signature", "history", "affected",
    "compile", "prove", "verify"};
  size_t i;
  phase = "metadata";
  exchange(REQUEST "\"tools/list\"}");
  problem(-32602);
  exchange(REQUEST "\"server/discover\",\"params\":{\"_meta\":{\"" VKEY "\":\"2099-01-01\","
           "\"" CKEY "\":{}}}}");
  problem(-32022);
  assert_json("json_extract(?1,'$.error.data.requested')='2099-01-01' AND "
              "json_extract(?1,'$.error.data.supported[0]')='" VERSION "'");
  exchange(REQUEST "\"tools/list\",\"params\":{\"_meta\":{\"" VKEY "\":\"" VERSION "\"}}}");
  problem(-32602);
  exchange(REQUEST "\"server/discover\",\"params\":{" META "}}");
  modern();
  assert_json("json_extract(?1,'$.result.ttlMs')=0 AND json_extract(?1,'$.result.cacheScope')='private'");
  assert_json("json_extract(?1,'$.result.supportedVersions[0]')='" VERSION "' AND "
              "json_type(?1,'$.result.capabilities.tools')='object'");
  exchange(REQUEST "\"tools/list\",\"params\":{" META "}}");
  modern();
  assert_json("json_extract(?1,'$.result.ttlMs')=0 AND json_extract(?1,'$.result.cacheScope')='private'");
  assert_json("json_array_length(?1,'$.result.tools')=15 AND "
              "json_type(?1,'$.result.nextCursor') IS NULL");
  for (i = 0; i < sizeof tools / sizeof tools[0]; i++) {
    strcpy(expected, tools[i]);
    assert_json("(SELECT count(*) FROM json_each(?1,'$.result.tools') WHERE "
                "json_extract(value,'$.name')=?2 AND length(json_extract(value,'$.description'))>5 "
                "AND json_extract(value,'$.inputSchema.type')='object' "
                "AND json_type(value,'$.inputSchema.properties')='object' "
                "AND json_type(value,'$.inputSchema.required')='array' "
                "AND json_type(value,'$.inputSchema.additionalProperties')='false' "
                "AND json_extract(value,'$.annotations.readOnlyHint')=(?2 NOT IN ('compile','prove')))=1");
  }
  exchange(REQUEST "\"tools/list\",\"params\":{" META ",\"cursor\":\"no-page\"}}");
  problem(-32602);
  exchange(REQUEST "\"unknown\",\"params\":{" META "}}");
  problem(-32601);
  exchange(CALL "\"update\",\"arguments\":{}}}");
  problem(-32602);
  exchange(CALL "\"check\",\"arguments\":[]}}");
  problem(-32602);

  phase = "initialize";
  exchange(REQUEST "\"initialize\",\"params\":{\"protocolVersion\":\"2025-11-25\"}}");
  problem(-32602);
  exchange(REQUEST "\"initialize\",\"params\":{" META "}}");
  problem(-32601);
  exchange(INIT);
  assert_json("json_extract(?1,'$.result.protocolVersion')='2025-11-25' AND "
              "json_extract(?1,'$.result.serverInfo.name')='tiller' AND "
              "json_type(?1,'$.result.capabilities.tools')='object'");
  exchange(REQUEST "\"tools/list\"}");
  problem(-32602);
  fputs(START "\"method\":\"notifications/initialized\"}\n", to_server);
  exchange(START "\"id\":\"a\\\"b\\uD83D\\uDE00\",\"method\":\"tools/list\"}");
  assert_json("json_extract(?1,'$.id')='a\"b'||char(128512) AND "
              "json_array_length(?1,'$.result.tools')=15");
  exchange(REQUEST "\"tools/call\",\"params\":{\"name\":\"check\","
           "\"arguments\":{\"file\":\"ledger.tl\"}}}");
  assert_json("json_type(?1,'$.result.isError')='false' AND "
              "json_extract(?1,'$.result.content[0].text')='ok'||char(10) AND "
              "json_type(?1,'$.result.structuredContent.ok')='true' AND "
              "json_type(?1,'$.result.structuredContent.status')='integer' AND "
              "json_extract(?1,'$.result.structuredContent.status')=0 AND "
              "json_extract(?1,'$.result.structuredContent.text')='ok'||char(10)");
  exchange(INIT);
  problem(-32600);
}

static void limits(void) {
  unsigned i;
  phase = "framing";
  fputs(START "\"id\":\"", to_server);
  for (i = 0; i < 256; i++) fputc('x', to_server);
  exchange("\",\"method\":\"ping\"}");
  assert_json("length(json_extract(?1,'$.id'))=256");
  fputs(START "\"id\":\"", to_server);
  for (i = 0; i < 257; i++) fputc('x', to_server);
  exchange("\",\"method\":\"ping\"}");
  problem(-32600);
  exchange(START "\"id\":\"x\\n\\t\\\"y\",\"method\":\"ping\"}");
  assert_json("json_extract(?1,'$.id')='x'||char(10)||char(9)||'\"y'");
  exchange(REQUEST "\"ping\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/clientInfo\":{}}}}");
  problem(-32602);
  exchange(REQUEST "\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/logLevel\":\"info\"}}}");
  problem(-32602);
  exchange("{");
  problem(-32700);
  exchange("[]");
  problem(-32600);
  exchange(START "\"id\":null,\"method\":\"ping\"}");
  problem(-32600);
  exchange(START "\"id\":1.5,\"method\":\"ping\"}");
  problem(-32600);
  exchange(START "\"id\":1,\"method\":\"p\\uD800\"}");
  problem(-32700);
  exchange(START "\"id\":1,\"method\":\"\xc0\xaf\"}");
  problem(-32700);
  exchange(START "\"id\":1,\"id\":2,\"method\":\"ping\"}");
  problem(-32600);
  exchange(CALL "\"check\",\"arguments\":{\"file\":\"ledger.tl\","
           "\"\\u0066ile\":\"bad.tl\"}}}");
  problem(-32600);
  exchange(REQUEST "\"tools/call\",\"params\":{" META ",\"name\":\"fmt\","
           "\"arguments\":{\"file\":\"ledger.tl\\u0000suffix\"}}}");
  problem(-32600);
  exchange(REQUEST "\"ping\",\"params\":{\"extra\":01}}");
  problem(-32700);
  exchange(REQUEST "\"ping\",\"params\":{\"extra\":5e+}}");
  problem(-32700);
  exchange(REQUEST "\"ping\"} trailing");
  problem(-32700);
  /* Root, version, ID, method, params, extra and 1018 scalar values. */
  for (i = 1018; i <= 1019; i++) {
    unsigned j;
    fputs(REQUEST "\"ping\",\"params\":{\"extra\":[0", to_server);
    for (j = 1; j < i; j++) fputs(",0", to_server);
    exchange("]}}");
    if (i == 1018) assert_json("json_type(?1,'$.result')='object'");
    else problem(-32600);
  }
  /* The leaf of 30 arrays under params.extra is at depth 32. */
  for (i = 30; i <= 31; i++) {
    unsigned j;
    fputs(REQUEST "\"ping\",\"params\":{\"extra\":", to_server);
    for (j = 0; j < i; j++) fputc('[', to_server);
    fputs("true", to_server);
    for (j = 0; j < i; j++) fputc(']', to_server);
    exchange("}}");
    if (i == 30) assert_json("json_type(?1,'$.result')='object'");
    else problem(-32600);
  }
  fputs(REQUEST "\"ping\",\"params\":{\"extra\":[0", to_server);
  for (i = 0; i < 1024; i++) fputs(",0", to_server);
  exchange("]}}");
  problem(-32600);
  for (i = sizeof(REQUEST "\"ping\"}") - 1; i < 65536; i++) fputc(' ', to_server);
  exchange(REQUEST "\"ping\"}");
  assert_json("json_type(?1,'$.result')='object'");
  for (i = 0; i < 40; i++) fputc('[', to_server);
  for (i = 0; i < 40; i++) fputc(']', to_server);
  exchange("");
  problem(-32600);
  for (i = 0; i < 65537; i++) fputc(' ', to_server);
  exchange(REQUEST "\"ping\"}");
  problem(-32600);
  fputs(START "\"method\":\"notifications/unrecognized\"}\n", to_server);
  fputs(START "\"method\":\"tools/call\",\"params\":{\"name\":\"compile\","
        "\"arguments\":{" SOURCE ",\"out\":\"unrequested.gguf\"}}}\n", to_server);
  exchange(START "\"id\":-820,\"method\":\"ping\"}\r");
  assert_json("json_extract(?1,'$.id')=-820 AND json_type(?1,'$.result')='object'");
  insist(access("unrequested.gguf", F_OK) != 0, "notifications have no side effects");
  for (i = 64; i <= 65; i++) {
    char fields[1024] = MODEL ",\"out\":\"many.gguf\",\"names\":[\"score\"";
    unsigned j;
    for (j = 1; j < i; j++) strcat(fields, ",\"score\"");
    strcat(fields, "]");
    if (i == 65) insist(!remove("many.gguf"), "remove 64-output fixture");
    call("compile", fields, i == 65);
    if (i == 64) assert_json("json_extract(?1,'$.result.structuredContent.outputs')=64");
    else {
      assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='MCP_ARGUMENT'");
      insist(access("many.gguf", F_OK) != 0, "65 names refused");
    }
  }
  bad_arg("compile", SOURCE ",\"out\":\"bad.gguf\",\"mode\":\"lora\"");
  bad_arg("compile", SOURCE ",\"out\":\"bad.gguf\",\"target\":\"blk.0.f32\"");
  bad_arg("compile", SOURCE ",\"out\":\"bad.gguf\",\"mode\":\"overlay\",\"target\":\"blk.0.f32\"");
  bad_arg("compile", SOURCE ",\"out\":\"bad.gguf\",\"mode\":\"bundle\",\"target\":\"blk.0.f32\"");
  bad_arg("compile", MODEL ",\"out\":\"bad.gguf\",\"mode\":\"lora\","
          "\"target\":\"blk.0.f32\",\"names\":[\"score\"]");
  bad_arg("compile", SOURCE ",\"out\":\"bad.gguf\",\"mode\":\"lora\",\"target\":\"blk.0.f32\"");
  bad_arg("compile", SOURCE ",\"out\":\"bad.gguf\",\"mode\":\"unknown\"");
  bad_arg("compile", MODEL ",\"out\":\"bad.gguf\",\"mode\":\"lora\","
          "\"target\":\"--bundle\",\"names\":[\"score\",\"vote\"]");
  bad_arg("prove", SOURCE ",\"out\":\"bad.tpw\",\"whir\":\"false\"");
  bad_arg("verify", MODEL ",\"proof\":\"bad.tpw\",\"names\":[]");
  bad_arg("check", "\"file\":\"ledger.tl\",\"preludes\":[\"llama.tl\",\"control.tl\",\"ledger.tl\"]");
  bad_arg("check", "\"file\":\"ledger.tl\",\"typo\":false");
  bad_arg("fmt", "\"file\":\"../ledger.tl\"");
  bad_arg("fmt", "\"file\":\"sub/../ledger.tl\"");
  bad_arg("fmt", "\"file\":\"alias.tl\"");
  bad_arg("fmt", "\"file\":\"fifo.tl\"");
  bad_arg("fmt", "\"file\":\"/dev/stdin\"");
  bad_arg("compile", SOURCE ",\"out\":\"--control\"");
  insist(access("bad.gguf", F_OK) && access("bad.tpw", F_OK), "rejected writes");
}

static void sources(void) {
  CLI(0, "fmt", "syntax.tl");
  call("fmt", "\"file\":\"syntax.tl\"", 0);
  plain("cli.out", 0);
  CLI(1, "fmt", "bad.tl");
  call("fmt", "\"file\":\"bad.tl\"", 1);
  plain("cli.err", 1);
  CLI(1, "check", "syntax.tl");
  call("check", "\"file\":\"syntax.tl\"", 1);
  plain("cli.err", 1);
  CLI(2, "check", "absent.tl");
  call("check", "\"file\":\"absent.tl\"", 1);
  plain("cli.err", 2);
  CLI(2, "fmt", "absent.tl");
  call("fmt", "\"file\":\"absent.tl\"", 1);
  plain("cli.err", 2);
  CLI(2, "check", "--json", "absent.tl");
  call("check_json", "\"file\":\"absent.tl\"", 1);
  matches("cli.out");
  CLI(1, "check", "--json", "model.tl");
  call("check_json", "\"file\":\"model.tl\"", 1);
  matches("cli.out");
  CLI(2, "--gguf", "none.gguf", "check", "--json", "model.tl");
  call("check_json", "\"file\":\"model.tl\",\"gguf\":\"none.gguf\"", 1);
  matches("cli.out");
  CLI(1, "--gguf", "ledger.tl", "check", "--json", "model.tl");
  call("check_json", "\"file\":\"model.tl\",\"gguf\":\"ledger.tl\"", 1);
  matches("cli.out");
  CLI(0, "--gguf", "llama.gguf", "--prelude", "llama.tl", "--prelude", "control.tl",
      "check", "--json", "g3.tl");
  call("check_json", "\"gguf\":\"llama.gguf\",\"file\":\"g3.tl\","
       "\"preludes\":[\"llama.tl\",\"control.tl\"]", 0);
  matches("cli.out");
  CLI(1, "--gguf", "llama.gguf", "--prelude", "control.tl", "--prelude", "llama.tl",
      "check", "--json", "g3.tl");
  call("check_json", "\"gguf\":\"llama.gguf\",\"file\":\"g3.tl\","
       "\"preludes\":[\"control.tl\",\"llama.tl\"]", 1);
  matches("cli.out");
}

static void queries(void) {
  static const char *forms[] = {"name", "refs", "callers", "type", "dependents",
    "find-by-signature", "history", "hash", "refs"};
  const char *hash = "75975d014cb6ca4ae78417b79f17188af5644c47c3bf109a8e59312d36568dad";
  char field[128];
  size_t i;
  for (i = 0; i < sizeof forms / sizeof forms[0]; i++) {
    const char *arg = i > 6 ? hash : (i == 5 ? "Flag -> Flag" : "choice");
    snprintf(field, sizeof field, "\"arg\":\"%s\"", arg);
    CLI(0, "--db", "ledger.db", "query", forms[i], arg);
    call(forms[i], field, 0);
    matches("cli.out");
  }
  CLI(1, "--db", "ledger.db", "query", "hash", "abc");
  call("hash", "\"arg\":\"abc\"", 1);
  matches("cli.out");
  CLI(0, "--db", "ledger.db", "affected", "same.tl");
  call("affected", "\"file\":\"same.tl\"", 0);
  matches("cli.out");
  CLI(1, "--db", "ledger.db", "affected", "fail.tl");
  call("affected", "\"file\":\"fail.tl\"", 1);
  matches("cli.out");
  identical("ledger.db", "prior.db");
}

static void preview(void) {
  CLI(0, "--gguf", "llama.gguf", "--db", "model.db", "add", "llama.tl");
  CLI(0, "--db", "model.db", "add", "store.tl");
  copy("model.db", "frozen.db", 0);
  start("model.db", 0);
  CLI(0, "--gguf", "edit.gguf", "--db", "model.db", "affected", "revised.tl");
  call("affected", "\"file\":\"revised.tl\",\"gguf\":\"edit.gguf\"", 0);
  matches("cli.out");
  assert_json("json_extract(?1,'$.result.structuredContent.dry_run')=1 AND "
              "json_extract(?1,'$.result.structuredContent.counts.affected')=38");
  identical("model.db", "frozen.db");
  CLI(1, "--gguf", "edit.gguf", "--db", "model.db", "affected", "empty.tl");
  call("affected", "\"file\":\"empty.tl\",\"gguf\":\"edit.gguf\"", 1);
  matches("cli.out");
  finish(0);
  identical("model.db", "frozen.db");
}

static void artifacts(void) {
  CLI(0, MODEL_ARGS, "compile", "model.tl", "cli.gguf", OUTPUTS);
  call("compile", SOURCE ",\"out\":\"overlay.gguf\"", 0);
  matches("cli.out");
  identical("overlay.gguf", "cli.gguf");
  CLI(2, MODEL_ARGS, "compile", "model.tl", "cli.gguf", OUTPUTS);
  call("compile", SOURCE ",\"out\":\"overlay.gguf\"", 1);
  matches("cli.out");
  identical("overlay.gguf", "cli.gguf");

  CLI(0, MODEL_ARGS, "compile", "--bundle", "model.tl", "cli-bundle.gguf", OUTPUTS);
  call("compile", SOURCE ",\"out\":\"bundle.gguf\",\"mode\":\"bundle\"", 0);
  matches("cli.out");
  identical("bundle.gguf", "cli-bundle.gguf");
  CLI(0, "run", "--artifact", "bundle.gguf");
  identical("cli.out", "claim.json");

  CLI(0, "--gguf", "llama.gguf", "--prelude", "llama.tl", "compile", "--control",
      "g1.tl", "cli-control.gguf", "direction");
  call("compile", "\"file\":\"g1.tl\",\"gguf\":\"llama.gguf\",\"preludes\":[\"llama.tl\"],"
       "\"out\":\"control.gguf\",\"names\":[\"direction\"],\"mode\":\"control\"", 0);
  matches("cli.out");
  identical("control.gguf", "cli-control.gguf");
  CLI(0, "--gguf", "llama.gguf", "run", "--artifact", "control.gguf");
  identical("cli.out", TEST_ROOT "/examples/skill/g1.run.json");

  CLI(0, "--gguf", "llama.gguf", "--prelude", "llama.tl", "compile", "--lora",
      "output.weight", "adapter.tl", "cli-adapter.gguf", "factorA", "factorB");
  call("compile", "\"file\":\"adapter.tl\",\"gguf\":\"llama.gguf\",\"preludes\":[\"llama.tl\"],"
       "\"out\":\"adapter.gguf\",\"names\":[\"factorA\",\"factorB\"],"
       "\"mode\":\"lora\",\"target\":\"output.weight\"", 0);
  matches("cli.out");
  identical("adapter.gguf", "cli-adapter.gguf");
}

/* Use the actual two-prelude control example as well as the small,
 * no-prelude proof goldens. Each verifier consumes the other issuer's file. */
static void control_proof(void) {
#define GLOBALS "--gguf", "llama.gguf", "--prelude", "llama.tl", "--prelude", "control.tl"
#define OBSERVE "shifted", "original", "changed"
#define GRADE "\"file\":\"g3.tl\",\"gguf\":\"llama.gguf\",\"preludes\":[\"llama.tl\"," \
              "\"control.tl\"],\"names\":[\"shifted\",\"original\",\"changed\"]"
  CLI(0, GLOBALS, "prove", "g3.tl", "cli-g3.tpf", OBSERVE);
  call("prove", GRADE ",\"out\":\"g3.tpf\"", 0);
  matches("cli.out");
  CLI(0, GLOBALS, "verify", "--claim", "g3.json", "g3.tl", "g3.tpf", OBSERVE);
  call("verify", GRADE ",\"claim\":\"g3.json\",\"proof\":\"cli-g3.tpf\"", 0);
  matches("cli.out");
  call("verify", GRADE ",\"claim\":\"short.json\",\"proof\":\"cli-g3.tpf\"", 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='PROOF_CLAIM'");
#undef GLOBALS
#undef OBSERVE
#undef GRADE
}

static void proofs(int whir) {
  const char *proof = whir ? "retry.tpw" : "small.tpf";
  const char *golden = whir ? TEST_ROOT "/test/s10/model.verify.json" :
                              TEST_ROOT "/test/s9/model.verify.json";
  char issue[256], verify[256], incorrect[300];
  char *verb;
  const char *choice = whir ? "true" : "false";
  snprintf(issue, sizeof issue, SOURCE ",\"out\":\"%s\",\"whir\":%s", proof, choice);
  snprintf(verify, sizeof verify, SOURCE ",\"proof\":\"%s\",\"whir\":%s", proof, choice);
  call("prove", issue, 0);
  read_bytes(golden, expected);
  verb = strstr(expected, "verify");
  insist(verb != NULL, "verify receipt");
  memcpy(verb, "prove", 5);
  memmove(verb+5, verb+6, strlen(verb+6)+1);
  assert_json("json_extract(?1,'$.result.content[0].text')=?2 AND "
              "json_extract(?1,'$.result.structuredContent')=json(?2)");
  if (whir)
    CLI(0, MODEL_ARGS, "verify", "--whir", "--claim", "claim.json", "model.tl", proof, OUTPUTS);
  else
    CLI(0, MODEL_ARGS, "verify", "--claim", "claim.json", "model.tl", proof, OUTPUTS);
  identical("cli.out", golden);
  call("verify", verify, 0);
  matches(golden);
  snprintf(incorrect, sizeof incorrect, "%s,\"claim\":\"short.json\"", verify);
  call("verify", incorrect, 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='PROOF_CLAIM'");
  if (!whir) {
    copy(proof, "saved.tpf", 0);
    call("prove", issue, 1);
    assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='IO'");
    identical(proof, "saved.tpf");
  }
  snprintf(incorrect, sizeof incorrect, "%s,\"claim\":\"claim.json\"", verify);
  call("verify", incorrect, 0);
  matches(golden);
  snprintf(incorrect, sizeof incorrect, "\"whir\":%s,\"file\":\"above.tl\","
           "\"names\":[\"answer\"],\"out\":\"over.proof\"", choice);
  call("prove", incorrect, 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='PROOF_LIMIT'");
  insist(access("over.proof", F_OK) != 0, "limit leaves no proof");
  snprintf(incorrect, sizeof incorrect, "\"whir\":%s,\"file\":\"above.tl\","
           "\"names\":[\"answer\"],\"proof\":\"%s\"", choice, proof);
  call("verify", incorrect, 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='PROOF_LIMIT'");
}

/* Two round trips separate reading the request from dispatch. The second
 * response requires the server to have started the first worker. */
static void cancel(void) {
  int i;
  phase = "cancel";
  fputs(START "\"id\":-0,\"method\":\"tools/call\",\"params\":{" META ","
        "\"name\":\"prove\",\"arguments\":{" SOURCE ",\"out\":\"retry.tpw\",\"whir\":true}}}\n",
        to_server);
  exchange(REQUEST "\"tools/list\",\"params\":{" META "}}");
  modern();
  exchange(REQUEST "\"server/discover\",\"params\":{" META "}}");
  modern();
  /* Negative and positive zero denote the same integer. */
  exchange(START "\"id\":0,\"method\":\"ping\"}");
  problem(-32600);
  for (i = 1; i <= 15; i++)
    fprintf(to_server, START "\"id\":\"q%d\",\"method\":\"tools/call\",\"params\":{" META ","
            "\"name\":\"compile\",\"arguments\":{" SOURCE ",\"out\":\"queued.gguf\"}}}\n", i);
  call("check_json", MODEL, 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='MCP_BUSY'");
  for (i = 1; i <= 15; i++)
    fprintf(to_server, START "\"method\":\"notifications/cancelled\","
            "\"params\":{\"requestId\":\"q%d\"}}\n", i);
  fputs(START "\"method\":\"notifications/cancelled\",\"params\":{\"requestId\":0}}\n",
        to_server);
  call("check_json", MODEL, 0);
  matches(TEST_ROOT "/test/s9/model.expected");
  insist(access("retry.tpw", F_OK) && access("queued.gguf", F_OK), "cancel before publication");
}

/* Stop reading replies without closing the pipe. Enough discovery replies
 * to fill a normal pipe must not prevent service termination. */
static void blocked_output(void) {
  struct pollfd fd;
  int i, status;
  pid_t child = 0;
  phase = "termination during a blocked reply with active worker";
  start("ledger.db", 0);
  fputs(START "\"id\":1,\"method\":\"tools/call\",\"params\":{" META ","
        "\"name\":\"prove\",\"arguments\":{" SOURCE ",\"out\":\"term.tpw\",\"whir\":true}}}\n",
        to_server);
  exchange(REQUEST "\"tools/list\",\"params\":{" META "}}");
  modern();
  exchange(REQUEST "\"server/discover\",\"params\":{" META "}}");
  modern();
  for (i = 10; i < 30; i++)
    fprintf(to_server, START "\"id\":%d,\"method\":\"tools/list\",\"params\":{" META "}}\n", i);
  insist(!fflush(to_server), "send pending lists");
  fd.fd = fileno(from_server);
  fd.events = POLLIN;
  insist(poll(&fd, 1, 5000) == 1 && (fd.revents & POLLIN), "list response started");
  poll(NULL, 0, 100);
  insist(!kill(server, SIGTERM), "signal server");
  for (i = 0; i < 200; i++) {
    child = waitpid(server, &status, WNOHANG);
    if (child != 0) break;
    poll(NULL, 0, 10);
  }
  if (!child) {
    kill(-server, SIGKILL);
    waitpid(server, &status, 0);
  }
  close_input();
  insist(!fclose(from_server), "close blocked output");
  insist(child == server && WIFEXITED(status) && WEXITSTATUS(status) == 128 + SIGTERM,
         "SIGTERM must stop a blocked server");
  insist(kill(-server, 0) == -1 && errno == ESRCH, "SIGTERM must reap active worker");
  insist(access("term.tpw", F_OK) != 0, "SIGTERM must prevent proof publication");
}

static void streams(void) {
  phase = "stdio shutdown";
  start("ledger.db", 0);
  finish(0);
  start("ledger.db", 0);
  fputs(CALL "\"compile\",\"arguments\":{" SOURCE ",\"out\":\"partial.gguf\"}}}", to_server);
  finish(2);
  insist(access("partial.gguf", F_OK) != 0, "incomplete frame cannot write");
  start("ledger.db", 0);
  fputs(CALL "\"check_json\",\"arguments\":{" MODEL "}}}\n", to_server);
  close_input();
  receive();
  modern();
  matches(TEST_ROOT "/test/s9/model.expected");
  finish(0);
}

static void default_server(void) {
  phase = "default store and first-request tools/call";
  start(NULL, 0);
  call("check_json", MODEL, 0);
  matches(TEST_ROOT "/test/s9/model.expected");
  CLI(2, "query", "name", "choice");
  call("name", "\"arg\":\"choice\"", 1);
  matches("cli.out");
  finish(0);
  insist(access("tiller.db", F_OK) != 0, "no default store created by read");
}

static void absent_store(void) {
  start("missing.db", 0);
  CLI(2, "--db", "missing.db", "query", "name", "choice");
  call("name", "\"arg\":\"choice\"", 1);
  matches("cli.out");
  finish(0);
  insist(access("missing.db", F_OK) != 0, "no database created by read");
}

static void interrupted(void) {
  DIR *here;
  struct dirent *e;
  start("ledger.db", 1);
  call("compile", SOURCE ",\"out\":\"overlay.gguf\"", 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='IO'");
  call("prove", SOURCE ",\"out\":\"small.tpf\"", 1);
  assert_json("json_extract(?1,'$.result.structuredContent.diagnostics[0].code')='IO'");
  finish(0);
  insist(access("overlay.gguf", F_OK) && access("small.tpf", F_OK), "interrupted write");
  here = opendir(".");
  insist(here != NULL, "check temporary files");
  while ((e = readdir(here)) != NULL)
    insist(strncmp(e->d_name, ".tiller-", 8) && strncmp(e->d_name, "_tiller-", 8),
           "no abandoned file after write error");
  insist(!closedir(here), "close fixture directory");
}

int main(int argc, char **argv) {
  int quick = argc == 2 && !strcmp(argv[1], "--quick");
  alarm(1800);
  setup();
  CLI(0, "--db", "ledger.db", "add", "ledger.tl");
  copy("ledger.db", "prior.db", 0);
  streams();
  blocked_output();
  preview();
  default_server();
  absent_store();
  interrupted();
  start("ledger.db", 0);
  lifecycle();
  limits();
  sources();
  queries();
  artifacts();
  cancel();
  if (!quick) {
    control_proof();
    proofs(0);
    proofs(1);
  }
  finish(0);
  cleanup();
  puts(quick ? "s12 mcp: quick checks passed, full proof round trips skipped" :
       "s12 mcp: stdio, both protocol revisions, 15 tools, bounds, cancellation and CLI parity ok");
  return 0;
}
