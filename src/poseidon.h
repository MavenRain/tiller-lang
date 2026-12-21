#ifndef TILLER_POSEIDON_H
#define TILLER_POSEIDON_H

#include "field.h"

enum { PWIDTH = 12, RATE = 8, DIGEST_WORDS = 4, BOXES = 8*PWIDTH + 22 };
typedef struct { F constants[BOXES]; } Poseidon;

void poseidon_init(Poseidon *p);
/* Record the inputs to the power maps if boxes is non-null. */
void poseidon_permute(const Poseidon *p, F *state, F *boxes);
/* Cut each power map. With independent outputs supplied, the entire
 * computation of power inputs and the final state is affine. */
void poseidon_affine(const Poseidon *p, const F *initial, const F *powers,
                     F *inputs, F *out);

#endif
