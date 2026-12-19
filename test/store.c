/* Drive real CLI processes. Open SQLite independently after each command.
 * All writes are confined to a fresh directory under the test build. */
#define _POSIX_C_SOURCE 200809L
#include "../src/sha3.h"
#include <sqlite3.h>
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

static void unchanged(const char *path, const char *before) {
  char after[DIGEST_SIZE];
  checksum(path, after);
  require(!strcmp(before, after), path);
}

static void invoke(int status, const char *command, const char *a, const char *b) {
  /* A later failure can name the subject after the caller's buffer is gone. */
  static char named[8192];
  char buf[8192];
  const char *args[9];
  int n = 0, result, plain = !strcmp(command, "check") || !strcmp(command, "fmt");
  size_t len;
  pid_t child;
  FILE *f;
  verb = command;
  snprintf(named, sizeof(named), "%s", a);
  subject = named;
  args[n++] = binary;
  if (!plain && strcmp(db, "tiller.db")) {
    args[n++] = "--db";
    args[n++] = db;
  }
  args[n++] = command;
  if (!strncmp(a, "test/", 5)) {
    snprintf(buf, sizeof(buf), "%s/%s", root, a);
    a = buf;
  }
  args[n++] = a;
  if (b) args[n++] = b;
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
  static const char *tables[] = {"defs","names","refs","links","history","obligations","typecache"};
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

static void round_trip(void) {
  const char *original = db;
  char digest[DIGEST_SIZE];
  sqlite3 *conn;
  invoke(0, "export", "view", NULL);
  checksum("view/tiller.tl", digest);
  invoke(2, "export", "view", NULL);
  unchanged("view/tiller.tl", digest);
  invoke(0, "fmt", "--check", "view/tiller.tl");
  invoke(0, "check", "--json", "view/tiller.tl");
  db = "import.db";
  invoke(0, "add", "view/tiller.tl", NULL);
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
  db = original;
  require(!remove("view/tiller.tl") && !remove("copy/tiller.tl") && !remove("import.db"),
          "remove round trip files");
}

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

/* Store and reload every successful finite fixture and kernel example.
 * Each codebase has its own namespace and gets a new SQLite file. */
static void earlier(void) {
  static const char *cases[] = {
    "s2/basic", "s2/diagonal", "s2/pi", "s2/interval", "s2/paths", "s2/transport",
    "s2/comp", "s2/tubes", "s2/binders", "s2/grouping",
    "s3/boolean", "s3/image", "s3/branch", "s3/base",
    "s3/finite", "s3/modular", "s3/saturating", "s3/suffix", "s3/sum", "s3/table",
    "s3/stream", "s3/record", "s3/tw2", "s3/symbolic-index", "s3/query-tree",
    "s3/query-equality", "s3/context-laws", "s3/saturation-law", "s3/extremes",
    "s3/parameter", "s3/bisimulation", "s3/frontier", "s3/table-eta", "s3/deep", "s3/layout"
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
  binding_edits();
  historical_content();
  aliases();
  other_obligations();
  earlier();
  require(!remove("out") && !remove("err") && !remove("view") && !remove("copy"), "cleanup");
  require(!chdir(root) && !remove(dir), "remove test directory");
  puts("s4 store: queries, aliases, one-row rename, rollback, cache and round trips ok");
  return 0;
}
