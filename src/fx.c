#include "fx.h"

#define GOLDILOCKS UINT64_C(18446744069414584321)

Fx fx_from(int numerator) {
  Fx result;
  result.residue = numerator < 0 ? GOLDILOCKS - (unsigned)-numerator : (unsigned)numerator;
  return result;
}

int fx_raw(Fx x) {
  return x.residue > GOLDILOCKS / 2 ? -(int)(GOLDILOCKS - x.residue) : (int)x.residue;
}

static Fx clamp(FxFormat fmt, int n) {
  int half = 1 << (fmt.bits - 1);
  return fx_from(n < -half ? -half : n >= half ? half - 1 : n);
}

/* Work on magnitudes. Compare the two distances, avoiding a doubled
 * remainder. Restoring the sign after rounding makes ties symmetric. */
static int rounded(int n, unsigned d) {
  unsigned x = n < 0 ? (unsigned)-n : (unsigned)n;
  unsigned q = x / d, r = x % d;
  if (r > d - r || (r == d - r && (q & 1u))) q++;
  return n < 0 ? -(int)q : (int)q;
}

/* Signed lifts are unique. Even a full-width product fits in [-2^30,2^30],
 * so these operations agree with field arithmetic before rescaling. */
Fx fx_add(FxFormat fmt, Fx x, Fx y) {
  return clamp(fmt, fx_raw(x) + fx_raw(y));
}

Fx fx_sub(FxFormat fmt, Fx x, Fx y) {
  return clamp(fmt, fx_raw(x) - fx_raw(y));
}

Fx fx_neg(FxFormat fmt, Fx x) {
  return clamp(fmt, -fx_raw(x));
}

int fx_product_raw(FxFormat fmt, Fx x, Fx y) {
  return rounded(fx_raw(x) * fx_raw(y), 1u << fmt.scale);
}

Fx fx_mul(FxFormat fmt, Fx x, Fx y) {
  return clamp(fmt, fx_product_raw(fmt, x, y));
}

Fx fx_div(FxFormat fmt, Fx x, int divisor) {
  int n = fx_raw(x);
  if (divisor < 0) {
    n = -n;
    divisor = -divisor;
  }
  return clamp(fmt, rounded(n, (unsigned)divisor));
}

int fx_lt(Fx x, Fx y) { return fx_raw(x) < fx_raw(y); }
int fx_eq(Fx x, Fx y) { return x.residue == y.residue; }
Fx fx_max(Fx x, Fx y) { return fx_lt(x, y) ? y : x; }

Fx fx_binary(FxFormat fmt, int coefficient, int exponent) {
  int shift = exponent + (int)fmt.scale;
  if (!coefficient || shift < -24) return fx_from(0);
  if (shift < 0) return clamp(fmt, rounded(coefficient, 1u << -shift));
  /* Reject a huge shift before forming any product. For shift 0..14,
   * a coefficient outside the target magnitude already saturates. */
  if (shift >= 15 || coefficient < -32768 || coefficient > 32767)
    return clamp(fmt, coefficient < 0 ? -32768 : 32767);
  return clamp(fmt, coefficient * (1 << shift));
}
