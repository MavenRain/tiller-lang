#include "cubical.h"

Value *equiv_type(Kernel *k, Value *a, Value *b, Value *level) {
  Value *v = node(k, EQUIV_TYPE);
  v->as.equivalence.source = a;
  v->as.equivalence.target = b;
  v->as.equivalence.universe = level;
  return v;
}

Value *equiv_value(Kernel *k, Value *type) {
  Value *v = node(k, EQUIVALENCE);
  v->as.equiv = storage(k, sizeof(Equivalence));
  v->as.equiv->type = type;
  return v;
}

Value *identity_equiv(Kernel *k, Value *a, Value *level) {
  Value *v = equiv_value(k, equiv_type(k, a, a, level));
  Value **fields = v->as.equiv->field;
  Value *x = fresh(k);
  fields[FORWARD] = fields[INVERSE] = bind_value(k, FUNCTION, a, x, x);
  fields[SECTION] = fields[RETRACT] = bind_value(k, FUNCTION, a, x, constant(k, x));
  fields[COHERENCE] = bind_value(k, FUNCTION, a, x, constant(k, constant(k, x)));
  return v;
}

/* Half-adjoint data. In addition to gf ~ id and fg ~ id, check the
 * triangle retract(f x) = ap f (section x) in the actual path space.
 * No proof fields are identified by fiat. */
Value *field_type(Kernel *k, Value *type, Value *e, EquivField field) {
  Value *a = type->as.equivalence.source, *b = type->as.equivalence.target;
  Value *f, *g, *x, *y, *z, *section, *i, *left, *right, *paths;
  if (field == FORWARD) return arrow(k, a, b);
  if (field == INVERSE) return arrow(k, b, a);
  f = equiv_field(k, e, FORWARD);
  g = equiv_field(k, e, INVERSE);
  x = fresh(k);
  if (field == RETRACT) {
    z = apply(k, f, apply(k, g, x, NULL), NULL);
    return bind_value(k, PRODUCT, b, x, path_type(k, constant(k, b), z, x));
  }
  y = apply(k, f, x, NULL);
  z = apply(k, g, y, NULL);
  section = path_type(k, constant(k, a), z, x);
  if (field == SECTION) return bind_value(k, PRODUCT, a, x, section);
  i = fresh(k);
  paths = path_type(k, constant(k, b), apply(k, f, z, NULL), y);
  left = apply(k, equiv_field(k, e, RETRACT), y, NULL);
  right = apply(k, equiv_field(k, e, SECTION), x, NULL);
  right = line(k, i, apply(k, f, apply(k, right, i, section), NULL));
  return bind_value(k, PRODUCT, a, x, path_type(k, constant(k, paths), left, right));
}

/* A dependent record fills in field order. Later fields use the entire
 * generated lines of their predecessors, including both homotopies.
 * For a projection only compute the prefix needed for that projection. */
static Value *move_fields(Kernel *k, Value *type, Value *i, System *walls, Value *base,
                          Direction dir, EquivField last) {
  Value *partial = last > INVERSE ? equiv_value(k, type) : NULL;
  EquivField field;
  for (field = FORWARD; field <= last; field++) {
    Value *family, *start;
    System *s, *faces = NULL;
    if (last == INVERSE && field == FORWARD) continue;
    if (last == RETRACT && field == SECTION) continue;
    family = line(k, i, field_type(k, type, partial, field));
    start = equiv_field(k, base, field);
    for (s = walls; s; s = s->next) {
      Value *j = fresh(k);
      Value *u = equiv_field(k, apply(k, s->tube, j, NULL), field);
      faces = wall(k, s->face, line(k, j, u), faces);
    }
    if (field == last) return dependent_comp(k, family, faces, start, dir);
    partial->as.equiv->field[field] = apply(k, filler(k, family, faces, start, dir), i, NULL);
  }
  return NULL;
}

Value *kan_equiv(Kernel *k, Value *type, Value *i, System *walls, Value *base, Direction dir) {
  /* Retain the checked box. Forcing a map must not recursively fill all
   * the path spaces in its proofs. Substitution still retries the box. */
  Value *v = node(k, EQUIV_KAN);
  v->as.kan.type = i ? line(k, i, type) : type;
  v->as.kan.base = base;
  v->as.kan.walls = walls;
  v->as.kan.dir = dir;
  return v;
}

/* Path induction transports the identity of the initial fiber in
 * Equiv [initial, F i]. The first two fields simplify to the forward
 * and backward transports. Delay the dependent fields until selected. */
static Value *induced_field(Kernel *k, Value *v, EquivField field) {
  Value *family = v->as.induced.line, *level = v->as.induced.universe;
  Direction dir = v->as.induced.dir;
  Value *i, *a, *type, *start;
  if (field == FORWARD || field == INVERSE) {
    Value *x = fresh(k);
    if (field == INVERSE) dir = dir == TO_ONE ? TO_ZERO : TO_ONE;
    a = apply(k, family, origin(dir), NULL);
    return bind_value(k, FUNCTION, a, x, coerce(k, family, x, dir));
  }
  i = fresh(k);
  a = apply(k, family, origin(dir), NULL);
  type = equiv_type(k, a, apply(k, family, i, NULL), level);
  start = identity_equiv(k, a, level);
  return move_fields(k, type, i, NULL, start, dir, field);
}

static Value *compute_field(Kernel *k, Value *equiv, EquivField field) {
  Value *v;
  if (equiv->kind == EQUIV_KAN) {
    Value *type = equiv->as.kan.type, *i = fresh(k);
    enter(k);
    if (!equiv->as.kan.walls) type = apply(k, type, i, NULL);
    v = move_fields(k, type, i, equiv->as.kan.walls, equiv->as.kan.base,
                    equiv->as.kan.dir, field);
    leave(k);
    return v;
  }
  enter(k);
  v = induced_field(k, equiv, field);
  leave(k);
  return v;
}

/* Keep a suspended field attached to the entire checked box or line.
 * Restriction then acts on its head first. In particular a neutral path
 * can become ua, recovering the supplied homotopies and triangle. */
Value *equiv_field(Kernel *k, Value *equiv, EquivField field) {
  Value *v;
  if (equiv->kind == EQUIVALENCE) return equiv->as.equiv->field[field];
  if (field <= INVERSE && (equiv->kind == INDUCED || equiv->kind == EQUIV_KAN))
    return compute_field(k, equiv, field);
  v = node(k, PROJECTION);
  v->as.projection.field = field;
  v->as.projection.value = equiv;
  return v;
}

Value *expand_projection(Kernel *k, Value *v) {
  Value *e = v->as.projection.value;
  if (e->kind == INDUCED && e->as.induced.dir == TO_ONE) {
    Value *fiber = apply(k, e->as.induced.line, fresh(k), NULL);
    /* A neutral or partial head may still specialize to an encoded
     * witness. Only unfold path induction past a stable constructor. */
    if (fiber->kind != PRODUCT && fiber->kind != PATH_TYPE &&
        fiber->kind != TWISTED_TYPE && fiber->kind != EQUIV_TYPE)
      return v;
  }
  return compute_field(k, e, v->as.projection.field);
}

int same_induced_kan(Kernel *k, Value *induced, Value *kan) {
  Value *family = induced->as.induced.line, *level = induced->as.induced.universe;
  Direction dir = induced->as.induced.dir;
  Value *i, *a, *type, *base;
  if (kan->as.kan.walls || kan->as.kan.dir != dir) return 0;
  if (dir == TO_ONE) {
    Value *fiber = apply(k, family, fresh(k), NULL);
    if (fiber->kind != PRODUCT && fiber->kind != PATH_TYPE &&
        fiber->kind != TWISTED_TYPE && fiber->kind != EQUIV_TYPE)
      return 0;
  }
  i = fresh(k);
  a = apply(k, family, origin(dir), NULL);
  type = line(k, i, equiv_type(k, a, apply(k, family, i, NULL), level));
  base = identity_equiv(k, a, level);
  return convert(k, kan->as.kan.type, type) && convert(k, kan->as.kan.base, base);
}

/* The universe path has the target as ambient type, the supplied chart
 * at zero and the identity chart at one. It is an ordinary dimension
 * abstraction. Transport uses the same Glue computation as written charts. */
Value *ua(Kernel *k, Value *type, Value *equiv) {
  Value *b = type->as.equivalence.target;
  Value *id = identity_equiv(k, b, type->as.equivalence.universe);
  Value *i = fresh(k);
  Value *end = chart(k, id->as.equiv->type, id);
  System *s = wall(k, equation(k, i, &one, NULL), end, NULL);
  s = wall(k, equation(k, i, &zero, NULL), chart(k, type, equiv), s);
  return line(k, i, glue_type(glue_data(k, b, s)));
}

Value *path_equiv(Kernel *k, Value *family, Direction dir, Value *level) {
  Value *i = fresh(k);
  Value *fiber = apply(k, family, i, NULL);
  Value *a = apply(k, family, origin(dir), NULL);
  Value *v;
  if (convert(k, fiber, a)) return identity_equiv(k, a, level);
  /* Recover an encoded witness only if the entire generic fiber is its
   * encoding. Endpoint agreement alone does not suffice. */
  if (dir == TO_ONE && fiber->kind == GLUE_TYPE) {
    System *s;
    for (s = fiber->as.kan.walls; s; s = s->next) {
      Assignment *p = s->face;
      spend(k);
      if (p && p->key == i && p->value == &zero && !p->next) {
        Value *c = s->tube;
        Value *encoded = ua(k, c->as.chart.type, c->as.chart.value);
        if (convert(k, fiber, apply(k, encoded, i, NULL))) return c->as.chart.value;
      }
    }
  }
  v = node(k, INDUCED);
  v->as.induced.line = family;
  v->as.induced.dir = dir;
  v->as.induced.universe = level;
  return v;
}
