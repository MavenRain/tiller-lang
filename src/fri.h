#ifndef TILLER_FRI_H
#define TILLER_FRI_H

#include "air.h"

typedef struct {
  E z, shifted, eta, weight[DEEP+1], constant, next;
} Batch;

typedef struct {
  unsigned n, rounds;
  Batch batch;
  Hash roots[3+MAX_FOLDS];
  E fold[MAX_FOLDS];
  E final[FINAL];
} Verifier;

void batch_weights(Batch *b, Hash *state, const Evaluations *evals);
E deep_value(const Batch *b, F x, const F *w, const F *a, const F *q);
E fold_pair(E left, E right, E coin, F inverse);
int finish_fold(Matrix *last, F offset, Proof *out, Hash *state);
int claims_at(Commitment *trees, unsigned n, Batch *b, Hash *state, Proof *out);
ProofStatus read_claims(const Circuit *c, Reader *in, Hash *state, Verifier *v);
int fri_commit(Commitment *trees, unsigned n, Batch *batch, Coins *coins, Proof *out, Hash *state);
ProofStatus verify_start(const Circuit *c, Reader *in, Hash *state, Verifier *v);
int fri_receive(Reader *in, Verifier *v, Hash *state);
int fri_send(Proof *out, const Commitment *trees, unsigned n, Hash *state);
int fri_verify(Reader *in, const Verifier *v, Hash *state);

#endif
