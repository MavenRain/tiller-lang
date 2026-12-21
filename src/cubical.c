#include "cubical.h"

/* The two copies of I share exactly their top. There is no new equation
 * between Dedekind expressions on either leg. */
Value twisted = {.kind = TW_INTERVAL};
Value low = {.kind = LEFT_LEG, .as.coordinate = &zero};
Value high = {.kind = RIGHT_LEG, .as.coordinate = &zero};
Value apex = {.kind = APEX};

Value *leg(Kernel *k, Kind side, Value *i) {
  Value *v;
  if (i == &one) return &apex;
  if (i == &zero) return side == LEFT_LEG ? &low : &high;
  v = node(k, side);
  v->as.coordinate = i;
  return v;
}

Value *swap_tw(Kernel *k, Value *path, Value *v) {
  Value *out;
  if (v->kind == SWAPPED) return v->as.swap.original;
  if (!path) {
    if (v == &apex) return v;
    if (v->kind == LEFT_LEG) return leg(k, RIGHT_LEG, v->as.coordinate);
    if (v->kind == RIGHT_LEG) return leg(k, LEFT_LEG, v->as.coordinate);
  } else {
    if (v->kind == TWISTED)
      return twist(k, v->as.twist.right, v->as.twist.left, v->as.twist.middle);
    if (v->kind == FUNCTION) {
      Value *s;
      if (!v->as.bind.var) return v;
      s = fresh(k);
      return bind_value(k, FUNCTION, &twisted, s, instantiate(k, v, swap_tw(k, NULL, s)));
    }
  }
  out = node(k, SWAPPED);
  out->as.swap.original = v;
  out->as.swap.path = path;
  return out;
}

Value *twist(Kernel *k, Value *left, Value *right, Value *middle) {
  Value *v = node(k, TWISTED);
  v->as.twist.left = left;
  v->as.twist.right = right;
  v->as.twist.middle = middle;
  return v;
}

Value *path_at(Kernel *k, Value *domain, Value *family, Value *a, Value *b) {
  Value *v = path_type(k, family, a, b);
  if (domain == &twisted) v->kind = TWISTED_TYPE;
  return v;
}

static Term twisted_type(Kernel *k, Binding *env, Expr *e) {
  Term f;
  Value *x, *y;
  if (e->as.cube.form == TW_PATH) {
    f = type_of(k, env, e->as.cube.first);
    f.value = bind_value(k, FUNCTION, &twisted, NULL, f.value);
  } else f = family(k, env, e->as.cube.first, &twisted);
  x = evaluate(k, env, e->as.cube.args[0], apply(k, f.value, &low, NULL)).value;
  y = evaluate(k, env, e->as.cube.args[1], apply(k, f.value, &high, NULL)).value;
  return (Term){f.type, path_at(k, &twisted, f.value, x, y)};
}

static Term pair_term(Kernel *k, Binding *env, Expr *e, Value *want) {
  Value *f, *m, *i, *l, *r;
  if (!want || want->kind != TWISTED_TYPE)
    refuse(k, e->at.start, "TW_GOAL", "twist needs a twisted path type",
           "give twist an expected TwPath or TwPathP");
  f = want->as.path.family;
  m = evaluate(k, env, e->as.cube.first, apply(k, f, &apex, NULL)).value;
  i = fresh(k);
  l = line(k, i, apply(k, f, leg(k, LEFT_LEG, i), NULL));
  r = line(k, i, apply(k, f, leg(k, RIGHT_LEG, i), NULL));
  l = path_type(k, l, want->as.path.start, m);
  r = path_type(k, r, want->as.path.end, m);
  l = line(k, i, apply(k, evaluate(k, env, e->as.cube.args[0], l).value, i, l));
  r = line(k, i, apply(k, evaluate(k, env, e->as.cube.args[1], r).value, i, r));
  return (Term){want, twist(k, l, r, m)};
}

static Term swap_term(Kernel *k, Binding *env, Expr *arg) {
  Term t = evaluate(k, env, arg, NULL);
  Value *p = t.type, *s, *f;
  if (p == &twisted) return (Term){p, swap_tw(k, NULL, t.value)};
  if (p->kind != TWISTED_TYPE)
    refuse(k, arg->at.start, "TW_SWAP", "expected a twisted dimension or twisted path",
           "give swap a Tw [2] point, TwPath or TwPathP");
  s = fresh(k);
  f = apply(k, p->as.path.family, swap_tw(k, NULL, s), NULL);
  f = bind_value(k, FUNCTION, &twisted, s, f);
  return (Term){path_at(k, &twisted, f, p->as.path.end, p->as.path.start),
                swap_tw(k, p, t.value)};
}

static Term fibrant(Kernel *k, Term t, Expr *e) {
  if (t.type == &sort)
    refuse(k, e->at.start, "KAN_TYPE", "operation requires a fibrant type",
           "use a type in a universe instead of the dimension sort");
  return t;
}

static Term witness(Kernel *k, Binding *env, Expr *e) {
  Term t = evaluate(k, env, e, NULL);
  if (t.type->kind != EQUIV_TYPE)
    refuse(k, e->at.start, "EQUIV_TYPE", "expected an equivalence",
           "supply a term of type Equiv [A, B]");
  return t;
}

static Term equivalence(Kernel *k, Binding *env, Expr *e) {
  Expr *a = e->as.cube.first, *b = e->as.cube.second;
  Term x = fibrant(k, type_of(k, env, a), a);
  Term y;
  Value *type, *v;
  EquivField field;
  if (e->as.cube.form == EQ_ID)
    return (Term){equiv_type(k, x.value, x.value, x.type), identity_equiv(k, x.value, x.type)};
  y = fibrant(k, type_of(k, env, b), b);
  if (x.type->as.level != y.type->as.level)
    refuse(k, b->at.start, "EQUIV_LEVEL", "equivalence endpoints have different universe levels",
           "use two types in the same universe");
  type = equiv_type(k, x.value, y.value, x.type);
  if (e->as.cube.form == EQ_TYPE) return (Term){x.type, type};
  v = equiv_value(k, type);
  for (field = FORWARD; field < EQ_FIELDS; field++) {
    Value *goal = field_type(k, type, v, field);
    v->as.equiv->field[field] = evaluate(k, env, e->as.cube.args[field], goal).value;
  }
  return (Term){type, v};
}

/* An impossible face still gets a full scope and typing check in the
 * ambient context. Only the compatibility equations are vacuous there. */
static Term glue_term(Kernel *k, Binding *env, Expr *e) {
  Expr *b = e->as.cube.first;
  Term type = fibrant(k, type_of(k, env, b), b);
  Value *base = NULL, *data;
  System *charts = NULL, *parts = NULL;
  Wall *w;
  if (e->as.cube.form == GL_INTRO)
    base = evaluate(k, env, e->as.cube.args[0], type.value).value;
  for (w = e->as.cube.walls; w; w = w->next) {
    System *s = cofibration(k, env, w->face);
    do {
      Assignment *face = s ? s->face : NULL;
      Binding *scope = on_face(k, env, face);
      Term t = witness(k, scope, w->tube);
      Value *c = chart(k, t.type, t.value);
      Value *target_type = substitute(k, type.value, face);
      if (!convert(k, t.type->as.equivalence.universe, type.type) ||
          !convert(k, t.type->as.equivalence.target, target_type))
        refuse(k, w->tube->at.start, "GLUE_TARGET", "equivalence does not target the base on this face",
               "check the target type and its universe level");
      if (s && !compatible(k, charts, face, c))
        refuse(k, w->tube->at.start, "GLUE_OVERLAP", "Glue charts disagree on an intersection",
               "use compatible equivalences on the common face");
      if (w->part) {
        Value *x = evaluate(k, scope, w->part, t.type->as.equivalence.source).value;
        if (s) {
          Value *image = apply(k, equiv_field(k, t.value, FORWARD), x, NULL);
          if (!convert_at(k, target_type, image, substitute(k, base, face)))
            refuse(k, w->part->at.start, "GLUE_BASE", "partial element does not map to the base",
                   "check the forward image on this face");
          if (!compatible(k, parts, face, x))
            refuse(k, w->part->at.start, "GLUE_PART", "partial elements disagree on an intersection",
                   "use matching elements on the common face");
          parts = wall(k, face, x, parts);
        }
      }
      if (s) charts = wall(k, face, c, charts);
    } while (s && (s = s->next) != NULL);
  }
  data = glue_data(k, type.value, charts);
  if (e->as.cube.form == GL_TYPE) return (Term){type.type, glue_type(data)};
  if (base) return (Term){glue_type(data), glue(k, data, parts, base)};
  base = evaluate(k, env, e->as.cube.args[0], glue_type(data)).value;
  return (Term){type.value, unglue(k, data, base)};
}

/* A declared proposition is already truncated at every level from -1
 * up. Require the actual contraction even when only checking formation.
 * Its application, not a global conversion rule, identifies proofs. */
static Term local_prop(Kernel *k, Binding *env, Expr *e) {
  Expr *a = e->as.cube.first;
  Term p = fibrant(k, type_of(k, env, a), a);
  Value *x = fresh(k), *y = fresh(k), *proof;
  Value *goal = path_type(k, constant(k, p.value), x, y);
  goal = bind_value(k, PRODUCT, p.value, y, goal);
  goal = bind_value(k, PRODUCT, p.value, x, goal);
  if (e->as.cube.form == IS_PROP) return (Term){p.type, goal};
  proof = evaluate(k, env, e->as.cube.second, goal).value;
  if (e->as.cube.form == TRUNCATION) return p;
  x = evaluate(k, env, e->as.cube.args[0], p.value).value;
  y = evaluate(k, env, e->as.cube.args[1], p.value).value;
  return (Term){path_type(k, constant(k, p.value), x, y),
                apply(k, apply(k, proof, x, NULL), y, NULL)};
}

Term cubical_term(Kernel *k, Binding *env, Expr *e, Value *want) {
  Expr *a = e->as.cube.first;
  CubicalForm op = e->as.cube.form;
  Term t;
  switch (op) {
    case TW_SORT:
      while (a->kind == GROUP) a = a->as.group;
      if (a->kind != NUMBER || a->at.end - a->at.start.offset != 1 ||
          k->program->source[a->at.start.offset] != '2')
        refuse(k, a->at.start, "TW_SIZE", "expected the twisted interval of 2", "write Tw [2]");
      return (Term){&sort, &twisted};
    case TW_LEFT: case TW_RIGHT:
      t = evaluate(k, env, a, &interval);
      return (Term){&twisted, leg(k, op == TW_LEFT ? LEFT_LEG : RIGHT_LEG, t.value)};
    case TW_SWAP: return swap_term(k, env, a);
    case TW_PATH: case TW_PATHP: return twisted_type(k, env, e);
    case TW_PAIR: return pair_term(k, env, e, want);
    case EQ_TYPE: case EQ_MAKE: case EQ_ID: return equivalence(k, env, e);
    case EQ_FORWARD: case EQ_INVERSE: case EQ_SECTION: case EQ_RETRACT: case EQ_COHERENCE: {
      EquivField field = (EquivField)(op - EQ_FORWARD);
      t = witness(k, env, a);
      return (Term){field_type(k, t.type, t.value, field), equiv_field(k, t.value, field)};
    }
    case EQ_LINE: {
      Value *x, *y;
      t = fibrant(k, family(k, env, a, &interval), a);
      x = apply(k, t.value, &zero, NULL);
      y = apply(k, t.value, &one, NULL);
      return (Term){equiv_type(k, x, y, t.type), path_equiv(k, t.value, TO_ONE, t.type)};
    }
    case EQ_UA:
      t = witness(k, env, a);
      return (Term){path_type(k, constant(k, t.type->as.equivalence.universe),
                              t.type->as.equivalence.source, t.type->as.equivalence.target),
                    ua(k, t.type, t.value)};
    case GL_TYPE: case GL_INTRO: case GL_ELIM: return glue_term(k, env, e);
    case IS_PROP: case TRUNCATION: case SQUASH: return local_prop(k, env, e);
  }
  return (Term){0};
}
