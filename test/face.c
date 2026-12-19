/* An independent finite oracle for the semantic interval. Truth tables
 * classify monotone lattice terms. A partial assignment forces an end
 * exactly when all its completions have that end. */
#include "../src/kernel.h"
#include <stdio.h>
#include <stdlib.h>

static void check(int ok, const char *message) {
  if (!ok) {
    fprintf(stderr, "face: %s\n", message);
    exit(1);
  }
}

static int monotone(unsigned table) {
  unsigned x, y;
  for (x = 0; x < 8; x++)
    for (y = 0; y < 8; y++)
      if ((x & y) == x && (table & (1u << x)) && !(table & (1u << y))) return 0;
  return 1;
}

static Value *expression(Kernel *k, Value **dims, unsigned table) {
  unsigned x, i;
  Value *out = &zero;
  for (x = 0; x < 8; x++) {
    Value *term = &one;
    if (!(table & (1u << x))) continue;
    for (i = 0; i < 3; i++)
      if (x & (1u << i)) term = lattice(k, MEET, term, dims[i]);
    out = lattice(k, JOIN, out, term);
  }
  return out;
}

/* Check coverage by inspecting the actual literals, without invoking the
 * kernel's implication or equality procedures. */
static int holds(System *s, Assignment *env) {
  for (; s; s = s->next) {
    Assignment *a;
    for (a = s->face; a; a = a->next) {
      Assignment *b;
      for (b = env; b; b = b->next)
        if (a->key == b->key && a->value == b->value) break;
      if (!b) break;
    }
    if (!a) return 1;
  }
  return 0;
}

static void oracle(Kernel *k, Value **dims, unsigned table, Value *value) {
  unsigned mask, bits;
  System *left = split(k, value, &zero);
  System *right = split(k, value, &one);
  check(!intersect(k, left, right), "opposite faces meet");
  for (mask = 0; mask < 8; mask++) {
    for (bits = 0; bits < 8; bits++) {
      unsigned x, i, possible = 0;
      Assignment *env = NULL;
      Value *restricted;
      if ((bits & mask) != bits) continue;
      for (i = 0; i < 3; i++)
        if (mask & (1u << i))
          env = equation(k, dims[i], (bits & (1u << i)) ? &one : &zero, env);
      for (x = 0; x < 8; x++)
        if ((x & mask) == bits) possible |= 1u << x;
      restricted = substitute(k, value, env);
      check(holds(left, env) == !(table & possible), "zero cover");
      check(holds(right, env) == ((table & possible) == possible), "one cover");
      check(holds(left, env) == (restricted == &zero), "zero restriction");
      check(holds(right, env) == (restricted == &one), "one restriction");
    }
  }
}

static void tables(Kernel *k) {
  Value *dims[3], *terms[256] = {0};
  unsigned a, b, count = 0;
  k->fuel = 200000;
  for (a = 0; a < 3; a++) dims[a] = fresh(k);
  for (a = 0; a < 256; a++) {
    if (!monotone(a)) continue;
    terms[a] = expression(k, dims, a);
    oracle(k, dims, a, terms[a]);
    count++;
  }
  check(count == 20, "expected twenty three-variable tables");
  for (a = 0; a < 256; a++) {
    if (!terms[a]) continue;
    for (b = 0; b < 256; b++) {
      if (!terms[b]) continue;
      k->fuel = 200000;
      check(convert(k, terms[a], terms[b]) == (a == b), "table equality");
      check(convert(k, lattice(k, MEET, terms[a], terms[b]), terms[a & b]), "meet");
      check(convert(k, lattice(k, JOIN, terms[a], terms[b]), terms[a | b]), "join");
      check(!k->depth, "unbalanced recursion accounting");
    }
  }
}

int main(void) {
  static Kernel kernel;
  static Program program;
  static Definition def;
  kernel.program = &program;
  kernel.def = &def;
  if (setjmp(kernel.stop)) {
    fprintf(stderr, "face: %s\n", program.error.code);
    return 1;
  }
  tables(&kernel);
  free_kernel(&kernel);
  puts("face: 20 tables, 540 restrictions, 400 pairs ok");
  return 0;
}
