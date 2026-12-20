#ifndef TILLER_FIELD_H
#define TILLER_FIELD_H

#include <stdint.h>

/* Canonical residues. In the cubic extension u^3 = 7. The generator
 * test in test/field.c also checks that 7 is not a cube. */
typedef uint64_t F;
typedef struct { F c[3]; } E;
#define PRIME UINT64_C(0xffffffff00000001)

F residue(int64_t a);
F fadd(F a, F b);
F fsub(F a, F b);
F fmul(F a, F b);
F fpow(F a, F exponent);
F finv(F a);
F root_of(unsigned order);
E base(F a);
E eadd(E a, E b);
E esub(E a, E b);
E scale(E a, F b);
E emul(E a, E b);
E epow(E a, unsigned exponent);
E einv(E a);
int eeq(E a, E b);
int invert_batch(E *values, E *products, unsigned n);

/* Transform in natural order at offset * root_of(n)^j, or interpolate.
 * The caller supplies a power of two n and a nonzero offset. */
void fft(F *v, unsigned n, F offset, int inverse);

#endif
