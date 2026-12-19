#include "kernel.h"

static Value *stuck(Kernel *k, Kind kind, Value *type, System *walls, Value *base) {
  Value *v = allocate(k);
  v->kind = kind;
  v->stamp = k->stamp;
  v->as.kan.type = type;
  v->as.kan.walls = walls;
  v->as.kan.base = base;
  return v;
}

static Value *line(Kernel *k, Value *i, Value *v) {
  return bind_value(k, FUNCTION, &interval, i, v);
}

static System *ends(Kernel *k, Value *j, Value *start, Value *end, System *rest) {
  Assignment *left = equation(k, j, &zero, NULL);
  Assignment *right = equation(k, j, &one, NULL);
  return wall(k, left, start, wall(k, right, end, rest));
}

/* Compare the generic fiber with the source, not just the two ends.
 * Fixed domains allow pointwise transport. A path with moving endpoints
 * in a fixed family needs two extra walls to track its boundary. */
static Value *move(Kernel *k, Value *family, Value *base) {
  Value *i = fresh(k);
  Value *fiber = apply(k, family, i, NULL);
  Value *source = apply(k, family, &zero, NULL);
  if (convert(k, fiber, source)) return base;
  if (fiber->kind == PRODUCT && source->kind == PRODUCT &&
      convert(k, fiber->as.bind.domain, source->as.bind.domain)) {
    Value *x = fresh(k);
    Value *codomain = line(k, i, instantiate(k, fiber, x));
    Value *body = transport(k, codomain, apply(k, base, x, NULL));
    return bind_value(k, FUNCTION, fiber->as.bind.domain, x, body);
  }
  if (fiber->kind == PATH_TYPE && source->kind == PATH_TYPE &&
      convert(k, fiber->as.path.family, source->as.path.family)) {
    Value *j = fresh(k);
    Value *type = apply(k, source->as.path.family, j, NULL);
    Value *start = line(k, i, fiber->as.path.start);
    Value *end = line(k, i, fiber->as.path.end);
    Value *cap = apply(k, base, j, source);
    return line(k, j, compose(k, type, ends(k, j, start, end, NULL), cap));
  }
  return stuck(k, COERCION, family, NULL, base);
}

Value *transport(Kernel *k, Value *family, Value *base) {
  Value *result;
  enter(k);
  result = move(k, family, base);
  leave(k);
  return result;
}

/* Distribute a box over a dependent function or a path. For the latter,
 * the new argument is a dimension and the endpoint walls are mandatory. */
static Value *pointwise(Kernel *k, Value *type, System *walls, Value *base) {
  int path = type->kind == PATH_TYPE;
  Value *x = fresh(k);
  Value *cap = apply(k, base, x, path ? type : NULL);
  Value *domain, *fiber, *body;
  System *out = NULL;
  for (; walls; walls = walls->next) {
    Value *i = fresh(k);
    Value *f = apply(k, walls->tube, i, NULL);
    Value *boundary = path ? substitute(k, type, walls->face) : NULL;
    Value *at = apply(k, f, x, boundary);
    out = wall(k, walls->face, line(k, i, at), out);
  }
  if (path) {
    domain = &interval;
    fiber = apply(k, type->as.path.family, x, NULL);
    out = ends(k, x, constant(k, type->as.path.start), constant(k, type->as.path.end), out);
  } else {
    domain = type->as.bind.domain;
    fiber = instantiate(k, type, x);
  }
  body = compose(k, fiber, out, cap);
  return bind_value(k, FUNCTION, domain, x, body);
}

static Value *fill(Kernel *k, Value *type, System *walls, Value *base) {
  System *s;
  for (s = walls; s; s = s->next) {
    spend(k);
    if (!s->face) return apply(k, s->tube, &one, NULL);
  }
  /* Empty or stationary tubes give the base. A loop with equal endpoints
   * need not be stationary, so compare the whole section. */
  for (s = walls; s; s = s->next) {
    Value *cap = substitute(k, base, s->face);
    if (!convert(k, s->tube, constant(k, cap))) break;
  }
  if (!s) return base;
  if (type->kind == PRODUCT || type->kind == PATH_TYPE)
    return pointwise(k, type, walls, base);
  return stuck(k, COMPOSITION, type, walls, base);
}

Value *compose(Kernel *k, Value *type, System *walls, Value *base) {
  Value *result;
  enter(k);
  result = fill(k, type, walls, base);
  leave(k);
  return result;
}
