#include "cubical.h"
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

static int delayed(Kernel *k, Value *v) {
  for (;;) {
    spend(k);
    if (v->kind == NEUTRAL_APP) return v->as.app.delayed;
    if (v->kind == UNGLUED) {
      v = v->as.kan.base;
      continue;
    }
    if (v->kind != PROJECTION) return 0;
    v = v->as.projection.value;
    if (v->kind == INDUCED || v->kind == EQUIV_KAN) return 1;
  }
}

static int has_span(Kernel *k, Value *v) {
  for (;;) {
    spend(k);
    if (v->kind == TWISTED) return 1;
    if (v->kind == NEUTRAL_APP) return v->as.app.span;
    if (v->kind == SWAPPED) v = v->as.swap.original;
    else if (v->kind == PROJECTION) v = v->as.projection.value;
    else if (v->kind == UNGLUED) v = v->as.kan.base;
    else return 0;
  }
}

/* A neutral path remembers its boundary so that specializing a dimension
 * later can expose an endpoint. Ordinary applications have no boundary. */
Value *apply(Kernel *k, Value *fn, Value *arg, Value *path) {
  Value *v;
  spend(k);
  if (fn->kind == FUNCTION) return instantiate(k, fn, arg);
  if (fn->kind == SWAPPED && fn->as.swap.path)
    return apply(k, fn->as.swap.original, swap_tw(k, NULL, arg), fn->as.swap.path);
  if (fn->kind == TWISTED) {
    if (arg == &apex) return fn->as.twist.middle;
    if (arg->kind == LEFT_LEG) return apply(k, fn->as.twist.left, arg->as.coordinate, NULL);
    if (arg->kind == RIGHT_LEG) return apply(k, fn->as.twist.right, arg->as.coordinate, NULL);
  }
  if (path) {
    int tw = path->kind == TWISTED_TYPE;
    if (arg == (tw ? &low : &zero)) return path->as.path.start;
    if (arg == (tw ? &high : &one)) return path->as.path.end;
  }
  v = node(k, NEUTRAL_APP);
  v->as.app.fn = fn;
  v->as.app.arg = arg;
  v->as.app.path = path;
  v->as.app.delayed = delayed(k, fn);
  v->as.app.span = has_span(k, fn);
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
    case NEUTRAL_APP: {
      Value *res;
      /* A dimension variable in a checked face can later specialize to
       * an unknown application. Restrict the whole atom in its tube, even
       * if another occurrence was evaluated separately. */
      for (a = env; a; a = a->next) {
        spend(k);
        if (a->key->kind == NEUTRAL_APP &&
            (v == a->key || (convert(k, v->as.app.fn, a->key->as.app.fn) &&
             convert(k, v->as.app.arg, a->key->as.app.arg)))) return a->value;
      }
      x = substitute(k, v->as.app.fn, env);
      y = substitute(k, v->as.app.arg, env);
      z = substitute(k, v->as.app.path, env);
      res = apply(k, x, y, z);
      if (v->as.app.arg_type && res->kind == NEUTRAL_APP && !res->as.app.path &&
          x->kind != FUNCTION && !(x->kind == SWAPPED && x->as.swap.path) &&
          x->kind != TWISTED)
        res->as.app.arg_type = substitute(k, v->as.app.arg_type, env);
      return v->as.app.index ? reduce_index(k, res) : res;
    }
    case TWISTED_TYPE: case PATH_TYPE:
      x = substitute(k, v->as.path.family, env);
      y = substitute(k, v->as.path.start, env);
      z = substitute(k, v->as.path.end, env);
      return path_at(k, v->kind == PATH_TYPE ? &interval : &twisted, x, y, z);
    case LEFT_LEG: case RIGHT_LEG:
      return leg(k, v->kind, substitute(k, v->as.coordinate, env));
    case SWAPPED:
      x = substitute(k, v->as.swap.path, env);
      y = substitute(k, v->as.swap.original, env);
      return swap_tw(k, x, y);
    case TWISTED:
      x = substitute(k, v->as.twist.left, env);
      y = substitute(k, v->as.twist.right, env);
      z = substitute(k, v->as.twist.middle, env);
      return twist(k, x, y, z);
    case EQUIV_TYPE:
      x = substitute(k, v->as.equivalence.source, env);
      y = substitute(k, v->as.equivalence.target, env);
      return equiv_type(k, x, y, v->as.equivalence.universe);
    case EQUIVALENCE: {
      EquivField field;
      x = equiv_value(k, substitute(k, v->as.equiv->type, env));
      for (field = FORWARD; field < EQ_FIELDS; field++)
        x->as.equiv->field[field] = substitute(k, v->as.equiv->field[field], env);
      return x;
    }
    case PROJECTION:
      x = substitute(k, v->as.projection.value, env);
      return equiv_field(k, x, v->as.projection.field);
    case INDUCED:
      x = substitute(k, v->as.induced.line, env);
      return path_equiv(k, x, v->as.induced.dir, v->as.induced.universe);
    case CHART:
      x = substitute(k, v->as.chart.type, env);
      y = substitute(k, v->as.chart.value, env);
      z = chart(k, x, y);
      z->as.chart.tube = substitute(k, v->as.chart.tube, env);
      return z;
    case GLUE_TYPE: return glue_type(restrict_glue(k, v, env));
    case GLUED: case UNGLUED:
      x = restrict_glue(k, v->as.kan.type, env);
      y = substitute(k, v->as.kan.base, env);
      if (v->kind == UNGLUED) return unglue(k, x, y);
      return glue(k, x, restrict_system(k, v->as.kan.walls, env), y);
    case MEET: case JOIN:
      x = substitute(k, v->as.op.left, env);
      y = substitute(k, v->as.op.right, env);
      return lattice(k, v->kind, x, y);
    case COERCION: case COMPOSITION: case EQUIV_KAN:
      x = substitute(k, v->as.kan.type, env);
      y = substitute(k, v->as.kan.base, env);
      if (v->kind == COERCION || (v->kind == EQUIV_KAN && !v->as.kan.walls))
        return coerce(k, x, y, v->as.kan.dir);
      return hcomp(k, x, restrict_system(k, v->as.kan.walls, env), y, v->as.kan.dir);
    case SUSPENDED: return specialize_data(k, v, env);
    case FINITE: case POINT: case MONOID: case SCALAR: case STORED:
    case APEX: case TW_INTERVAL:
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

/* A neutral point can block a pair of legs. Comparing the two maps at
 * fresh legs also has to work after either map is applied, even when the
 * other side has already beta-reduced. Split only the point that blocks
 * elimination, never the value of an arbitrary ordinary path. */
static Value *blocked_point(Kernel *k, Value *v) {
  while (v->kind == NEUTRAL_APP || v->kind == SWAPPED ||
         v->kind == PROJECTION || v->kind == UNGLUED) {
    if (v->kind == NEUTRAL_APP && !v->as.app.span) return NULL;
    spend(k);
    if (v->kind == SWAPPED) v = v->as.swap.original;
    else if (v->kind == PROJECTION) v = v->as.projection.value;
    else if (v->kind == UNGLUED) v = v->as.kan.base;
    else if (v->as.app.fn->kind == TWISTED) {
      Value *point = v->as.app.arg;
      if (point->kind == SWAPPED) point = point->as.swap.original;
      return point->kind == VARIABLE || point->kind == NEUTRAL_APP ? point : NULL;
    } else v = v->as.app.fn;
  }
  return NULL;
}

static int on_leg(Kernel *k, Value *type, Value *a, Value *b, Value *point, Kind side) {
  Assignment test = {point, leg(k, side, fresh(k)), NULL, 0};
  Value *t = substitute(k, type, &test);
  Value *left = substitute(k, a, &test), *right = substitute(k, b, &test);
  return convert_at(k, t, left, right);
}

/* A dimension or type has a fixed sort, even when the point blocking
 * its computation varies. Try the value at the middle as a normal form
 * only after comparing with it along BOTH generic legs. Remember this
 * judgment on a neutral application so substitution can retry it before
 * a surrounding endpoint test, face restriction or type elimination. */
Value *reduce_index(Kernel *k, Value *v) {
  Value *point, *result;
  for (;;) {
    if (v->kind == NEUTRAL_APP && v->as.app.index) return v;
    if (v->kind != NEUTRAL_APP && v->kind != UNGLUED && v->kind != PROJECTION) return v;
    spend(k);
    point = blocked_point(k, v);
    if (point) {
      Assignment at_middle = {point, &apex, NULL, 0};
      Value *candidate = substitute(k, v, &at_middle);
      if (candidate != v && on_leg(k, NULL, v, candidate, point, LEFT_LEG) &&
          on_leg(k, NULL, v, candidate, point, RIGHT_LEG)) {
        v = candidate;
        continue;
      }
    }
    if (v->kind != NEUTRAL_APP) return v;
    /* The same neutral can still be shared by another evaluation. */
    result = node(k, NEUTRAL_APP);
    result->as.app = v->as.app;
    result->as.app.index = 1;
    return result;
  }
}

/* Read back two well-typed semantic values together. Pi and lambda
 * comparison extend the context with the very same rigid variable.
 * Testing just the two ends of a path would be unsound. */
static int equal(Kernel *k, Value *type, Value *a, Value *b) {
  Value *i, *left, *right;
  /* A map out of the span is determined by the two whole legs. Looking at
   * three points alone would identify unrelated neutral paths. */
  if (a->kind == TWISTED || b->kind == TWISTED ||
      (a->kind == SWAPPED && a->as.swap.path) ||
      (b->kind == SWAPPED && b->as.swap.path) ||
      (a->kind == FUNCTION && a->as.bind.domain == &twisted) ||
      (b->kind == FUNCTION && b->as.bind.domain == &twisted)) {
    Value *path = type && type->kind == TWISTED_TYPE ? type : NULL;
    Value *lf, *rf;
    i = fresh(k);
    left = leg(k, LEFT_LEG, i);
    right = leg(k, RIGHT_LEG, i);
    lf = path ? apply(k, path->as.path.family, left, NULL) : NULL;
    rf = path ? apply(k, path->as.path.family, right, NULL) : NULL;
    return convert_at(k, lf, apply(k, a, left, path), apply(k, b, left, path)) &&
           convert_at(k, rf, apply(k, a, right, path), apply(k, b, right, path));
  }
  if (a->kind == FUNCTION || b->kind == FUNCTION) {
    Value *path = type && type->kind == PATH_TYPE ? type : NULL;
    Value *cod;
    i = fresh(k);
    cod = path ? apply(k, path->as.path.family, i, NULL)
               : (type && type->kind == PRODUCT ? instantiate(k, type, i) : NULL);
    left = apply(k, a, i, path);
    right = apply(k, b, i, path);
    return convert_at(k, cod, left, right);
  }
  if (a->kind == MEET || a->kind == JOIN || b->kind == MEET || b->kind == JOIN) {
    System *l = split(k, a, &one);
    System *r = split(k, b, &one);
    return same_system(k, l, r);
  }
  if (a->kind == EQUIVALENCE || b->kind == EQUIVALENCE) {
    Value *ev = a->kind == EQUIVALENCE ? a : b;
    Value *et = ev->as.equiv->type;
    EquivField field;
    for (field = FORWARD; field < EQ_FIELDS; field++)
      if (!convert_at(k, field_type(k, et, ev, field),
                      equiv_field(k, a, field), equiv_field(k, b, field))) return 0;
    return 1;
  }
  if (a->kind != b->kind) {
    if (a->kind == GLUED) return glue_eta(k, a, b);
    if (b->kind == GLUED) return glue_eta(k, b, a);
    if (a->kind == INDUCED && b->kind == EQUIV_KAN) return same_induced_kan(k, a, b);
    if (a->kind == EQUIV_KAN && b->kind == INDUCED) return same_induced_kan(k, b, a);
    return 0;
  }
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
    case TWISTED_TYPE: case PATH_TYPE: {
      int tw = a->kind == TWISTED_TYPE;
      if (!convert(k, a->as.path.family, b->as.path.family)) return 0;
      return convert_at(k, apply(k, a->as.path.family, tw ? &low : &zero, NULL),
                        a->as.path.start, b->as.path.start) &&
             convert_at(k, apply(k, a->as.path.family, tw ? &high : &one, NULL),
                        a->as.path.end, b->as.path.end);
    }
    case NEUTRAL_APP:
      return convert(k, a->as.app.fn, b->as.app.fn) &&
             convert_at(k, a->as.app.arg_type ? a->as.app.arg_type : b->as.app.arg_type,
                        a->as.app.arg, b->as.app.arg);
    case LEFT_LEG: case RIGHT_LEG:
      return convert(k, a->as.coordinate, b->as.coordinate);
    case SWAPPED:
      return !!a->as.swap.path == !!b->as.swap.path &&
             convert(k, a->as.swap.original, b->as.swap.original);
    case EQUIV_TYPE:
      return convert(k, a->as.equivalence.universe, b->as.equivalence.universe) &&
             convert(k, a->as.equivalence.source, b->as.equivalence.source) &&
             convert(k, a->as.equivalence.target, b->as.equivalence.target);
    case PROJECTION:
      return a->as.projection.field == b->as.projection.field &&
             convert(k, a->as.projection.value, b->as.projection.value);
    case INDUCED:
      return a->as.induced.dir == b->as.induced.dir &&
             convert(k, a->as.induced.line, b->as.induced.line);
    case CHART:
      return !!a->as.chart.tube == !!b->as.chart.tube &&
             convert(k, a->as.chart.tube, b->as.chart.tube) &&
             convert(k, a->as.chart.type, b->as.chart.type) &&
             convert(k, a->as.chart.value, b->as.chart.value);
    case GLUE_TYPE: case GLUED: case UNGLUED:
    case EQUIV_KAN: case COMPOSITION: case COERCION:
      return a->as.kan.dir == b->as.kan.dir &&
             convert(k, a->as.kan.type, b->as.kan.type) &&
             convert(k, a->as.kan.base, b->as.kan.base) &&
             same_system(k, a->as.kan.walls, b->as.kan.walls);
    /* Variables and singletons were compared by identity. */
    default: return 0;
  }
}

/* Compare projections structurally first. If conversion needs their
 * contents, expand the selected field and replay its eliminators. */
static Value *expand(Kernel *k, Value *v) {
  Value *inner;
  if (!delayed(k, v)) return v;
  if (v->kind == PROJECTION) {
    Value *e = v->as.projection.value;
    if (e->kind == INDUCED || e->kind == EQUIV_KAN)
      return expand_projection(k, v);
    enter(k);
    inner = expand(k, e);
    if (inner != e) v = equiv_field(k, inner, v->as.projection.field);
    leave(k);
    return v;
  }
  if (v->kind == UNGLUED) {
    enter(k);
    inner = expand(k, v->as.kan.base);
    if (inner != v->as.kan.base) v = unglue(k, v->as.kan.type, inner);
    leave(k);
    return v;
  }
  enter(k);
  inner = expand(k, v->as.app.fn);
  if (inner != v->as.app.fn) {
    Value *res = apply(k, inner, v->as.app.arg, v->as.app.path);
    if (v->as.app.arg_type && res->kind == NEUTRAL_APP && !res->as.app.path &&
        inner->kind != FUNCTION && !(inner->kind == SWAPPED && inner->as.swap.path) &&
        inner->kind != TWISTED)
      res->as.app.arg_type = v->as.app.arg_type;
    v = res;
  }
  leave(k);
  return v;
}

int convert_at(Kernel *k, Value *type, Value *a, Value *b) {
  int result;
  Value *point;
  spend(k);
  if (a == b) return 1;
  enter(k);
  if (type) type = reduce_index(k, type);
  result = equal(k, type, a, b);
  if (!result && ((point = blocked_point(k, a)) || (point = blocked_point(k, b))))
    result = on_leg(k, type, a, b, point, LEFT_LEG) &&
             on_leg(k, type, a, b, point, RIGHT_LEG);
  if (!result && (delayed(k, a) || delayed(k, b))) {
    Value *left = expand(k, a), *right = expand(k, b);
    if (left != a || right != b) result = convert_at(k, type, left, right);
  }
  if (!result && (a->kind == SUSPENDED || b->kind == SUSPENDED))
    result = finite_cases(k, a, b);
  leave(k);
  return result;
}

int convert(Kernel *k, Value *a, Value *b) {
  return convert_at(k, NULL, a, b);
}
