/* Independent dyadic reference. Arithmetic in the implementation is integer-only.
 * All tested products are exact doubles, and the divisor tests compare distances
 * to the neighbouring integers, including on the negative half-line. */
#include "../src/fx.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned long trials;

static int reference(FxFormat fmt, double n) {
  int magnitude = 1 << (fmt.bits - 1);
  int nearest;
  double remainder;
  if (n >= magnitude - 1) return magnitude - 1;
  if (n <= -magnitude) return -magnitude;
  nearest = (int)n;
  remainder = n - nearest;
  if (remainder > 0.5 || (remainder == 0.5 && nearest % 2)) nearest++;
  if (remainder < -0.5 || (remainder == -0.5 && nearest % 2)) nearest--;
  return nearest;
}

static void check(int ok, const char *what, FxFormat fmt, int x, int y) {
  trials++;
  if (!ok) {
    fprintf(stderr, "fx oracle: %s, Fx[%u,%u] %d %d\n", what, fmt.bits, fmt.scale, x, y);
    exit(1);
  }
}

static void pair(FxFormat fmt, int x, int y) {
  Fx a = fx_from(x), b = fx_from(y);
  check(fx_raw(fx_add(fmt, a, b)) == reference(fmt, (double)x + y), "add", fmt, x, y);
  check(fx_raw(fx_sub(fmt, a, b)) == reference(fmt, (double)x - y), "sub", fmt, x, y);
  check(fx_raw(fx_mul(fmt, a, b)) == reference(fmt, (double)x * y / (1u << fmt.scale)),
        "mul", fmt, x, y);
  check(fx_lt(a, b) == (x < y), "lt", fmt, x, y);
  check(fx_eq(a, b) == (x == y), "eq", fmt, x, y);
  check(fx_raw(fx_max(a, b)) == (x > y ? x : y), "max", fmt, x, y);
  if (y) check(fx_raw(fx_div(fmt, a, y)) == reference(fmt, (double)x / y),
               "div", fmt, x, y);
}

int main(void) {
  unsigned b, s;
  for (b = 2; b <= 16; b++) {
    int bound = 1 << (b - 1);
    for (s = 0; s < b; s++) {
      FxFormat fmt = {b, s};
      int x, y;
      for (x = -bound; x < bound; x++) {
        Fx a = fx_from(x);
        uint64_t residue = x >= 0 ? (uint64_t)x : UINT64_C(18446744069414584321) - (unsigned)-x;
        check(a.residue == residue && fx_raw(a) == x, "Goldilocks", fmt, x, 0);
        check(fx_raw(fx_neg(fmt, a)) == reference(fmt, -(double)x), "neg", fmt, x, 0);
        if (b <= 8) {
          for (y = -bound; y < bound; y++) pair(fmt, x, y);
        } else {
          int cases[] = {-bound, -3, -2, -1, 0, 1, 2, 3, bound - 1, x};
          unsigned i;
          for (i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) pair(fmt, x, cases[i]);
        }
      }
    }
  }
  printf("fx: 135 layouts, %lu signed field and reference checks ok\n", trials);
  return 0;
}
