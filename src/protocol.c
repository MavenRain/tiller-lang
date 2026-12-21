/* TPF1. All sizes, public columns and the expected statement come from
 * checked inputs. No count in a proof controls an allocation or a loop. */
#include "fri.h"
#include <stdlib.h>
#include <string.h>

static int ready(const Circuit *c) {
  return c->record && c->gates && !c->oom && c->rows && c->rows <= CIRCUIT_LIMIT;
}

static int publish(Commitment *trees, unsigned index, Coins *coins, Hash *state, Proof *out) {
  Commitment *tree = trees+index;
  if (!commit(tree,coins,index)) return 0;
  if (!proof_bytes(out,tree->nodes[1].b,HASH_SIZE)) return 0;
  bind_hash(state,10+index,tree->nodes[1].b,HASH_SIZE);
  return 1;
}

static int trace_commitment(Commitment *trees, unsigned index, const Matrix *input,
                            Coins *coins, Hash *state, Proof *out) {
  Matrix *d = &trees[index].matrix;
  return matrix(d,EXPANSION*input->rows,input->width) && extend_coset(input,d,coins) &&
         publish(trees,index,coins,state,out);
}

int claims_at(Commitment *trees, unsigned n, Batch *b, Hash *state, Proof *out) {
  unsigned i;
  Evaluations e;
  Matrix accumulator = trees[1].matrix;
  E t[PIECES], tmp[AUX];
  size_t begin = out->len;
  b->z = challenge(state);
  b->shifted = scale(b->z,root_of(n));
  if (!interpolate_at(&trees[0].matrix,2*n,OFFSET,b->z,0,e.at) ||
      !interpolate_at(&accumulator,2*n,OFFSET,b->z,1,e.at+MAIN) ||
      !interpolate_at(&accumulator,2*n,OFFSET,b->shifted,1,tmp) ||
      !interpolate_at(&trees[2].matrix,2*n,OFFSET,b->z,1,t)) return 0;
  e.next = tmp[SUM];
  for (i = 0; i < PARTS; i++) e.at[MAIN+AUX+i] = t[i];
  for (i = 0; i < DEEP; i++) if (!send_ext(out,e.at[i])) return 0;
  if (!send_ext(out,e.next)) return 0;
  bind_hash(state,4,out->data+begin,out->len-begin);
  batch_weights(b,state,&e);
  return 1;
}

ProofStatus prove_execution(const Circuit *c, Hash statement, const Hash *secret, Proof *out) {
  Matrix fixed = {0}, trace = {0}, lookups = {0};
  Commitment trees[3+MAX_FOLDS] = {0};
  Hash state = statement;
  Coins coins = {0};
  Batch batch;
  Air air;
  unsigned i;
  int result;
  ProofStatus status = PROOF_MEMORY;
  *out = (Proof){0};
  if (!ready(c) || !secret) return PROOF_RELATION;
  coins.key = *secret;
  out->data = malloc(PROOF_CAP);
  if (!out->data || !proof_bytes(out,"TPF1",4) ||
      !proof_bytes(out,statement.b,HASH_SIZE) || !air_program(c,&fixed)) goto end;
  if (!air_trace(c,&trace)) {
    if (trace.data) status = PROOF_RELATION;
    goto end;
  }
  if (!trace_commitment(trees,0,&trace,&coins,&state,out)) goto end;
  air_challenges(c,&state,&air);
  if (!air_lookups(&fixed,&trace,&air,&lookups)) {
    if (lookups.data) status = PROOF_RELATION;
    goto end;
  }
  free(trace.data);
  trace.data = NULL;
  if (!trace_commitment(trees,1,&lookups,&coins,&state,out)) goto end;
  free(lookups.data);
  lookups.data = NULL;
  air.alpha = challenge(&state);
  status = quotient_columns(&air,&fixed,&trees[0].matrix,&trees[1].matrix,
                            &coins,&trees[2].matrix);
  if (status != PROOF_OK) goto end;
  status = PROOF_MEMORY;
  if (!publish(trees,2,&coins,&state,out) ||
      !claims_at(trees,fixed.rows,&batch,&state,out)) goto end;
  result = fri_commit(trees,fixed.rows,&batch,&coins,out,&state);
  if (result < 0) goto end;
  status = result && fri_send(out,trees,fixed.rows,&state) ? PROOF_OK : PROOF_RELATION;
end:
  for (i = 0; i < 3+MAX_FOLDS; i++) release_commitment(trees+i);
  wipe_bytes(&coins,sizeof(coins));
  free(trace.data);
  free(lookups.data);
  free(fixed.data);
  if (status != PROOF_OK) {
    free(out->data);
    *out = (Proof){0};
  }
  return status;
}

ProofStatus read_claims(const Circuit *c, Reader *in, Hash *state, Verifier *v) {
  const unsigned char *begin;
  Evaluations e;
  Air air;
  Matrix fixed = {0};
  unsigned i;
  int ok;
  v->n = domain_size(c);
  for (i = 0; i < 3; i++) {
    if (!read_bytes(in,v->roots[i].b,HASH_SIZE)) return PROOF_INVALID;
    bind_hash(state,10+i,v->roots[i].b,HASH_SIZE);
    if (i == 0) air_challenges(c,state,&air);
    if (i == 1) air.alpha = challenge(state);
  }
  v->batch.z = challenge(state);
  v->batch.shifted = scale(v->batch.z,root_of(v->n));
  begin = in->s;
  for (i = 0; i < DEEP; i++) if (!read_ext(in,e.at+i)) return PROOF_INVALID;
  if (!read_ext(in,&e.next)) return PROOF_INVALID;
  if (!air_program(c,&fixed)) return PROOF_MEMORY;
  ok = air_identity(&air,&fixed,v->batch.z,&e);
  free(fixed.data);
  if (ok < 0) return PROOF_MEMORY;
  if (!ok) return PROOF_INVALID;
  bind_hash(state,4,begin,(size_t)(in->s-begin));
  batch_weights(&v->batch,state,&e);
  return PROOF_OK;
}

ProofStatus verify_start(const Circuit *c, Reader *in, Hash *state, Verifier *v) {
  Hash expected;
  char magic[4];
  ProofStatus status;
  if (!read_bytes(in,magic,4) || memcmp(magic,"TPF1",4) ||
      !read_bytes(in,expected.b,HASH_SIZE) || memcmp(state->b,expected.b,HASH_SIZE))
    return PROOF_INVALID;
  status = read_claims(c,in,state,v);
  if (status != PROOF_OK) return status;
  return fri_receive(in,v,state) ? PROOF_OK : PROOF_INVALID;
}

ProofStatus verify_execution(const Circuit *c, Hash statement, const unsigned char *buf,
                             size_t len) {
  Hash state = statement;
  Verifier v = {0};
  Reader in = {buf,len};
  ProofStatus status;
  if (!ready(c) || !buf || len > PROOF_CAP) return PROOF_INVALID;
  status = verify_start(c,&in,&state,&v);
  if (status != PROOF_OK) return status;
  return fri_verify(&in,&v,&state) ? PROOF_OK : PROOF_INVALID;
}
