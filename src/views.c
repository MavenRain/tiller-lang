#define _POSIX_C_SOURCE 200809L
#include "store.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void summary(Store *s, const char *name, const char *hash, const char *type,
                    const char *kind) {
  out(s, "{\"name\":");
  string_json(s, name);
  out(s, ",\"hash\":");
  string_json(s, hash);
  out(s, ",\"type_hash\":");
  string_json(s, type);
  out(s, ",\"kind\":");
  string_json(s, kind);
}

static void count(Store *s, const char *label, size_t n) {
  out(s, ",\"");
  out(s, label);
  out(s, "\":");
  decimal(s, n);
}

void report_changes(Store *s) {
  size_t i;
  int first = 1;
  out(s, ",\"dry_run\":");
  out(s, s->action == AFFECTED ? "true" : "false");
  out(s, ",\"counts\":{\"affected\":");
  decimal(s, s->affected);
  count(s, "rechecked", s->rechecked);
  count(s, "relinked", s->relinked);
  count(s, "cache_hits", s->hits);
  count(s, "restored", s->restored);
  count(s, "tests", s->tests);
  count(s, "laws", s->laws);
  count(s, "contracts", s->contracts);
  count(s, "proofs", s->proofs);
  out(s, "},\"definitions\":[");
  for (i = 0; i < s->count; i++) {
    RowInfo *r = s->order[i];
    if (!r->affected) continue;
    if (!first) out(s, ",");
    first = 0;
    summary(s, r->name, r->hash, r->type_hash, r->kind);
    out(s, ",\"action\":");
    string_json(s, r->relink ? "relink" : "check");
    out(s, "}");
  }
  out(s, "]");
}

/* Finish the descriptor even on a short write. The caller owns the
 * paths and removes only the files it created on failure. */
static int write_output(int fd, const void *data, size_t size) {
  const unsigned char *bytes = data;
  size_t offset = 0;
  while (offset < size) {
    ssize_t n = write(fd, bytes + offset, size - offset);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    offset += (size_t)n;
  }
  return !close(fd) && offset == size;
}

static void export_source(Store *s) {
  Buffer text = {0}, file = {0}, model = {0};
  int fd;
  size_t i;
  for (i = 0; i < s->count; i++) {
    show_source(s, &text, s->order[i], 0);
    if (text.size > SOURCE_CAP)
      fail_store(s, 2, "IO_SIZE", "export exceeds 1 MiB", "use a smaller codebase");
  }
  append_str(s, &file, s->arg);
  append_str(s, &file, "/tiller.tl");
  out(s, ",\"file\":\"tiller.tl\"");
  count(s, "definitions", s->count);
  if (s->has_weights) {
    append_str(s, &model, s->arg);
    append_str(s, &model, "/model.gguf");
    out(s, ",\"model\":\"model.gguf\",\"model_hash\":");
    string_json(s, s->model_hash);
  }
  if (!*s->arg || (mkdir(s->arg, 0755) && errno != EEXIST))
    fail_store(s, 2, "IO", "cannot create the export directory", "check the directory path");
  /* Reserve both names before writing. A preexisting model must never
   * be paired with a new complete source, even during a failed export. */
  fd = open(file.data, O_WRONLY | O_CREAT | O_EXCL, 0644);
  if (fd < 0)
    fail_store(s, 2, "IO", "cannot create tiller.tl", "choose a writable directory with no tiller.tl");
  if (s->has_weights) {
    int weights = open(model.data, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (weights < 0 || !write_output(weights, s->model.source, s->model.length)) {
      close(fd);
      if (weights >= 0) unlink(model.data);
      unlink(file.data);
      fail_store(s, 2, "IO", "cannot export model.gguf",
                 "check disk space and choose a writable directory with no model.gguf");
    }
  }
  if (!write_output(fd, text.data, text.size)) {
    unlink(file.data);
    if (s->has_weights) unlink(model.data);
    fail_store(s, 2, "IO", "incomplete export", "check available disk space");
  }
}

static void missing_hash(Store *s) {
  s->hash = s->other;
  fail_store(s, 1, "HASH_UNKNOWN", "definition hash is not in the store",
             "supply the complete lowercase SHA3-256 identity");
}

static void result(Store *s, RowInfo *r, int *first) {
  Buffer type = {0};
  if (!*first) out(s, ",");
  *first = 0;
  summary(s, r->name, r->hash, r->type_hash, r->kind);
  show_source(s, &type, r, 1);
  out(s, ",\"type\":");
  string_json(s, type.data);
  out(s, "}");
}

static void history(Store *s, RowInfo *r) {
  int first = 1;
  prepare(s, "SELECT h.revision,d.hash,d.type_hash,d.kind FROM history h "
             "JOIN defs d ON h.hash=d.hash WHERE h.meta=?1 ORDER BY h.revision");
  bind_id(s, 1, r->id);
  while (step_row(s)) {
    if (!first) out(s, ",");
    first = 0;
    summary(s, r->name, column(s, 1), column(s, 2), column(s, 3));
    count(s, "revision", column_id(s, 0));
    out(s, "}");
  }
}

/* Historical definitions remain addressable after the last current name
 * has moved away. Refer to their dependencies by content identity. */
static void by_hash(Store *s, int refs) {
  int first = 1;
  if (!is_digest(s->other)) missing_hash(s);
  prepare(s, "SELECT 1 FROM defs WHERE hash=?1");
  bind_text(s, 1, s->other);
  if (!step_row(s)) missing_hash(s);
  execute(s);
  prepare(s, refs ?
      "SELECT n.name,d.hash,d.type_hash,d.kind,d.canon FROM refs e JOIN defs d ON e.\"to\"=d.hash "
      "LEFT JOIN names n ON n.hash=d.hash WHERE e.\"from\"=?1 ORDER BY d.hash,n.name" :
      "SELECT n.name,d.hash,d.type_hash,d.kind,d.canon FROM defs d LEFT JOIN names n ON n.hash=d.hash "
      "WHERE d.hash=?1 ORDER BY n.name");
  bind_text(s, 1, s->other);
  while (step_row(s)) {
    const char *name = sqlite3_column_type(s->statement, 0) == SQLITE_NULL ? NULL : column(s, 0);
    const char *hash = column(s, 1), *type = column(s, 2), *canon = column(s, 4);
    check_identity(s, name, hash, type, canon);
    if (!first) out(s, ",");
    first = 0;
    summary(s, name, hash, type, column(s, 3));
    out(s, ",\"canon\":");
    string_json(s, canon);
    out(s, "}");
  }
}

static void by_name(Store *s) {
  const char *form = s->arg;
  RowInfo *r = lookup_name(s, s->other);
  int first = 1;
  size_t i;
  Edge *e;
  if (!strcmp(form, "find-by-signature")) {
    const char *hash = !r && is_digest(s->other) ? s->other : signature_hash(s, s->other);
    for (i = 0; i < s->count; i++)
      if (!strcmp(s->rows[i].type_hash, hash)) result(s, &s->rows[i], &first);
    return;
  }
  if (!strcmp(form, "refs") && !r && is_digest(s->other)) {
    by_hash(s, 1);
    return;
  }
  if (!r) missing_name(s, s->other);
  if (!strcmp(form, "history")) { history(s, r); return; }
  if (!strcmp(form, "name") || !strcmp(form, "type")) {
    result(s, r, &first);
    return;
  }
  if (!strcmp(form, "refs")) {
    for (e = r->uses; e; e = e->next) e->target->needed = 1;
  } else {
    int transitive = !strcmp(form, "dependents");
    for (i = 0; i < s->count; i++) {
      RowInfo *target = s->order[i];
      if (target != r && !(transitive && target->needed)) continue;
      for (e = target->callers; e; e = e->caller) e->owner->needed = 1;
    }
  }
  for (i = 0; i < s->count; i++)
    if (s->rows[i].needed) result(s, &s->rows[i], &first);
}

void read_store(Store *s) {
  static const char *forms[] = {
    "name", "hash", "refs", "callers", "type", "dependents", "find-by-signature", "history", NULL
  };
  if (s->action == EXPORT) {
    load_graph(s);
    plan_changes(s);
    export_source(s);
    return;
  }
  {
    size_t i;
    for (i = 0; forms[i] && strcmp(s->arg, forms[i]); i++) {}
    if (!forms[i])
      fail_store(s, 2, "USAGE", "unknown query form", "use a documented store query");
  }
  out(s, ",\"form\":");
  string_json(s, s->arg);
  out(s, ",\"results\":[");
  if (!strcmp(s->arg, "hash")) by_hash(s, 0);
  else {
    load_graph(s);
    plan_changes(s);
    by_name(s);
  }
  out(s, "]");
}
