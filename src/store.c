#include "store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STORE_LIMIT (192u * 1024u * 1024u)
#define TILLER_ID 1414287924 /* 0x544c5234 */
#define VERSION 2

struct Memory {
  Memory *next;
  void *allocation;
};

void fail_store(Store *s, int status, const char *code, const char *message, const char *hint) {
  s->status = status;
  s->error.code = code;
  s->error.message = message;
  s->error.hint = hint;
  longjmp(s->stop, 1);
}

void store_fault(Store *s) {
  int code = sqlite3_errcode(s->db);
  if (code == SQLITE_BUSY || code == SQLITE_LOCKED)
    fail_store(s, 2, "STORE_BUSY", "another transaction holds the store", "retry later");
  fail_store(s, 2, "STORE_IO", "SQLite could not complete the operation",
             "check the database, permissions and available space");
}

void invalid_store(Store *s) {
  fail_store(s, 2, "STORE_FORMAT", "inconsistent or unsupported Tiller database",
             "use a matching compiler or restore a verified copy");
}

static void too_large(Store *s) {
  fail_store(s, 2, "STORE_LIMIT", "store working set exceeds the memory limit",
             "split the codebase into smaller stores");
}

void *reserve(Store *s, size_t n, size_t size) {
  Memory *m;
  if (!n) n = 1;
  if (sizeof(*m) > STORE_LIMIT - s->bytes ||
      size > (STORE_LIMIT - s->bytes - sizeof(*m)) / n) too_large(s);
  m = malloc(sizeof(*m));
  if (!m || !(m->allocation = calloc(n, size))) {
    free(m);
    fail_store(s, 2, "OOM", "cannot allocate store memory", "free memory and retry");
  }
  s->bytes += sizeof(*m) + n * size;
  m->next = s->memory;
  s->memory = m;
  return m->allocation;
}

char *copy_bytes(Store *s, const char *src, size_t n) {
  char *p = reserve(s, n + 1, 1);
  memcpy(p, src, n);
  return p;
}

void append_bytes(Store *s, Buffer *b, const char *src, size_t n) {
  if (n >= STORE_LIMIT - b->size) too_large(s);
  if (b->size + n >= b->capacity) {
    char *next;
    size_t capacity = b->capacity ? b->capacity : 64;
    while (b->size + n >= capacity) capacity *= 2;
    next = reserve(s, capacity, 1);
    if (b->size) memcpy(next, b->data, b->size);
    b->data = next;
    b->capacity = capacity;
  }
  memcpy(b->data + b->size, src, n);
  b->size += n;
  b->data[b->size] = 0;
}

void append_str(Store *s, Buffer *b, const char *src) {
  append_bytes(s, b, src, strlen(src));
}

void out(Store *s, const char *text) {
  append_str(s, &s->output, text);
}

void decimal(Store *s, size_t n) {
  char digits[32];
  snprintf(digits, sizeof(digits), "%zu", n);
  out(s, digits);
}

/* Success output consists of identifiers, digests, canonical ASCII
 * tokens and fixed strings. Reject invalid stored bytes before printing. */
void string_json(Store *s, const char *value) {
  const unsigned char *p = (const unsigned char *)value, *from = p;
  if (!p) { out(s, "null"); return; }
  out(s, "\"");
  for (; *p; ++p) {
    if (*p < ' ' || *p > '~') invalid_store(s);
    if (*p == '"' || *p == '\\') {
      append_bytes(s, &s->output, (const char *)from, (size_t)(p - from));
      out(s, "\\");
      from = p;
    }
  }
  append_bytes(s, &s->output, (const char *)from, (size_t)(p - from));
  out(s, "\"");
}

static void exec_sql(Store *s, const char *sql) {
  if (sqlite3_exec(s->db, sql, NULL, NULL, NULL) != SQLITE_OK) store_fault(s);
}

void prepare(Store *s, const char *sql) {
  if (sqlite3_prepare_v2(s->db, sql, -1, &s->statement, NULL) != SQLITE_OK)
    store_fault(s);
}

void bind_text(Store *s, int pos, const char *text) {
  if (sqlite3_bind_text(s->statement, pos, text, -1, SQLITE_TRANSIENT) != SQLITE_OK)
    store_fault(s);
}

void bind_id(Store *s, int pos, size_t id) {
  if (sqlite3_bind_int64(s->statement, pos, (sqlite3_int64)id) != SQLITE_OK)
    store_fault(s);
}

int step_row(Store *s) {
  int rc = sqlite3_step(s->statement);
  if (rc == SQLITE_ROW) return 1;
  if (rc != SQLITE_DONE) store_fault(s);
  rc = sqlite3_finalize(s->statement);
  s->statement = NULL;
  if (rc != SQLITE_OK) store_fault(s);
  return 0;
}

void execute(Store *s) {
  if (step_row(s)) invalid_store(s);
}

char *column(Store *s, int pos) {
  const char *v = (const char *)sqlite3_column_text(s->statement, pos);
  size_t n = (size_t)sqlite3_column_bytes(s->statement, pos);
  if (!v || strlen(v) != n) invalid_store(s);
  return copy_bytes(s, v, n);
}

size_t column_id(Store *s, int pos) {
  sqlite3_int64 v = sqlite3_column_int64(s->statement, pos);
  if (sqlite3_column_type(s->statement, pos) != SQLITE_INTEGER ||
      v < 0 || (sqlite3_int64)(size_t)v != v) invalid_store(s);
  return (size_t)v;
}

static size_t scalar(Store *s, const char *sql) {
  size_t n;
  prepare(s, sql);
  if (!step_row(s)) invalid_store(s);
  n = column_id(s, 0);
  execute(s);
  return n;
}

int is_digest(const char *text) {
  return strlen(text) == 64 && strspn(text, "0123456789abcdef") == 64;
}

void missing_name(Store *s, const char *name) {
  s->name = name;
  fail_store(s, 1, "NAME_UNKNOWN", "name is not in the store", "query a stored name");
}

static int valid_name(const char *name) {
  static const char *reserved[] = {
    "I", "i0", "i1", "meet", "join", "Tags", "Cyclic", "Sat", "Last", "Depth", NULL
  };
  size_t i, n = strlen(name);
  Lexer in = lexer(name, n);
  Token t = lex(&in);
  if (t.kind != TOK_NAME || t.at.start.offset || t.at.end != n) return 0;
  for (i = 0; reserved[i]; i++) if (!strcmp(reserved[i], name)) return 0;
  return strncmp(name, "Type", 4) || strspn(name + 4, "0123456789") != n - 4;
}

void check_name(Store *s, const char *name) {
  if (!valid_name(name)) {
    if (!s->name) s->name = name;
    fail_store(s, 1, "NAME_RESERVED", "invalid or reserved definition name",
               "use a nonreserved Tiller identifier");
  }
}

/* Immutable Merkle edges answer historical queries. Live links retain
 * occurrence order and the particular binding chosen at resolution. */
static const char schema[] =
  "PRAGMA application_id=1414287924;"
  "CREATE TABLE defs(hash TEXT PRIMARY KEY,kind TEXT NOT NULL,canon BLOB NOT NULL,"
    "type_hash TEXT NOT NULL) WITHOUT ROWID;"
  "CREATE INDEX signatures ON defs(type_hash);"
  "CREATE TABLE names(name TEXT NOT NULL UNIQUE,hash TEXT NOT NULL REFERENCES defs,"
    "meta INTEGER PRIMARY KEY);"
  "CREATE INDEX aliases ON names(hash);"
  "CREATE TABLE refs(\"from\" TEXT REFERENCES defs,\"to\" TEXT REFERENCES defs,"
    "PRIMARY KEY(\"from\",\"to\")) WITHOUT ROWID;"
  "CREATE INDEX callers ON refs(\"to\");"
  "CREATE TABLE typecache(hash TEXT PRIMARY KEY REFERENCES defs,verdict TEXT NOT NULL "
    "CHECK(verdict IN ('checked','parametric'))) WITHOUT ROWID;"
  "CREATE TABLE obligations(hash TEXT REFERENCES defs,subject TEXT REFERENCES defs,"
    "kind TEXT NOT NULL CHECK(kind IN ('test','law','contract','proof')),last INTEGER NOT NULL,"
    "PRIMARY KEY(hash,subject)) WITHOUT ROWID;"
  "CREATE TABLE links(owner INTEGER REFERENCES names(meta),position INTEGER,"
    "target INTEGER NOT NULL REFERENCES names(meta),PRIMARY KEY(owner,position)) WITHOUT ROWID;"
  "CREATE INDEX users ON links(target);"
  "CREATE TABLE history(revision INTEGER PRIMARY KEY,meta INTEGER NOT NULL REFERENCES names(meta),"
    "hash TEXT NOT NULL REFERENCES defs);"
  "CREATE INDEX versions ON history(meta,revision);";

static const char model_schema[] =
  "CREATE TABLE model(id INTEGER PRIMARY KEY CHECK(id=1),hash TEXT NOT NULL,"
    "bytes BLOB NOT NULL);"
  "PRAGMA user_version=2;";

static void open_store(Store *s, const char *path) {
  int create = s->action == ADD;
  int write = create || s->action == UPDATE || s->action == RENAME;
  int flags = write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
  if (!*path || !strcmp(path, ":memory:"))
    fail_store(s, 2, "STORE_IO", "expected a persistent database path", "choose a file path");
  if (create) flags |= SQLITE_OPEN_CREATE;
  if (sqlite3_open_v2(path, &s->db, flags, NULL) != SQLITE_OK)
    fail_store(s, 2, "STORE_IO", "cannot open the Tiller database",
               "check the path and permissions or use add to create the store");
  sqlite3_limit(s->db, SQLITE_LIMIT_LENGTH, 32 * 1024 * 1024);
  exec_sql(s, "PRAGMA foreign_keys=ON;PRAGMA trusted_schema=OFF;");
  exec_sql(s, write ? "BEGIN IMMEDIATE" : "BEGIN");
  if (create && !scalar(s, "PRAGMA application_id") &&
      !scalar(s, "PRAGMA user_version") && !scalar(s, "SELECT count(*) FROM sqlite_schema")) {
    exec_sql(s, schema);
    exec_sql(s, model_schema);
  }
  s->version = scalar(s, "PRAGMA user_version");
  if (scalar(s, "PRAGMA application_id") != TILLER_ID ||
      (s->version != 1 && s->version != VERSION)) invalid_store(s);
}

/* Choose one immutable byte snapshot for the whole transaction. A supplied
 * file is read once. On reopen the stored digest and bytes must agree before
 * any cached judgment can be used. Rename does not load the graph or model. */
static void select_model(Store *s) {
  ModelIssue issue = MODEL_OK;
  int status;
  if (s->version == VERSION) {
    prepare(s, "SELECT hash,bytes FROM model WHERE id=1");
    if (step_row(s)) {
      int n;
      const void *blob;
      if (sqlite3_column_type(s->statement, 1) != SQLITE_BLOB) invalid_store(s);
      n = sqlite3_column_bytes(s->statement, 1);
      if (n < 24 || (unsigned)n > MODEL_LIMIT) invalid_store(s);
      blob = sqlite3_column_blob(s->statement, 1);
      if (!blob) store_fault(s);
      s->old_model = column(s, 0);
      sha3_256(blob, (size_t)n, s->model_hash);
      if (strcmp(s->old_model, s->model_hash)) invalid_store(s);
      if (!s->model_path) {
        unsigned char *copy = reserve(s, (size_t)n, 1);
        memcpy(copy, blob, (size_t)n);
        issue = gguf_parse(&s->model, copy, (size_t)n);
        if (issue != MODEL_OK && issue != MODEL_OOM) invalid_store(s);
      }
      execute(s);
    }
  }
  if (s->model_path) {
    issue = gguf_load(&s->model, s->model_path);
    if (issue == MODEL_OK) {
      sha3_256(s->model.source, s->model.length, s->model_hash);
      if (s->action == ADD && s->old_model && strcmp(s->old_model, s->model_hash))
        fail_store(s, 1, "MODEL_CHANGED", "add cannot replace the stored model",
                   "preview the new binding with affected and apply it with update");
    }
  }
  status = model_diagnostic(&s->error, issue);
  if (status) fail_store(s, status, s->error.code, s->error.message, s->error.hint);
  if (*s->model_hash) s->kernel.model = &s->model;
}

static void save_model(Store *s) {
  if (s->version == 1) exec_sql(s, model_schema);
  if (!s->has_weights) {
    if (s->old_model) exec_sql(s, "DELETE FROM model");
    return;
  }
  if (!*s->model_hash) invalid_store(s);
  if (s->old_model && !strcmp(s->old_model, s->model_hash)) return;
  prepare(s, "INSERT INTO model(id,hash,bytes) VALUES(1,?1,?2) "
             "ON CONFLICT(id) DO UPDATE SET hash=excluded.hash,bytes=excluded.bytes");
  bind_text(s, 1, s->model_hash);
  if (sqlite3_bind_blob(s->statement, 2, s->model.source, (int)s->model.length,
                        SQLITE_STATIC) != SQLITE_OK) store_fault(s);
  execute(s);
}

static void rename_row(Store *s) {
  const char *identity;
  check_name(s, s->other);
  prepare(s, "SELECT hash FROM names WHERE name=?1");
  bind_text(s, 1, s->arg);
  if (!step_row(s)) missing_name(s, s->arg);
  s->name = s->arg;
  s->hash = identity = column(s, 0);
  execute(s);
  prepare(s, "SELECT 1 FROM names WHERE name=?1");
  bind_text(s, 1, s->other);
  if (step_row(s))
    fail_store(s, 1, "NAME_DUPLICATE", "destination name is already in use",
               "choose a fresh name");
  prepare(s, "UPDATE names SET name=?1 WHERE name=?2");
  bind_text(s, 1, s->other);
  bind_text(s, 2, s->arg);
  execute(s);
  if (sqlite3_changes(s->db) != 1) invalid_store(s);
  out(s, ",\"name\":");
  string_json(s, s->other);
  out(s, ",\"hash\":");
  string_json(s, identity);
  out(s, ",\"rows\":1");
}

static void save_definition(Store *s, RowInfo *r) {
  Edge *edge;
  size_t pos = 0;
  prepare(s, "INSERT INTO defs(hash,kind,canon,type_hash) VALUES(?1,?2,CAST(?3 AS BLOB),?4)"
             " ON CONFLICT(hash) DO NOTHING");
  bind_text(s, 1, r->hash);
  bind_text(s, 2, r->kind);
  bind_text(s, 3, r->canon);
  bind_text(s, 4, r->type_hash);
  execute(s);
  prepare(s, "INSERT INTO typecache(hash,verdict) VALUES(?1,?2)"
             " ON CONFLICT(hash) DO NOTHING");
  bind_text(s, 1, r->hash);
  bind_text(s, 2, r->step->simple ? "parametric" : "checked");
  execute(s);
  prepare(s, "INSERT INTO names(meta,name,hash) VALUES(?1,?2,?3)"
             " ON CONFLICT(meta) DO UPDATE SET hash=excluded.hash");
  bind_id(s, 1, r->id);
  bind_text(s, 2, r->name);
  bind_text(s, 3, r->hash);
  execute(s);
  if (r->input) {
    prepare(s, "DELETE FROM links WHERE owner=?1");
    bind_id(s, 1, r->id);
    execute(s);
  }
  for (edge = r->uses; edge; edge = edge->next) {
    if (r->input) {
      prepare(s, "INSERT INTO links(owner,position,target) VALUES(?1,?2,?3)");
      bind_id(s, 1, r->id);
      bind_id(s, 2, pos++);
      bind_id(s, 3, edge->target->id);
      execute(s);
    }
    prepare(s, "INSERT OR IGNORE INTO refs(\"from\",\"to\") VALUES(?1,?2)");
    bind_text(s, 1, r->hash);
    bind_text(s, 2, edge->target->hash);
    execute(s);
  }
  prepare(s, "INSERT INTO history(meta,hash) VALUES(?1,?2)");
  bind_id(s, 1, r->id);
  bind_text(s, 2, r->hash);
  execute(s);
  if (r->step->law) {
    size_t revision = (size_t)sqlite3_last_insert_rowid(s->db);
    edge = r->uses;
    do {
      prepare(s, "INSERT INTO obligations(hash,subject,kind,last) VALUES(?1,?2,?3,?4)"
                 " ON CONFLICT(hash,subject) DO UPDATE SET last=excluded.last");
      bind_text(s, 1, r->hash);
      bind_text(s, 2, edge ? edge->target->hash : r->hash);
      bind_text(s, 3, r->kind);
      bind_id(s, 4, revision);
      execute(s);
      if (edge) edge = edge->next;
    } while (edge);
  }
}

static void transaction(Store *s, const char *path) {
  size_t i;
  open_store(s, path);
  if (s->action != RENAME) select_model(s);
  out(s, "{\"schema\":\"tiller-store-v1\",\"ok\":true,\"command\":");
  string_json(s, s->verb);
  if (s->action == RENAME) rename_row(s);
  else if (s->action == QUERY || s->action == EXPORT) read_store(s);
  else {
    s->source = load_source(s->arg, &s->input);
    if (s->input.error.code) {
      Diagnostic e = s->input.error;
      s->error = e;
      if (e.name.end > e.name.start.offset)
        s->name = copy_bytes(s, s->source + e.name.start.offset, e.name.end - e.name.start.offset);
      fail_store(s, !s->source || !strcmp(e.code, "OOM") ? 2 : 1, e.code, e.message, e.hint);
    }
    load_graph(s);
    plan_changes(s);
    check_changes(s);
    if (s->action != AFFECTED && s->affected) {
      save_model(s);
      for (i = 0; i < s->count; i++) {
        RowInfo *r = s->order[i];
        if (r->affected) {
          s->name = r->name;
          s->hash = r->hash;
          save_definition(s, r);
        }
      }
    }
    report_changes(s);
  }
  out(s, "}\n");
  s->name = s->hash = NULL;
  exec_sql(s, s->action == AFFECTED ? "ROLLBACK" : "COMMIT");
}

static void diagnostic_name(const char *name) {
  const unsigned char *p = (const unsigned char *)name;
  if (!name) { fputs("null", stdout); return; }
  putchar('"');
  for (; *p; p++) {
    if (*p < ' ' || *p > '~' || *p == '"' || *p == '\\') printf("\\u%04x", (unsigned)*p);
    else putchar(*p);
  }
  putchar('"');
}

static void diagnostic(Store *s) {
  Diagnostic *e = &s->error;
  printf("{\"schema\":\"tiller-store-v1\",\"ok\":false,\"command\":\"%s\","
         "\"diagnostics\":[{\"code\":\"%s\",\"def\":{\"name\":", s->verb, e->code);
  diagnostic_name(s->name);
  fputs(",\"hash\":", stdout);
  diagnostic_name(s->hash);
  printf("},\"line\":%u,\"col\":%u,\"message\":\"%s\",\"hint\":\"%s\"}]}\n",
         e->at.line, e->at.col, e->message, e->hint);
  fprintf(stderr, "langc: %s %u:%u: %s (hint: %s)\n", e->code, e->at.line, e->at.col,
          e->message, e->hint);
}

void release_memory(Store *s) {
  while (s->memory) {
    Memory *m = s->memory;
    s->memory = m->next;
    free(m->allocation);
    free(m);
  }
  s->bytes = 0;
}

static int run(Store *s, const char *path) {
  if (!setjmp(s->stop)) transaction(s, path);
  sqlite3_finalize(s->statement);
  if (s->db && !sqlite3_get_autocommit(s->db))
    sqlite3_exec(s->db, "ROLLBACK", NULL, NULL, NULL);
  sqlite3_close(s->db);
  if (s->status) diagnostic(s);
  else if (fwrite(s->output.data, 1, s->output.size, stdout) != s->output.size) s->status = 2;
  free_kernel(&s->kernel);
  gguf_free(&s->model);
  free_program(&s->program);
  free_program(&s->input);
  free(s->source);
  release_memory(s);
  return s->status;
}

int store_command(int argc, char **argv, const char *model) {
  const char *path = "tiller.db";
  Store s = {0};
  if (argc > 2 && !strcmp(argv[1], "--db")) {
    path = argv[2];
    argv += 2;
    argc -= 2;
  }
  if (argc < 3) return -1;
  s.verb = argv[1];
  s.arg = argv[2];
  s.other = argc > 3 ? argv[3] : NULL;
  if (argc == 3 && !strcmp(s.verb, "add")) s.action = ADD;
  else if (argc == 3 && !strcmp(s.verb, "update")) s.action = UPDATE;
  else if (argc == 3 && !strcmp(s.verb, "affected")) s.action = AFFECTED;
  else if (argc == 3 && !strcmp(s.verb, "export")) s.action = EXPORT;
  else if (argc == 4 && !strcmp(s.verb, "rename")) s.action = RENAME;
  else if (argc == 4 && !strcmp(s.verb, "query")) {
    if (!strcmp(s.arg, "affected")) {
      s.verb = s.arg;
      s.arg = s.other;
      s.action = AFFECTED;
    } else s.action = QUERY;
  } else return -1;
  if (model && s.action != ADD && s.action != UPDATE && s.action != AFFECTED) return -1;
  s.model_path = model;
  return run(&s, path);
}
