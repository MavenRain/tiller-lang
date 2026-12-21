#include "cubical.h"

Value *origin(Direction dir) { return dir == TO_ONE ? &zero : &one; }
Value *target(Direction dir) { return dir == TO_ONE ? &one : &zero; }
static Direction opposite(Direction dir) { return dir == TO_ONE ? TO_ZERO : TO_ONE; }

Value *line(Kernel *k, Value *i, Value *v) {
  return bind_value(k, FUNCTION, &interval, i, v);
}

static Value *stuck(Kernel *k, Kind kind, Value *type, System *walls,
                    Value *base, Direction dir) {
  Value *v = node(k, kind);
  v->as.kan.type = type;
  v->as.kan.walls = walls;
  v->as.kan.base = base;
  v->as.kan.dir = dir;
  return v;
}

/* Push the base and tubes into the target fiber before composing there.
 * At the target the remaining segment is constant. Both directions use
 * connections, never a reversal on dimensions. */
Value *dependent_comp(Kernel *k, Value *family, System *walls, Value *base, Direction dir) {
  System *out = NULL, *s;
  Value *type, *v;
  enter(k);
  for (s = walls; s; s = s->next) {
    spend(k);
    if (!s->face) {
      v = apply(k, s->tube, target(dir), NULL);
      leave(k);
      return v;
    }
  }
  type = apply(k, family, target(dir), NULL);
  if (walls && convert(k, family, constant(k, type))) {
    v = hcomp(k, type, walls, base, dir);
  } else {
    v = coerce(k, family, base, dir);
    for (; walls; walls = walls->next) {
      Value *i = fresh(k), *j = fresh(k);
      Value *p = lattice(k, dir == TO_ONE ? JOIN : MEET, i, j);
      Value *f = substitute(k, family, walls->face);
      Value *rest = line(k, j, apply(k, f, p, NULL));
      Value *u = apply(k, walls->tube, i, NULL);
      out = wall(k, walls->face, line(k, i, coerce(k, rest, u, dir)), out);
    }
    if (out) v = hcomp(k, type, out, v, dir);
  }
  leave(k);
  return v;
}

/* The initial segment from the source to i. At the source every tube is
 * stationary and the restricted family is constant. */
Value *filler(Kernel *k, Value *family, System *walls, Value *base, Direction dir) {
  Value *i = fresh(k), *j = fresh(k), *segment, *type, *v;
  System *out = NULL;
  enter(k);
  segment = lattice(k, dir == TO_ONE ? MEET : JOIN, i, j);
  type = line(k, j, apply(k, family, segment, NULL));
  for (; walls; walls = walls->next) {
    Value *u = apply(k, walls->tube, segment, NULL);
    out = wall(k, walls->face, line(k, j, u), out);
  }
  v = line(k, i, dependent_comp(k, type, out, base, dir));
  leave(k);
  return v;
}

/* Move an ordinary path, or one leg of a span. A leg has only its outer
 * end prescribed. At its other end both legs compute the same middle. */
static Value *move_path(Kernel *k, Value *fiber, Value *source, Value *i,
                        Value *base, Direction dir, Kind side) {
  Value *j = fresh(k);
  Value *x = side == INTERVAL ? j : leg(k, side, j);
  Value *at = apply(k, fiber->as.path.family, x, NULL);
  Value *a = side == RIGHT_LEG ? fiber->as.path.end : fiber->as.path.start;
  Value *cap = apply(k, base, x, source);
  System *walls = wall(k, equation(k, j, &zero, NULL), line(k, i, a), NULL);
  if (side == INTERVAL)
    walls = wall(k, equation(k, j, &one, NULL), line(k, i, fiber->as.path.end), walls);
  return line(k, j, dependent_comp(k, line(k, i, at), walls, cap, dir));
}

static Value *move(Kernel *k, Value *family, Value *base, Direction dir) {
  Value *i = fresh(k);
  Value *fiber = apply(k, family, i, NULL);
  Value *source = apply(k, family, origin(dir), NULL);
  if (convert(k, fiber, source)) return base;
  if (fiber->kind == PRODUCT) {
    Value *dom = fiber->as.bind.domain;
    Value *x = fresh(k), *arg = x, *start = x, *codomain, *body;
    if (!convert(k, dom, source->as.bind.domain)) {
      /* A contravariant argument starts in the target. Track its entire
       * line so that a dependent result is always in the right fiber. */
      Value *back = filler(k, line(k, i, dom), NULL, x, opposite(dir));
      start = apply(k, back, origin(dir), NULL);
      arg = apply(k, back, i, NULL);
      dom = apply(k, line(k, i, dom), target(dir), NULL);
    }
    codomain = line(k, i, instantiate(k, fiber, arg));
    body = coerce(k, codomain, apply(k, base, start, NULL), dir);
    return bind_value(k, FUNCTION, dom, x, body);
  }
  if (fiber->kind == PATH_TYPE)
    return move_path(k, fiber, source, i, base, dir, INTERVAL);
  if (fiber->kind == TWISTED_TYPE) {
    Value *l = move_path(k, fiber, source, i, base, dir, LEFT_LEG);
    Value *r = move_path(k, fiber, source, i, base, dir, RIGHT_LEG);
    return twist(k, l, r, apply(k, l, &one, NULL));
  }
  if (fiber->kind == GLUE_TYPE) return kan_glue(k, fiber, i, NULL, base, dir);
  if (fiber->kind == EQUIV_TYPE) return kan_equiv(k, fiber, i, NULL, base, dir);
  return stuck(k, COERCION, family, NULL, base, dir);
}

Value *coerce(Kernel *k, Value *family, Value *base, Direction dir) {
  Value *result;
  enter(k);
  result = move(k, family, base, dir);
  leave(k);
  return result;
}

Value *transport(Kernel *k, Value *family, Value *base) {
  return coerce(k, family, base, TO_ONE);
}

/* Distribute a box over a dependent function, path or twisted leg. */
static Value *pointwise(Kernel *k, Value *type, System *walls, Value *base,
                        Direction dir, Kind side) {
  int path = type->kind != PRODUCT;
  Value *j = fresh(k);
  Value *x = side == INTERVAL ? j : leg(k, side, j);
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
    Value *a = side == RIGHT_LEG ? type->as.path.end : type->as.path.start;
    domain = &interval;
    fiber = apply(k, type->as.path.family, x, NULL);
    out = wall(k, equation(k, j, &zero, NULL), constant(k, a), out);
    if (side == INTERVAL)
      out = wall(k, equation(k, j, &one, NULL), constant(k, type->as.path.end), out);
  } else {
    domain = type->as.bind.domain;
    fiber = instantiate(k, type, x);
  }
  body = hcomp(k, fiber, out, cap, dir);
  return bind_value(k, FUNCTION, domain, j, body);
}

static Value *fill(Kernel *k, Value *type, System *walls, Value *base, Direction dir) {
  System *s;
  for (s = walls; s; s = s->next) {
    spend(k);
    if (!s->face) return apply(k, s->tube, target(dir), NULL);
  }
  for (s = walls; s; s = s->next) {
    Value *cap = substitute(k, base, s->face);
    if (!convert(k, s->tube, constant(k, cap))) break;
  }
  if (!s) return base;
  if (type->kind == PRODUCT || type->kind == PATH_TYPE)
    return pointwise(k, type, walls, base, dir, INTERVAL);
  if (type->kind == TWISTED_TYPE) {
    Value *l = pointwise(k, type, walls, base, dir, LEFT_LEG);
    Value *r = pointwise(k, type, walls, base, dir, RIGHT_LEG);
    return twist(k, l, r, apply(k, l, &one, NULL));
  }
  if (type->kind == UNIVERSE) {
    System *charts = NULL;
    for (s = walls; s; s = s->next) {
      Value *a = apply(k, s->tube, target(dir), NULL);
      Value *b = substitute(k, base, s->face);
      Value *e = path_equiv(k, s->tube, opposite(dir), type);
      Value *c = chart(k, equiv_type(k, a, b, type), e);
      c->as.chart.tube = s->tube;
      charts = wall(k, s->face, c, charts);
    }
    return glue_type(glue_data(k, base, charts));
  }
  if (type->kind == GLUE_TYPE) return kan_glue(k, type, NULL, walls, base, dir);
  if (type->kind == EQUIV_TYPE) return kan_equiv(k, type, NULL, walls, base, dir);
  return stuck(k, COMPOSITION, type, walls, base, dir);
}

Value *hcomp(Kernel *k, Value *type, System *walls, Value *base, Direction dir) {
  Value *result;
  enter(k);
  result = fill(k, type, walls, base, dir);
  leave(k);
  return result;
}

Value *compose(Kernel *k, Value *type, System *walls, Value *base) {
  return hcomp(k, type, walls, base, TO_ONE);
}
