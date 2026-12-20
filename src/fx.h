#ifndef TILLER_FX_H
#define TILLER_FX_H

#include <stdint.h>

/* The checker admits 2..16 bits and 0 <= scale < bits. An Fx is the
 * Goldilocks embedding of a signed numerator, never a storage float. */
typedef struct { unsigned bits, scale; } FxFormat;
typedef struct { uint64_t residue; } Fx;

Fx fx_from(int numerator);
int fx_raw(Fx x);
Fx fx_add(FxFormat fmt, Fx x, Fx y);
Fx fx_sub(FxFormat fmt, Fx x, Fx y);
Fx fx_neg(FxFormat fmt, Fx x);
Fx fx_mul(FxFormat fmt, Fx x, Fx y);
int fx_product_raw(FxFormat fmt, Fx x, Fx y); /* rounded before saturation */
Fx fx_div(FxFormat fmt, Fx x, int divisor); /* checked nonzero integer */
int fx_lt(Fx x, Fx y);
int fx_eq(Fx x, Fx y);
Fx fx_max(Fx x, Fx y);

/* Exact storage conversion of coefficient * 2^exponent. Coefficients
 * fit in 24 magnitude bits, including after applying a Q8_0 lane. */
Fx fx_binary(FxFormat fmt, int coefficient, int exponent);

#endif
