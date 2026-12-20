#ifndef TILLER_STORE_H
#define TILLER_STORE_H

#include "kernel.h"
#include "sha3.h"
#include <sqlite3.h>

/* A live name has a stable row number. The immutable DAG uses hashes.
 * Keep the target row of each occurrence, even for equal-content aliases. */
typedef struct RowInfo RowInfo;
typedef struct Edge Edge;
typedef struct Memory Memory;
typedef struct Store Store;
typedef struct Buffer Buffer;
typedef enum { ADD, UPDATE, AFFECTED, RENAME, EXPORT, QUERY } Action;

struct Edge {
  RowInfo *owner, *target;
  Edge *next, *caller;
};

struct RowInfo {
  size_t id;
  char *name;
  const char *kind;
  const char *old_hash, *old_type, *old_canon;
  const char *hash, *type_hash, *canon;
  int cached, simple;
  Definition *input;
  size_t proposal;
  Edge *uses, *callers;
  int visit;
  int changed, affected, needed, relink;
  RowInfo *next;
  CheckStep *step;
};

struct Buffer { char *data; size_t size, capacity; };

struct Store {
  sqlite3 *db;
  sqlite3_stmt *statement;
  Memory *memory;
  size_t bytes;
  jmp_buf stop;
  Diagnostic error;
  int status;
  const char *name, *hash;
  Action action;
  const char *verb, *arg, *other;

  Program input, program;
  Kernel kernel;
  const char *model_path;
  Model model;
  size_t version;
  const char *old_model;
  char model_hash[DIGEST_SIZE];
  int has_weights;
  char *source;
  RowInfo *rows, **names, **order;
  size_t count, slots;
  const char *prefix;
  Buffer output;
  size_t affected, rechecked, relinked, hits, restored;
  size_t tests, laws, contracts, proofs;
};

/* The command owns one arena and one transaction. Failures return to its
 * single cleanup site, including SQLite errors during a write or commit. */
void fail_store(Store *s, int status, const char *code, const char *message, const char *hint);
void store_fault(Store *s);
void invalid_store(Store *s);
void *reserve(Store *s, size_t n, size_t size);
void release_memory(Store *s);
char *copy_bytes(Store *s, const char *src, size_t n);
void append_bytes(Store *s, Buffer *b, const char *src, size_t n);
void append_str(Store *s, Buffer *b, const char *src);
void string_json(Store *s, const char *value);
void out(Store *s, const char *text);
void decimal(Store *s, size_t n);

void prepare(Store *s, const char *sql);
void bind_text(Store *s, int pos, const char *text);
void bind_id(Store *s, int pos, size_t id);
int step_row(Store *s);
void execute(Store *s);
char *column(Store *s, int pos);
size_t column_id(Store *s, int pos);
int is_digest(const char *text);
void check_name(Store *s, const char *name);
void missing_name(Store *s, const char *name);

RowInfo *lookup_name(Store *s, const char *name);
void check_identity(Store *s, const char *name, const char *hash,
                    const char *type, const char *canon);
void load_graph(Store *s);
void plan_changes(Store *s);
/* Resolve a checked source in an empty scratch arena. No database is opened. */
void entry_graph(Store *s, const Program *p, size_t count, char **names,
                 Buffer *source, RowInfo **entries);
void check_changes(Store *s);
void show_source(Store *s, Buffer *b, RowInfo *row, int signature);
char *signature_hash(Store *s, const char *source);
void read_store(Store *s);
void report_changes(Store *s);
int model_diagnostic(Diagnostic *e, ModelIssue error);
int store_command(int argc, char **argv, const char *model);
char *load_source(const char *path, Program *p);

#endif
