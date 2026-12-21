#include "front.h"
#include <stdlib.h>
#include <string.h>

/* Bump allocation keeps child pointers stable. A failed parse, including a
 * partially built definition, can be released without walking the tree. */
typedef union {
  Expr expr;
  Definition def;
  Field field;
  Wall wall;
  Face face;
  Number number;
  Row row;
  Letter letter;
  Relation relation;
  Clause clause;
} Item;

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
  return k == TOK_NAME || k == TOK_REFL || k == TOK_LP || k == TOK_NUMBER;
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
    e = node(s, t.kind == TOK_NAME ? NAME : t.kind == TOK_NUMBER ? NUMBER : REFL, t.at.start);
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

static int number(Parser *s, Span *at) {
  *at = s->tok.at;
  return expect(s, TOK_NUMBER, "expected a number", "write a decimal bound or index");
}

static int numbers(Parser *s, Number **tail) {
  do {
    Item *i = item(s);
    if (!i || !number(s, &i->number.at)) return 0;
    *tail = &i->number;
    tail = &i->number.next;
  } while (s->tok.kind == TOK_NUMBER);
  return 1;
}

static int table(Parser *s, Row **tail) {
  if (!expect(s, TOK_LBRACE, "expected {", "enclose the multiplication table in braces"))
    return 0;
  if (accept(s, TOK_RBRACE)) return 1;
  do {
    Item *i;
    if (s->tok.kind != TOK_NUMBER)
      return unexpected(s, "expected a table row", "write one or more numeric entries per row");
    i = item(s);
    if (!i || !numbers(s, &i->row.entries)) return 0;
    *tail = &i->row;
    tail = &i->row.next;
  } while (accept(s, TOK_COMMA));
  return expect(s, TOK_RBRACE, "expected a comma or }", "separate rows with commas");
}

static int word(Parser *s, Letter **tail) {
  do {
    Item *i = item(s);
    if (!i) return 0;
    i->letter.label = s->tok.at;
    if (!expect(s, TOK_NAME, "expected a label", "give both sides of the equation")) return 0;
    if (s->tok.kind == TOK_NUMBER && !number(s, &i->letter.index)) return 0;
    *tail = &i->letter;
    tail = &i->letter.next;
  } while (s->tok.kind == TOK_NAME);
  return 1;
}

static int relations(Parser *s, Relation **tail) {
  if (!accept(s, TOK_WHERE)) return 1;
  if (!expect(s, TOK_LBRACE, "expected {", "enclose equations in braces")) return 0;
  do {
    Item *i = item(s);
    if (!i || !word(s, &i->relation.left) ||
        !expect(s, TOK_EQ, "expected =", "separate the two sides of an equation") ||
        !word(s, &i->relation.right)) return 0;
    *tail = &i->relation;
    tail = &i->relation.next;
  } while (accept(s, TOK_COMMA));
  return expect(s, TOK_RBRACE, "expected a comma or }", "separate equations with commas");
}

static int clauses(Parser *s, unsigned depth, Clause **tail, int path_only) {
  if (!expect(s, TOK_LBRACE, "expected {", "enclose the labels in braces")) return 0;
  if (accept(s, TOK_RBRACE)) return 1;
  do {
    Item *i = item(s);
    if (!i) return 0;
    i->clause.label = s->tok.at;
    if (!expect(s, TOK_NAME, "expected a label", "use a signature label")) return 0;
    if (!path_only) {
      if (!expect(s, TOK_BODY, "expected =>", "write label => term") || !room(s, depth)) return 0;
      i->clause.body = term(s, depth + 1);
      if (!i->clause.body) return 0;
    }
    *tail = &i->clause;
    tail = &i->clause.next;
  } while (accept(s, TOK_COMMA));
  return expect(s, TOK_RBRACE, "expected a comma or }", "separate labels with commas");
}

static Expr *operation(Parser *s, unsigned depth, ExprKind kind) {
  Expr *e = node(s, kind, s->tok.at.start);
  if (!e) return NULL;
  advance(s);
  e->as.data.source = atom(s, depth);
  if (!e->as.data.source) return NULL;
  if (kind == MAKE) {
    e->as.data.label = s->tok.at;
    if (!expect(s, TOK_NAME, "expected a label", "write make Q label")) return NULL;
  } else if (kind == CONTEXT) {
    if (!number(s, &e->as.data.left) || !number(s, &e->as.data.right)) return NULL;
  } else if (kind != MULTIPLY) {
    if (kind == FOLD || kind == UNFOLD) {
      e->as.data.target = atom(s, depth);
      if (!e->as.data.target) return NULL;
    }
    if (!clauses(s, depth, &e->as.data.cases, kind == OBSERVE)) return NULL;
    if (kind == UNFOLD && !clauses(s, depth, &e->as.data.steps, 0)) return NULL;
  }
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
    if (accept(s, TOK_ARITY) && !number(s, &f->arity)) return 0;
    if (s->tok.kind == TOK_COLON) {
      if (!room(s, depth)) return 0;
      advance(s);
      f->type = term(s, depth + 1);
      if (!f->type) return 0;
    }
    if (accept(s, TOK_BODY) && !numbers(s, &f->images)) return 0;
    f->at.end = s->end;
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
  e->as.quot.start = s->tok.at.start;
  e->as.quot.dual = accept(s, TOK_COCELL);
  if (!e->as.quot.dual && !expect(s, TOK_CELL, "expected cell or cocell", "choose a signature kind"))
    return NULL;
  if (!expect(s, TOK_LBRACE, "expected {", "enclose the signature fields in braces") ||
      !fields(s, depth, &e->as.quot.fields) ||
      !relations(s, &e->as.quot.relations) ||
      !expect(s, TOK_RP, "expected )", "close the signature before by") ||
      !expect(s, TOK_BY, "expected by", "write by followed by the observer")) return NULL;
  e->as.quot.observer = application(s, depth);
  if (!e->as.quot.observer) return NULL;
  e->at.end = s->end;
  return e;
}

static int walls(Parser *s, unsigned depth, Wall **tail, int parts) {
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
    if (parts) {
      if (!expect(s, TOK_COLON, "expected : before the partial element",
                  "write an equivalence followed by : and a term")) return 0;
      w->part = term(s, depth + 1);
      if (!w->part) return 0;
    }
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
       !walls(s, depth, &e->as.comp.walls, 0))) return NULL;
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

static int numeric_head(Parser look, NumericForm *form) {
  static const struct { const char *name; NumericForm form; } forms[] = {
    {"Fx", FX_TYPE}, {"fx", FX_LITERAL}, {"fxAdd", FX_ADD}, {"fxSub", FX_SUB},
    {"fxMul", FX_MUL}, {"fxDiv", FX_DIV}, {"fxNeg", FX_NEG}, {"fxMax", FX_MAX},
    {"fxLt", FX_LT}, {"fxEq", FX_EQ}, {"fxLookup", FX_LOOKUP},
    {"Axis", AXIS_TYPE}, {"coord", COORD}, {"Tensor", TENSOR_TYPE},
    {"tensor", TENSOR_LITERAL}, {"tensorAt", TENSOR_AT}, {"weights", WEIGHTS},
    {"dequant", DEQUANT}, {"fxLookupD", FX_LOOKUP_D}, {"grad", GRAD}
  };
  Span word = look.tok.at;
  size_t i, n = word.end - word.start.offset;
  advance(&look);
  if (look.tok.kind != TOK_LS && look.tok.kind != TOK_STRING) return 0;
  for (i = 0; i < sizeof(forms)/sizeof(forms[0]); i++) {
    if (n == strlen(forms[i].name) &&
        !memcmp(look.in.source + word.start.offset, forms[i].name, n)) {
      *form = forms[i].form;
      return (*form == WEIGHTS) == (look.tok.kind == TOK_STRING);
    }
  }
  return 0;
}

static int dimensions(Parser *s, Number **tail) {
  do {
    Item *item_ptr = item(s);
    if (!item_ptr) return 0;
    item_ptr->number.at = s->tok.at;
    if (!expect(s, TOK_NUMBER, "expected a dimension",
                "supply a nonempty comma-separated shape")) return 0;
    *tail = &item_ptr->number;
    tail = &item_ptr->number.next;
  } while (accept(s, TOK_COMMA));
  return 1;
}

static int entries(Parser *s, unsigned depth, Clause **tail) {
  if (!expect(s, TOK_LBRACE, "expected {", "write the tensor entries in braces")) return 0;
  if (accept(s, TOK_RBRACE)) return 1;
  if (!room(s, depth)) return 0;
  do {
    Item *i = item(s);
    if (!i) return 0;
    i->clause.body = term(s, depth + 1);
    if (!i->clause.body) return 0;
    *tail = &i->clause;
    tail = &i->clause.next;
  } while (accept(s, TOK_COMMA));
  return expect(s, TOK_RBRACE, "expected a comma or }", "close the tensor entries");
}

static Expr *numeric(Parser *s, unsigned depth, NumericForm form) {
  Expr *e = node(s, NUMERIC, s->tok.at.start);
  if (!e) return NULL;
  e->as.numeric.form = form;
  advance(s);
  if (form == WEIGHTS) {
    e->as.numeric.literal = s->tok.at;
    advance(s);
  } else {
    advance(s); /* numeric_head checked the opening bracket. */
    if (form == FX_TYPE || form == TENSOR_TYPE || form == AXIS_TYPE || form == COORD) {
      if (!dimensions(s, &e->as.numeric.dims)) return NULL;
    } else {
      e->as.numeric.source = atom(s, depth);
      if (!e->as.numeric.source) return NULL;
      if (form == FX_LT || form == FX_EQ) {
        if (!expect(s, TOK_COMMA, "expected a comparison result type",
                    "write the scalar and Boolean types separated by a comma")) return NULL;
        e->as.numeric.target = atom(s, depth);
        if (!e->as.numeric.target) return NULL;
      }
    }
    if (!expect(s, TOK_RS, "expected ]", "close the numeric parameters")) return NULL;
    if (form == FX_LITERAL || form == FX_DIV || form == FX_LOOKUP ||
        form == FX_LOOKUP_D || form == COORD) {
      e->as.numeric.literal = s->tok.at;
      /* Preserve an identifier as a nonliteral for the division diagnostic.
       * A name is never evaluated to decide whether a divisor is admissible. */
      if (!accept(s, TOK_SIGNED) && !accept(s, TOK_NUMBER) &&
          !(form == FX_DIV && accept(s, TOK_NAME))) {
        unexpected(s, "expected an integer literal", "write a signed decimal integer");
        return NULL;
      }
      if ((form == FX_LOOKUP || form == FX_LOOKUP_D) && !number(s, &e->as.numeric.step))
        return NULL;
    } else if (form == TENSOR_TYPE && s->tok.kind == TOK_STRING) {
      e->as.numeric.literal = s->tok.at;
      advance(s);
    } else if (form == TENSOR_TYPE || form == DEQUANT || form == GRAD) {
      e->as.numeric.target = atom(s, depth);
      if (!e->as.numeric.target) return NULL;
    } else if (form == TENSOR_LITERAL && !entries(s, depth, &e->as.numeric.entries))
      return NULL;
  }
  e->at.end = s->end;
  return e;
}

static int cube_head(Parser look, CubicalForm *form) {
  static const struct { const char *name; CubicalForm form; } forms[] = {
    {"Tw", TW_SORT}, {"left", TW_LEFT}, {"right", TW_RIGHT}, {"swap", TW_SWAP},
    {"TwPath", TW_PATH}, {"TwPathP", TW_PATHP}, {"twist", TW_PAIR},
    {"Equiv", EQ_TYPE}, {"equiv", EQ_MAKE}, {"idEquiv", EQ_ID},
    {"forward", EQ_FORWARD}, {"inverse", EQ_INVERSE}, {"section", EQ_SECTION},
    {"retract", EQ_RETRACT}, {"coherence", EQ_COHERENCE}, {"pathEquiv", EQ_LINE},
    {"ua", EQ_UA}, {"Glue", GL_TYPE}, {"glue", GL_INTRO}, {"unglue", GL_ELIM},
    {"isProp", IS_PROP}, {"Trunc", TRUNCATION}, {"squash", SQUASH}
  };
  Span word = look.tok.at;
  size_t i, n = word.end - word.start.offset;
  advance(&look);
  if (look.tok.kind != TOK_LS) return 0;
  for (i = 0; i < sizeof(forms)/sizeof(forms[0]); i++) {
    if (n == strlen(forms[i].name) &&
        !memcmp(look.in.source + word.start.offset, forms[i].name, n)) {
      *form = forms[i].form;
      return 1;
    }
  }
  return 0;
}

static Expr *cubical(Parser *s, unsigned depth, CubicalForm form) {
  Expr *e = node(s, CUBICAL, s->tok.at.start);
  unsigned count = 0, i;
  if (!e || !room(s, depth)) return NULL;
  e->as.cube.form = form;
  advance(s);
  advance(s);
  e->as.cube.first = term(s, depth + 1);
  if (!e->as.cube.first) return NULL;
  if (form == EQ_TYPE || form == EQ_MAKE || form == TRUNCATION || form == SQUASH) {
    if (!expect(s, TOK_COMMA, "expected a comma", form == TRUNCATION || form == SQUASH ?
                "supply the proposition witness after the type" : "separate the two endpoint types"))
      return NULL;
    e->as.cube.second = term(s, depth + 1);
    if (!e->as.cube.second) return NULL;
  }
  if (!expect(s, TOK_RS, "expected ]", "close the cubical arguments")) return NULL;
  if (form == GL_TYPE || form == GL_INTRO || form == GL_ELIM) {
    if (!expect(s, TOK_LBRACE, "expected {", "enclose the Glue charts in braces") ||
        !walls(s, depth, &e->as.cube.walls, form == GL_INTRO)) return NULL;
    count = form == GL_TYPE ? 0 : 1;
  } else if (form == TW_PATH || form == TW_PATHP || form == TW_PAIR || form == SQUASH) count = 2;
  else if (form == EQ_MAKE) count = 5;
  for (i = 0; i < count; i++) {
    e->as.cube.args[i] = atom(s, depth);
    if (!e->as.cube.args[i]) return NULL;
  }
  e->at.end = s->end;
  return e;
}

static Expr *term(Parser *s, unsigned depth) {
  Expr *e;
  NumericForm form;
  CubicalForm cube;
  if (s->tok.kind == TOK_LP && starts_pi(*s)) return binder(s, depth, PI);
  switch (s->tok.kind) {
    case TOK_FUN: return binder(s, depth, LAMBDA);
    case TOK_QUOT: e = quotient(s, depth); break;
    case TOK_MAKE: e = operation(s, depth, MAKE); break;
    case TOK_MULTIPLY: e = operation(s, depth, MULTIPLY); break;
    case TOK_CONTEXT: e = operation(s, depth, CONTEXT); break;
    case TOK_FOLD: e = operation(s, depth, FOLD); break;
    case TOK_PACK: e = operation(s, depth, PACK); break;
    case TOK_OBSERVE: e = operation(s, depth, OBSERVE); break;
    case TOK_UNFOLD: e = operation(s, depth, UNFOLD); break;
    case TOK_PATH: case TOK_PATHP: e = path(s, depth); break;
    case TOK_TRANSPORT: case TOK_HCOMP: e = kan(s, depth); break;
    default:
      if (s->tok.kind == TOK_NAME && numeric_head(*s, &form)) e = numeric(s, depth, form);
      else if (s->tok.kind == TOK_NAME && cube_head(*s, &cube)) e = cubical(s, depth, cube);
      else e = application(s, depth);
      break;
  }
  if (!e || s->tok.kind != TOK_ARROW) return e;
  if (!room(s, depth)) return NULL;
  advance(s);
  return binary(s, ARROW, e, term(s, depth + 1));
}

static Role marker(Parser *s) {
  const char *name = s->program->source + s->name.start.offset;
  size_t n = s->name.end - s->name.start.offset;
  if (n == 4 && !memcmp(name, "test", n)) return TEST;
  if (n == 8 && !memcmp(name, "contract", n)) return CONTRACT;
  if (n == 5 && !memcmp(name, "proof", n)) return PROOF;
  return ORDINARY;
}

static Definition *definition(Parser *s) {
  Position start = s->tok.at.start;
  Item *i;
  Definition *d;
  int monoid = accept(s, TOK_MONOID);
  const char *hint = monoid ? "write monoid name := {rows}" : "write def name : type := term";
  s->name = (Span){0};
  if (!monoid && !expect(s, TOK_DEF, "expected def or monoid",
                         "start the declaration with def or monoid")) return NULL;
  if (s->tok.kind != TOK_NAME) {
    unexpected(s, monoid ? "expected a monoid name" : "expected a definition name", hint);
    return NULL;
  }
  s->name = s->tok.at;
  advance(s);
  i = item(s);
  if (!i) return NULL;
  d = &i->def;
  d->at.start = start;
  /* A marker is contextual. "def test : ..." still declares test. */
  if (!monoid && s->tok.kind == TOK_NAME && (d->role = marker(s)) != ORDINARY) {
    s->name = s->tok.at;
    advance(s);
  }
  d->name = s->name;
  d->monoid = monoid;
  if (monoid) {
    if (!expect(s, TOK_ASSIGN, "expected :=", hint) || !table(s, &d->rows)) return NULL;
  } else {
    if (!expect(s, TOK_COLON, "expected :", hint)) return NULL;
    d->type = term(s, 0);
    if (!d->type || !expect(s, TOK_ASSIGN, "expected :=", hint)) return NULL;
    d->value = term(s, 0);
    if (!d->value) return NULL;
  }
  if (s->tok.kind != TOK_END && s->tok.kind != TOK_DEF && s->tok.kind != TOK_MONOID) {
    unexpected(s, "expected def, monoid or end of file",
               "start the next declaration with def or monoid");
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
