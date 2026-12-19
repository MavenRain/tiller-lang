/* Independent enumeration of the two different twisted categories.
 * Use the checked guest terms, including their declared observation maps. */
#include "../src/finite.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Kernel kernel;
static Program program;
static char source[16384];

static void check(int ok, const char *message) {
  if (!ok) {
    fprintf(stderr, "finite: %s\n", message);
    exit(1);
  }
}

static void fixture(const char *file, void (*test)(Kernel *)) {
  FILE *in = fopen(file, "rb");
  size_t n;
  check(in != NULL, file);
  n = fread(source, 1, sizeof(source), in);
  check(n < sizeof(source) && !ferror(in), "read fixture");
  check(fclose(in) == 0, "close fixture");
  parse(&program, source, n);
  kernel = (Kernel){0};
  check_definitions(&kernel, &program);
  check(!program.error.code && program.typed == program.parsed, file);
  if (setjmp(kernel.stop)) {
    fprintf(stderr, "finite: %s: %s\n", file, program.error.code);
    exit(1);
  }
  kernel.fuel = 200000;
  test(&kernel);
  check(!kernel.depth, "balanced semantic calls");
  free_kernel(&kernel);
  free_program(&program);
}

static Value *get(Kernel *k, const char *name) {
  Definition *d;
  for (d = program.first; d; d = d->next)
    if (d->name.end - d->name.start.offset == strlen(name) &&
        !memcmp(source + d->name.start.offset, name, strlen(name)))
      return resolve(k, NULL, d->name).value;
  check(0, name);
  return NULL;
}

static Quotient *carrier(Kernel *k, const char *name, unsigned size) {
  Value *v = get(k, name);
  check(v->kind == FINITE && v->as.finite->size == size, name);
  return v->as.finite;
}

static unsigned index_of(Value *v, Quotient *q) {
  check(v->kind == POINT && v->as.point.of == q && v->as.point.index < q->size,
        "expected a member of the specified quotient");
  return v->as.point.index;
}

static void interval_category(Kernel *k) {
  const char *rows[] = {"fromL", "fromM", "fromR", "afterF", "afterG"};
  unsigned lo[3], hi[3], src[5], dst[5], hom[3][3] = {{0}};
  unsigned i, j, count = 0, defined = 0;
  Quotient *obj = carrier(k, "Obj", 3);
  Quotient *arrow = carrier(k, "Arrow", 5);
  Quotient *sum = carrier(k, "Composite", 6);
  Value *arrows[5], *compose = get(k, "compose");
  for (i = 0; i < 2; i++)
    for (j = i; j < 2; j++) {
      lo[count] = i;
      hi[count++] = j;
    }
  for (i = 0; i < 5; i++) {
    arrows[i] = point(k, arrow, i);
    src[i] = index_of(apply(k, get(k, "src"), arrows[i], NULL), obj);
    dst[i] = index_of(apply(k, get(k, "dst"), arrows[i], NULL), obj);
    check(!hom[src[i]][dst[i]], "parallel intervals");
    hom[src[i]][dst[i]] = i + 1;
  }
  for (i = 0; i < count; i++) {
    Value *id = apply(k, get(k, "ident"), point(k, obj, i), NULL);
    check(hom[i][i] == 1 + index_of(id, arrow), "identity");
    for (j = 0; j < count; j++)
      check(!!hom[i][j] == (lo[j] <= lo[i] && hi[i] <= hi[j]), "interval inclusion");
  }
  for (i = 0; i < 5; i++) {
    Value *next = apply(k, compose, arrows[i], NULL);
    for (j = 0; j < 5; j++) {
      Value *expected = get(k, "none");
      Value *result = apply(k, next, arrows[j], NULL);
      if (dst[i] == src[j]) {
        unsigned h = hom[src[i]][dst[j]];
        check(h != 0, "missing composite");
        expected = apply(k, get(k, "some"), arrows[h - 1], NULL);
        defined++;
      }
      check(index_of(result, sum) == index_of(expected, sum), "composition");
      check(convert(k, result, apply(k, get(k, rows[i]), arrows[j], NULL)), "row");
    }
  }
  check(defined == 7, "composable pairs");
}

/* Act on words directly, without using a multiplication table. The
 * shortlex representatives are empty, f, t, ff, ft, tf, tt. */
static unsigned extend(unsigned x, unsigned y) {
  if (!y) return x;
  if (!x || y >= 3) return y;
  return 3 + 2 * ((x - 1) % 2) + y - 1;
}

static void words(Kernel *k) {
  Quotient *q = carrier(k, "Window", 7);
  Monoid *m = q->monoid;
  unsigned x, u, v, a, b, arrows = 0;
  check(m->size == 7, "Last 2 cardinality");
  for (x = 0; x < 7; x++) {
    for (u = 0; u < 7; u++) {
      check(equivalent(k, m, x, u) == (x == u), "class separation");
      check(m->product[u][x] == extend(u, x), "suffix product");
      for (v = 0; v < 7; v++) {
        unsigned y = action(m, u, x, v);
        check(y == extend(extend(u, x), v), "twisted action");
        arrows++;
        for (a = 0; a < 7; a++)
          for (b = 0; b < 7; b++)
            check(action(m, a, y, b) == action(m, extend(a, u), x, extend(v, b)),
                  "left and right composition order");
      }
    }
  }
  check(arrows == 343, "missing twisted arrows");
  check(action(m, 1, 2, 0) != action(m, 0, 2, 1), "leg distinction");
}

static void image(Kernel *k) {
  Quotient *q = carrier(k, "Even", 2);
  Monoid *m = q->monoid;
  unsigned i, j;
  check(m->size == 4 && q->rank[1] == ABSENT && q->rank[3] == ABSENT, "proper image");
  for (i = 0; i < 4; i++)
    for (j = 0; j < 4; j++) {
      unsigned a = action(m, i, 0, j), b = action(m, i, 2, j);
      check(a == (i + j) % 4 && b == (i + 2 + j) % 4, "unreachable context");
    }
}

static void tables(Kernel *k) {
  Quotient *keys = carrier(k, "Key", 8), *bits = carrier(k, "Bool", 2);
  Quotient *q = carrier(k, "Table", 256);
  Value *get_bit = get(k, "get"), *tabulate = get(k, "tabulate");
  unsigned i, j;
  for (i = 0; i < 256; i++) {
    Value *table, *read;
    k->fuel = 200000;
    table = point(k, q, i);
    read = apply(k, get_bit, table, NULL);
    for (j = 0; j < 8; j++) {
      Value *bit = apply(k, read, point(k, keys, j), NULL);
      check(index_of(bit, bits) == ((i >> j) & 1), "table response");
    }
    check(index_of(apply(k, tabulate, read, NULL), q) == i, "table reconstruction");
  }
}

int main(void) {
  fixture("test/s3/tw2.tl", interval_category);
  fixture("test/s3/suffix.tl", words);
  fixture("test/s3/image.tl", image);
  fixture("test/s3/extremes.tl", tables);
  puts("finite: Tw(2) 3 objects, 5 arrows, 25 pairs, Tw(Last 2) 343 arrows, proper image, 2048 answers ok");
  return 0;
}
