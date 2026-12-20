#include "finite.h"
#include <string.h>

Value interval = {.kind = INTERVAL};
Value zero = {.kind = ZERO};
Value one = {.kind = ONE};
Value sort = {.kind = SORT};

Value *node(Kernel *k, Kind kind) {
  Value *v = allocate(k);
  v->kind = kind;
  v->stamp = k->stamp;
  return v;
}

Value *fresh(Kernel *k) {
  k->stamp++;
  return node(k, VARIABLE);
}

Value *universe(Kernel *k, unsigned level) {
  Value *v = node(k, UNIVERSE);
  v->as.level = level;
  return v;
}

Value *bind_value(Kernel *k, Kind kind, Value *domain, Value *var, Value *body) {
  Value *v = node(k, kind);
  v->as.bind.domain = domain;
  v->as.bind.var = var;
  v->as.bind.body = body;
  return v;
}

Value *constant(Kernel *k, Value *body) {
  return bind_value(k, FUNCTION, &interval, NULL, body);
}

Value *path_type(Kernel *k, Value *family, Value *start, Value *end) {
  Value *v = node(k, PATH_TYPE);
  v->as.path.family = family;
  v->as.path.start = start;
  v->as.path.end = end;
  return v;
}

/* Reduce endpoints eagerly. Distributive equality of the open expressions
 * is decided by comparing the two covers where the expressions are one. */
Value *lattice(Kernel *k, Kind kind, Value *left, Value *right) {
  Value *v, *unit = kind == MEET ? &one : &zero;
  Value *absorber = kind == MEET ? &zero : &one;
  if (left == absorber || right == absorber) return absorber;
  if (left == unit) return right;
  if (right == unit || left == right) return left;
  v = node(k, kind);
  v->as.op.left = left;
  v->as.op.right = right;
  return v;
}

Value *instantiate(Kernel *k, Value *binder, Value *arg) {
  Assignment a = {binder->as.bind.var, arg, NULL, ++k->substitutions};
  return a.key ? substitute(k, binder->as.bind.body, &a) : binder->as.bind.body;
}

/* A neutral path remembers its boundary so that specializing a dimension
 * later can expose an endpoint. Ordinary applications have no boundary. */
Value *apply(Kernel *k, Value *fn, Value *arg, Value *path) {
  Value *v;
  spend(k);
  if (fn->kind == FUNCTION) return instantiate(k, fn, arg);
  if (path && arg == &zero) return path->as.path.start;
  if (path && arg == &one) return path->as.path.end;
  v = node(k, NEUTRAL_APP);
  v->as.app.fn = fn;
  v->as.app.arg = arg;
  v->as.app.path = path;
  return v;
}

/* Evaluate an open semantic body under a substitution, replaying eliminators
 * as their heads become known. Rename under binders: two uses of the same
 * global closure can otherwise capture one another's arguments. */
static Value *under(Kernel *k, Value *v, Assignment *env) {
  Assignment *a;
  Value *x, *y, *z;
  switch (v->kind) {
    case VARIABLE:
      for (a = env; a; a = a->next) {
        spend(k);
        if (v == a->key) return a->value;
      }
      return v;
    case PRODUCT: case FUNCTION: {
      Assignment inner = {v->as.bind.var, NULL, env, env->serial ? ++k->substitutions : 0};
      x = substitute(k, v->as.bind.domain, env);
      if (inner.key) inner.value = fresh(k);
      y = substitute(k, v->as.bind.body, inner.key ? &inner : env);
      return bind_value(k, v->kind, x, inner.value, y);
    }
    case NEUTRAL_APP:
      /* A dimension variable in a checked face can later specialize to
       * an unknown application. Restrict the whole atom in its tube, even
       * if another occurrence was evaluated separately. */
      for (a = env; a; a = a->next) {
        spend(k);
        if (a->key->kind == NEUTRAL_APP && convert(k, v, a->key)) return a->value;
      }
      x = substitute(k, v->as.app.fn, env);
      y = substitute(k, v->as.app.arg, env);
      z = substitute(k, v->as.app.path, env);
      return apply(k, x, y, z);
    case PATH_TYPE:
      x = substitute(k, v->as.path.family, env);
      y = substitute(k, v->as.path.start, env);
      z = substitute(k, v->as.path.end, env);
      return path_type(k, x, y, z);
    case MEET: case JOIN:
      x = substitute(k, v->as.op.left, env);
      y = substitute(k, v->as.op.right, env);
      return lattice(k, v->kind, x, y);
    case COERCION: case COMPOSITION:
      x = substitute(k, v->as.kan.type, env);
      y = substitute(k, v->as.kan.base, env);
      if (v->kind == COERCION) return transport(k, x, y);
      return compose(k, x, restrict_system(k, v->as.kan.walls, env), y);
    case SUSPENDED: return specialize_data(k, v, env);
    case FINITE: case POINT: case MONOID: case SCALAR: case STORED:
    case ZERO: case ONE: case INTERVAL: case SORT: case UNIVERSE: return v;
  }
  return v;
}

Value *substitute(Kernel *k, Value *v, Assignment *env) {
  Value *result;
  if (!v) return NULL;
  /* A value cannot contain a newer variable. Equivalent applications
   * can have different creation times. */
  while (env && env->key->kind == VARIABLE && env->key->stamp > v->stamp) {
    spend(k);
    env = env->next;
  }
  if (!env) return v;
  enter(k);
  result = under(k, v, env);
  leave(k);
  return result;
}

/* Read back two well-typed semantic values together. Pi and lambda
 * comparison extend the context with the very same rigid variable.
 * Testing just the two ends of a path would be unsound. */
static int equal(Kernel *k, Value *a, Value *b) {
  Value *i, *left, *right;
  if (a->kind == FUNCTION || b->kind == FUNCTION) {
    i = fresh(k);
    left = apply(k, a, i, NULL);
    right = apply(k, b, i, NULL);
    return convert(k, left, right);
  }
  if (a->kind == MEET || a->kind == JOIN || b->kind == MEET || b->kind == JOIN) {
    System *l = split(k, a, &one);
    System *r = split(k, b, &one);
    return same_system(k, l, r);
  }
  if (a->kind != b->kind) return 0;
  switch (a->kind) {
    case UNIVERSE: return a->as.level == b->as.level;
    case FINITE: return same_quotient(k, a->as.finite, b->as.finite);
    case SCALAR:
      return fx_eq(a->as.scalar.value, b->as.scalar.value) &&
             convert(k, a->as.scalar.of->type, b->as.scalar.of->type);
    case STORED: {
      const Weight *x = a->as.weight, *y = b->as.weight;
      if (x == y) return 1;
      if (x->encoding != y->encoding || !same_shape(&x->shape, &y->shape)) return 0;
      return x->bytes == y->bytes && !memcmp(x->data, y->data, x->bytes);
    }
    case POINT:
      return a->as.point.index == b->as.point.index &&
             convert(k, a->as.point.of->type, b->as.point.of->type);
    case SUSPENDED: return same_data(k, a, b);
    case PRODUCT:
      if (!convert(k, a->as.bind.domain, b->as.bind.domain)) return 0;
      i = fresh(k);
      left = instantiate(k, a, i);
      right = instantiate(k, b, i);
      return convert(k, left, right);
    case PATH_TYPE:
      return convert(k, a->as.path.family, b->as.path.family) &&
             convert(k, a->as.path.start, b->as.path.start) &&
             convert(k, a->as.path.end, b->as.path.end);
    case NEUTRAL_APP:
      return convert(k, a->as.app.fn, b->as.app.fn) &&
             convert(k, a->as.app.arg, b->as.app.arg);
    case COMPOSITION: case COERCION:
      return convert(k, a->as.kan.type, b->as.kan.type) &&
             convert(k, a->as.kan.base, b->as.kan.base) &&
             same_system(k, a->as.kan.walls, b->as.kan.walls);
    /* Variables and all four singletons were compared by identity. */
    default: return 0;
  }
}

int convert(Kernel *k, Value *a, Value *b) {
  int result;
  spend(k);
  if (a == b) return 1;
  enter(k);
  result = equal(k, a, b);
  if (!result && (a->kind == SUSPENDED || b->kind == SUSPENDED))
    result = finite_cases(k, a, b);
  leave(k);
  return result;
}
