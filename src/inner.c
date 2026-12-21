/* Public part of the inner verifier. The private part (recursive.c)
 * checks the commitments, DEEP batch and every queried FRI equation.
 * The Fiat-Shamir state starts at the versioned TPW1 statement. */
#include "inner_tree.h"
#include "parallel.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
  Inner inner;
  Commitment values[INNER_TREES];
  InnerTree tree[INNER_TREES];
  Hash *state;
  Proof *out;
} Prover;

static int publish(Prover *p, unsigned tag) {
  Hash *root = p->inner.v.roots+tag;
  if (!inner_commit(p->tree+tag,root) || !proof_bytes(p->out,root->b,HASH_SIZE))
    return 0;
  bind_hash(p->state,tag < 3 ? 10+tag : 5,root->b,HASH_SIZE);
  return 1;
}

static int masked(Prover *p, unsigned tag, Matrix *values, Coins *coins) {
  Matrix *d = &p->values[tag].matrix;
  return matrix(d,EXPANSION*values->rows,values->width) &&
         extend_coset(values,d,coins) && publish(p,tag);
}

static ProofStatus trace(Prover *p, const Circuit *c, Coins *coins) {
  Matrix fixed = {0}, main = {0}, aux = {0};
  Air air;
  ProofStatus result = PROOF_MEMORY;
  if (!air_program(c,&fixed)) goto end;
  if (!air_trace(c,&main)) {
    if (main.data) result = PROOF_RELATION;
    goto end;
  }
  if (!masked(p,0,&main,coins)) goto end;
  air_challenges(c,p->state,&air);
  if (!air_lookups(&fixed,&main,&air,&aux)) {
    if (aux.data) result = PROOF_RELATION;
    goto end;
  }
  if (!masked(p,1,&aux,coins)) goto end;
  air.alpha = challenge(p->state);
  result = quotient_columns(&air,&fixed,&p->values[0].matrix,&p->values[1].matrix,
                            coins,&p->values[2].matrix);
  if (result == PROOF_OK && (!publish(p,2) ||
      !claims_at(p->values,fixed.rows,&p->inner.v.batch,p->state,p->out)))
    result = PROOF_MEMORY;
end:
  free(fixed.data);
  free(main.data);
  free(aux.data);
  return result;
}

typedef struct {
  Prover *prover;
  Matrix *from, *to;
  F offset;
  E coin;
} Fold;

static E initial(Prover *p, unsigned i, F x) {
  return deep_value(&p->inner.v.batch,x,row(&p->values[0].matrix,i),
                    row(&p->values[1].matrix,i),row(&p->values[2].matrix,i));
}

static void halve(void *context, unsigned first, unsigned end, unsigned slot) {
  Fold *f = context;
  unsigned i, half = f->to->rows;
  F step = root_of(2*half), x = fmul(f->offset,fpow(step,first));
  F inverse = finv(x), back = finv(step);
  (void)slot;
  for (i = first; i < end; i++) {
    E l = f->from ? load_ext(row(f->from,i)) : initial(f->prover,i,x);
    E r = f->from ? load_ext(row(f->from,i+half)) :
                    initial(f->prover,i+half,fsub(0,x));
    store_ext(row(f->to,i),fold_pair(l,r,f->coin,inverse));
    inverse = fmul(inverse,back);
    x = fmul(x,step);
  }
}

static ProofStatus folding(Prover *p) {
  F offset = OFFSET;
  unsigned tag, round = 0;
  for (tag = 2; tag < INNER_TREES; tag++) {
    const InnerShape *s = p->inner.tree+tag;
    Matrix *source = tag == 2 ? NULL : &p->values[tag].matrix;
    Matrix current = {0};
    unsigned j;
    for (j = 0; j < s->bits; j++) {
      Matrix next = {0};
      Fold fold = {p,j ? &current : source,&next,offset,challenge(p->state)};
      p->inner.v.fold[round++] = fold.coin;
      if (!matrix(&next,s->rows >> (j+1),3)) {
        free(current.data);
        return PROOF_MEMORY;
      }
      prove_ranges(next.rows,halve,&fold);
      free(current.data);
      current = next;
      offset = fmul(offset,offset);
    }
    if (tag+1 == INNER_TREES) {
      int ok = finish_fold(&current,offset,p->out,p->state);
      free(current.data);
      return ok ? PROOF_OK : PROOF_RELATION;
    }
    p->values[tag+1].matrix = current;
    if (!publish(p,tag+1)) return PROOF_MEMORY;
  }
  return PROOF_RELATION;
}

static void indices(Hash *state, Inner *inner) {
  unsigned i;
  for (i = 0; i < QUERIES; i++)
    inner->index[i] = query_index(state,inner->tree[0].leaves);
}

static int inner_supported(const Circuit *c, const Inner *inner) {
  unsigned tag, sum = 0;
  if (!c || !c->rows || c->rows > CIRCUIT_LIMIT) return 0;
  for (tag = 2; tag < INNER_TREES; tag++) {
    if (!inner->tree[tag].bits) return 0;
    sum += inner->tree[tag].bits;
  }
  return sum == inner->v.rounds &&
         inner->tree[INNER_TREES-1].leaves == FINAL*EXPANSION/2 &&
         tape_used(inner) <= TAPE_SIZE;
}

ProofStatus inner_prove(const Circuit *c, const Poseidon *p, Coins *coins,
                        Hash *state, Proof *out, F *tape) {
  Prover prover = {0};
  Inner *inner = &prover.inner;
  unsigned tag, q;
  ProofStatus status;
  if (!c || !c->rows || c->rows > CIRCUIT_LIMIT) return PROOF_RELATION;
  prover.state = state;
  prover.out = out;
  inner_shapes(inner,domain_size(c));
  if (!inner_supported(c,inner) || !proof_bytes(out,"TPW1",4) ||
      !proof_bytes(out,state->b,HASH_SIZE)) return PROOF_RELATION;
  for (tag = 0; tag < INNER_TREES; tag++)
    prover.tree[tag] = (InnerTree){p,inner->tree+tag,&prover.values[tag].matrix,
                                  &coins->key,NULL};
  status = trace(&prover,c,coins);
  if (status == PROOF_OK) status = folding(&prover);
  if (status == PROOF_OK) {
    indices(state,inner);
    for (q = 0; q < QUERIES; q++) {
      for (tag = 0; tag < INNER_TREES; tag++) {
        const InnerShape *s = inner->tree+tag;
        inner_path(prover.tree+tag,path_index(inner,q,tag),tape);
        tape += STRIDE*(s->blocks+s->height);
      }
    }
  }
  for (tag = 0; tag < INNER_TREES; tag++) {
    free(prover.tree[tag].node);
    free(prover.values[tag].matrix.data);
  }
  return status;
}

ProofStatus inner_read(const Circuit *c, Hash *state, Reader *input, Inner *inner) {
  Hash claim;
  char magic[4];
  Verifier *v = &inner->v;
  unsigned tag, j, round = 0;
  const unsigned char *begin = input->s;
  ProofStatus result;
  if (!read_bytes(input,magic,4) || memcmp(magic,"TPW1",4) ||
      !read_bytes(input,claim.b,HASH_SIZE) || memcmp(claim.b,state->b,HASH_SIZE))
    return PROOF_INVALID;
  if (!c || !c->rows || c->rows > CIRCUIT_LIMIT) return PROOF_INVALID;
  inner_shapes(inner,domain_size(c));
  if (!inner_supported(c,inner)) return PROOF_INVALID;
  result = read_claims(c,input,state,v);
  if (result != PROOF_OK) return result;
  for (tag = 0; tag < INNER_TREES; tag++) {
    if (tag >= 3) {
      if (!read_bytes(input,v->roots[tag].b,HASH_SIZE)) return PROOF_INVALID;
      bind_hash(state,5,v->roots[tag].b,HASH_SIZE);
    }
    for (j = 0; j < DIGEST_WORDS; j++)
      if (get64(v->roots[tag].b+8*j) >= PRIME) return PROOF_INVALID;
    if (tag >= 2)
      for (j = 0; j < inner->tree[tag].bits; j++) v->fold[round++] = challenge(state);
  }
  for (j = 0; j < FINAL; j++) if (!read_ext(input,v->final+j)) return PROOF_INVALID;
  if (round != v->rounds || (size_t)(input->s-begin) != INNER_BYTES) return PROOF_INVALID;
  bind_hash(state,6,input->s-24*FINAL,24*FINAL);
  indices(state,inner);
  return PROOF_OK;
}
