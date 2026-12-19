#include "kernel.h"

Assignment *equation(Kernel *k, Value *key, Value *value, Assignment *next) {
  Assignment *a = allocate(k);
  a->key = key;
  a->value = value;
  a->next = next;
  return a;
}

System *wall(Kernel *k, Assignment *face, Value *tube, System *next) {
  System *s = allocate(k);
  s->face = face;
  s->tube = tube;
  s->next = next;
  return s;
}

static Value *lookup(Kernel *k, Assignment *a, Value *key) {
  for (; a; a = a->next) {
    spend(k);
    if (convert(k, a->key, key)) return a->value;
  }
  return NULL;
}

static int implies(Kernel *k, Assignment *a, Assignment *b) {
  for (; b; b = b->next) {
    spend(k);
    if (lookup(k, a, b->key) != b->value) return 0;
  }
  return 1;
}

/* Conjunction. Failure means the intersection is empty. A successful
 * intersection with no assignments is the entire cube. */
static int combine(Kernel *k, Assignment *a, Assignment *b, Assignment **out) {
  for (; b; b = b->next) {
    Value *v = lookup(k, a, b->key);
    if (v && v != b->value) return 0;
    if (!v) a = equation(k, b->key, b->value, a);
  }
  *out = a;
  return 1;
}

/* Keep the minimal clauses of a positive disjunctive normal form.
 * Only use this for bare faces. Every user tube must first be checked. */
static void include(Kernel *k, System **out, Assignment *face) {
  System **p = out;
  while (*p) {
    spend(k);
    if (implies(k, face, (*p)->face)) return;
    if (implies(k, (*p)->face, face)) *p = (*p)->next;
    else p = &(*p)->next;
  }
  *p = wall(k, face, NULL, NULL);
}

System *intersect(Kernel *k, System *a, System *b) {
  System *out = NULL, *s;
  Assignment *face;
  for (; a; a = a->next) {
    spend(k);
    for (s = b; s; s = s->next) {
      spend(k);
      if (combine(k, a->face, s->face, &face)) include(k, &out, face);
    }
  }
  return out;
}

/* meet = 1 and join = 0 split conjunctively. Their dual tests split
 * disjunctively. No rule turns (i = 0) or (i = 1) into the whole cube. */
System *split(Kernel *k, Value *dim, Value *end) {
  System *s, *a, *b;
  spend(k);
  if (dim == &zero || dim == &one)
    return dim == end ? wall(k, NULL, NULL, NULL) : NULL;
  if (dim->kind != MEET && dim->kind != JOIN)
    return wall(k, equation(k, dim, end, NULL), NULL, NULL);
  enter(k);
  a = split(k, dim->as.op.left, end);
  b = split(k, dim->as.op.right, end);
  if ((dim->kind == MEET) == (end == &one)) a = intersect(k, a, b);
  else for (s = b; s; s = s->next) include(k, &a, s->face);
  leave(k);
  return a;
}

static int agree(Kernel *k, Value *a, Value *b, Assignment *face) {
  Value *left, *right;
  if (a == b) return 1;
  left = substitute(k, a, face);
  right = substitute(k, b, face);
  return convert(k, left, right);
}

int compatible(Kernel *k, System *walls, Assignment *face, Value *tube) {
  Assignment *both;
  for (; walls; walls = walls->next) {
    spend(k);
    if (combine(k, face, walls->face, &both) && !agree(k, tube, walls->tube, both))
      return 0;
  }
  return 1;
}

/* Inclusion is tested at the generic point of each face. On that face
 * the two partial elements must agree, independently of list order. */
static int covered(Kernel *k, System *a, System *b) {
  System *s;
  for (; a; a = a->next) {
    spend(k);
    for (s = b; s; s = s->next) {
      spend(k);
      if (implies(k, a->face, s->face)) break;
    }
    if (!s || !agree(k, a->tube, s->tube, a->face)) return 0;
  }
  return 1;
}

int same_system(Kernel *k, System *a, System *b) {
  return covered(k, a, b) && covered(k, b, a);
}

/* A substitution may discard a wall, split it in several, or make it
 * unconditional. Substitute in its already checked tube as well. */
System *restrict_system(Kernel *k, System *walls, Assignment *env) {
  System *out = NULL;
  for (; walls; walls = walls->next) {
    Assignment *a;
    System *s = wall(k, NULL, NULL, NULL);
    Value *tube;
    for (a = walls->face; a && s; a = a->next) {
      Value *d = substitute(k, a->key, env);
      s = intersect(k, s, split(k, d, a->value));
    }
    if (!s) continue;
    tube = substitute(k, walls->tube, env);
    for (; s; s = s->next)
      out = wall(k, s->face, substitute(k, tube, s->face), out);
  }
  return out;
}
