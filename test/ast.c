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

static void finite_syntax(void) {
  Program p;
  Definition *d;
  Expr *e;
  Field *field;
  Relation *rel;
  Clause *c;
  load(&p, "test/s3/layout.tl");
  d = p.first;
  check(!p.error.code && p.parsed == 9 && d && d->monoid && spells(d->name, "Join"),
        "monoid declaration");
  check(d->rows && d->rows->next && !d->rows->next->next &&
        d->rows->entries->next && spells(d->rows->entries->next->at, "1"), "table rows");
  d = d->next;
  e = d->value;
  check(e->kind == QUOT && spells(e->as.quot.observer->at, "(Join)"), "named observer");
  field = e->as.quot.fields->next;
  rel = e->as.quot.relations;
  check(field && spells(field->at, "raise arity 1=>1") && spells(field->arity, "1") &&
        field->images && spells(field->images->at, "1"), "generator arity and image");
  check(rel && rel->left->next && !rel->left->next->next &&
        spells(rel->left->next->label, "raise") && spells(rel->right->label, "raise"),
        "history equation");
  d = d->next;
  check(d->value->kind == MAKE && spells(d->value->as.data.label, "low"), "constructor");
  d = d->next->next;
  e = d->value->as.quot.observer;
  check(e->kind == APPLY && e->as.binary.right->kind == NUMBER, "depth");
  d = d->next;
  check(d->value->kind == PACK && d->value->as.data.cases->body->kind == GROUP, "record");
  d = d->next;
  check(d->value->kind == OBSERVE && !d->value->as.data.cases->body, "test path");
  d = d->next;
  c = d->value->as.data.cases;
  check(d->value->kind == FOLD && c && c->next && !c->next->next &&
        spells(c->next->label, "raise") && spells(c->next->body->at, "raise"), "fold clauses");
  free_program(&p);
  load(&p, "test/s3/query-tree.tl");
  check(!p.error.code && p.parsed == 16, "query tree");
  for (d = p.first; d && !spells(d->name, "view"); d = d->next) {}
  check(d && d->value->kind == UNFOLD && d->value->as.data.steps &&
        spells(d->value->as.data.steps->body->at, "transition"), "continuation");
  e = d->next->value;
  check(e->kind == OBSERVE && e->as.data.cases->next &&
        !e->as.data.cases->next->next, "two tests");
  free_program(&p);
}

static void numeric_syntax(void) {
  Program p;
  Definition *d;
  Number *n;
  Expr *e;
  Clause *c;
  load(&p, "test/s5/floats.tl");
  check(!p.error.code && p.parsed == 16 && p.first, "numeric declarations");
  d = p.first;
  e = d->value;
  check(e->kind == NUMERIC && e->as.numeric.form == FX_TYPE, "Fx form");
  n = e->as.numeric.dims;
  check(n && n->next && !n->next->next && spells(n->at, "16") && spells(n->next->at, "8"),
        "bit width and fractional bits");
  d = d->next->next->next->next;
  e = d->value;
  check(e->kind == NUMERIC && e->as.numeric.form == TENSOR_TYPE &&
        spells(e->as.numeric.literal, "\"F32\""), "tensor storage encoding");
  n = e->as.numeric.dims;
  check(n && n->next && !n->next->next && spells(n->at, "2") && spells(n->next->at, "4"),
        "shape in file order");
  e = d->next->value;
  check(e->kind == NUMERIC && e->as.numeric.form == WEIGHTS &&
        spells(e->as.numeric.literal, "\"blk.0.f32\""), "weight name");
  e = d->next->next->next->next->value;
  check(e->kind == LAMBDA && e->as.lambda.body->kind == NUMERIC, "open dequantization");
  e = e->as.lambda.body;
  check(e->as.numeric.form == DEQUANT && spells(e->as.numeric.source->at, "F") &&
        spells(e->as.numeric.target->at, "w"), "dequant operands");
  free_program(&p);

  load(&p, "test/s5/shape.tl");
  check(!p.error.code && p.parsed == 18, "shaped declarations");
  d = p.first;
  while (d && !spells(d->name, "cube")) d = d->next;
  check(d && d->value->kind == NUMERIC && d->value->as.numeric.form == TENSOR_LITERAL,
        "typed tensor literal");
  c = d->value->as.numeric.entries;
  check(c && c->next && !c->next->next && c->body->kind == NUMERIC &&
        spells(c->body->as.numeric.literal, "-8") && spells(c->next->body->at, "fx [F] 8"),
        "signed entries and source spans");
  free_program(&p);
}

static void gradient_syntax(void) {
  Program p;
  Definition *d;
  Expr *e;
  load(&p, "test/s8/analytic.tl");
  check(!p.error.code && p.parsed == 19, "gradient declarations");
  for (d = p.first; d && !spells(d->name, "reverse"); d = d->next) {}
  check(d && d->value->kind == NUMERIC, "gradient term");
  e = d->value;
  check(e->as.numeric.form == GRAD && spells(e->at, "grad [V] f") &&
        spells(e->as.numeric.source->at, "V") && spells(e->as.numeric.target->at, "f"),
        "gradient domain and function");
  free_program(&p);
  load(&p, "test/s8/distinct.tl");
  check(!p.error.code && p.parsed == 13, "paired lookup declarations");
  for (d = p.first; d && !spells(d->name, "lookup"); d = d->next) {}
  check(d && d->value->kind == NUMERIC, "paired lookup term");
  e = d->value;
  check(e->as.numeric.form == FX_LOOKUP_D && spells(e->at, "fxLookupD [Table] 0 1") &&
        spells(e->as.numeric.source->at, "Table") && spells(e->as.numeric.literal, "0") &&
        spells(e->as.numeric.step, "1"), "paired lookup type, origin and step");
  free_program(&p);
}

static Expr *body(Program *p, const char *name) {
  Definition *d;
  Expr *e;
  for (d = p->first; d && !spells(d->name, name); d = d->next) {}
  check(!p->error.code && d && d->value, name);
  e = d->value;
  while (e->kind == LAMBDA) e = e->as.lambda.body;
  return e;
}

static void cubical_syntax(void) {
  Program p;
  Expr *e;
  Wall *w;
  load(&p, "test/s11/twisted.tl");
  e = body(&p, "identity");
  check(e->kind == CUBICAL && e->as.cube.form == TW_PAIR &&
        spells(e->as.cube.first->at, "M") && !e->as.cube.second &&
        spells(e->as.cube.args[0]->at, "(fun (i : I) => left [i])") &&
        spells(e->as.cube.args[1]->at, "(fun (i : I) => right [i])") &&
        !e->as.cube.args[2], "common midpoint and legs");
  e = body(&p, "flipped");
  check(e->kind == CUBICAL && e->as.cube.form == TW_SWAP &&
        spells(e->as.cube.first->at, "asymmetric"), "swap operand");
  free_program(&p);
  load(&p, "test/s11/univalence.tl");
  e = body(&p, "line");
  check(e->kind == CUBICAL && e->as.cube.form == GL_INTRO &&
        spells(e->as.cube.first->at, "B") && spells(e->as.cube.args[0]->at, "((forward [e]) x)"),
        "glue base");
  w = e->as.cube.walls;
  check(w && w->next && !w->next->next && spells(w->face->dim->at, "i") &&
        spells(w->face->end->at, "i0") && spells(w->tube->at, "e") &&
        spells(w->part->at, "x") && w->next->tube->kind == CUBICAL &&
        w->next->tube->as.cube.form == EQ_ID && w->next->part->kind == APPLY,
        "both equivalences and local elements in source order");
  free_program(&p);
  load(&p, "examples/layout.tl");
  e = body(&p, "layout");
  check(e->kind == CUBICAL && e->as.cube.form == EQ_MAKE &&
        spells(e->as.cube.first->at, "Rows") && spells(e->as.cube.second->at, "Columns") &&
        spells(e->as.cube.args[0]->at, "byColumn") && spells(e->as.cube.args[1]->at, "byRow") &&
        spells(e->as.cube.args[2]->at, "rowRoundTrip") &&
        spells(e->as.cube.args[3]->at, "columnRoundTrip") &&
        spells(e->as.cube.args[4]->at, "(fun (x : Rows) => refl)"), "equivalence data");
  e = body(&p, "change");
  check(e->kind == CUBICAL && e->as.cube.form == EQ_UA &&
        spells(e->at, "ua [layout]"), "universe path");
  free_program(&p);
  load(&p, "test/s11/local.tl");
  e = body(&p, "local");
  check(e->kind == CUBICAL && e->as.cube.form == TRUNCATION &&
        spells(e->as.cube.first->at, "P") && spells(e->as.cube.second->at, "h") &&
        !e->as.cube.args[0], "local proposition certificate");
  e = body(&p, "example");
  check(e->kind == CUBICAL && e->as.cube.form == SQUASH &&
        spells(e->as.cube.second->at, "only") && spells(e->as.cube.args[0]->at, "fact") &&
        spells(e->as.cube.args[1]->at, "u"), "proof comparison operands");
  free_program(&p);
}

static void skill_syntax(void) {
  static const struct {
    const char *path, *name, *carrier;
    unsigned count, packed;
  } cases[] = {
    {"examples/skill/g1.tl", "separates", "Vec", 7, 0},
    {"examples/skill/g2.tl", "classifies", "Reading", 6, 1},
    {"examples/skill/g3.tl", "redirects", "Intervention", 9, 1},
    {"examples/skill/g4.tl", "rounded", "Ablation", 6, 1},
    {"examples/skill/g5.tl", "perpendicular", "Alignment", 5, 1},
    {"test/s12/exact-zero.tl", "exactZero", "F", 5, 0},
    {"examples/retry.tl", "once", "Audit", 11, 1},
    {"test/s13/duplicate.tl", "doubleCharge", "DebitCount", 1, 0}
  };
  size_t i;
  for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    Program p;
    Definition *law;
    load(&p, cases[i].path);
    check(!p.error.code && p.parsed == cases[i].count && p.first, cases[i].path);
    for (law = p.first; law->next; law = law->next)
      check(law->role == ORDINARY, "unmarked example definitions");
    check(law->role == TEST && spells(law->name, cases[i].name) &&
          law->type->kind == PATH && law->value->kind == REFL &&
          spells(law->type->as.path.type->at, cases[i].carrier), "outer typed path");
    if (cases[i].packed) {
      Expr *from = law->type->as.path.from, *to = law->type->as.path.to;
      check(from->kind == GROUP && from->as.group->kind == PACK &&
            to->kind == GROUP && to->as.group->kind == PACK, "paired observations");
    }
    free_program(&p);
  }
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
  finite_syntax();
  numeric_syntax();
  gradient_syntax();
  cubical_syntax();
  skill_syntax();
  return 0;
}
