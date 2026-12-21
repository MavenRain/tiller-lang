/* Drive real CLI processes. Open SQLite independently after each command.
 * All writes are confined to a fresh directory under the test build. */
#define _POSIX_C_SOURCE 200809L
#include "../src/gguf.h"
#include "../src/sha3.h"
#include <sqlite3.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* The Darwin SDK hides mkdtemp in strict POSIX mode. */
#ifdef __APPLE__
extern char *mkdtemp(char *);
#endif

static const char root[] = TEST_ROOT;
static const char binary[] = TEST_BUILD "/langc";
static char dir[] = TEST_BUILD "/store-XXXXXX";
static char reply[1048576];
static const char *verb, *subject;
static const char *db = "tiller.db";
static const char *external;

static void require(int ok, const char *what) {
  if (ok) return;
  fprintf(stderr, "store: %s %s: %s (see %s/out and err)\n",
          verb ? verb : "", subject ? subject : "", what, dir);
  exit(1);
}

static sqlite3 *open_db(const char *name, int write) {
  sqlite3 *conn = NULL;
  int mode = write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
  require(sqlite3_open_v2(name, &conn, mode, NULL) == SQLITE_OK, name);
  return conn;
}

static sqlite3_stmt *statement(sqlite3 *conn, const char *sql) {
  sqlite3_stmt *q = NULL;
  require(sqlite3_prepare_v2(conn, sql, -1, &q, NULL) == SQLITE_OK, sql);
  if (sqlite3_bind_parameter_count(q))
    require(sqlite3_bind_text(q, 1, reply, -1, SQLITE_TRANSIENT) == SQLITE_OK, sql);
  return q;
}

static void finish(sqlite3 *conn, sqlite3_stmt *q) {
  require(sqlite3_finalize(q) == SQLITE_OK, "finalize");
  require(sqlite3_close(conn) == SQLITE_OK, "close");
}

static void exec_on(sqlite3 *conn, const char *sql) {
  require(sqlite3_exec(conn, sql, NULL, NULL, NULL) == SQLITE_OK, sql);
}

static void change(const char *sql) {
  sqlite3 *conn = open_db(db, 1);
  exec_on(conn, sql);
  require(sqlite3_close(conn) == SQLITE_OK, "close");
}

static void scalar(const char *sql, int expected) {
  sqlite3 *conn = open_db(db, 0);
  sqlite3_stmt *q = statement(conn, sql);
  require(sqlite3_step(q) == SQLITE_ROW, sql);
  require(sqlite3_column_type(q, 0) == SQLITE_INTEGER && sqlite3_column_int(q, 0) == expected, sql);
  require(sqlite3_step(q) == SQLITE_DONE, sql);
  finish(conn, q);
}

static void hash_of(const char *sql, char dst[DIGEST_SIZE]) {
  sqlite3 *conn = open_db(db, 0);
  sqlite3_stmt *q = statement(conn, sql);
  require(sqlite3_step(q) == SQLITE_ROW && sqlite3_column_bytes(q, 0) == 64, sql);
  memcpy(dst, sqlite3_column_text(q, 0), DIGEST_SIZE);
  require(sqlite3_step(q) == SQLITE_DONE, sql);
  finish(conn, q);
}

static void checksum(const char *path, char dst[DIGEST_SIZE]) {
  FILE *f = fopen(path, "rb");
  long n;
  void *bytes;
  require(f && !fseek(f, 0, SEEK_END), path);
  n = ftell(f);
  require(n >= 0, path);
  rewind(f);
  bytes = malloc((size_t)n + 1);
  require(bytes && fread(bytes, 1, (size_t)n, f) == (size_t)n && !fclose(f), path);
  sha3_256(bytes, (size_t)n, dst);
  free(bytes);
}

/* Replace PATH with bytes that no export writes and record their digest. */
static void sentinel(const char *path, char dst[DIGEST_SIZE]) {
  FILE *f = fopen(path, "wb");
  require(f != NULL, path);
  require(fputs("sentinel: not an export\n", f) >= 0, path);
  require(!fclose(f), path);
  checksum(path, dst);
}

static void unchanged(const char *path, const char *before) {
  char after[DIGEST_SIZE];
  checksum(path, after);
  require(!strcmp(before, after), path);
}

static void invoke_with_outputs(int status, const char *command, const char *a, const char *b,
                                const char *first, const char *second, const char *target) {
  /* A later failure can name the subject after the caller's buffer is gone. */
  static char named[8192];
  char buf[8192];
  const char *args[13];
  int n = 0, result, plain = !strcmp(command, "check") || !strcmp(command, "fmt") ||
                            !strcmp(command, "run") || !strcmp(command, "compile");
  size_t len;
  pid_t child;
  FILE *f;
  verb = command;
  snprintf(named, sizeof(named), "%s", a);
  subject = named;
  args[n++] = binary;
  if (external) {
    args[n++] = "--gguf";
    args[n++] = external;
  }
  if (!plain && strcmp(db, "tiller.db")) {
    args[n++] = "--db";
    args[n++] = db;
  }
  args[n++] = command;
  if (target) {
    args[n++] = "--lora";
    args[n++] = target;
  }
  if (!strncmp(a, "test/", 5)) {
    snprintf(buf, sizeof(buf), "%s/%s", root, a);
    a = buf;
  }
  args[n++] = a;
  if (b) args[n++] = b;
  if (first) args[n++] = first;
  if (second) args[n++] = second;
  args[n] = NULL;
  child = fork();
  require(child >= 0, "fork");
  if (!child) {
    if (!freopen("out", "wb", stdout) || !freopen("err", "wb", stderr)) _exit(126);
    execv(binary, (char *const *)args);
    _exit(127);
  }
  require(waitpid(child, &result, 0) == child && WIFEXITED(result), "child failed");
  f = fopen("out", "rb");
  require(f != NULL, "out");
  len = fread(reply, 1, sizeof(reply)-1, f);
  require(feof(f) && !ferror(f) && !fclose(f), "read stdout");
  reply[len] = 0;
  require(WEXITSTATUS(result) == status, "exit status");
  f = fopen("err", "rb");
  require(f && (fgetc(f) == EOF) == (status == 0) && !fclose(f), "stderr");
  if (!strcmp(command, "fmt")) { require(!len, "fmt --check"); return; }
  require(len > 1 && strchr(reply, '\n') == reply + len - 1, "one JSON line");
  scalar("SELECT json_valid(?1)", 1);
  scalar("SELECT json_extract(?1,'$.ok')", status == 0);
}

static void invoke(int status, const char *command, const char *a, const char *b) {
  invoke_with_outputs(status, command, a, b, NULL, NULL, NULL);
}

#define S4(name) "test/s4/" name ".tl"
#define ADD(name) invoke(0, "add", S4(name), NULL)
#define UPDATE(name) invoke(0, "update", S4(name), NULL)
#define QUERY(form, arg) invoke(0, "query", form, arg)
#define CHECK(field, n) scalar("SELECT json_extract(?1,'$." field "')", n)
#define RESULTS(n) scalar("SELECT json_array_length(?1,'$.results')", n)

static void verify_contents(void) {
  sqlite3 *conn = open_db(db, 0);
  sqlite3_stmt *q = statement(conn, "SELECT hash,canon FROM defs");
  char hex[DIGEST_SIZE];
  int rc;
  while ((rc = sqlite3_step(q)) == SQLITE_ROW) {
    require(sqlite3_column_type(q, 1) == SQLITE_BLOB, "binary canonical form");
    sha3_256(sqlite3_column_blob(q, 1), (size_t)sqlite3_column_bytes(q, 1), hex);
    require(!strcmp(hex, (const char *)sqlite3_column_text(q, 0)), "stored digest");
  }
  require(rc == SQLITE_DONE, "read canonical rows");
  finish(conn, q);
  scalar("SELECT count(*) FROM pragma_foreign_key_check", 0);
  scalar("SELECT count(*) FROM defs d LEFT JOIN typecache c ON c.hash=d.hash "
         "WHERE c.verdict IS NULL", 0);
  scalar("SELECT count(*) FROM links l JOIN names a ON l.owner=a.meta "
         "JOIN names b ON l.target=b.meta LEFT JOIN refs r "
         "ON a.hash=r.\"from\" AND b.hash=r.\"to\" WHERE r.\"to\" IS NULL", 0);
  scalar("SELECT count(*) FROM names n WHERE n.hash IS NOT (SELECT hash FROM history h "
         "WHERE n.meta=h.meta ORDER BY revision DESC LIMIT 1)", 0);
}

static void rejected(const char *command, const char *file, int status, const char *code,
                     const char *name) {
  char before[DIGEST_SIZE];
  checksum(db, before);
  invoke(status, command, file, NULL);
  {
    sqlite3 *conn = open_db(db, 0);
    sqlite3_stmt *q = statement(conn, "SELECT json_extract(?1,'$.diagnostics[0].code'),"
                                 "json_extract(?1,'$.diagnostics[0].def.name')");
    require(sqlite3_step(q) == SQLITE_ROW, "diagnostic");
    require(sqlite3_column_type(q, 0) == SQLITE_TEXT &&
            !strcmp((const char *)sqlite3_column_text(q, 0), code), code);
    if (name)
      require(sqlite3_column_type(q, 1) == SQLITE_TEXT &&
              !strcmp((const char *)sqlite3_column_text(q, 1), name), name);
    finish(conn, q);
  }
  scalar("SELECT json_array_length(?1,'$.diagnostics')", 1);
  unchanged(db, before);
}

static void queries(void) {
  char identity[DIGEST_SIZE];
  QUERY("name", "choice");
  RESULTS(1);
  hash_of("SELECT hash FROM names WHERE name='choice'", identity);
  require(strstr(reply, identity) != NULL, "query name");
  QUERY("hash", identity);
  RESULTS(1);
  require(strstr(reply, "\"canon\":\"def : #") && !strstr(reply, "forward"), "resolved body");
  QUERY("refs", "choice");
  RESULTS(3);
  require(strstr(reply, "forward") && strstr(reply, "dark"), "direct refs");
  QUERY("refs", identity);
  RESULTS(3);
  QUERY("callers", "choice");
  RESULTS(4);
  require(!strstr(reply, "\"name\":\"display\""), "no indirect callers");
  QUERY("dependents", "choice");
  RESULTS(7);
  require(strstr(reply, "\"name\":\"display\"") && strstr(reply, "\"name\":\"stable\""),
          "transitive dependents");
  QUERY("type", "forward");
  require(strstr(reply, "\"type\":\"Flag -> Flag\"") != NULL, "signature");
  hash_of("SELECT type_hash FROM defs JOIN names USING(hash) WHERE name='forward'", identity);
  QUERY("find-by-signature", "(Flag) -> Flag");
  RESULTS(1);
  require(strstr(reply, "forward") != NULL, "signature lookup");
  QUERY("find-by-signature", identity);
  RESULTS(1);
  QUERY("history", "choice");
  RESULTS(1);
  invoke(1, "query", "hash", "abc");
  require(strstr(reply, "HASH_UNKNOWN") != NULL, "incomplete digest");
  invoke(2, "query", "unrecognized", "choice");
  require(strstr(reply, "USAGE") != NULL, "unknown query");
}

static void same_type(void) {
  char before[DIGEST_SIZE], old[DIGEST_SIZE], actual[DIGEST_SIZE], proposed[DIGEST_SIZE];
  checksum(db, before);
  hash_of("SELECT hash FROM names WHERE name='choice'", old);
  invoke(0, "affected", S4("same"), NULL);
  CHECK("dry_run", 1);
  CHECK("counts.affected", 8);
  CHECK("counts.rechecked", 6);
  CHECK("counts.relinked", 2);
  CHECK("counts.cache_hits", 9);
  CHECK("counts.restored", 5);
  CHECK("counts.tests", 1);
  CHECK("counts.laws", 1);
  CHECK("counts.proofs", 1);
  CHECK("counts.contracts", 1);
  require(!strstr(reply, "unrelated"), "unrelated proof not affected");
  hash_of("SELECT json_extract(?1,'$.definitions[0].hash')", proposed);
  unchanged(db, before);
  /* query affected takes a path relative to the child. */
  {
    char path[8192];
    snprintf(path, sizeof(path), "%s/" S4("same"), root);
    QUERY("affected", path);
    CHECK("dry_run", 1);
    unchanged(db, before);
  }
  /* Without read's verdict its caller cannot use the transport rule.
   * A dry run must leave this deliberately cold cache untouched. */
  change("DELETE FROM typecache WHERE hash=(SELECT hash FROM names WHERE name='read')");
  checksum(db, before);
  invoke(0, "affected", S4("same"), NULL);
  CHECK("counts.cache_hits", 8);
  CHECK("counts.rechecked", 8);
  CHECK("counts.relinked", 0);
  unchanged(db, before);
  change("INSERT INTO typecache SELECT hash,'parametric' FROM names WHERE name='read'");
  UPDATE("same");
  CHECK("dry_run", 0);
  CHECK("counts.affected", 8);
  CHECK("counts.rechecked", 6);
  CHECK("counts.cache_hits", 9);
  hash_of("SELECT hash FROM names WHERE name='choice'", actual);
  require(strcmp(actual, old) && !strcmp(actual, proposed), "predicted identity");
  scalar("SELECT count(*) FROM history", 26);
  scalar("SELECT count(DISTINCT hash) FROM obligations WHERE last>18", 4);
  scalar("SELECT count(DISTINCT d.type_hash) FROM history h JOIN defs d USING(hash) "
         "JOIN names n ON n.meta=h.meta WHERE n.name='choice'", 1);
  scalar("SELECT count(*) FROM names n JOIN history h ON h.meta=n.meta "
         "WHERE n.name='unrelated'", 1);
  QUERY("history", "choice");
  RESULTS(2);
  require(strstr(reply, old) && strstr(reply, actual), "version history");
  QUERY("hash", old);
  RESULTS(1);
  require(strstr(reply, "\"name\":null") != NULL, "unnamed old identity");
  QUERY("refs", old);
  RESULTS(3);
  QUERY("refs", "choice");
  RESULTS(2);
  QUERY("callers", "forward");
  RESULTS(1);
  scalar("SELECT count(*) FROM defs WHERE hash NOT IN (SELECT hash FROM names)", 8);
  verify_contents();
  checksum(db, before);
  UPDATE("same");
  CHECK("counts.affected", 0);
  unchanged(db, before);
  UPDATE("shadow");
  CHECK("counts.affected", 0);
  unchanged(db, before);
}

static void failures(void) {
  char saved[DIGEST_SIZE];
  hash_of("SELECT hash FROM names WHERE name='choice'", saved);
  rejected("affected", S4("fail"), 1, "PATH_BOUNDARY", "neutral");
  rejected("update", S4("fail"), 1, "PATH_BOUNDARY", "neutral");
  scalar("SELECT length(json_extract(?1,'$.diagnostics[0].def.hash'))", 64);
  QUERY("name", "choice");
  require(strstr(reply, saved) != NULL, "rollback after contract");
  rejected("update", S4("cycle"), 1, "CHECK_CYCLE", "choice");
  rejected("update", S4("unknown"), 1, "NAME_UNKNOWN", "choice");
  CHECK("diagnostics[0].line", 1);
  CHECK("diagnostics[0].col", 22);
  rejected("update", S4("invalid-binder"), 1, "NAME_RESERVED", "forward");
  CHECK("diagnostics[0].col", 36);
  rejected("add", S4("later"), 1, "TYPE_MISMATCH", "fault");
  CHECK("diagnostics[0].line", 2);
  scalar("SELECT count(*) FROM names WHERE name='ready'", 0);
  rejected("add", S4("ill"), 1, "TYPE_MISMATCH", "wrong");
  rejected("add", S4("ledger"), 1, "NAME_DUPLICATE", "Switch");
  rejected("add", S4("partial"), 1, "PATH_BOUNDARY", "lawOfNext");
  rejected("update", S4("break"), 1, "TYPE_MISMATCH", "relay");
  rejected("update", "test/s1/parse.tl", 1, "PARSE_EXPECT", "bad");
  rejected("update", "test/s0/missing.tl", 2, "IO", NULL);
  /* Abort after successful writes to multiple tables. Check the original
   * database bytes and reopen after SQLite unwinds the whole transaction. */
  change("CREATE TRIGGER stop_insert BEFORE INSERT ON history WHEN NEW.meta="
         "(SELECT meta FROM names WHERE name='relay') BEGIN SELECT RAISE(ABORT,'stop'); END");
  rejected("update", S4("type"), 2, "STORE_IO", "relay");
  scalar("SELECT count(*) FROM history", 26);
  change("DROP TRIGGER stop_insert");
  verify_contents();
}

static void changed_type(void) {
  UPDATE("type");
  CHECK("counts.affected", 2);
  CHECK("counts.rechecked", 2);
  CHECK("counts.relinked", 0);
  CHECK("counts.cache_hits", 4);
  scalar("SELECT count(DISTINCT d.type_hash) FROM history h JOIN defs d USING(hash) "
         "JOIN names n ON n.meta=h.meta WHERE n.name='side'", 2);
  rejected("update", S4("break"), 1, "TYPE_MISMATCH", "relay");
  UPDATE("reshape");
  CHECK("counts.rechecked", 2);
  QUERY("type", "relay");
  require(strstr(reply, "\"type\":\"I\"") != NULL, "changed type");
  ADD("material");
  rejected("update", S4("narrow"), 1, "TYPE_MISMATCH", "component");
  verify_contents();
}

static void audit_changes(void) {
  static const char *tables[] = {"defs","names","refs","links","history","obligations","typecache","model"};
  static const char *ops[] = {"INSERT","DELETE","UPDATE"};
  size_t i, j;
  sqlite3 *conn = open_db(db, 1);
  exec_on(conn, "CREATE TABLE audit(t TEXT,op TEXT)");
  for (i = 0; i < sizeof(tables)/sizeof(*tables); i++) {
    for (j = 0; j < 3; j++) {
      char sql[512];
      snprintf(sql, sizeof(sql), "CREATE TRIGGER log_%zu_%zu AFTER %s ON %s "
               "BEGIN INSERT INTO audit VALUES('%s','%s'); END",
               i, j, ops[j], tables[i], tables[i], ops[j]);
      exec_on(conn, sql);
    }
  }
  require(sqlite3_close(conn) == SQLITE_OK, "close audit");
}

static void round_trip_model(const char *model) {
  const char *original = db;
  char digest[DIGEST_SIZE];
  sqlite3 *conn;
  invoke(0, "export", "view", NULL);
  checksum("view/tiller.tl", digest);
  invoke(2, "export", "view", NULL);
  unchanged("view/tiller.tl", digest);
  invoke(0, "fmt", "--check", "view/tiller.tl");
  if (model) {
    char expected[DIGEST_SIZE];
    checksum(model, expected);
    unchanged("view/model.gguf", expected);
    external = "view/model.gguf";
  }
  invoke(0, "check", "--json", "view/tiller.tl");
  db = "import.db";
  invoke(0, "add", "view/tiller.tl", NULL);
  external = NULL;
  verify_contents();
  db = original;
  conn = open_db(db, 0);
  exec_on(conn, "ATTACH 'import.db' AS other");
  {
    sqlite3_stmt *q = statement(conn, "SELECT (SELECT count(*) FROM "
      "(SELECT name,hash FROM main.names EXCEPT SELECT name,hash FROM other.names))"
      "+(SELECT count(*) FROM (SELECT name,hash FROM other.names EXCEPT SELECT name,hash FROM main.names))");
    require(sqlite3_step(q) == SQLITE_ROW && !sqlite3_column_int(q, 0), "round trip identities");
    finish(conn, q);
  }
  db = "import.db";
  invoke(0, "export", "copy", NULL);
  unchanged("copy/tiller.tl", digest);
  if (model) {
    checksum(model, digest);
    unchanged("copy/model.gguf", digest);
    require(!remove("view/model.gguf") && !remove("copy/model.gguf"), "remove exported models");
  }
  db = original;
  require(!remove("view/tiller.tl") && !remove("copy/tiller.tl") && !remove("import.db"),
          "remove round trip files");
}

static void round_trip(void) { round_trip_model(NULL); }

/* Lock acquisition and commit can fail separately. In both cases the
 * proposed edit must disappear when a new process reopens the store. */
static void contention(void) {
  char before[DIGEST_SIZE];
  sqlite3 *lock;
  checksum(db, before);
  lock = open_db(db, 1);
  exec_on(lock, "BEGIN IMMEDIATE");
  invoke(2, "update", S4("same"), NULL);
  require(strstr(reply, "STORE_BUSY") != NULL, "competing writer");
  invoke(0, "affected", S4("same"), NULL);
  CHECK("counts.affected", 8);
  exec_on(lock, "ROLLBACK");
  exec_on(lock, "BEGIN; SELECT count(*) FROM names");
  invoke(2, "update", S4("same"), NULL);
  require(strstr(reply, "STORE_BUSY") != NULL, "commit blocked by reader");
  exec_on(lock, "ROLLBACK");
  require(sqlite3_close(lock) == SQLITE_OK, "release read lock");
  unchanged(db, before);
  scalar("SELECT count(*) FROM history", 18);
  verify_contents();
}

static void binding_edits(void) {
  static const char hex_name[] =
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  char saved[DIGEST_SIZE], same[DIGEST_SIZE];
  db = "bindings.db";
  ADD("ledger");
  rejected("update", S4("changed"), 1, "PATH_BOUNDARY", "neutral");
  UPDATE("reorder");
  CHECK("counts.affected", 2);
  QUERY("callers", "display");
  require(strstr(reply, "\"name\":\"side\"") != NULL, "added dependency");
  UPDATE("same");
  CHECK("counts.affected", 10);
  rejected("update", S4("changed"), 1, "PATH_BOUNDARY", "visible");
  invoke(0, "rename", "Flag", hex_name);
  QUERY("find-by-signature", hex_name);
  RESULTS(7);
  verify_contents();
  require(!remove(db), db);

  /* Switching to an equal-content alias changes a link but keeps the
   * canonical identity. A later change follows the selected binding. */
  ADD("ledger");
  ADD("more");
  hash_of("SELECT hash FROM names WHERE name='separate'", saved);
  UPDATE("rebind");
  CHECK("counts.affected", 1);
  hash_of("SELECT hash FROM names WHERE name='separate'", same);
  require(!strcmp(saved, same), "equal-content rebind");
  QUERY("callers", "aliasChoice");
  RESULTS(0);
  UPDATE("same");
  CHECK("counts.affected", 11);
  hash_of("SELECT hash FROM names WHERE name='separate'", same);
  require(strcmp(saved, same) != 0, "rebound dependency changed");
  verify_contents();
  require(!remove(db), db);
}

/* An old definition is no longer in the live graph. Its stored bytes
 * still have to agree with the identity returned by a hash query. */
static void historical_content(void) {
  char old[DIGEST_SIZE], before[DIGEST_SIZE];
  db = "historical.db";
  ADD("ledger");
  hash_of("SELECT hash FROM names WHERE name='choice'", old);
  UPDATE("same");
  change("UPDATE defs SET canon=CAST('damaged' AS BLOB) WHERE hash=("
         "SELECT h.hash FROM history h JOIN names n ON n.meta=h.meta "
         "WHERE n.name='choice' ORDER BY revision LIMIT 1)");
  checksum(db, before);
  invoke(2, "query", "hash", old);
  require(strstr(reply, "STORE_FORMAT") && strstr(reply, old), "damaged historical content");
  unchanged(db, before);
  require(!remove(db), db);
}

static void aliases(void) {
  char before[DIGEST_SIZE], after[DIGEST_SIZE], id[DIGEST_SIZE];
  db = "aliases.db";
  ADD("ledger");
  ADD("more");
  /* Shadowed binders, labels, and identical bodies must not introduce
   * false references or collapse the bindings of real occurrences. */
  scalar("SELECT count(*) FROM names", 27);
  scalar("SELECT count(DISTINCT hash) FROM names WHERE name IN ('under','copy','forward')", 1);
  scalar("SELECT count(DISTINCT hash) FROM names WHERE name IN ('aliasChoice','choice')", 1);
  QUERY("callers", "choice");
  RESULTS(5);
  QUERY("callers", "aliasChoice");
  RESULTS(1);
  require(strstr(reply, "separate") != NULL, "alias caller");
  QUERY("refs", "named");
  RESULTS(1);
  QUERY("refs", "under");
  RESULTS(1);
  hash_of("SELECT hash FROM names WHERE name='separate'", before);
  UPDATE("same");
  CHECK("counts.affected", 10);
  hash_of("SELECT hash FROM names WHERE name='separate'", after);
  require(!strcmp(before, after), "unrelated alias unchanged");
  QUERY("refs", "separate");
  require(strstr(reply, "aliasChoice") != NULL, "specific occurrence target");
  UPDATE("rebind");
  QUERY("callers", "aliasChoice");
  RESULTS(0);
  audit_changes();
  hash_of("SELECT hash FROM names WHERE name='choice'", id);
  invoke(0, "rename", "choice", "renamed");
  CHECK("rows", 1);
  scalar("SELECT count(*) FROM audit", 1);
  scalar("SELECT count(*) FROM audit WHERE t='names' AND op='UPDATE'", 1);
  QUERY("name", "renamed");
  require(strstr(reply, id) != NULL, "identity after rename");
  QUERY("refs", "globalUse");
  require(strstr(reply, "renamed") != NULL, "renamed binding visible");
  QUERY("history", "renamed");
  RESULTS(2);
  QUERY("callers", "Flag");
  scalar("SELECT json_array_length(?1,'$.results') >= 12", 1);
  invoke(0, "rename", "Flag", "_b0_0");
  scalar("SELECT count(*) FROM audit", 2);
  invoke(0, "rename", "unrelated", "leaf");
  scalar("SELECT count(*) FROM audit", 3);
  invoke(1, "rename", "renamed", "Type");
  invoke(1, "rename", "renamed", "leaf");
  invoke(1, "rename", "renamed", "def");
  invoke(1, "rename", "renamed", "invalid name");
  invoke(1, "rename", "missing", "fresh");
  scalar("SELECT count(*) FROM audit", 3);
  verify_contents();
  round_trip();
  require(!remove(db), db);
}

static void other_obligations(void) {
  static const struct { const char *file, *failed; } examples[] = {
    {S4("test-rollback"), "exact"}, {S4("proof-rollback"), "covers"}, {S4("body"), "lawBody"}
  };
  size_t i;
  db = "obligation.db";
  for (i = 0; i < sizeof(examples)/sizeof(*examples); i++) {
    invoke(0, "add", examples[i].file, NULL);
    rejected("update", S4("turn"), 1, "PATH_BOUNDARY", examples[i].failed);
    scalar("SELECT count(*) FROM history", i == 2 ? 3 : 2);
    verify_contents();
    require(!remove(db), db);
  }
  ADD("order");
  UPDATE("switch-order");
  CHECK("counts.affected", 2);
  round_trip();
  require(!remove(db), db);
}

#define S5(name) "test/s5/" name ".tl"
#define TINY TEST_BUILD "/tiny.gguf"
#define CHANGED TEST_BUILD "/changed.gguf"

/* Reopen under a new process for every step. Hash changes must reach
 * both a direct weight in a type and callers that mention no model. */
static void model_store(void) {
  char before[DIGEST_SIZE], digest[DIGEST_SIZE], proposed[DIGEST_SIZE];
  char old[DIGEST_SIZE], pin[DIGEST_SIZE], actual[DIGEST_SIZE];
  db = "weights.db";
  external = TINY;
  invoke(0, "add", S5("model"), NULL);
  CHECK("counts.affected", 12);
  CHECK("counts.tests", 1);
  checksum(TINY, digest);
  hash_of("SELECT hash FROM model", actual);
  require(!strcmp(digest, actual), "saved GGUF digest");
  external = NULL;
  invoke(0, "add", S5("reopen"), NULL);
  CHECK("counts.proofs", 1);
  invoke(0, "add", S5("source-type"), NULL);
  hash_of("SELECT d.type_hash FROM defs d JOIN names n USING(hash) WHERE n.name='pin'", pin);
  hash_of("SELECT hash FROM names WHERE name='raw'", old);
  QUERY("hash", old);
  require(strstr(reply, digest) != NULL, "model in canonical identity");
  QUERY("find-by-signature", "Path Slot (weights \"blk.0.f32\") (weights \"blk.0.f32\")");
  RESULTS(1);
  QUERY("type", "pin");
  require(strstr(reply, pin) && !strstr(reply, digest), "rendered type omits internal pin");
  QUERY("callers", "raw");
  RESULTS(4);
  QUERY("dependents", "raw");
  RESULTS(8);
  rejected("update", S5("wrong-store-shape"), 1, "WEIGHT_SHAPE", "raw");
  rejected("affected", S5("wrong-store-encoding"), 1, "WEIGHT_ENCODING", "raw");
  rejected("add", S5("bad-name"), 1, "WEIGHT_NAME", "bad");
  invoke(0, "affected", S5("weight-changed"), NULL);
  CHECK("counts.affected", 9);
  external = TEST_BUILD "/unknown.gguf";
  rejected("update", "test/s0/empty.tl", 1, "UNSUPPORTED_GGML_TYPE", NULL);
  external = CHANGED;
  rejected("add", S5("direct"), 1, "MODEL_CHANGED", NULL);
  rejected("affected", "test/s0/empty.tl", 1, "PATH_BOUNDARY", "fixed");
  rejected("update", "test/s0/empty.tl", 1, "PATH_BOUNDARY", "fixed");
  checksum(db, before);
  invoke(0, "affected", S5("update"), NULL);
  CHECK("dry_run", 1);
  CHECK("counts.affected", 11);
  CHECK("counts.rechecked", 9);
  CHECK("counts.relinked", 2);
  CHECK("counts.tests", 1);
  CHECK("counts.proofs", 3);
  CHECK("counts.contracts", 1);
  CHECK("counts.laws", 1);
  hash_of("SELECT json_extract(?1,'$.definitions[0].hash')", proposed);
  unchanged(db, before);
  change("CREATE TRIGGER inject BEFORE INSERT ON history BEGIN SELECT RAISE(ABORT,'halt'); END");
  rejected("update", S5("update"), 2, "STORE_IO", "raw");
  change("DROP TRIGGER inject");
  hash_of("SELECT hash FROM model", actual);
  require(!strcmp(actual, digest), "late failure rolls back model bytes");
  invoke(0, "update", S5("update"), NULL);
  CHECK("counts.affected", 11);
  hash_of("SELECT hash FROM names WHERE name='raw'", actual);
  require(strcmp(old, actual) && !strcmp(proposed, actual), "predicted model identity");
  hash_of("SELECT d.type_hash FROM defs d JOIN names n USING(hash) WHERE n.name='pin'", actual);
  require(strcmp(pin, actual) != 0, "type identity changes with embedded weight");
  checksum(CHANGED, digest);
  hash_of("SELECT hash FROM model", actual);
  require(!strcmp(digest, actual), "successful model change");
  invoke(0, "update", "test/s0/empty.tl", NULL);
  CHECK("counts.affected", 0);
  external = NULL;
  QUERY("history", "raw");
  RESULTS(2);
  QUERY("hash", old);
  RESULTS(1);
  QUERY("history", "unrelated");
  RESULTS(1);
  audit_changes();
  invoke(0, "rename", "raw", "weights");
  scalar("SELECT count(*) FROM audit", 1);
  QUERY("refs", "decoded");
  require(strstr(reply, "\"weights\"") != NULL, "renamed weight binding");
  verify_contents();
  round_trip_model(CHANGED);

  /* A collision on either half must preserve the existing file and
   * leave no companion from the failed export. The surviving half holds
   * a sentinel, so a rewrite with the same export bytes is detected. */
  char mark[DIGEST_SIZE];
  invoke(0, "export", "view", NULL);
  require(!remove("view/tiller.tl"), "keep only the model");
  sentinel("view/model.gguf", mark);
  rejected("export", "view", 2, "IO", NULL);
  unchanged("view/model.gguf", mark);
  require(!fopen("view/tiller.tl", "rb") && errno == ENOENT, "no orphan source");
  require(!remove("view/model.gguf"), "clear model");
  invoke(0, "export", "view", NULL);
  checksum("view/tiller.tl", before);
  require(!remove("view/model.gguf"), "keep only the source");
  sentinel("view/tiller.tl", mark);
  rejected("export", "view", 2, "IO", NULL);
  unchanged("view/tiller.tl", mark);
  require(!fopen("view/model.gguf", "rb") && errno == ENOENT, "no orphan model");
  require(!remove("view/tiller.tl"), "clear source");

  change("UPDATE model SET bytes=CAST(bytes AS TEXT)");
  scalar("SELECT typeof(bytes)='text' FROM model", 1);
  rejected("update", "test/s0/empty.tl", 2, "STORE_FORMAT", NULL);
  change("UPDATE model SET bytes=CAST(bytes AS BLOB)");
  invoke(0, "update", "test/s0/empty.tl", NULL);
  CHECK("counts.affected", 0);
  change("UPDATE model SET bytes=zeroblob(length(bytes))");
  rejected("update", "test/s0/empty.tl", 2, "STORE_FORMAT", NULL);
  require(!remove(db), db);
}

/* A model-only replacement updates omitted pins. Removing the final pin
 * drops the current bytes, while history keeps the old content identity. */
static void model_lifetime(void) {
  char before[DIGEST_SIZE], old[DIGEST_SIZE], proposed[DIGEST_SIZE], actual[DIGEST_SIZE];
  db = "lifetime.db";
  external = TINY;
  invoke(0, "add", S5("need-model"), NULL);
  hash_of("SELECT hash FROM names WHERE name='bad'", old);
  checksum(db, before);
  external = CHANGED;
  QUERY("affected", TEST_ROOT "/test/s0/empty.tl");
  CHECK("dry_run", 1);
  CHECK("counts.affected", 1);
  CHECK("counts.rechecked", 1);
  CHECK("counts.relinked", 0);
  hash_of("SELECT json_extract(?1,'$.definitions[0].hash')", proposed);
  unchanged(db, before);
  invoke(0, "update", "test/s0/empty.tl", NULL);
  CHECK("counts.affected", 1);
  hash_of("SELECT hash FROM names WHERE name='bad'", actual);
  require(strcmp(old, actual) && !strcmp(actual, proposed), "model-only identity");
  external = NULL;
  round_trip_model(CHANGED);
  invoke(0, "rename", "bad", "Input");
  invoke(0, "update", S5("wrong-store-encoding"), NULL);
  CHECK("counts.affected", 1);
  scalar("SELECT count(*) FROM model", 0);
  QUERY("history", "Input");
  RESULTS(3);
  QUERY("hash", old);
  RESULTS(1);
  rejected("add", S5("need-model"), 1, "MODEL_REQUIRED", "bad");
  round_trip();
  require(!remove(db), db);
}

#define LLAMA TEST_BUILD "/llama.gguf"
#define EDIT TEST_BUILD "/llama-edit.gguf"
#define PRELUDE TEST_ROOT "/prelude/llama.tl"

/* Only output.weight changes. The file pin also reaches the eleven
 * omitted bindings whose payload bytes are identical, including all
 * ancestors of the forward pass and the weight in sameHead's type. */
static void inference_store(void) {
  char before[DIGEST_SIZE], old[DIGEST_SIZE], actual[DIGEST_SIZE];
  char proposed[DIGEST_SIZE], old_type[DIGEST_SIZE], digest[DIGEST_SIZE];
  /* Freeze the complete bytes, including metadata and padding. */
  unchanged(TINY, "cbea3f61c4a8986b0f5d67a27f163294d5b3ea68e24d812007473ebbe1a57a68");
  unchanged(LLAMA, "b2bdf4519b640b00b0db21b1394a0aa2c45593029250abf9f1b06b5b5ad34e92");
  unchanged(EDIT, "3fa49eb083fa8a154778df53a33540973ddbb8305af64c27e9fc8e3181034407");
  db = "inference.db";
  external = LLAMA;
  invoke(0, "add", PRELUDE, NULL);
  CHECK("counts.affected", 144);
  external = NULL;
  invoke(0, "add", "test/s6/store.tl", NULL);
  CHECK("counts.tests", 1);
  CHECK("counts.proofs", 2);
  hash_of("SELECT hash FROM names WHERE name='displayHead'", old);
  hash_of("SELECT type_hash FROM defs JOIN names USING(hash) WHERE name='sameHead'", old_type);
  checksum(LLAMA, digest);
  hash_of("SELECT hash FROM model", actual);
  require(!strcmp(actual, digest), "initial model digest");
  external = EDIT;
  rejected("affected", "test/s0/empty.tl", 1, "PATH_BOUNDARY", "headMatches");
  rejected("update", "test/s0/empty.tl", 1, "PATH_BOUNDARY", "headMatches");
  checksum(db, before);
  invoke(0, "affected", "test/s6/revised.tl", NULL);
  CHECK("dry_run", 1);
  CHECK("counts.affected", 38);
  CHECK("counts.rechecked", 37);
  CHECK("counts.relinked", 1);
  CHECK("counts.cache_hits", 109);
  CHECK("counts.tests", 1);
  CHECK("counts.proofs", 2);
  scalar("SELECT count(*) FROM json_each(?1,'$.definitions') WHERE "
         "value->>'name' IN ('embeddingWeights','attentionGain','queryWeights','keyWeights',"
         "'valueWeights','mixWeights','ffnGain','gateWeights','upWeights','downWeights',"
         "'outputGain','headWeights') AND value->>'action'='check'", 12);
  scalar("SELECT (json_extract(?1,'$.counts.cache_hits') > 0) AND "
         "(json_extract(?1,'$.counts.relinked') > 0)", 1);
  hash_of("SELECT value->>'hash' FROM json_each(?1,'$.definitions') "
          "WHERE value->>'name'='displayHead'", proposed);
  require(strcmp(proposed, old) != 0, "inference caller changes");
  unchanged(db, before);
  invoke(0, "update", "test/s6/revised.tl", NULL);
  CHECK("dry_run", 0);
  CHECK("counts.tests", 1);
  CHECK("counts.proofs", 2);
  hash_of("SELECT hash FROM names WHERE name='displayHead'", actual);
  require(!strcmp(actual, proposed), "preview predicts relinked caller");
  hash_of("SELECT type_hash FROM defs JOIN names USING(hash) WHERE name='sameHead'", actual);
  require(strcmp(actual, old_type) != 0, "head in type changes with model");
  checksum(EDIT, digest);
  scalar("SELECT count(*) FROM model", 1);
  hash_of("SELECT hash FROM model", actual);
  require(!strcmp(actual, digest), "new snapshot is current");
  external = NULL;
  QUERY("history", "embeddingWeights");
  RESULTS(2);
  QUERY("history", "onOutput");
  RESULTS(2);
  QUERY("history", "invRoot");
  RESULTS(1);
  QUERY("hash", old);
  RESULTS(1);
  invoke(0, "affected", "test/s6/revised.tl", NULL);
  CHECK("counts.affected", 0);
  audit_changes();
  invoke(0, "rename", "headWeights", "outputMatrix");
  scalar("SELECT count(*) FROM audit", 1);
  verify_contents();
  round_trip_model(EDIT);
  require(!remove(db), db);

  /* Exercise all of the reading laws again after import. */
  db = "reading.db";
  external = LLAMA;
  invoke(0, "add", PRELUDE, NULL);
  external = NULL;
  invoke(0, "add", "test/s6/forward.tl", NULL);
  CHECK("counts.tests", 4);
  invoke(0, "add", "test/s6/limits.tl", NULL);
  CHECK("counts.tests", 5);
  invoke(0, "add", "test/s6/range.tl", NULL);
  CHECK("counts.tests", 3);
  verify_contents();
  round_trip_model(LLAMA);
  require(!remove(db), db);
}

static void compile_export(const char *first, const char *second, const char *target) {
  char trace[DIGEST_SIZE], before[DIGEST_SIZE], hash[DIGEST_SIZE];
  const Metadata *ir;
  Model m = {0};
  checksum(db, before);
  invoke(0, "export", "entry", NULL);
  external = "entry/model.gguf";
  invoke_with_outputs(0, "run", "entry/tiller.tl", NULL, first, second, NULL);
  checksum("out", trace);
  invoke_with_outputs(0, "compile", "entry/tiller.tl", "entry.gguf", first, second, target);
  CHECK("outputs", 2);
  require(gguf_load(&m, "entry.gguf") == MODEL_OK, "read exported entry");
  ir = gguf_field(&m, "tiller.program.ir");
  require(ir && ir->tag == 9 && ir->length > 12+8+2*68 &&
          !memcmp(ir->value+12, target ? "TLA1" : "TIR1", 4), "entry graph");
  hash_of(target ? "SELECT hash FROM names WHERE name='learnedA'" :
                   "SELECT hash FROM names WHERE name='steered'", hash);
  require(!memcmp(ir->value+24, hash, 64), "first root agrees with store");
  hash_of(target ? "SELECT hash FROM names WHERE name='adapterB'" :
                   "SELECT hash FROM names WHERE name='generated'", hash);
  require(!memcmp(ir->value+24+68, hash, 64), "second root agrees with store");
  gguf_free(&m);
  invoke(0, "run", "--artifact", "entry.gguf");
  unchanged("out", trace);
  external = NULL;
  unchanged(db, before);
  require(!remove("entry.gguf") && !remove("entry/model.gguf") &&
          !remove("entry/tiller.tl") && !remove("entry"), "remove entry files");
}

static void control_store(void) {
  char before[DIGEST_SIZE], old[DIGEST_SIZE], proposed[DIGEST_SIZE], actual[DIGEST_SIZE];
  db = "control.db";
  external = LLAMA;
  invoke(0, "add", PRELUDE, NULL);
  external = NULL;
  invoke(0, "add", TEST_ROOT "/prelude/control.tl", NULL);
  CHECK("counts.affected", 41);
  invoke(0, "add", "test/s7/zero.tl", NULL);
  CHECK("counts.tests", 2);
  invoke(0, "add", TEST_ROOT "/examples/control.tl", NULL);
  CHECK("counts.tests", 4);
  invoke(0, "add", "test/s6/store.tl", NULL);
  hash_of("SELECT hash FROM names WHERE name='direction'", old);
  external = EDIT;
  rejected("update", "test/s0/empty.tl", 1, "PATH_BOUNDARY", "headMatches");
  checksum(db, before);
  invoke(0, "affected", "test/s6/revised.tl", NULL);
  CHECK("dry_run", 1);
  CHECK("counts.tests", 7);
  CHECK("counts.proofs", 2);
  scalar("SELECT count(*) FROM json_each(?1,'$.definitions') WHERE "
         "value->>'name' IN ('generated','steered','unchangedPair','unchangedSingle','sameHead')", 5);
  hash_of("SELECT value->>'hash' FROM json_each(?1,'$.definitions') "
          "WHERE value->>'name'='direction'", proposed);
  require(strcmp(old, proposed) != 0, "pin reaches contrast passes");
  unchanged(db, before);
  invoke(0, "update", "test/s6/revised.tl", NULL);
  CHECK("counts.tests", 7);
  CHECK("counts.proofs", 2);
  external = NULL;
  scalar("SELECT count(*) FROM model", 1);
  hash_of("SELECT hash FROM names WHERE name='direction'", actual);
  require(!strcmp(actual, proposed), "preview predicts control identity");
  QUERY("history", "generated");
  RESULTS(2);
  QUERY("history", "greedy");
  RESULTS(1);
  audit_changes();
  invoke(0, "rename", "direction", "contrastDirection");
  scalar("SELECT count(*) FROM audit", 1);
  verify_contents();
  compile_export("steered", "generated", NULL);
  round_trip_model(EDIT);
  require(!remove(db), db);
}

/* A same-layout slope edit changes the gradient but leaves every
 * forward table value alone. A model edit reaches both training graphs
 * even though the edited output head is downstream from the losses. */
static void training_store(void) {
  char before[DIGEST_SIZE], old[DIGEST_SIZE], proposed[DIGEST_SIZE], actual[DIGEST_SIZE];
  db = "train.db";
  external = LLAMA;
  invoke(0, "add", PRELUDE, NULL);
  external = NULL;
  invoke(0, "add", TEST_ROOT "/prelude/train.tl", NULL);
  CHECK("counts.affected", 38);
  invoke(0, "add", "test/s8/training.tl", NULL);
  CHECK("counts.tests", 2);
  CHECK("counts.proofs", 1);
  rejected("affected", "test/s8/wrong-slopes.tl", 1, "PATH_BOUNDARY", "firstProbe");
  rejected("update", "test/s8/wrong-slopes.tl", 1, "PATH_BOUNDARY", "firstProbe");
  QUERY("history", "lossSlopes");
  RESULTS(1);
  invoke(0, "add", TEST_ROOT "/examples/train.tl", NULL);
  CHECK("counts.tests", 2);
  invoke(0, "add", "test/s6/store.tl", NULL);
  scalar("SELECT count(*) FROM names JOIN typecache USING(hash) WHERE name IN "
         "('probeDerivative','representationDerivative') AND verdict<>'parametric'", 2);
  hash_of("SELECT hash FROM names WHERE name='adapterA'", old);
  external = EDIT;
  rejected("affected", "test/s0/empty.tl", 1, "PATH_BOUNDARY", "headMatches");
  rejected("update", "test/s0/empty.tl", 1, "PATH_BOUNDARY", "headMatches");
  checksum(db, before);
  invoke(0, "affected", "test/s6/revised.tl", NULL);
  CHECK("dry_run", 1);
  CHECK("counts.tests", 5);
  CHECK("counts.proofs", 2);
  scalar("SELECT count(*) FROM json_each(?1,'$.definitions') WHERE value->>'name' IN "
         "('embeddingWeights','mixWeights','headWeights','sameHead','probeDerivative',"
         "'representationDerivative','adaptedLogits','adapterA','adapterB','classifier',"
         "'adapted','initialUpdate','firstProbe')", 13);
  hash_of("SELECT value->>'hash' FROM json_each(?1,'$.definitions') "
          "WHERE value->>'name'='adapterA'", proposed);
  require(strcmp(old, proposed) != 0, "pin reaches learned factors");
  unchanged(db, before);
  invoke(0, "update", "test/s6/revised.tl", NULL);
  CHECK("counts.tests", 5);
  CHECK("counts.proofs", 2);
  external = NULL;
  scalar("SELECT count(*) FROM model", 1);
  hash_of("SELECT hash FROM names WHERE name='adapterA'", actual);
  require(!strcmp(actual, proposed), "adapter preview predicts new identity");
  QUERY("history", "probeDerivative");
  RESULTS(2);
  QUERY("history", "representationDerivative");
  RESULTS(2);
  QUERY("history", "lossSlopes");
  RESULTS(1);
  audit_changes();
  invoke(0, "rename", "adapterA", "learnedA");
  scalar("SELECT count(*) FROM audit", 1);
  verify_contents();
  compile_export("learnedA", "adapterB", "blk.0.attn_output.weight");
  round_trip_model(EDIT);
  require(!remove(db), db);
}

static void legacy_store(void) {
  db = "legacy.db";
  ADD("ledger");
  change("DROP TABLE model; PRAGMA user_version=1");
  invoke(0, "update", "test/s0/empty.tl", NULL);
  CHECK("counts.affected", 0);
  invoke(0, "rename", "choice", "legacyChoice");
  invoke(0, "rename", "legacyChoice", "choice");
  scalar("PRAGMA user_version", 1);
  QUERY("name", "choice");
  RESULTS(1);
  invoke(0, "affected", S4("same"), NULL);
  CHECK("counts.affected", 8);
  scalar("PRAGMA user_version", 1);
  rejected("update", S4("fail"), 1, "PATH_BOUNDARY", "neutral");
  scalar("PRAGMA user_version", 1);
  UPDATE("same");
  CHECK("counts.cache_hits", 9);
  scalar("PRAGMA user_version", 2);
  scalar("SELECT count(*) FROM model", 0);
  verify_contents();
  require(!remove(db), db);
}

/* Exercise chart dependencies across two files in the same store. */
static void cubical_store(void) {
  char before[DIGEST_SIZE], proposed[DIGEST_SIZE], old[DIGEST_SIZE], actual[DIGEST_SIZE];
  char trace[DIGEST_SIZE];
  Model m = {0};
  const Metadata *ir;
  db = "cubical.db";
  invoke(0, "add", "test/s11/cycle.tl", NULL);
  invoke(0, "add", "test/s11/links.tl", NULL);
  verify_contents();
  QUERY("callers", "local");
  RESULTS(1);
  require(strstr(reply, "\"payload\"") != NULL, "dependency in local element");
  QUERY("callers", "sourceEnd");
  RESULTS(3);
  QUERY("callers", "copied");
  RESULTS(3);
  QUERY("callers", "cycle");
  RESULTS(2);
  hash_of("SELECT hash FROM names WHERE name='observed'", old);
  checksum(db, before);
  invoke(0, "affected", "test/s11/change.tl", NULL);
  CHECK("dry_run", 1);
  CHECK("counts.affected", 14);
  CHECK("counts.cache_hits", 14);
  CHECK("counts.rechecked", 13);
  CHECK("counts.relinked", 1);
  CHECK("counts.tests", 2);
  CHECK("counts.proofs", 1);
  scalar("SELECT count(*) FROM json_each(?1,'$.definitions') WHERE "
         "value->>'name'='copied' AND value->>'action'='relink'", 1);
  hash_of("SELECT value->>'hash' FROM json_each(?1,'$.definitions') "
          "WHERE value->>'name'='observed'", proposed);
  require(strcmp(proposed, old) != 0, "partial chart change propagates");
  unchanged(db, before);
  rejected("affected", "test/s11/reject.tl", 1, "PATH_BOUNDARY", "cycle");
  rejected("update", "test/s11/reject.tl", 1, "PATH_BOUNDARY", "cycle");
  change("CREATE TRIGGER stop_chart BEFORE INSERT ON history WHEN NEW.meta="
         "(SELECT meta FROM names WHERE name='payload') BEGIN SELECT RAISE(ABORT,'stop'); END");
  rejected("update", "test/s11/change.tl", 2, "STORE_IO", "payload");
  scalar("SELECT count(*) FROM history", 22);
  change("DROP TRIGGER stop_chart");
  change("CREATE TABLE saved AS SELECT * FROM typecache WHERE "
         "hash=(SELECT hash FROM names WHERE name='copied')");
  change("DELETE FROM typecache WHERE hash IN (SELECT hash FROM saved)");
  checksum(db, before);
  invoke(0, "affected", "test/s11/change.tl", NULL);
  CHECK("counts.rechecked", 14);
  CHECK("counts.relinked", 0);
  unchanged(db, before);
  invoke(0, "update", "test/s11/change.tl", NULL);
  CHECK("counts.affected", 14);
  CHECK("counts.tests", 2);
  CHECK("counts.proofs", 1);
  hash_of("SELECT hash FROM names WHERE name='observed'", actual);
  require(!strcmp(proposed, actual), "cold update matches warm preview");
  /* The old version is historical now, so checking the new one did not
   * refill its missing cache entry. Restore the exact original verdict. */
  change("INSERT INTO typecache SELECT * FROM saved");
  change("DROP TABLE saved");
  QUERY("history", "observed");
  RESULTS(2);
  require(strstr(reply, old) && strstr(reply, proposed), "partial chart history");
  audit_changes();
  invoke(0, "rename", "cycle", "ua");
  scalar("SELECT count(*) FROM audit", 1);
  scalar("SELECT count(*) FROM audit WHERE t='names' AND op='UPDATE'", 1);
  QUERY("callers", "ua");
  RESULTS(2);
  verify_contents();
  round_trip();
  checksum(db, before);
  invoke(0, "export", "entry", NULL);
  external = TINY;
  invoke(0, "run", "entry/tiller.tl", "observed");
  checksum("out", trace);
  invoke_with_outputs(0, "compile", "entry/tiller.tl", "entry.gguf", "observed", NULL, NULL);
  require(gguf_load(&m, "entry.gguf") == MODEL_OK, "read chart entry");
  ir = gguf_field(&m, "tiller.program.ir");
  require(ir && ir->tag == 9 && ir->length > 12+8+68 &&
          !memcmp(ir->value+12, "TIR1", 4) && !memcmp(ir->value+24, actual, 64),
          "chart root agrees with store");
  gguf_free(&m);
  invoke(0, "run", "--artifact", "entry.gguf");
  external = NULL;
  unchanged("out", trace);
  unchanged(db, before);
  require(!remove("entry.gguf") && !remove("entry/tiller.tl") && !remove("entry") &&
          !remove(db), "remove chart store and entry");
}

/* Store and reload finite fixtures and kernel examples.
 * Each codebase has its own namespace and gets a new SQLite file. */
static void earlier(void) {
  static const char *cases[] = {
    "s2/basic", "s2/diagonal", "s2/pi", "s2/interval", "s2/paths", "s2/transport",
    "s2/comp", "s2/tubes", "s2/binders", "s2/grouping",
    "s3/boolean", "s3/image", "s3/branch", "s3/base",
    "s3/finite", "s3/modular", "s3/saturating", "s3/suffix", "s3/sum", "s3/table",
    "s3/stream", "s3/record", "s3/tw2", "s3/symbolic-index", "s3/query-tree",
    "s3/query-equality", "s3/context-laws", "s3/saturation-law", "s3/extremes",
    "s3/parameter", "s3/bisimulation", "s3/frontier", "s3/table-eta", "s3/deep", "s3/layout",
    "s5/arithmetic", "s5/rounding", "s5/compare", "s5/table", "s5/shape", "s5/open",
    "s5/compact-eta", "s5/max-shape", "s5/wrong-store-shape", "s5/wrong-store-encoding",
    "s11/twisted", "s11/tw-kan", "s11/glue", "s11/univalence", "s11/kan", "s11/tensor-eta",
    "s11/fiber", "s11/derived", "s11/project", "s11/local", "s11/group", "s11/open-tw",
    "s11/specialize", "s11/compose", "s11/tw-apex", "s11/tw-apply", "s11/tw-cover",
    "s11/tw-spine", "s11/tw-outer", "s11/tw-constant", "s11/coherence"
  };
  size_t i;
  db = "example.db";
  for (i = 0; i < sizeof(cases)/sizeof(*cases); i++) {
    char path[128];
    snprintf(path, sizeof(path), "test/%s.tl", cases[i]);
    invoke(0, "add", path, NULL);
    verify_contents();
    round_trip();
    require(!remove(db), db);
  }
  {
    static const char *bound[] = {S5("floats"), S5("blocks"), S5("direct"), S5("source-type")};
    for (i = 0; i < sizeof(bound)/sizeof(*bound); i++) {
      external = TINY;
      invoke(0, "add", bound[i], NULL);
      external = NULL;
      verify_contents();
      round_trip_model(TINY);
      require(!remove(db), db);
    }
  }
}

int main(void) {
  require(mkdtemp(dir) && !chdir(dir), "fresh test directory");
  ADD("ledger");
  CHECK("counts.affected", 18);
  CHECK("counts.rechecked", 18);
  CHECK("counts.cache_hits", 0);
  scalar("SELECT count(*) FROM names", 18);
  scalar("SELECT count(DISTINCT hash) FROM obligations", 5);
  scalar("SELECT count(DISTINCT kind) FROM obligations", 4);
  scalar("SELECT count(*) FROM defs WHERE CAST(canon AS TEXT)='monoid := { 0 1 , 1 0 }'", 1);
  verify_contents();
  queries();
  contention();
  same_type();
  failures();
  changed_type();
  round_trip();
  require(!remove(db), db);
  model_store();
  model_lifetime();
  binding_edits();
  historical_content();
  aliases();
  other_obligations();
  earlier();
  legacy_store();
  inference_store();
  control_store();
  training_store();
  cubical_store();
  require(!remove("out") && !remove("err") && !remove("view") && !remove("copy"), "cleanup");
  require(!chdir(root) && !remove(dir), "remove test directory");
  puts("s4 store: queries, aliases, one-row rename, rollback, cache and round trips ok");
  puts("s5 store: model pin, reopen, rebind, rollback, round trips and S4 upgrade ok");
  puts("s6 store: forward pass, model and type changes, rollback and reading export ok");
  puts("s7 store: control, generation, joint edit, one-row rename and export ok");
  puts("s8 store: slopes, rollback, joint edit, gradient history and adapter export ok");
  puts("s11 store: chart dependencies, preview, rollback, rename, export and replay ok");
  return 0;
}
