#include "front.h"
#include <stdlib.h>

/* Bump allocation keeps child pointers stable. A failed parse, including a
 * partially built definition, can be released without walking the tree. */
typedef union { Expr expr; Definition def; Field field; Wall wall; Face face; } Item;

struct Page {
  struct Page *prev;
  size_t used;
  Item items[256];
};

void free_program(Program *p) {
  while (p->pages) {
    struct Page *page = p->pages;
    p->pages = page->prev;
    free(page);
  }
}

typedef struct {
  Lexer in;
  Token tok;
  size_t end; /* exclusive end of the last consumed token, before trivia */
  Span name;
  Program *program;
} Parser;

static void fail(Parser *s, const char *code, const char *message, const char *hint) {
  Diagnostic *e = &s->program->error;
  if (e->code) return;
  e->code = code;
  e->name = s->name;
  e->at = s->tok.at.start;
  e->message = message;
  e->hint = hint;
}

static Item *item(Parser *s) {
  struct Page *page = s->program->pages;
  if (!page || page->used == sizeof(page->items) / sizeof(page->items[0])) {
    page = calloc(1, sizeof(*page));
    if (!page) {
      fail(s, "OOM", "cannot allocate syntax tree", "split the source file");
      return NULL;
    }
    page->prev = s->program->pages;
    s->program->pages = page;
  }
  return &page->items[page->used++];
}

static Expr *node(Parser *s, ExprKind kind, Position start) {
  Item *i = item(s);
  if (!i) return NULL;
  i->expr.kind = kind;
  i->expr.at.start = start;
  return &i->expr;
}

static void advance(Parser *s) {
  s->end = s->tok.at.end;
  do {
    s->tok = lex(&s->in);
  } while (s->tok.kind == TOK_COMMENT);
}

static int accept(Parser *s, TokenKind kind) {
  if (s->tok.kind != kind) return 0;
  advance(s);
  return 1;
}

static int unexpected(Parser *s, const char *message, const char *hint) {
  if (s->tok.kind == TOK_BAD)
    fail(s, "LEX_CHAR", "unexpected source byte",
         "use an ASCII name, punctuation from docs/SYNTAX.md or a -- comment");
  else
    fail(s, "PARSE_EXPECT", message, hint);
  return 0;
}

static int expect(Parser *s, TokenKind k, const char *message, const char *hint) {
  return accept(s, k) || unexpected(s, message, hint);
}

static int room(Parser *s, unsigned depth) {
  if (depth < NESTING_CAP) return 1;
  fail(s, "PARSE_DEPTH", "term nesting exceeds 128 levels", "split the term into smaller definitions");
  return 0;
}

static Expr *term(Parser *s, unsigned depth);

static int starts_atom(TokenKind k) {
  return k == TOK_NAME || k == TOK_REFL || k == TOK_LP;
}

static Expr *atom(Parser *s, unsigned depth) {
  Token t = s->tok;
  Expr *e;
  if (!starts_atom(t.kind)) {
    unexpected(s, "expected an atom", "write a name, refl or a parenthesized term");
    return NULL;
  }
  if (t.kind == TOK_LP) {
    if (!room(s, depth)) return NULL;
    advance(s);
    e = node(s, GROUP, t.at.start);
    if (!e) return NULL;
    e->as.group = term(s, depth + 1);
    if (!e->as.group || !expect(s, TOK_RP, "expected )", "close the parenthesized term"))
      return NULL;
  } else {
    advance(s);
    e = node(s, t.kind == TOK_NAME ? NAME : REFL, t.at.start);
    if (!e) return NULL;
  }
  e->at.end = s->end;
  return e;
}

static Expr *binary(Parser *s, ExprKind kind, Expr *left, Expr *right) {
  Expr *e;
  if (!right) return NULL;
  e = node(s, kind, left->at.start);
  if (!e) return NULL;
  e->as.binary.left = left;
  e->as.binary.right = right;
  e->at.end = right->at.end;
  return e;
}

static Expr *application(Parser *s, unsigned depth) {
  Expr *e = atom(s, depth);
  while (e && starts_atom(s->tok.kind)) e = binary(s, APPLY, e, atom(s, depth));
  return e;
}

static Expr *path(Parser *s, unsigned depth) {
  Expr *e = node(s, s->tok.kind == TOK_PATH ? PATH : PATHP, s->tok.at.start);
  if (!e) return NULL;
  advance(s);
  e->as.path.type = atom(s, depth);
  if (!e->as.path.type) return NULL;
  e->as.path.from = atom(s, depth);
  if (!e->as.path.from) return NULL;
  e->as.path.to = atom(s, depth);
  if (!e->as.path.to) return NULL;
  e->at.end = s->end;
  return e;
}

static int fields(Parser *s, unsigned depth, Field **tail) {
  if (accept(s, TOK_RBRACE)) return 1;
  do {
    Span name = s->tok.at;
    Item *i;
    Field *f;
    if (!expect(s, TOK_NAME, "expected a field name", "write a name or name : type between commas"))
      return 0;
    i = item(s);
    if (!i) return 0;
    f = &i->field;
    f->at = f->name = name;
    if (s->tok.kind == TOK_COLON) {
      if (!room(s, depth)) return 0;
      advance(s);
      f->type = term(s, depth + 1);
      if (!f->type) return 0;
      f->at.end = s->end;
    }
    *tail = f;
    tail = &f->next;
  } while (accept(s, TOK_COMMA));
  return expect(s, TOK_RBRACE, "expected a comma or }", "separate fields with commas and close the signature");
}

static Expr *quotient(Parser *s, unsigned depth) {
  Expr *e = node(s, QUOT, s->tok.at.start);
  if (!e) return NULL;
  advance(s);
  if (!expect(s, TOK_LP, "expected (", "write quot (cell {...}) by M or quot (cocell {...}) by M"))
    return NULL;
  e->as.quot.dual = accept(s, TOK_COCELL);
  if (!e->as.quot.dual && !expect(s, TOK_CELL, "expected cell or cocell", "choose a signature kind"))
    return NULL;
  if (!expect(s, TOK_LBRACE, "expected {", "enclose the signature fields in braces") ||
      !fields(s, depth, &e->as.quot.fields) ||
      !expect(s, TOK_RP, "expected )", "close the signature before by") ||
      !expect(s, TOK_BY, "expected by", "write by followed by the observer")) return NULL;
  e->as.quot.observer = application(s, depth);
  if (!e->as.quot.observer) return NULL;
  e->at.end = s->end;
  return e;
}

static int walls(Parser *s, unsigned depth, Wall **tail) {
  if (accept(s, TOK_RBRACE)) return 1;
  if (!room(s, depth)) return 0;
  do {
    Item *i = item(s);
    Wall *w;
    Face **face;
    if (!i) return 0;
    w = &i->wall;
    face = &w->face;
    do {
      i = item(s);
      if (!i) return 0;
      *face = &i->face;
      i->face.dim = atom(s, depth);
      if (!i->face.dim || !expect(s, TOK_EQ, "expected =", "write a dimension = i0 or i1"))
        return 0;
      i->face.end = atom(s, depth);
      if (!i->face.end) return 0;
      face = &i->face.next;
    } while (accept(s, TOK_AND));
    if (!expect(s, TOK_BODY, "expected =>", "write a face followed by => and a tube"))
      return 0;
    w->tube = term(s, depth + 1);
    if (!w->tube) return 0;
    *tail = w;
    tail = &w->next;
  } while (accept(s, TOK_COMMA));
  return expect(s, TOK_RBRACE, "expected a comma or }", "separate walls with commas and close the system");
}

static Expr *kan(Parser *s, unsigned depth) {
  Expr *e = node(s, s->tok.kind == TOK_HCOMP ? HCOMP : TRANSPORT, s->tok.at.start);
  if (!e) return NULL;
  advance(s);
  e->as.comp.type = atom(s, depth);
  if (!e->as.comp.type) return NULL;
  if (e->kind == HCOMP &&
      (!expect(s, TOK_LBRACE, "expected {", "enclose the walls in braces") ||
       !walls(s, depth, &e->as.comp.walls))) return NULL;
  e->as.comp.base = atom(s, depth);
  if (!e->as.comp.base) return NULL;
  e->at.end = s->end;
  return e;
}

/* Look through comments without consuming a parenthesized domain. */
static int starts_pi(Parser look) {
  return accept(&look, TOK_LP) && accept(&look, TOK_NAME) && look.tok.kind == TOK_COLON;
}

static Expr *binder(Parser *s, unsigned depth, ExprKind kind) {
  const char *hint = kind == PI ? "write (x : A) -> B" : "write fun (x : A) => body";
  Expr *e;
  if (!room(s, depth)) return NULL;
  e = node(s, kind, s->tok.at.start);
  if (!e) return NULL;
  if (kind == LAMBDA) advance(s);
  if (!expect(s, TOK_LP, "expected (", hint)) return NULL;
  e->as.lambda.name = s->tok.at;
  if (!expect(s, TOK_NAME, "expected a binder name", hint) ||
      !expect(s, TOK_COLON, "expected :", hint)) return NULL;
  e->as.lambda.type = term(s, depth + 1);
  if (!e->as.lambda.type || !expect(s, TOK_RP, "expected )", hint)) return NULL;
  if (kind == PI) {
    if (!expect(s, TOK_ARROW, "expected ->", hint)) return NULL;
  } else if (!expect(s, TOK_BODY, "expected =>", hint)) return NULL;
  e->as.lambda.body = term(s, depth + 1);
  if (!e->as.lambda.body) return NULL;
  e->at.end = s->end;
  return e;
}

static Expr *term(Parser *s, unsigned depth) {
  Expr *e;
  if (s->tok.kind == TOK_LP && starts_pi(*s)) return binder(s, depth, PI);
  switch (s->tok.kind) {
    case TOK_FUN: return binder(s, depth, LAMBDA);
    case TOK_QUOT: e = quotient(s, depth); break;
    case TOK_PATH: case TOK_PATHP: e = path(s, depth); break;
    case TOK_TRANSPORT: case TOK_HCOMP: e = kan(s, depth); break;
    default: e = application(s, depth); break;
  }
  if (!e || s->tok.kind != TOK_ARROW) return e;
  if (!room(s, depth)) return NULL;
  advance(s);
  return binary(s, ARROW, e, term(s, depth + 1));
}

static Definition *definition(Parser *s) {
  const char *hint = "write def name : type := term";
  Position start = s->tok.at.start;
  Item *i;
  Definition *d;
  s->name = (Span){0};
  if (!expect(s, TOK_DEF, "expected def", hint)) return NULL;
  if (s->tok.kind != TOK_NAME) {
    unexpected(s, "expected a definition name", hint);
    return NULL;
  }
  s->name = s->tok.at;
  advance(s);
  if (!expect(s, TOK_COLON, "expected :", hint)) return NULL;
  i = item(s);
  if (!i) return NULL;
  d = &i->def;
  d->at.start = start;
  d->name = s->name;
  d->type = term(s, 0);
  if (!d->type || !expect(s, TOK_ASSIGN, "expected :=", hint)) return NULL;
  d->value = term(s, 0);
  if (!d->value) return NULL;
  if (s->tok.kind != TOK_END && s->tok.kind != TOK_DEF) {
    unexpected(s, "expected def or end of file", "start the next definition with def");
    return NULL;
  }
  d->at.end = s->end;
  return d;
}

void parse(Program *p, const char *source, size_t length) {
  Parser s = {0};
  Definition **tail = &p->first;
  *p = (Program){0};
  p->source = source;
  p->length = length;
  s.program = p;
  s.in = lexer(source, length);
  advance(&s);
  while (s.tok.kind != TOK_END) {
    Definition *d = definition(&s);
    if (!d) return;
    *tail = d;
    tail = &d->next;
    p->parsed++;
  }
}
