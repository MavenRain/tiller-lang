#ifndef TILLER_AIR_H
#define TILLER_AIR_H

#include "proof.h"

/* Fixed program polynomials, main trace, LogUp trace and composition.
 * An extension column is stored as three consecutive base columns. */
enum {
  MUL, CX, CY, CZ, BIAS, SPAN, WIDE, OX, OY, BOTTOM, STEP, WIDTH,
  X_ADDR, Y_ADDR, Z_ADDR, READS, BYTE, PIN, CLAIM, FIXED
};
enum { X, Y, Z, LIMBS, FREQ = LIMBS+8, MAIN };
enum { INPUTS, WRITES, PAIRS, TABLE = PAIRS+4, SUM, AUX };
enum { PARTS = 5, MASK = PARTS, PIECES, DEEP = MAIN+AUX+PARTS };

typedef struct {
  E beta, gamma, average, alpha;
} Air;

typedef struct {
  E at[DEEP];
  E next;
} Evaluations;

int air_program(const Circuit *c, Matrix *fixed);
int air_trace(const Circuit *c, Matrix *main);
void air_challenges(const Circuit *c, Hash *state, Air *a);
int air_lookups(const Matrix *fixed, const Matrix *main, const Air *air, Matrix *aux);
E air_constraints(const Air *air, const E *p, const E *w, const E *a, E next);
void unfold_row(E *dst, const F *src, unsigned count, int extended);

int extend_coset(const Matrix *h, Matrix *d, Coins *mask);
int interpolate_at(const Matrix *samples, unsigned degree, F coset, E z,
                   int extended, E *out);
ProofStatus quotient_columns(const Air *air, const Matrix *program, Matrix *main,
                             Matrix *aux, Coins *coins, Matrix *pieces);
int air_identity(const Air *air, const Matrix *fixed, E z, const Evaluations *claims);

#endif
