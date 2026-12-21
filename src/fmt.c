#include "front.h"
#include <stdlib.h>
#include <string.h>

/* Each parent slot accepts one of the four nonterminals in SYNTAX.md.
 * Record only the delimiters we can omit. Replaying the lexer afterwards
 * keeps comments in token order, including inside a grouped expression. */
typedef enum { TERM, DOMAIN, APPLICATION, ATOM } Slot;

static Slot level(ExprKind k) {
  switch (k) {
    case LAMBDA: case ARROW: case PI: return TERM;
    case PATH: case PATHP: case QUOT: case TRANSPORT: case HCOMP:
    case MAKE: case MULTIPLY: case CONTEXT: case FOLD:
    case PACK: case OBSERVE: case UNFOLD: case NUMERIC: case CUBICAL: return DOMAIN;
    case APPLY: return APPLICATION;
    default: return ATOM;
  }
}

typedef struct {
  unsigned char *omit;
  VisitName visit;
  void *data;
} Marks;

static void mark(const Expr *e, Slot need, Marks *m, const Scope *env) {
  const Field *field;
  const Clause *clause;
  const Wall *wall;
  const Face *face;
  for (;;) {
    switch (e->kind) {
      case GROUP:
        if (level(e->as.group->kind) >= need) {
          m->omit[e->at.start.offset] = 1;
          m->omit[e->at.end - 1] = 1;
        }
        e = e->as.group;
        break;
      case APPLY:
        /* Flat application chains need no recursive call on the left. */
        mark(e->as.binary.right, ATOM, m, env);
        e = e->as.binary.left;
        need = APPLICATION;
        break;
      case ARROW:
        mark(e->as.binary.left, DOMAIN, m, env);
        mark(e->as.binary.right, TERM, m, env);
        return;
      case PI: case LAMBDA: {
        Scope local = {e->as.lambda.name, env ? env->level + 1 : 0, env};
        if (m->visit) m->visit(m->data, local.name, &local, 1);
        mark(e->as.lambda.type, TERM, m, env);
        mark(e->as.lambda.body, TERM, m, &local);
        return;
      }
      case PATH: case PATHP:
        mark(e->as.path.type, ATOM, m, env);
        mark(e->as.path.from, ATOM, m, env);
        mark(e->as.path.to, ATOM, m, env);
        return;
      case CUBICAL: case TRANSPORT: case HCOMP:
        if (e->kind == CUBICAL) {
          mark(e->as.cube.first, TERM, m, env);
          if (e->as.cube.second) mark(e->as.cube.second, TERM, m, env);
          wall = e->as.cube.walls;
        } else {
          mark(e->as.comp.type, ATOM, m, env);
          wall = e->as.comp.walls;
        }
        for (; wall; wall = wall->next) {
          for (face = wall->face; face; face = face->next) {
            mark(face->dim, ATOM, m, env);
            mark(face->end, ATOM, m, env);
          }
          mark(wall->tube, TERM, m, env);
          if (wall->part) mark(wall->part, TERM, m, env);
        }
        if (e->kind == CUBICAL) {
          unsigned i;
          for (i = 0; i < 5 && e->as.cube.args[i]; i++)
            mark(e->as.cube.args[i], ATOM, m, env);
        } else mark(e->as.comp.base, ATOM, m, env);
        return;
      case QUOT:
        for (field = e->as.quot.fields; field; field = field->next)
          if (field->type) mark(field->type, TERM, m, env);
        mark(e->as.quot.observer, APPLICATION, m, env);
        return;
      case MAKE: case MULTIPLY: case CONTEXT: case FOLD:
      case PACK: case OBSERVE: case UNFOLD:
        mark(e->as.data.source, ATOM, m, env);
        if (e->as.data.target) mark(e->as.data.target, ATOM, m, env);
        for (clause = e->as.data.cases; clause; clause = clause->next)
          if (clause->body) mark(clause->body, TERM, m, env);
        for (clause = e->as.data.steps; clause; clause = clause->next)
          mark(clause->body, TERM, m, env);
        return;
      case NAME:
        if (m->visit) m->visit(m->data, e->at, env, 0);
        return;
      case NUMERIC:
        if (e->as.numeric.source) mark(e->as.numeric.source, ATOM, m, env);
        if (e->as.numeric.target) mark(e->as.numeric.target, ATOM, m, env);
        for (clause = e->as.numeric.entries; clause; clause = clause->next)
          mark(clause->body, TERM, m, env);
        return;
      case REFL: case NUMBER: return;
    }
  }
}

void syntax_marks(const Definition *d, unsigned char *omit, VisitName visit, void *data) {
  Marks m = {omit, visit, data};
  if (d->monoid) return;
  mark(d->type, TERM, &m, NULL);
  mark(d->value, TERM, &m, NULL);
}

static char separator(Token prev, Token t) {
  if (prev.kind == TOK_END) return 0;
  if (prev.kind == TOK_COMMENT || t.kind == TOK_DEF || t.kind == TOK_MONOID) return '\n';
  if (t.kind == TOK_COMMENT) return t.at.start.line == prev.at.start.line ? ' ' : '\n';
  if (prev.kind == TOK_LP || prev.kind == TOK_LBRACE || prev.kind == TOK_LS ||
      t.kind == TOK_RP || t.kind == TOK_RBRACE || t.kind == TOK_RS || t.kind == TOK_COMMA)
    return 0;
  return ' ';
}

char *format(Program *p, size_t *length) {
  const Definition *d;
  unsigned char *omit = calloc(p->length + 1, 1);
  char *out = malloc(SOURCE_CAP);
  size_t n = 0;
  Lexer in = lexer(p->source, p->length);
  Token prev = {0}, t;
  if (!omit || !out) {
    p->error.code = "OOM";
    p->error.message = "cannot allocate formatter buffers";
    p->error.hint = "free memory and retry";
    free(omit);
    free(out);
    return NULL;
  }
  for (d = p->first; d; d = d->next) syntax_marks(d, omit, NULL, NULL);
  for (;;) {
    size_t start, end;
    char sep;
    t = lex(&in);
    if (t.kind == TOK_END) break;
    start = t.at.start.offset;
    if (omit[start]) continue;
    end = t.at.end;
    if (t.kind == TOK_COMMENT) {
      while (end > start && (p->source[end - 1] == ' ' || p->source[end - 1] == '\t')) end--;
    }
    sep = separator(prev, t);
    /* Reserve the final LF before copying any part of this token. */
    if (end - start + (sep != 0) >= SOURCE_CAP - n) {
      p->error.code = "IO_SIZE";
      p->error.at = t.at.start;
      p->error.message = "canonical source would exceed 1 MiB";
      p->error.hint = "split the program into smaller files";
      free(omit);
      free(out);
      return NULL;
    }
    if (sep) out[n++] = sep;
    memcpy(out + n, p->source + start, end - start);
    n += end - start;
    prev = t;
  }
  if (n) out[n++] = '\n';
  free(omit);
  *length = n;
  return out;
}
