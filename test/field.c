/* Fixed external answers for roots, then a shift-and-add multiplication
 * and polynomial convolution independent of the prover's limb reduction. */
#include "../src/field.h"
#include <stdio.h>
#include <stdlib.h>

static void need(int condition, const char *what) {
  if (!condition) {
    fprintf(stderr, "field: %s\n", what);
    exit(1);
  }
}

static F plus(F a, F b) {
  return a < PRIME - b ? a+b : a-(PRIME-b);
}

static F product(F a, F b) {
  F r = 0;
  while (b) {
    if (b & 1) r = plus(r, a);
    a = plus(a, a);
    b >>= 1;
  }
  return r;
}

static void check(F a, F b) {
  need(fadd(a,b) == plus(a,b), "add");
  need(fsub(a,b) == plus(a,b ? PRIME-b : 0), "subtract");
  need(fmul(a,b) == product(a,b), "multiply");
}

static F random_word(void) {
  static F state = UINT64_C(0x1a29483756473829);
  state ^= state << 13;
  state ^= state >> 7;
  state ^= state << 17;
  return state % PRIME;
}

static void extensions(void) {
  unsigned i, j, k;
  for (i = 0; i < 512; i++) {
    E a, b, z;
    F p[5] = {0};
    for (j = 0; j < 3; j++) {
      a.c[j] = random_word();
      b.c[j] = random_word();
    }
    for (j = 0; j < 3; j++)
      for (k = 0; k < 3; k++)
        p[j+k] = plus(p[j+k], product(a.c[j], b.c[k]));
    z = emul(a,b);
    need(z.c[0] == plus(p[0],product(7,p[3])) &&
         z.c[1] == plus(p[1],product(7,p[4])) && z.c[2] == p[2], "cubic product");
    need(eeq(emul(a,einv(a)), base(1)), "extension inverse");
  }
}

static void boundaries(void) {
  const int64_t signed_cases[] = {0, 1, -1, 2, -2, INT64_MAX, INT64_MIN};
  const F inv_cases[] = {1, 2, 7, PRIME/2, PRIME-2, PRIME-1};
  E orig[6], batch[6], scratch[6], bad[3];
  unsigned i, j;
  need(finv(0) == 0, "zero base inverse");
  for (i = 0; i < sizeof(inv_cases)/sizeof(inv_cases[0]); i++)
    need(fmul(inv_cases[i], finv(inv_cases[i])) == 1, "base inverse");
  for (i = 0; i < sizeof(signed_cases)/sizeof(signed_cases[0]); i++) {
    int64_t v = signed_cases[i];
    F r = residue(v);
    need(r < PRIME, "canonical residue");
    if (v != INT64_MIN) need(fadd(r, residue(-v)) == 0, "residue negation");
  }
  need(fadd(residue(INT64_MIN), residue(INT64_MAX)) == PRIME-1, "INT64_MIN residue");
  need(eeq(einv(base(0)), base(0)), "zero extension inverse");
  for (i = 0; i < 3; i++) {
    E sparse = {{0,0,0}}, other = {{5,9,13}};
    sparse.c[i] = 7 + i;
    need(eeq(emul(sparse, einv(sparse)), base(1)), "sparse extension inverse");
    other.c[i] = fadd(other.c[i], 1);
    need(!eeq((E){{5,9,13}}, other), "eeq mismatch");
  }
  {
    E a = {{3, 11, 29}}, b = {{5, 17, 31}}, p = base(1);
    need(eeq(esub(eadd(a, b), b), a), "eadd/esub");
    need(eeq(scale(a, 7), emul(a, base(7))), "scale");
    need(eeq(epow(a, 0), base(1)), "epow zero");
    need(eeq(epow(a, 1), a), "epow one");
    for (j = 0; j < 13; j++) {
      need(eeq(epow(a, j), p), "epow small");
      p = emul(p, a);
    }
  }
  need(invert_batch(batch, scratch, 0), "empty invert_batch");
  for (i = 0; i < 6; i++)
    orig[i] = batch[i] = (E){{random_word(), random_word(), random_word()}};
  need(invert_batch(batch, scratch, 6), "invert_batch valid");
  for (i = 0; i < 6; i++)
    need(eeq(emul(orig[i], batch[i]), base(1)), "invert_batch product");
  bad[0] = orig[0];
  bad[1] = base(0);
  bad[2] = orig[2];
  need(!invert_batch(bad, scratch, 3), "invert_batch zero");
}

static void transform(void) {
  const F offsets[] = {1, 7};
  F coefficients[256], evals[256];
  unsigned i, j, k, n;
  for (k = 0; k < 2; k++) {
    F offset = offsets[k];
    for (n = 1; n <= 256; n *= 2) {
      F x = offset;
      for (i = 0; i < n; i++) evals[i] = coefficients[i] = random_word();
      fft(evals, n, offset, 0);
      for (i = 0; i < n; i++) {
        F y = 0;
        for (j = n; j; j--) y = plus(product(y,x), coefficients[j-1]);
        need(evals[i] == y, "coset evaluation");
        x = product(x, root_of(n));
      }
      fft(evals,n,offset,1);
      for (i = 0; i < n; i++) need(evals[i] == coefficients[i], "interpolation");
    }
  }
}

int main(void) {
  const F limits[] = {0,1,2,7,UINT32_MAX,UINT64_C(1)<<32,PRIME/2,PRIME-2,PRIME-1};
  const unsigned factors[] = {2,3,5,17,257,65537};
  unsigned i, j;
  need(fpow(7,PRIME-1) == 1, "multiplicative order");
  for (i = 0; i < 6; i++)
    need(fpow(7,(PRIME-1)/factors[i]) != 1, "generator");
  for (i = 0; i < 9; i++)
    for (j = 0; j < 9; j++) check(limits[i], limits[j]);
  for (i = 0; i < 50000; i++) {
    F a = random_word(), b = random_word();
    check(a,b);
  }
  boundaries();
  extensions();
  transform();
  puts("field: Goldilocks 50081 pairs, 512 cubic extensions, cosets through 256 ok");
  return 0;
}
