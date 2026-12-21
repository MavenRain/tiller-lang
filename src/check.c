#include "circuit.h"
#include "cubical.h"
#include <stdlib.h>
#include <string.h>

/* One arena per file. No partially checked declaration is ever published.
 * The jump target owns no resources besides the arena and global table,
 * both released by its caller on success, refusal and allocation failure. */
typedef union {
  Value value;
  Binding binding;
  Assignment assignment;
  System system;
} Cell;

struct Block {
  struct Block *prev;
  size_t used;
  Cell cells[512];
};

#define DEFINITION_FUEL 200000u
#define DEPTH_LIMIT 384u
#define BLOCK_LIMIT 4096u

void refuse(Kernel *k, Position at, const char *code, const char *message, const char *hint) {
  k->program->error = (Diagnostic){code, k->def->name, at, message, hint};
  longjmp(k->stop, 1);
}

static void exhausted(Kernel *k) {
  refuse(k, k->def->at.start, "CHECK_FUEL", "definition exceeds the checking limit",
         "split the definition or simplify its reductions");
}

void spend(Kernel *k) {
  if (!k->fuel) exhausted(k);
  k->fuel--;
}

void enter(Kernel *k) {
  spend(k);
  if (k->depth >= DEPTH_LIMIT) exhausted(k);
  k->depth++;
}

void leave(Kernel *k) {
  k->depth--;
}

/* All auxiliary arrays are bounded by one block. They share the lifetime
 * and failure path of expressions, including on a longjmp. */
void *storage(Kernel *k, size_t bytes) {
  struct Block *block = k->blocks;
  size_t count;
  if (!bytes || bytes > sizeof(block->cells)) exhausted(k);
  count = (bytes + sizeof(Cell) - 1) / sizeof(Cell);
  if (count > k->fuel) exhausted(k);
  k->fuel -= (unsigned)count;
  if (!block || count > sizeof(block->cells) / sizeof(Cell) - block->used) {
    if (k->blocks_used >= BLOCK_LIMIT || !(block = calloc(1, sizeof(*block))))
      refuse(k, k->def->at.start, "OOM", "cannot allocate semantic values", "split the source file");
    block->prev = k->blocks;
    k->blocks = block;
    k->blocks_used++;
  }
  block->used += count;
  return &block->cells[block->used - count];
}

void *allocate(Kernel *k) {
  return storage(k, sizeof(Cell));
}

static size_t length(Span name) {
  return name.end - name.start.offset;
}

static const char *spelling(Kernel *k, Span name) {
  return k->program->source + name.start.offset;
}

int same(Kernel *k, Span a, Span b) {
  spend(k);
  return length(a) == length(b) && !memcmp(spelling(k, a), spelling(k, b), length(a));
}

static Binding **slot(Kernel *k, Span name) {
  const char *s = spelling(k, name);
  size_t i, h = 0;
  for (i = 0; i < length(name); i++) {
    if (i % 64 == 0) spend(k);
    h = h * 31 + (unsigned char)s[i];
  }
  return &k->globals[h % k->slots];
}

static Binding *lookup(Kernel *k, Binding *b, Span name) {
  for (; b; b = b->next)
    if (same(k, b->name, name)) return b;
  return NULL;
}

static Binding *extend(Kernel *k, Binding *outer, Span name, Term term) {
  Binding *b = allocate(k);
  b->name = name;
  b->term = term;
  b->next = outer;
  return b;
}

Value *arrow(Kernel *k, Value *a, Value *b) {
  return bind_value(k, PRODUCT, a, NULL, b);
}

static Term connection(Kernel *k, Kind kind) {
  Value *i = fresh(k), *j = fresh(k);
  Value *body = lattice(k, kind, i, j);
  Value *inner = bind_value(k, FUNCTION, &interval, j, body);
  return (Term){arrow(k, &interval, arrow(k, &interval, &interval)),
                bind_value(k, FUNCTION, &interval, i, inner)};
}

static Term builtin(Kernel *k, Span name) {
  const char *s = spelling(k, name);
  size_t i, n = length(name);
  if (n == 1 && *s == 'I') return (Term){&sort, &interval};
  if (n == 2 && s[0] == 'i') {
    if (s[1] == '0') return (Term){&interval, &zero};
    if (s[1] == '1') return (Term){&interval, &one};
  }
  if (n == 4 && !memcmp(s, "meet", 4)) return connection(k, MEET);
  if (n == 4 && !memcmp(s, "join", 4)) return connection(k, JOIN);
  if (n >= 4 && !memcmp(s, "Type", 4)) {
    unsigned level = 0;
    for (i = 4; i < n; i++) {
      if (s[i] < '0' || s[i] > '9') return (Term){0};
      if (level <= 255) level = level * 10 + (unsigned)(s[i] - '0');
    }
    if (level > 255 || (n > 4 && s[4] == '0'))
      refuse(k, name.start, "TYPE_LEVEL", "universe level is out of range",
             "use Type or Type1 through Type255");
    return (Term){universe(k, level + 1), universe(k, level)};
  }
  return (Term){0};
}

static void bindable(Kernel *k, Span name) {
  if (builtin(k, name).value || observer_name(k, name))
    refuse(k, name.start, "NAME_RESERVED", "a kernel name cannot be rebound",
           "choose a different name");
}

Term resolve(Kernel *k, Binding *env, Span name) {
  Binding *b = lookup(k, env, name);
  Term t;
  if (b) return b->term;
  t = builtin(k, name);
  if (t.value) return t;
  b = lookup(k, *slot(k, name), name);
  if (b) return b->term;
  if (same(k, k->def->name, name))
    refuse(k, name.start, "CHECK_CYCLE", "recursive reference", "use only earlier definitions");
  refuse(k, name.start, "NAME_UNKNOWN", "name is not in scope",
         "use a binder, builtin or earlier definition");
  return (Term){0};
}

static void mismatch(Kernel *k, Expr *e) {
  refuse(k, e->at.start, "TYPE_MISMATCH", "term does not have the expected type",
         "check the annotation, arguments and universe levels");
}

static void boundary(Kernel *k, Expr *e, Value *path) {
  refuse(k, e->at.start, "PATH_BOUNDARY", "path does not match its endpoints",
         path->kind == TWISTED_TYPE ? "check the values at left [i0] and right [i0]" :
         "check the values at i0 and i1");
}

Term type_of(Kernel *k, Binding *env, Expr *e) {
  Term t = evaluate(k, env, e, NULL);
  if (t.type->kind != UNIVERSE && t.type != &sort)
    refuse(k, e->at.start, "TYPE_EXPECTED", "expected a type",
           "write a universe, I or a type in scope");
  return t;
}

/* Dimensions are separate sorts. A family of fibrant types indexed by
 * either interval still has a fibrant function type. */
static Value *product_sort(Term domain, Term codomain) {
  if (codomain.type == &sort) return &sort;
  if (domain.type == &sort)
    return domain.value == &interval || domain.value == &twisted ? codomain.type : &sort;
  return domain.type->as.level > codomain.type->as.level ? domain.type : codomain.type;
}

static Term product(Kernel *k, Binding *env, Expr *e) {
  Value *x = NULL;
  Term dom, cod;
  if (e->kind == PI) {
    Span name = e->as.lambda.name;
    bindable(k, name);
    dom = type_of(k, env, e->as.lambda.type);
    x = fresh(k);
    env = extend(k, env, name, (Term){dom.value, x});
    cod = type_of(k, env, e->as.lambda.body);
  } else {
    dom = type_of(k, env, e->as.binary.left);
    cod = type_of(k, env, e->as.binary.right);
  }
  return (Term){product_sort(dom, cod), bind_value(k, PRODUCT, dom.value, x, cod.value)};
}

static Term abstraction(Kernel *k, Binding *env, Expr *e, Value *want) {
  Expr *annotation = e->as.lambda.type;
  Value *dom, *x, *goal = NULL, *fn;
  Term body;
  bindable(k, e->as.lambda.name);
  dom = type_of(k, env, annotation).value;
  x = fresh(k);
  if (want && want->kind == PRODUCT) {
    if (!convert(k, dom, want->as.bind.domain)) mismatch(k, annotation);
    goal = instantiate(k, want, x);
  } else if (want && (want->kind == PATH_TYPE || want->kind == TWISTED_TYPE)) {
    if (dom != (want->kind == PATH_TYPE ? &interval : &twisted)) mismatch(k, annotation);
    goal = apply(k, want->as.path.family, x, NULL);
  } else if (want) mismatch(k, e);
  env = extend(k, env, e->as.lambda.name, (Term){dom, x});
  body = evaluate(k, env, e->as.lambda.body, goal);
  fn = bind_value(k, FUNCTION, dom, x, body.value);
  if (want && (want->kind == PATH_TYPE || want->kind == TWISTED_TYPE)) {
    Value *start_end = dom == &interval ? &zero : &low;
    Value *finish_end = dom == &interval ? &one : &high;
    if (!convert_at(k, apply(k, want->as.path.family, start_end, NULL),
                    instantiate(k, fn, start_end), want->as.path.start) ||
        !convert_at(k, apply(k, want->as.path.family, finish_end, NULL),
                    instantiate(k, fn, finish_end), want->as.path.end))
      boundary(k, e, want);
  }
  if (!want) want = bind_value(k, PRODUCT, dom, x, body.type);
  return (Term){want, fn};
}

static Term application(Kernel *k, Binding *env, Expr *e) {
  Term fn = evaluate(k, env, e->as.binary.left, NULL);
  Expr *arg = e->as.binary.right;
  Value *x;
  if (k->record && (fn.type->kind != PRODUCT || fn.type->as.bind.var))
    k->record->simple = 0;
  if (fn.type->kind == PRODUCT) {
    Value *res;
    x = evaluate(k, env, arg, fn.type->as.bind.domain).value;
    res = apply(k, fn.value, x, NULL);
    if (res->kind == NEUTRAL_APP && fn.value->kind != FUNCTION &&
        !(fn.value->kind == SWAPPED && fn.value->as.swap.path) &&
        fn.value->kind != TWISTED)
      res->as.app.arg_type = fn.type->as.bind.domain;
    return (Term){instantiate(k, fn.type, x), res};
  }
  if (fn.type->kind == PATH_TYPE || fn.type->kind == TWISTED_TYPE) {
    x = evaluate(k, env, arg, fn.type->kind == PATH_TYPE ? &interval : &twisted).value;
    return (Term){apply(k, fn.type->as.path.family, x, NULL), apply(k, fn.value, x, fn.type)};
  }
  refuse(k, e->at.start, "TYPE_APPLY", "expected a function or path",
         "apply a function or evaluate a path at a dimension");
  return (Term){0};
}

/* Return the sort of a generic fiber and its semantic family. Abstracting
 * the application preserves the endpoints of a neutral path in a universe. */
Term family(Kernel *k, Binding *env, Expr *e, Value *dimension) {
  Term f = evaluate(k, env, e, NULL);
  Value *i = fresh(k), *level = NULL, *path = NULL, *fiber, *dom = NULL;
  if (f.type->kind == PRODUCT) {
    dom = f.type->as.bind.domain;
    if (dom == &interval || dom == &twisted) level = instantiate(k, f.type, i);
  } else if (f.type->kind == PATH_TYPE || f.type->kind == TWISTED_TYPE) {
    dom = f.type->kind == PATH_TYPE ? &interval : &twisted;
    path = f.type;
    level = apply(k, path->as.path.family, i, NULL);
  }
  if (level) level = reduce_index(k, level);
  if ((dom != &interval && dom != &twisted) || (dimension && dom != dimension) ||
      !level || (level->kind != UNIVERSE && level != &sort)) {
    if ((dimension ? dimension : dom) == &twisted)
      refuse(k, e->at.start, "TYPE_FAMILY", "expected a family of types over Tw [2]",
             "use a twisted family or a twisted path in a universe");
    refuse(k, e->at.start, "TYPE_FAMILY", "expected a family of types over I",
           "use an I-indexed type or a path in a universe");
  }
  fiber = reduce_index(k, apply(k, f.value, i, path));
  return (Term){level, bind_value(k, FUNCTION, dom, i, fiber)};
}

static Term path(Kernel *k, Binding *env, Expr *e) {
  Term f;
  Value *a, *b;
  if (e->kind == PATH) {
    f = type_of(k, env, e->as.path.type);
    f.value = constant(k, f.value);
  } else f = family(k, env, e->as.path.type, &interval);
  a = evaluate(k, env, e->as.path.from, apply(k, f.value, &zero, NULL)).value;
  b = evaluate(k, env, e->as.path.to, apply(k, f.value, &one, NULL)).value;
  return (Term){f.type, path_type(k, f.value, a, b)};
}

static Term reflexivity(Kernel *k, Expr *e, Value *want) {
  Value *f, *a, *v;
  if (!want || (want->kind != PATH_TYPE && want->kind != TWISTED_TYPE))
    refuse(k, e->at.start, "TYPE_REFL", "refl needs a path type",
           "give refl an expected Path or constant PathP");
  f = want->as.path.family;
  if (want->kind == TWISTED_TYPE) {
    v = apply(k, f, &low, NULL);
    if (!convert(k, f, bind_value(k, FUNCTION, &twisted, NULL, v)))
      refuse(k, e->at.start, "PATH_FAMILY", "refl needs a constant family",
             "give a dimension lambda in the specified family");
    a = want->as.path.start;
    if (!convert_at(k, v, a, want->as.path.end)) boundary(k, e, want);
    return (Term){want, bind_value(k, FUNCTION, &twisted, NULL, a)};
  }
  v = apply(k, f, &zero, NULL);
  if (!convert(k, f, constant(k, v)))
    refuse(k, e->at.start, "PATH_FAMILY", "refl needs a constant family",
           "give a dimension lambda in the specified family");
  a = want->as.path.start;
  if (!convert_at(k, v, a, want->as.path.end)) boundary(k, e, want);
  return (Term){want, constant(k, a)};
}

static int is_dimension(Kernel *k, Value *d) {
  int ok;
  if (d->kind != MEET && d->kind != JOIN)
    return d->kind == VARIABLE || d == &zero || d == &one;
  enter(k);
  ok = is_dimension(k, d->as.op.left) && is_dimension(k, d->as.op.right);
  leave(k);
  return ok;
}

System *cofibration(Kernel *k, Binding *env, Face *f) {
  System *result = wall(k, NULL, NULL, NULL);
  for (; f; f = f->next) {
    Value *dim = evaluate(k, env, f->dim, &interval).value;
    Value *end = evaluate(k, env, f->end, &interval).value;
    if (end != &zero && end != &one)
      refuse(k, f->end->at.start, "FACE_ENDPOINT", "expected i0 or i1 on the right of a face",
             "select a dimension endpoint");
    if (!is_dimension(k, dim))
      refuse(k, f->dim->at.start, "FACE_DIM", "expected a lattice expression in dimension variables",
             "form a face from dimensions, endpoints, meet and join");
    result = intersect(k, result, split(k, dim, end));
  }
  return result;
}

Binding *on_face(Kernel *k, Binding *env, Assignment *face) {
  Binding *out = NULL, **tail = &out;
  if (!face) return env;
  for (; env; env = env->next) {
    Term term;
    term.type = substitute(k, env->term.type, face);
    term.value = substitute(k, env->term.value, face);
    *tail = extend(k, NULL, env->name, term);
    tail = &(*tail)->next;
  }
  return out;
}

static System *check_walls(Kernel *k, Binding *env, Wall *w, Value *type, Value *base) {
  System *walls = NULL;
  for (; w; w = w->next) {
    System *s = cofibration(k, env, w->face);
    /* Even an impossible face cannot hide ill-scoped or ill-typed code. */
    if (!s) evaluate(k, env, w->tube, arrow(k, &interval, type));
    for (; s; s = s->next) {
      Binding *local = on_face(k, env, s->face);
      Value *fiber = substitute(k, type, s->face);
      Value *tube = evaluate(k, local, w->tube, arrow(k, &interval, fiber)).value;
      Value *cap = substitute(k, base, s->face);
      if (!convert_at(k, fiber, apply(k, tube, &zero, NULL), cap))
        refuse(k, w->tube->at.start, "COMP_BASE", "tube disagrees with the base at i0",
               "match the base on this face");
      if (!compatible(k, walls, s->face, tube))
        refuse(k, w->tube->at.start, "COMP_OVERLAP", "tubes disagree on an intersection",
               "make the entire tubes agree on their common face");
      walls = wall(k, s->face, tube, walls);
    }
  }
  return walls;
}

static Term kan(Kernel *k, Binding *env, Expr *e) {
  Expr *a = e->as.comp.type;
  Term t = e->kind == HCOMP ? type_of(k, env, a) : family(k, env, a, NULL);
  Value *base;
  System *walls;
  if (t.type == &sort)
    refuse(k, a->at.start, "KAN_TYPE", "operation requires a fibrant type",
           "use a type in a universe instead of the dimension sort");
  if (e->kind == TRANSPORT) {
    if (t.value->as.bind.domain == &twisted) {
      Value *i = fresh(k);
      Value *l = line(k, i, apply(k, t.value, leg(k, LEFT_LEG, i), NULL));
      Value *r = line(k, i, apply(k, t.value, leg(k, RIGHT_LEG, i), NULL));
      base = evaluate(k, env, e->as.comp.base, apply(k, t.value, &low, NULL)).value;
      base = coerce(k, l, base, TO_ONE);
      return (Term){apply(k, t.value, &high, NULL), coerce(k, r, base, TO_ZERO)};
    }
    base = evaluate(k, env, e->as.comp.base, apply(k, t.value, &zero, NULL)).value;
    return (Term){apply(k, t.value, &one, NULL), transport(k, t.value, base)};
  }
  base = evaluate(k, env, e->as.comp.base, t.value).value;
  walls = check_walls(k, env, e->as.comp.walls, t.value, base);
  return (Term){t.value, compose(k, t.value, walls, base)};
}

/* Bidirectional checking and evaluation share the local environment.
 * A weight binding needs the expected shape and storage encoding here. */
Term evaluate(Kernel *k, Binding *env, Expr *e, Value *want) {
  Term t = {0};
  enter(k);
  if (want) want = reduce_index(k, want);
term:
  if (k->record && e->kind != NAME && e->kind != GROUP && e->kind != APPLY)
    k->record->simple = 0;
  switch (e->kind) {
    case GROUP:
      /* Grouping carries a span, but introduces no extra judgment. */
      e = e->as.group;
      goto term;
    case NAME:
      t = resolve(k, env, e->at);
      if (!t.type) observation_error(k, e->at.start);
      break;
    case ARROW: case PI: t = product(k, env, e); break;
    case LAMBDA: t = abstraction(k, env, e, want); break;
    case APPLY: t = application(k, env, e); break;
    case PATH: case PATHP: t = path(k, env, e); break;
    case REFL: t = reflexivity(k, e, want); break;
    case TRANSPORT: case HCOMP: t = kan(k, env, e); break;
    case CUBICAL: t = cubical_term(k, env, e, want); break;
    case NUMBER:
      refuse(k, e->at.start, "STATIC_NUMBER", "a numeral is not a data value",
             "use a quotient constructor or a static bound");
      break;
    case QUOT: t = quotient(k, env, e); break;
    case NUMERIC: t = numeric_term(k, env, e, want); break;
    case MAKE: case CONTEXT: case FOLD: case MULTIPLY:
    case OBSERVE: case UNFOLD: case PACK: t = data_term(k, env, e); break;
  }
  t.type = reduce_index(k, t.type);
  if (t.type == &interval || t.type == &twisted || t.type == &sort || t.type->kind == UNIVERSE)
    t.value = reduce_index(k, t.value);
  if (want && !convert(k, t.type, want)) mismatch(k, e);
  leave(k);
  return t;
}

/* A saved formation judgment is keyed by the resolved type bytes. In
 * the name/product fragment, rebuild the semantic type directly without
 * re-deriving universe levels or checking conversion. More general types
 * use the ordinary evaluator on the first use of the signature. */
static int simple_signature(Expr *e) {
  while (e->kind == GROUP) e = e->as.group;
  if (e->kind == ARROW)
    return simple_signature(e->as.binary.left) && simple_signature(e->as.binary.right);
  if (e->kind == PI)
    return simple_signature(e->as.lambda.type) && simple_signature(e->as.lambda.body);
  return e->kind == NAME;
}

static Value *restore_type(Kernel *k, Binding *env, Expr *e) {
  Value *v;
  enter(k);
  while (e->kind == GROUP) e = e->as.group;
  if (e->kind == NAME) v = resolve(k, env, e->at).value;
  else if (e->kind == ARROW) {
    Value *domain = restore_type(k, env, e->as.binary.left);
    v = arrow(k, domain, restore_type(k, env, e->as.binary.right));
  } else {
    Value *domain = restore_type(k, env, e->as.lambda.type);
    Value *x = fresh(k);
    env = extend(k, env, e->as.lambda.name, (Term){domain, x});
    v = bind_value(k, PRODUCT, domain, x, restore_type(k, env, e->as.lambda.body));
  }
  leave(k);
  return v;
}

/* A name or a spine of nondependent applications can be linked using
 * just the checked signatures of its leaves. This is value evaluation,
 * with no type inference, conversion or instantiation of result types.
 * Dependent applications, path elimination and data eliminators never
 * get this verdict. Keep the ordinary fuel and depth limits. */
static Value *link_value(Kernel *k, Expr *e) {
  Value *v = NULL;
  enter(k);
  while (e->kind == GROUP) e = e->as.group;
  if (e->kind == NAME) v = resolve(k, NULL, e->at).value;
  else if (e->kind == APPLY) {
    Value *fn = link_value(k, e->as.binary.left);
    Value *arg = link_value(k, e->as.binary.right);
    v = apply(k, fn, arg, NULL);
  } else refuse(k, e->at.start, "STORE_CACHE", "invalid link verdict",
                "rebuild the store from checked text");
  leave(k);
  return v;
}

static void declarations(Kernel *k) {
  Program *p = k->program;
  Definition *d;
  if (setjmp(k->stop)) return;
  for (d = p->first; d; d = d->next) {
    Binding **bucket;
    CheckStep *step = k->steps ? k->steps + p->typed : NULL;
    Value *type, *result;
    Term t;
    k->def = d;
    k->fuel = DEFINITION_FUEL;
    bindable(k, d->name);
    bucket = slot(k, d->name);
    if (lookup(k, *bucket, d->name))
      refuse(k, d->name.start, "NAME_DUPLICATE", "duplicate definition",
             "give each definition a distinct name");
    if (d->monoid) {
      Value *m = node(k, MONOID);
      k->reuse_table = step && step->cached;
      m->as.monoid = table_monoid(k, d);
      if (step) step->reused = k->reuse_table;
      k->reuse_table = 0;
      *bucket = extend(k, *bucket, d->name, (Term){NULL, m});
      p->typed++;
      continue;
    }
    if (step && *step->signature) {
      type = *step->signature;
      step->reused = step->cached;
    } else {
      if (step && step->cached && simple_signature(d->type)) {
        type = restore_type(k, NULL, d->type);
        step->reused = 1;
      } else type = type_of(k, NULL, d->type).value;
      if (step) *step->signature = type;
    }
    if (step) step->simple = 1;
    if (step && step->relink) t = (Term){type, link_value(k, d->value)};
    else {
      k->record = step;
      t = evaluate(k, NULL, d->value, type);
      k->record = NULL;
    }
    /* Inspect the generic result, never the name, proof spelling, or
     * paths occurring in arguments. Count at most once per definition. */
    result = type;
    while (result->kind == PRODUCT) {
      spend(k);
      result = result->as.bind.body;
    }
    if (d->role != ORDINARY && result->kind != PATH_TYPE && result->kind != TWISTED_TYPE)
      refuse(k, d->type->at.start, "OBLIGATION_TYPE", "obligation needs a path result",
             "state a Path or PathP, optionally under products");
    *bucket = extend(k, *bucket, d->name, (Term){type, t.value});
    if (k->circuit) circuit_binding(k, t.value);
    p->typed++;
    if (step) step->law = result->kind == PATH_TYPE || result->kind == TWISTED_TYPE;
    if (result->kind == PATH_TYPE || result->kind == TWISTED_TYPE) p->laws++;
    if (d->role == TEST) p->tests++;
  }
}

void check_definitions(Kernel *k, Program *p) {
  if (p->error.code || !p->first) return;
  p->typed = p->laws = p->tests = 0;
  k->program = p;
  k->slots = 2 * p->parsed + 1;
  k->globals = calloc(k->slots, sizeof(*k->globals));
  if (!k->globals) {
    p->error.code = "OOM";
    p->error.message = "cannot allocate definition table";
    p->error.hint = "split the source file";
    return;
  }
  declarations(k);
}

void check_program(Program *p) {
  Kernel k = {0};
  check_definitions(&k, p);
  free_kernel(&k);
}

void free_kernel(Kernel *k) {
  while (k->blocks) {
    struct Block *block = k->blocks;
    k->blocks = block->prev;
    free(block);
  }
  free(k->globals);
  k->globals = NULL;
  k->blocks_used = 0;
}
