/* Exercise the checked examples independently of the CLI and the laws.
 * Use the source and target strides to calculate every expected index. */
#include "../src/circuit.h"
#include "../src/cubical.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Program program;
static Kernel kernel;
static char source[16384];

static void check(int ok, const char *what) {
  if (!ok) {
    fprintf(stderr, "cubical: %s\n", what);
    exit(1);
  }
}

static Term get(const char *name) {
  Definition *d;
  for (d = program.first; d; d = d->next) {
    size_t start = d->name.start.offset;
    if (d->name.end - start == strlen(name) && !memcmp(source + start, name, strlen(name)))
      return resolve(&kernel, NULL, d->name);
  }
  check(0, name);
  return (Term){0};
}

static void points(Kernel *k) {
  Value *p[] = {&low, &apex, &high};
  const char *names[] = {"L", "M", "R"};
  Term id = get("identity"), rev = get("reverse"), path = get("asymmetric");
  unsigned i;
  for (i = 0; i < 3; i++) {
    Value *u = get(names[i]).value;
    Value *v = swap_tw(k, NULL, u);
    check(u == p[i] && v == p[2-i], "closed Tw point and swap");
    check(apply(k, id.value, u, id.type) == u, "two-leg identity");
    check(apply(k, rev.value, u, rev.type) == v, "twisted reversal");
    check(apply(k, path.value, u, path.type) == (i ? &one : &zero), "asymmetric path");
    check(apply(k, swap_tw(k, path.type, path.value), u, NULL) == (i < 2 ? &one : &zero),
          "swapped asymmetric path");
  }
  check(k->circuit->rows == 1, "only the finite tag needs a row");
}

static Value **lanes(Value *v) {
  check(v->kind == SUSPENDED && v->as.suspended.op->kind == NUMERIC &&
        v->as.suspended.op->form == TENSOR_LITERAL && v->as.suspended.op->n == 6,
        "six concrete coordinates");
  return v->as.suspended.args;
}

typedef struct { Value *matrix, *move, *line, *read; unsigned count; } Maps;

/* Permute the six distinct input values. No table of expected outputs
 * or calls to the guest inverse participate in the reference calculation. */
static void enumerate(Kernel *k, Maps *m, Value **order, unsigned at, unsigned used) {
  Value **entries = lanes(m->matrix);
  unsigned i;
  if (at == 6) {
    Value *in, *out, *back, *score;
    Value **x = storage(k, 6 * sizeof(*x)), **y, **z;
    memcpy(x, order, 6 * sizeof(*x));
    in = compute_data(k, m->matrix->as.suspended.op, x);
    out = apply(k, m->move, in, NULL);
    back = coerce(k, m->line, out, TO_ZERO);
    score = apply(k, m->read, out, NULL);
    y = lanes(out);
    z = lanes(back);
    for (i = 0; i < 6; i++) {
      unsigned column = i % 3, row = i / 3;
      check(y[2 * column + row] == x[i] && z[i] == x[i], "move and recover each wire");
    }
    check(score->kind == SCALAR && circuit_signal(score).value ==
          circuit_signal(x[2]).value - circuit_signal(x[3]).value, "transport a reader");
    m->count++;
    return;
  }
  for (i = 0; i < 6; i++) {
    if (!(used & (1u << i))) {
      order[at] = entries[i];
      enumerate(k, m, order, at + 1, used | (1u << i));
    }
  }
}

static void layout(Kernel *k) {
  static const int input[] = {257, -385, 514, -1027, 1538, 7};
  Maps m = {get("matrix").value, get("reindex").value, get("change").value,
            get("readColumns").value, 0};
  Value **out = lanes(get("moved").value), **back = lanes(get("recovered").value);
  Value *order[6];
  Circuit *c = k->circuit;
  Signal score = circuit_signal(get("score").value);
  unsigned i;
  Gate *g;
  check(c->rows == 7 && !c->oom && score.id == 7 && score.value == 1541, "layout rows");
  for (i = 0; i < 6; i++) {
    Signal a = circuit_signal(out[(i % 3) * 2 + i / 3]), b = circuit_signal(back[i]);
    g = c->gates + i;
    check(g->kind == G_COPY && g->x.id == 0 && g->x.value == input[i] && g->z == input[i],
          "input copy");
    check(a.id == i + 1 && b.id == a.id && circuit_pin(c, a) && circuit_pin(c, b),
          "ordered public pins reuse the original wires");
  }
  g = c->gates + 6;
  check(g->kind == G_ARITHMETIC && g->x.id == 3 && g->y.id == 4 &&
        g->rule.a == 1 && g->rule.b == -1 && g->z == score.value && circuit_pin(c, score),
        "reader subtracts wires three and four");
  k->circuit = NULL;
  enumerate(k, &m, order, 0, 0);
  check(m.count == 720, "all permutations");
}

static void fixture(const char *path, void (*test)(Kernel *)) {
  Circuit c = {0};
  FILE *in = fopen(path, "rb");
  size_t n;
  check(in != NULL, path);
  n = fread(source, 1, sizeof(source), in);
  check(n < sizeof(source) && !ferror(in) && !fclose(in), "fixture read");
  kernel = (Kernel){0};
  c.record = 1;
  kernel.circuit = &c;
  parse(&program, source, n);
  check_definitions(&kernel, &program);
  check(!program.error.code && program.typed == program.parsed, path);
  if (setjmp(kernel.stop)) check(0, program.error.code);
  kernel.fuel = 200000;
  test(&kernel);
  check(!kernel.depth, "balanced kernel depth");
  free(c.gates);
  free_kernel(&kernel);
  free_program(&program);
}

int main(void) {
  fixture("test/s11/twisted.tl", points);
  fixture("examples/layout.tl", layout);
  puts("s11 cubical: three points, swap, 720 permutations, six shared wires and subtraction ok");
  return 0;
}
