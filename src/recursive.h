#ifndef TILLER_RECURSIVE_H
#define TILLER_RECURSIVE_H

#include "inner.h"

/* C + sum(linear[i] * v[i] + seventh[i] * v[i]^7) = 0. */
typedef struct { E linear, seventh; } RecWeight;
enum { REC_END = 32 };
typedef struct { E box, block, fold, start; } Mixing;

Mixing rec_challenges(Hash *state);
/* Prover expands weights into a zeroed TAPE_SIZE array. Verifier evaluates
 * their restrictions at the first 16 coordinates, leaving 32 entries.
 * Both return C. */
E rec_expand(const Poseidon *p, const Inner *in, Mixing mix, RecWeight *table);
E rec_evaluate(const Poseidon *p, const Inner *in, Mixing mix, const E *point, RecWeight *at);

#endif
