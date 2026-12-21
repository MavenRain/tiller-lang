#ifndef TILLER_WHIR_H
#define TILLER_WHIR_H

#include "recursive.h"

/* Entire verifier configuration. No proof-controlled dimensions. */
enum {
  WHIR_STAGES = 5, WHIR_CAP = 64, WHIR_QUERIES = 96,
  WHIR_END = REC_END, WHIR_ROUNDS = TAPE_BITS-5, WHIR_SAMPLES = 9,
  WHIR_HEADER = INNER_BYTES + HASH_SIZE*(WHIR_CAP*WHIR_STAGES+1) +
                24*(WHIR_SAMPLES*WHIR_ROUNDS+WHIR_STAGES-1+WHIR_END)
};

typedef struct {
  unsigned count, bits, rate, queries;
} WhirShape;

typedef struct {
  Hash cap[WHIR_CAP];
  E outside, reply, gamma;
  unsigned index[WHIR_QUERIES];
} WhirStage;

typedef struct {
  Inner inner;
  Mixing mix;
  WhirStage stage[WHIR_STAGES];
  E sample[WHIR_ROUNDS][WHIR_SAMPLES], point[WHIR_ROUNDS], final[WHIR_END];
} Whir;

extern const WhirShape whir_shape[WHIR_STAGES];
size_t whir_length(void);
void whir_parameters(Sha3 *h);
ProofStatus prove_whir(const Circuit *c, Hash statement, const Hash *secret, Proof *out);
ProofStatus verify_whir(const Circuit *c, Hash statement, const unsigned char *buf, size_t len);

/* The offline gate also invokes these mandatory predicates separately. */
ProofStatus whir_read(const Circuit *c, Hash statement, Reader *input, Whir *v);
int whir_authenticate(Reader *in, const Whir *v, unsigned stage, unsigned query, E *values);
int whir_decide(Reader *in, const Whir *v);

#endif
