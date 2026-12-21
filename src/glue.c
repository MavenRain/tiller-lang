#include "cubical.h"

Value *chart(Kernel *k, Value *type, Value *value) {
  Value *c = node(k, CHART);
  c->as.chart.type = type;
  c->as.chart.value = value;
  return c;
}

static Value *total(Kernel *k, System *s) {
  for (; s; s = s->next) {
    spend(k);
    if (!s->face) return s->tube;
  }
  return NULL;
}

/* A raw description is retained by a neutral unglue. Reducing just the
 * type would lose the map needed on a subsequently total face. */
Value *glue_data(Kernel *k, Value *type, System *charts) {
  Value *data = node(k, GLUE_TYPE);
  data->as.kan.type = type;
  data->as.kan.walls = charts;
  data->as.kan.base = total(k, charts);
  return data;
}

Value *glue_type(Value *data) {
  Value *c = data->as.kan.base;
  if (c) return c->as.chart.type->as.equivalence.source;
  return data->as.kan.walls ? data : data->as.kan.type;
}

Value *restrict_glue(Kernel *k, Value *data, Assignment *env) {
  Value *type = substitute(k, data->as.kan.type, env);
  System *charts = restrict_system(k, data->as.kan.walls, env);
  System *s;
  /* A universe box may have become stationary on all surviving faces.
   * Test its actual tubes. An explicit chart, even an identity, carries
   * no such reduction, and matching endpoints alone do not suffice. */
  for (s = charts; s; s = s->next) {
    Value *c = s->tube, *line = c->as.chart.tube;
    if (!line || !convert(k, line, constant(k, c->as.chart.type->as.equivalence.target))) break;
  }
  if (!s) charts = NULL;
  return glue_data(k, type, charts);
}

Value *glue(Kernel *k, Value *data, System *parts, Value *base) {
  Value *v;
  if (!data->as.kan.walls) return base;
  if (data->as.kan.base) return total(k, parts);
  v = node(k, GLUED);
  v->as.kan.type = data;
  v->as.kan.base = base;
  v->as.kan.walls = parts;
  return v;
}

static Value *image(Kernel *k, Value *c, Value *x) {
  return apply(k, equiv_field(k, c->as.chart.value, FORWARD), x, NULL);
}

Value *unglue(Kernel *k, Value *data, Value *v) {
  Value *out;
  if (!data->as.kan.walls) return v;
  if (data->as.kan.base) return image(k, data->as.kan.base, v);
  if (v->kind == GLUED) return v->as.kan.base;
  out = node(k, UNGLUED);
  out->as.kan.type = data;
  out->as.kan.base = v;
  return out;
}

int glue_eta(Kernel *k, Value *intro, Value *v) {
  System *s;
  if (!convert_at(k, intro->as.kan.type->as.kan.type, intro->as.kan.base,
                  unglue(k, intro->as.kan.type, v))) return 0;
  for (s = intro->as.kan.walls; s; s = s->next) {
    Value *part_type = glue_type(restrict_glue(k, intro->as.kan.type, s->face));
    spend(k);
    if (!convert_at(k, part_type, s->tube, substitute(k, v, s->face))) return 0;
  }
  return 1;
}

/* Over a new target chart, start in the fiber over b at (g b, retract b).
 * On the old faces we must end at each prescribed x with f x = b, with
 * the constant witness there. Section moves the first coordinate. The
 * triangle aligns the second with the image of that very section. */
typedef struct { Value *element, *proof; } Fiber;

static Fiber extend_fiber(Kernel *k, Value *c, Value *b, System *old, int need_proof) {
  Value *type = c->as.chart.type, *e = c->as.chart.value;
  Value *a = type->as.equivalence.source, *ambient = type->as.equivalence.target;
  Value *x = total(k, old), *start, *paths, *witness, *t, *i, *j, *partial;
  System *s, *sections = NULL, *triangles = NULL, *ends = NULL;
  if (x) return (Fiber){x, constant(k, b)};
  start = apply(k, equiv_field(k, e, INVERSE), b, NULL);
  if (!old && !need_proof) return (Fiber){start, NULL};
  i = fresh(k);
  j = fresh(k);
  for (s = old; s; s = s->next) {
    Value *local = substitute(k, c, s->face);
    Value *eq = local->as.chart.value, *source = local->as.chart.type;
    Value *section = apply(k, equiv_field(k, eq, SECTION), s->tube, NULL);
    Value *boundary = instantiate(k, field_type(k, source, eq, SECTION), s->tube);
    Value *u = line(k, i, apply(k, section, i, boundary));
    sections = wall(k, s->face, u, sections);
    if (need_proof) {
      Value *triangle = apply(k, equiv_field(k, eq, COHERENCE), s->tube, NULL);
      Value *p = instantiate(k, field_type(k, source, eq, COHERENCE), s->tube);
      Value *tail = apply(k, u, lattice(k, JOIN, i, j), NULL);
      triangles = wall(k, s->face, line(k, i, apply(k, triangle, i, p)), triangles);
      ends = wall(k, s->face, line(k, i, image(k, local, tail)), ends);
    }
  }
  if (!need_proof) return (Fiber){compose(k, a, sections, start), NULL};
  witness = apply(k, equiv_field(k, e, RETRACT), b, NULL);
  paths = path_type(k, constant(k, ambient), image(k, c, start), b);
  if (!old) return (Fiber){start, line(k, j, apply(k, witness, j, paths))};
  t = filler(k, constant(k, a), sections, start, TO_ONE);
  partial = compose(k, paths, triangles, witness);
  ends = wall(k, equation(k, j, &zero, NULL),
              line(k, i, image(k, c, apply(k, t, i, NULL))), ends);
  ends = wall(k, equation(k, j, &one, NULL), constant(k, b), ends);
  witness = compose(k, ambient, ends, apply(k, partial, j, paths));
  return (Fiber){apply(k, t, &one, NULL), line(k, j, witness)};
}

/* The persistent region is the union of faces independent of i. An opaque
 * dimension application introduced by specialization can itself depend
 * on i. Keep the coercion neutral until its dependence is known. */
static int persistence(Kernel *k, Assignment *face, Value *i) {
  Assignment at_zero = {i, &zero, NULL, 0};
  for (; face; face = face->next) {
    Value *key = face->key;
    spend(k);
    if (key == i) return 0;
    if (key->kind != VARIABLE && !convert(k, key, substitute(k, key, &at_zero))) return -1;
  }
  return 1;
}

Value *kan_glue(Kernel *k, Value *data, Value *i, System *walls, Value *base, Direction dir) {
  Value *start = data, *end = data, *cap, *result;
  System *s, *fixed = NULL, *lower = NULL, *parts = NULL, *proofs = NULL;
  int moving = i != NULL;
  if (moving) {
    Assignment from = {i, origin(dir), NULL, 0}, to = {i, target(dir), NULL, 0};
    start = restrict_glue(k, data, &from);
    end = restrict_glue(k, data, &to);
  } else i = fresh(k);
  cap = unglue(k, start, base);
  for (s = walls; s; s = s->next) {
    Value *restricted = restrict_glue(k, data, s->face);
    Value *u = unglue(k, restricted, apply(k, s->tube, i, NULL));
    lower = wall(k, s->face, line(k, i, u), lower);
  }
  for (s = data->as.kan.walls; s; s = s->next) {
    Value *c = s->tube, *local, *x, *lift;
    int keep = persistence(k, s->face, i);
    if (keep < 0) {
      Value *v = node(k, COERCION);
      v->as.kan.type = line(k, i, data);
      v->as.kan.base = base;
      v->as.kan.dir = dir;
      return v;
    }
    if (!keep) continue;
    local = c->as.chart.type->as.equivalence.source;
    x = substitute(k, base, s->face);
    lift = filler(k, line(k, i, local), restrict_system(k, walls, s->face), x, dir);
    fixed = wall(k, s->face, apply(k, lift, target(dir), NULL), fixed);
    lower = wall(k, s->face, line(k, i, image(k, c, apply(k, lift, i, NULL))), lower);
  }
  result = dependent_comp(k, line(k, i, data->as.kan.type), lower, cap, dir);
  if (!moving) return glue(k, data, fixed, result);
  if (!end->as.kan.walls) return result;
  if (end->as.kan.base)
    return extend_fiber(k, end->as.kan.base, result, fixed, 0).element;
  for (s = end->as.kan.walls; s; s = s->next) {
    Value *b = substitute(k, result, s->face);
    Fiber fiber = extend_fiber(k, s->tube, b, restrict_system(k, fixed, s->face), 1);
    parts = wall(k, s->face, fiber.element, parts);
    proofs = wall(k, s->face, fiber.proof, proofs);
  }
  /* The proofs run from the chosen images to the tentative result.
   * Fill from one to zero to obtain a base agreeing on all target faces. */
  result = hcomp(k, end->as.kan.type, proofs, result, TO_ZERO);
  return glue(k, end, parts, result);
}
