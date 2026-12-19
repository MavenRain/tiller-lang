/* Check the tree independently of the formatter and its golden files. */
#include "../src/front.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(int ok, const char *label) {
  if (!ok) {
    fprintf(stderr, "AST: %s\n", label);
    exit(1);
  }
}

static char source[8192];

static int spells(Span s, const char *want) {
  return s.end == s.start.offset + strlen(want) && s.end <= sizeof(source) &&
         memcmp(source + s.start.offset, want, strlen(want)) == 0;
}

static void load(Program *p, const char *file) {
  size_t n;
  FILE *in = fopen(file, "rb");
  check(in != NULL, "read fixture");
  n = fread(source, 1, sizeof(source), in);
  check(n < sizeof(source) && !ferror(in), "complete fixture");
  fclose(in);
  parse(p, source, n);
}

static void binders(void) {
  Program p;
  Expr *e;
  Wall *w;
  load(&p, "test/s2/binders.tl");
  check(!p.error.code && p.parsed == 1 && p.first, "dependent program");
  e = p.first->type;
  check(e->kind == PI && spells(e->as.lambda.name, "X"), "outer Pi");
  e = e->as.lambda.body;
  check(e->kind == PI && e->as.lambda.type->kind == ARROW &&
        e->as.lambda.body->kind == PI, "dependent binder scope");
  e = e->as.lambda.body->as.lambda.body;
  check(e->kind == PATHP && e->as.path.type->kind == GROUP &&
        e->as.path.type->as.group->kind == LAMBDA, "path family");
  e = p.first->value;
  while (e->kind == LAMBDA) e = e->as.lambda.body;
  check(e->kind == HCOMP && spells(e->as.comp.base->at, "(u j)"), "composition cap");
  w = e->as.comp.walls;
  check(w && !w->next && w->tube->kind == LAMBDA && w->face && !w->face->next &&
        spells(w->face->dim->at, "(i)") && spells(w->face->end->at, "i1"), "face and tube");
  free_program(&p);
}

int main(void) {
  Program p;
  Definition *d;
  Field *f;
  Expr *e;
  size_t n;
  load(&p, "test/s1/syntax.tl");
  check(!p.error.code && p.parsed == 9, "complete program");
  n = 0;
  for (d = p.first; d; d = d->next) {
    check(d->type && d->value && n < p.parsed, "complete definition");
    n++;
  }
  check(n == p.parsed, "definition list length");
  d = p.first;
  check(d && d->at.start.line == 2 && d->at.start.col == 1 &&
        spells(d->name, "Parity") && spells(d->at, "def  Parity:Type:=quot(cell{even,odd})by Toggle"),
        "definition and name spans");
  e = d->value;
  check(e->kind == QUOT && !e->as.quot.dual && e->as.quot.observer &&
        spells(e->as.quot.observer->at, "Toggle"),
        "cell and observer");
  d = d->next;
  e = d->value;
  check(e->kind == QUOT && e->as.quot.observer && e->as.quot.observer->kind == APPLY &&
        spells(e->as.quot.observer->at, "Sat N"), "observer application");
  d = d->next;
  e = d->value;
  check(e->kind == QUOT && e->as.quot.dual, "cocell");
  f = e->as.quot.fields;
  check(f && f->next && f->next->next && !f->next->next->next, "three cocell fields");
  f = f->next->next;
  check(f->type && spells(f->at, "at: Index -> Parity") && f->type->kind == ARROW,
        "typed field span");
  d = d->next->next;
  e = d->type;
  check(e->kind == ARROW && e->as.binary.left && e->as.binary.right &&
        e->as.binary.left->kind == GROUP && e->as.binary.right->kind == ARROW,
        "right associative arrow");
  e = d->value;
  check(e->kind == LAMBDA && spells(e->as.lambda.name, "read"), "outer binder");
  e = e->as.lambda.body;
  check(e && e->kind == LAMBDA && e->as.lambda.body &&
        e->as.lambda.body->kind == APPLY && spells(e->as.lambda.body->at, "read x"), "lambda scope");
  d = d->next->next;
  e = d->type;
  check(e->kind == PATH && e->as.path.type && e->as.path.from && e->as.path.to &&
        spells(e->as.path.type->at, "(Path A x x)") &&
        e->as.path.from->kind == REFL && e->as.path.to->kind == REFL && d->value->kind == REFL,
        "path endpoints");
  free_program(&p);
  binders();
  return 0;
}
