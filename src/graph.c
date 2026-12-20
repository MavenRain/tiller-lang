#include "store.h"
#include <stdio.h>
#include <string.h>

static char *digest(Store *s, const char *data, size_t n) {
  char *result = reserve(s, DIGEST_SIZE, 1);
  sha3_256(data, n, result);
  return result;
}

static size_t bucket(Store *s, const char *text) {
  size_t h = 0;
  while (*text) h = h * 31 + (unsigned char)*text++;
  return h % s->slots;
}

RowInfo *lookup_name(Store *s, const char *name) {
  RowInfo *row;
  for (row = s->names[bucket(s, name)]; row; row = row->next)
    if (!strcmp(row->name, name)) return row;
  return NULL;
}

static RowInfo *new_name(Store *s, char *name) {
  size_t h = bucket(s, name);
  RowInfo *r = &s->rows[s->count++];
  r->id = s->count;
  r->name = name;
  r->next = s->names[h];
  s->names[h] = r;
  return r;
}

static RowInfo *by_id(Store *s, size_t id) {
  if (!id || id > s->count) invalid_store(s);
  return &s->rows[id-1];
}

static Edge *link_to(Store *s, RowInfo *r, RowInfo *target) {
  Edge *edge = reserve(s, 1, sizeof(*edge));
  edge->owner = r;
  edge->target = target;
  return edge;
}

/* Parse one input file in its own coordinate space. The scope pass
 * distinguishes labels, local variables and references before the graph
 * is sorted. De Bruijn levels survive both shadowing and later renames. */
typedef struct {
  Store *store;
  RowInfo *row;
  int *at;
} Resolution;

static void reference(void *ctx, Span name, const Scope *env, int binder) {
  Resolution *res = ctx;
  Store *s = res->store;
  size_t start = name.start.offset, n = name.end - start;
  const char *p = s->input.source;
  RowInfo *target;
  /* Reject illegal alpha-renamings even when no content would change. */
  if (binder) {
    s->error.at = name.start;
    check_name(s, copy_bytes(s, p + start, n));
  }
  for (; env; env = env->parent) {
    size_t at = env->name.start.offset;
    if (binder || (env->name.end - at == n && !memcmp(p + start, p + at, n))) {
      res->at[start] = -(int)(env->level + 1);
      return;
    }
  }
  target = lookup_name(s, copy_bytes(s, p + start, n));
  if (!target) return; /* The kernel distinguishes builtins from missing names. */
  if (target == res->row) {
    s->error.at = name.start;
    fail_store(s, 1, "CHECK_CYCLE", "recursive reference", "use only earlier definitions");
  }
  if (target->proposal && target->proposal > res->row->proposal && !target->old_hash) {
    s->error.at = name.start;
    fail_store(s, 1, "NAME_UNKNOWN", "name is not in scope",
               "use a binder, builtin or earlier definition");
  }
  res->at[start] = (int)target->id;
}

/* Only weights has a string immediately after a name. A Tensor storage
 * tag follows ']'. Keep untrusted string bytes out of the internal marker
 * alphabet before scanning for references or computing a type signature. */
static void string_token(Store *s, Buffer *pattern, Token previous, Token t) {
  const char *name = s->input.source + t.at.start.offset + 1;
  size_t length = t.at.end - t.at.start.offset - 2;
  int weight = previous.kind == TOK_NAME;
  if (!weight_name(name, length)) {
    s->error.at = t.at.start;
    if (weight)
      fail_store(s, 1, "WEIGHT_NAME", "invalid tensor name",
                 "use 1 to 64 ASCII letters, digits, dots, underscores, hyphens or slashes");
    fail_store(s, 1, "UNSUPPORTED_GGML_TYPE", "unsupported ggml tensor type",
               "use F32, F16, BF16 or Q8_0");
  }
  if (weight) {
    if (!*s->model_hash) {
      s->error.at = previous.at.start;
      fail_store(s, 1, "MODEL_REQUIRED", "weights need a bound model",
                 "pass --gguf FILE before the command");
    }
    append_str(s, pattern, "!");
    append_str(s, pattern, s->model_hash);
    append_str(s, pattern, " ");
  }
}

static void resolve_input(Store *s, RowInfo *r, int *marks, unsigned char *omit) {
  Definition *d = r->input;
  Lexer input = lexer(s->input.source, d->at.end);
  Resolution res = {s, r, marks};
  Token previous = {0};
  Buffer pattern = {0};
  Edge *old = r->uses, **tail = &r->uses;
  input.next = d->at.start;
  s->name = r->name;
  s->hash = r->old_hash;
  syntax_marks(d, omit, reference, &res);
  for (;;) {
    Token t = lex(&input);
    size_t i = t.at.start.offset;
    if (t.kind == TOK_END) break;
    if (t.kind == TOK_COMMENT || i == d->name.start.offset || omit[i]) continue;
    if (pattern.size) append_str(s, &pattern, " ");
    if (t.kind == TOK_STRING) string_token(s, &pattern, previous, t);
    previous = t;
    if (marks[i] < 0) {
      char label[32];
      snprintf(label, sizeof(label), "@%u", (unsigned)(-marks[i]-1));
      append_str(s, &pattern, label);
    } else if (marks[i] > 0) {
      RowInfo *target = by_id(s, (size_t)marks[i]);
      if (!old || old->target != target) r->changed = 1;
      if (old) old = old->next;
      *tail = link_to(s, r, target);
      tail = &(*tail)->next;
      append_str(s, &pattern, "#");
    } else append_bytes(s, &pattern, input.source + i, t.at.end - i);
  }
  if (old) r->changed = 1;
  *tail = NULL;
  r->canon = pattern.data;
}

/* Types are delimited by the first colon and the sole assignment token.
 * A monoid's interface is the table itself. */
static const char *interface(Store *s, const char *canon, size_t *length) {
  const char *end = strstr(canon, " := ");
  const char *begin = strstr(canon, " : ");
  if (!end) invalid_store(s);
  if (!strncmp(canon, "monoid := ", 10)) {
    *length = strlen(canon);
    return canon;
  }
  if (!begin || begin + 3 >= end) invalid_store(s);
  *length = (size_t)(end - begin - 3);
  return begin + 3;
}

static char *type_digest(Store *s, const char *canon) {
  size_t n;
  const char *type = interface(s, canon, &n);
  return digest(s, type, n);
}

void check_identity(Store *s, const char *name, const char *hash,
                    const char *type, const char *canon) {
  if (strcmp(hash, digest(s, canon, strlen(canon))) || strcmp(type, type_digest(s, canon))) {
    s->name = name;
    s->hash = hash;
    invalid_store(s);
  }
}

static void load_links(Store *s) {
  prepare(s, "SELECT owner,target FROM links ORDER BY owner DESC,position DESC");
  while (step_row(s)) {
    RowInfo *r = by_id(s, column_id(s, 0));
    Edge *edge = link_to(s, r, by_id(s, column_id(s, 1)));
    edge->next = r->uses;
    r->uses = edge;
  }
}

static void validate_links(Store *s, RowInfo *r) {
  const char *p = r->old_canon;
  Edge *e = r->uses;
  while ((p = strchr(p, '#')) != NULL) {
    if (!e || strncmp(p+1, e->target->old_hash, 64)) invalid_store(s);
    p += 65;
    if (*p && *p != ' ') invalid_store(s);
    e = e->next;
  }
  if (e) invalid_store(s);
  p = r->old_canon;
  while ((p = strchr(p, '!')) != NULL) {
    if (!s->old_model || strncmp(p + 1, s->old_model, 64) || p[65] != ' ') invalid_store(s);
    p += 66;
  }
}

void load_graph(Store *s) {
  size_t i, count;
  prepare(s, "SELECT count(*) FROM names");
  if (!step_row(s)) invalid_store(s);
  count = column_id(s, 0);
  execute(s);
  s->rows = reserve(s, count + s->input.parsed, sizeof(RowInfo));
  s->slots = 2 * (count + s->input.parsed) + 1;
  s->names = reserve(s, s->slots, sizeof(RowInfo *));
  prepare(s, "SELECT n.meta,n.name,d.hash,d.kind,d.canon,d.type_hash,c.verdict "
             "FROM names n JOIN defs d ON n.hash=d.hash "
             "LEFT JOIN typecache c ON c.hash=d.hash ORDER BY n.meta");
  while (step_row(s)) {
    const char *verdict;
    RowInfo *r;
    if (s->count >= count || column_id(s, 0) != s->count + 1) invalid_store(s);
    r = new_name(s, column(s, 1));
    r->hash = r->old_hash = column(s, 2);
    r->kind = column(s, 3);
    r->canon = r->old_canon = column(s, 4);
    r->type_hash = r->old_type = column(s, 5);
    check_identity(s, r->name, r->hash, r->type_hash, r->canon);
    if (sqlite3_column_type(s->statement, 6) != SQLITE_NULL) {
      verdict = column(s, 6);
      r->simple = !strcmp(verdict, "parametric");
      r->cached = r->simple || !strcmp(verdict, "checked");
      if (!r->cached) invalid_store(s);
    }
  }
  if (s->count != count) invalid_store(s);
  load_links(s);
  for (i = 0; i < count; i++) validate_links(s, s->rows + i);
}

/* A canonical declaration has no leading name. Each '#' occurrence is
 * followed by the target digest. Parsing a proposal first leaves holes
 * here, then topological traversal fills them, including in unchanged
 * callers whose dependency has acquired a new content identity. */
static void identify(Store *s, RowInfo *r) {
  Buffer b = {0};
  const char *p = r->canon, *mark;
  Edge *e = r->uses;
  while ((mark = strchr(p, '#')) != NULL) {
    if (!e || !e->target->hash) invalid_store(s);
    append_bytes(s, &b, p, (size_t)(mark - p) + 1);
    append_str(s, &b, e->target->hash);
    p = mark + (r->input ? 1 : 65);
    e = e->next;
  }
  if (e) invalid_store(s);
  append_str(s, &b, p);
  r->canon = b.data;
  r->hash = digest(s, b.data, b.size);
  r->type_hash = type_digest(s, b.data);
  if (!r->old_hash || strcmp(r->hash, r->old_hash)) r->changed = 1;
}

/* Pick a prefix that is fresh for every binder level. No caller or
 * binder text has to be rewritten when a global is renamed. */
static void fresh_prefix(Store *s) {
  size_t i;
  char prefix[48];
  unsigned char *used = reserve(s, s->count + 1, 1);
  for (i = 0; i < s->count; i++) {
    size_t n = 0;
    const char *p = s->rows[i].name;
    if (strncmp(p, "_b", 2)) continue;
    p += 2;
    while (*p >= '0' && *p <= '9' && n <= s->count)
      n = n * 10 + (size_t)(*p++ - '0');
    if (n <= s->count && *p == '_') used[n] = 1;
  }
  for (i = 0; used[i]; i++) {}
  snprintf(prefix, sizeof(prefix), "_b%zu_", i);
  s->prefix = copy_bytes(s, prefix, strlen(prefix));
}

void show_source(Store *s, Buffer *b, RowInfo *r, int signature) {
  const char *p = r->canon, *end = p + strlen(p), *name_at = NULL;
  Edge *e = r->uses;
  int space = 0;
  if (signature) {
    size_t n;
    if (!strncmp(p, "monoid ", 7)) { append_str(s, b, "monoid"); return; }
    p = interface(s, p, &n);
    end = p + n;
  } else {
    name_at = strstr(p, " : ");
    if (!name_at) name_at = strstr(p, " := ");
    if (!name_at) invalid_store(s);
  }
  while (p < end) {
    const char *q = memchr(p, ' ', (size_t)(end - p));
    if (!q) q = end;
    if (*p == '!') {
      if (q - p != 65 || q == end) invalid_store(s);
      p = q + 1;
      continue;
    }
    if (space && *p != ')' && *p != '}' && *p != ']' && *p != ',') append_str(s, b, " ");
    if (*p == '#') {
      if (!e) invalid_store(s);
      append_str(s, b, e->target->name);
      e = e->next;
    } else if (*p == '@') {
      append_str(s, b, s->prefix);
      append_bytes(s, b, p + 1, (size_t)(q - p - 1));
    } else append_bytes(s, b, p, (size_t)(q - p));
    if (q == name_at) {
      append_str(s, b, " ");
      append_str(s, b, r->name);
    }
    space = *p != '(' && *p != '{' && *p != '[';
    p = q == end ? end : q+1;
  }
  if (!signature) append_str(s, b, "\n");
}

static void propose(Store *s) {
  Program *p = &s->input;
  int *marks = reserve(s, p->length + 1, sizeof(int));
  unsigned char *omit = reserve(s, p->length + 1, 1);
  Definition *d;
  size_t i = 0;
  for (d = p->first; d; d = d->next) {
    size_t offset = d->name.start.offset;
    char *name = copy_bytes(s, p->source + offset, d->name.end - offset);
    RowInfo *r = lookup_name(s, name);
    s->error.at = d->name.start;
    s->name = name;
    s->hash = r ? r->old_hash : NULL;
    check_name(s, name);
    if (!r) r = new_name(s, name);
    else if (r->input || s->action == ADD)
      fail_store(s, 1, "NAME_DUPLICATE", "duplicate definition",
                 "give each definition a distinct name or use update");
    r->input = d;
    r->proposal = ++i;
  }
  for (i = 0; i < s->count; i++)
    if (s->rows[i].input) resolve_input(s, s->rows + i, marks, omit);
  s->name = s->hash = NULL;
  s->error.at = (Position){0};
}

/* Nonrecursive postorder preserves a valid declaration order. A new
 * dependency on a later binding moves that dependency before its user.
 * Re-importing the resulting export therefore preserves its byte order. */
typedef struct { RowInfo *row; Edge *next; } Frame;

static size_t order_graph(Store *s, RowInfo **roots, size_t count) {
  size_t i, n = 0, depth = 0;
  Frame *stack = reserve(s, s->count, sizeof(Frame));
  for (i = 0; i < count; i++) {
    RowInfo *r = roots ? roots[i] : s->rows + i;
    if (r->visit) continue;
    r->visit = 1;
    stack[depth++] = (Frame){r, r->uses};
    while (depth) {
      Frame *f = stack + depth - 1;
      Edge *e = f->next;
      if (!e) {
        s->order[n++] = f->row;
        f->row->visit = 2;
        depth--;
        continue;
      }
      f->next = e->next;
      r = e->target;
      if (r->visit == 1) {
        /* The old graph was acyclic. Identify an input on this cycle. */
        size_t j = depth;
        do {
          RowInfo *owner = stack[--j].row;
          if (owner->input) {
            s->name = owner->name;
            s->hash = owner->old_hash;
            s->error.at = owner->input->name.start;
            fail_store(s, 1, "CHECK_CYCLE", "update creates a dependency cycle",
                       "remove the reference to a dependent");
          }
        } while (j && stack[j].row != r);
        invalid_store(s);
      }
      if (!r->visit) {
        r->visit = 1;
        stack[depth++] = (Frame){r, r->uses};
      }
    }
  }
  return n;
}

/* Emit an executable DAG in the ordinary grammar. The roots are in
 * observation order and edges are in token order, so postorder does
 * not depend on the placement of independent source declarations.
 * Only scratch rows are renamed. The caller owns the parsed program. */
void entry_graph(Store *s, const Program *p, size_t count, char **names,
                 Buffer *source, RowInfo **entries) {
  RowInfo **seen;
  size_t i, n, unique = 0;
  s->action = ADD;
  s->input = *p;
  s->count = 0;
  s->slots = 2 * p->parsed + 1;
  s->rows = reserve(s, p->parsed, sizeof(RowInfo));
  s->names = reserve(s, s->slots, sizeof(RowInfo *));
  s->order = reserve(s, p->parsed, sizeof(RowInfo *));
  propose(s);
  for (i = 0; i < count; i++) {
    entries[i] = lookup_name(s, names[i]);
    if (!entries[i])
      fail_store(s, 1, "RUN_NAME", "entry is not defined", "select a checked observation");
  }
  n = order_graph(s, entries, count);
  /* Identify first, while every edge still has its original target.
   * A second pass assigns one graph number per distinct identity. */
  for (i = 0; i < n; i++) identify(s, s->order[i]);
  seen = reserve(s, s->slots, sizeof(RowInfo *));
  s->prefix = "v";
  for (i = 0; i < n; i++) {
    RowInfo *r = s->order[i], *old;
    size_t h = bucket(s, r->hash);
    char name[32];
    for (old = seen[h]; old; old = old->next)
      if (!strcmp(old->hash, r->hash)) break;
    if (old) {
      r->name = old->name;
      r->id = old->id;
      continue;
    }
    r->next = seen[h];
    seen[h] = r;
    r->id = unique++;
    snprintf(name, sizeof(name), "g%zu", r->id);
    r->name = copy_bytes(s, name, strlen(name));
    show_source(s, source, r, 0);
    if (source->size > SOURCE_CAP)
      fail_store(s, 2, "IO_SIZE", "compiled graph exceeds 1 MiB", "select fewer observations");
  }
}

/* Replace pins even in omitted declarations, including their signatures.
 * The live graph was validated against the old model. Copy the template
 * so history and the saved cache key stay immutable throughout planning. */
static void rebind(Store *s, RowInfo *r) {
  char *copy = copy_bytes(s, r->canon, strlen(r->canon));
  char *p = copy;
  while ((p = strchr(p, '!')) != NULL) {
    memcpy(p + 1, s->model_hash, 64);
    p += 65;
  }
  r->canon = copy;
  r->changed = 1;
}

void plan_changes(Store *s) {
  size_t i;
  if (s->input.first) propose(s);
  fresh_prefix(s);
  s->order = reserve(s, s->count, sizeof(RowInfo *));
  order_graph(s, NULL, s->count);
  /* A forward pass computes the reverse closure. Occurrences point
   * to bindings, so equal-content aliases can change independently. */
  for (i = 0; i < s->count; i++) {
    RowInfo *r = s->order[i];
    Edge *e;
    for (e = r->uses; e; e = e->next) {
      e->caller = e->target->callers;
      e->target->callers = e;
      if (e->target->affected) r->affected = 1;
    }
    if (strchr(r->canon, '!')) {
      s->has_weights = 1;
      if (!r->input && s->old_model && strcmp(s->old_model, s->model_hash)) rebind(s, r);
    }
    if (r->input || r->affected || r->changed) identify(s, r);
    if (r->changed) r->affected = 1;
    if (r->affected) {
      s->affected++;
      r->needed = 1;
    }
  }
  for (i = s->count; i; i--) {
    RowInfo *r = s->order[i-1];
    Edge *e;
    if (r->needed) for (e = r->uses; e; e = e->next) e->target->needed = 1;
  }
}

/* Parsing synthesized text can fail even when the database is valid.
 * Preserve resource faults independently of the caller's syntax error. */
static void parse_batch(Store *s, Program *p, Buffer *b) {
  parse(p, b->data, b->size);
  if (p->error.code && !strcmp(p->error.code, "OOM"))
    fail_store(s, 2, p->error.code, p->error.message, p->error.hint);
}

char *signature_hash(Store *s, const char *source) {
  Buffer probe = {0};
  RowInfo r = {0};
  Program *p = &s->input;
  append_str(s, &probe, "def _query : ");
  append_str(s, &probe, source);
  append_str(s, &probe, "\n:= i0");
  if (probe.size > SOURCE_CAP)
    fail_store(s, 2, "IO_SIZE", "query exceeds the source limit", "use a shorter signature");
  parse_batch(s, p, &probe);
  if (p->error.code || p->parsed != 1)
    fail_store(s, 1, "SIGNATURE", "invalid type signature", "supply one Tiller type");
  r.input = p->first;
  resolve_input(s, &r, reserve(s, probe.size + 1, sizeof(int)), reserve(s, probe.size + 1, 1));
  /* A later fault on the query path has no position in the probe. */
  s->error.at = (Position){0};
  identify(s, &r);
  return (char *)r.type_hash;
}

/* Cache a signature by its complete resolved type (including every value
 * mentioned by that type). The corresponding Value lives only in this
 * kernel arena. No native pointers or layout enter the database. */
typedef struct Signature Signature;
struct Signature {
  const char *hash;
  Value *type;
  Signature *next;
};

static Value **signature_slot(Store *s, Signature **slots, const char *hash) {
  size_t h = bucket(s, hash);
  Signature *p;
  for (p = slots[h]; p; p = p->next) if (!strcmp(p->hash, hash)) return &p->type;
  p = reserve(s, 1, sizeof(*p));
  p->hash = hash;
  p->next = slots[h];
  slots[h] = p;
  return &p->type;
}

static int same_signature(RowInfo *r) {
  return r->cached && !strcmp(r->old_type, r->type_hash);
}

static int linkable(RowInfo *r) {
  Edge *e;
  if (!r->simple || r->input || strcmp(r->kind, "def") || !same_signature(r)) return 0;
  for (e = r->uses; e; e = e->next)
    if (!same_signature(e->target)) return 0;
  return 1;
}

static const char *kind(Definition *d, CheckStep *step) {
  if (d->monoid) return "monoid";
  if (d->role == TEST) return "test";
  if (d->role == CONTRACT) return "contract";
  if (d->role == PROOF) return "proof";
  return step->law ? "law" : "def";
}

static void checked_error(Store *s, RowInfo *r, Definition *d) {
  Diagnostic e = s->program.error;
  if (!e.at.line) {
    s->error = e;
    fail_store(s, 2, e.code, e.message, e.hint);
  }
  s->name = r->name;
  s->hash = r->hash;
  if (r->input) {
    Position from = d->at.start, to = r->input->at.start;
    if (e.at.line == from.line) e.at.col = e.at.col - from.col + to.col;
    e.at.line = e.at.line - from.line + to.line;
  } else {
    /* Stored declarations are rendered one per line. Report the line
     * in the complete proposed export rather than the reduced batch. */
    size_t i;
    for (i = 0; i < s->count && s->order[i] != r; i++) {}
    e.at.line = (unsigned)(i+1);
  }
  s->error = e;
  fail_store(s, !strcmp(e.code, "OOM") ? 2 : 1, e.code, e.message, e.hint);
}

void check_changes(Store *s) {
  size_t i, n = 0;
  Program *p = &s->program;
  Definition *d;
  Buffer batch = {0};
  Signature **slots = reserve(s, s->slots, sizeof(*slots));
  s->kernel.steps = reserve(s, s->count, sizeof(CheckStep));
  for (i = 0; i < s->count; i++) {
    RowInfo *r = s->order[i];
    if (!r->needed) continue;
    r->step = s->kernel.steps + n++;
    r->step->signature = signature_slot(s, slots, r->type_hash);
    r->step->relink = r->relink = linkable(r);
    r->step->cached = same_signature(r);
    if (!r->affected) s->restored++;
    else if (r->relink) s->relinked++;
    else s->rechecked++;
    if (r->input) {
      Span span = r->input->at;
      append_bytes(s, &batch, s->input.source + span.start.offset, span.end - span.start.offset);
      append_str(s, &batch, "\n");
    } else show_source(s, &batch, r, 0);
    if (batch.size > SOURCE_CAP)
      fail_store(s, 2, "IO_SIZE", "checking closure exceeds 1 MiB", "split the dependency graph");
  }
  if (!n) return;
  parse_batch(s, p, &batch);
  if (p->error.code || p->parsed != n) invalid_store(s);
  check_definitions(&s->kernel, p);
  d = p->first;
  n = 0;
  for (i = 0; i < s->count; i++) {
    RowInfo *r = s->order[i];
    if (!r->needed) continue;
    if (p->error.code && p->typed == n) checked_error(s, r, d);
    if (r->step->reused) {
      Edge *e = r->callers;
      while (e && !e->owner->needed) e = e->caller;
      if (e || r->relink) s->hits++;
    }
    r->kind = kind(d, r->step);
    if (r->affected && r->step->law) {
      if (d->role == TEST) s->tests++;
      else if (d->role == PROOF) s->proofs++;
      else if (d->role == CONTRACT) s->contracts++;
      else s->laws++;
    }
    d = d->next;
    n++;
  }
}
