/* TPW1. The outer WHIR argument checks a proof of the inner verifier's
 * query work. Its only advice consists of the salted openings, paths
 * and permutation inputs. No trace or verdict goes into the verifier. */
#include "sumcheck.h"
#include "whir_tree.h"
#include <stdlib.h>
#include <string.h>

static int ready(const Circuit *c) {
  return c->record && c->gates && !c->oom && c->rows && c->rows <= CIRCUIT_LIMIT;
}

/* Redundant framing check for corrupted headers. The algebraic, path
 * and transcript tests are mandatory even with a valid checksum. */
static Hash seal(const unsigned char *bytes) {
  Sha3 h = {0};
  sha3_absorb(&h,"TPW1/header",11);
  sha3_absorb(&h,bytes,WHIR_HEADER-HASH_SIZE);
  return hash_end(&h);
}

static int send_values(Proof *out, Hash *state, unsigned domain, const E *values, unsigned n) {
  size_t start = out->len;
  unsigned i;
  for (i = 0; i < n; i++) if (!send_ext(out,values[i])) return 0;
  bind_hash(state,domain,out->data+start,out->len-start);
  return 1;
}

static int take_values(Reader *in, Hash *state, unsigned domain, E *values, unsigned n) {
  const unsigned char *start = in->s;
  unsigned i;
  for (i = 0; i < n; i++) if (!read_ext(in,values+i)) return 0;
  bind_hash(state,domain,start,(size_t)(in->s-start));
  return 1;
}

static void queries(Hash *state, Whir *v, unsigned tag) {
  const WhirShape *s = whir_shape+tag;
  unsigned i, leaves = s->count*s->rate >> s->bits;
  for (i = 0; i < s->queries; i++)
    v->stage[tag].index[i] = query_index(state,leaves);
}

typedef struct {
  E *coeff;
  RecWeight *weights;
  Proof *out, paths;
  WhirTree tree[WHIR_STAGES];
  Whir v;
  Hash state;
} Outer;

static int send_cap(Outer *p, unsigned tag) {
  const Hash *cap = p->tree[tag].nodes+WHIR_CAP;
  size_t bytes = WHIR_CAP*HASH_SIZE;
  if (!proof_bytes(p->out,cap,bytes)) return 0;
  bind_hash(&p->state,40+tag,cap,bytes);
  return 1;
}

static int sumcheck(Outer *p, unsigned tag, unsigned start, E *target) {
  const WhirShape *s = whir_shape+tag;
  unsigned n = s->count, i;
  for (i = 0; i < s->bits; i++, n >>= 1) {
    E *h = p->v.sample[start+i], x;
    sumcheck_message(p->coeff,p->weights,n,h);
    if (!eeq(eadd(h[0],h[1]),*target) ||
        !send_values(p->out,&p->state,60+start+i,h,WHIR_SAMPLES)) return 0;
    p->v.point[start+i] = x = challenge(&p->state);
    *target = sumcheck_value(h,x);
    sumcheck_reduce(p->coeff,p->weights,n,x);
  }
  return 1;
}

/* A fresh codeword for the restricted coefficients was committed first.
 * Add one out-of-domain evaluation and the previous codeword's folded
 * samples as new linear constraints in the next sumcheck. */
static int shift(Outer *p, unsigned tag, unsigned start, E *target) {
  unsigned n = whir_shape[tag+1].count, j;
  E z = challenge(&p->state), y = whir_polynomial(p->coeff,n,z), gamma, factor;
  if (!send_values(p->out,&p->state,50+tag,&y,1)) return 0;
  queries(&p->state,&p->v,tag);
  gamma = challenge(&p->state);
  factor = gamma;
  *target = eadd(*target,emul(factor,y));
  whir_constraint(p->weights,n,z,factor,NULL,0);
  for (j = 0; j < whir_shape[tag].queries; j++) {
    unsigned index = p->v.stage[tag].index[j];
    E lanes[MAX_ARITY], answer;
    F x;
    if (!whir_open(&p->paths,p->tree+tag,index,lanes)) return 0;
    answer = whir_fold(tag,index,lanes,p->v.point+start,&x);
    factor = emul(factor,gamma);
    *target = eadd(*target,emul(factor,answer));
    whir_constraint(p->weights,n,base(x),factor,NULL,0);
  }
  return 1;
}

static int finish(Outer *p, unsigned start, E target) {
  unsigned j, last = WHIR_STAGES-1;
  Hash digest;
  if (!eeq(target,whir_total(p->coeff,p->weights,WHIR_END)) ||
      !send_values(p->out,&p->state,80,p->coeff,WHIR_END)) return 0;
  queries(&p->state,&p->v,last);
  for (j = 0; j < whir_shape[last].queries; j++) {
    unsigned index = p->v.stage[last].index[j];
    E lanes[MAX_ARITY], answer;
    F x;
    if (!whir_open(&p->paths,p->tree+last,index,lanes)) return 0;
    answer = whir_fold(last,index,lanes,p->v.point+start,&x);
    if (!eeq(answer,whir_polynomial(p->coeff,WHIR_END,base(x)))) return 0;
  }
  if (p->out->len != WHIR_HEADER-HASH_SIZE) return 0;
  digest = seal(p->out->data);
  return proof_bytes(p->out,digest.b,HASH_SIZE) &&
         proof_bytes(p->out,p->paths.data,p->paths.len) && p->out->len == whir_length();
}

static ProofStatus compress(Outer *p, const Poseidon *poseidon, const Hash *key) {
  unsigned tag, start = 0;
  E target = base(0);
  for (tag = 0; tag < WHIR_STAGES; tag++) {
    if (!whir_commit(p->tree+tag,tag,key,p->coeff) || !send_cap(p,tag))
      return PROOF_MEMORY;
    if (tag == 0) {
      Mixing mix = rec_challenges(&p->state);
      target = esub(base(0),rec_expand(poseidon,&p->v.inner,mix,p->weights));
    } else {
      if (!shift(p,tag-1,start-whir_shape[tag-1].bits,&target)) return PROOF_RELATION;
      whir_release(p->tree+tag-1);
    }
    if (!sumcheck(p,tag,start,&target)) return PROOF_RELATION;
    start += whir_shape[tag].bits;
  }
  if (start != WHIR_ROUNDS ||
      !finish(p,start-whir_shape[WHIR_STAGES-1].bits,target)) return PROOF_RELATION;
  return PROOF_OK;
}

ProofStatus prove_whir(const Circuit *c, Hash statement, const Hash *secret, Proof *out) {
  Outer p = {0};
  Poseidon poseidon;
  Coins coins = {0};
  Hash replay = statement;
  Reader header;
  F *tape = NULL;
  unsigned i;
  ProofStatus status = PROOF_MEMORY;
  *out = (Proof){0};
  if (!secret || !ready(c)) return PROOF_RELATION;
  if (whir_length() > PROOF_CAP) return PROOF_MEMORY;
  poseidon_init(&poseidon);
  p.state = statement;
  coins.key = *secret;
  bind_hash(&coins.key,90,statement.b,HASH_SIZE);
  p.out = out;
  out->data = malloc(PROOF_CAP);
  tape = calloc(TAPE_SIZE,sizeof(F));
  if (!out->data || !tape) goto end;
  status = inner_prove(c,&poseidon,&coins,&p.state,out,tape);
  if (status != PROOF_OK) goto end;
  header = (Reader){out->data,out->len};
  status = inner_read(c,&replay,&header,&p.v.inner);
  if (status != PROOF_OK) goto end;
  if (header.left || memcmp(replay.b,p.state.b,HASH_SIZE)) {
    status = PROOF_RELATION;
    goto end;
  }
  status = PROOF_MEMORY;
  p.paths.data = malloc(PROOF_CAP);
  p.coeff = malloc(TAPE_SIZE*sizeof(E));
  p.weights = calloc(TAPE_SIZE,sizeof(RecWeight));
  if (!p.paths.data || !p.coeff || !p.weights) goto end;
  for (i = 0; i < TAPE_SIZE; i++) p.coeff[i] = base(tape[i]);
  free(tape);
  tape = NULL;
  status = compress(&p,&poseidon,&coins.key);
end:
  wipe_bytes(&coins,sizeof(coins));
  for (i = 0; i < WHIR_STAGES; i++) whir_release(p.tree+i);
  free(p.paths.data);
  free(p.coeff);
  free(p.weights);
  free(tape);
  if (status != PROOF_OK) {
    free(out->data);
    *out = (Proof){0};
  }
  return status;
}

ProofStatus whir_read(const Circuit *c, Hash state, Reader *input, Whir *v) {
  unsigned tag, round = 0;
  Hash digest;
  ProofStatus status;
  if (input->left != whir_length()) return PROOF_INVALID;
  digest = seal(input->s);
  if (memcmp(digest.b,input->s+WHIR_HEADER-HASH_SIZE,HASH_SIZE)) return PROOF_INVALID;
  status = inner_read(c,&state,input,&v->inner);
  if (status != PROOF_OK) return status;
  for (tag = 0; tag < WHIR_STAGES; tag++) {
    unsigned i;
    WhirStage *s = v->stage+tag;
    if (!read_bytes(input,s->cap,sizeof(s->cap))) return PROOF_INVALID;
    bind_hash(&state,40+tag,s->cap,sizeof(s->cap));
    if (!tag) {
      v->mix = rec_challenges(&state);
    } else {
      s->outside = challenge(&state);
      if (!take_values(input,&state,49+tag,&s->reply,1)) return PROOF_INVALID;
      queries(&state,v,tag-1);
      s->gamma = challenge(&state);
    }
    for (i = 0; i < whir_shape[tag].bits; i++, round++) {
      if (!take_values(input,&state,60+round,v->sample[round],WHIR_SAMPLES))
        return PROOF_INVALID;
      v->point[round] = challenge(&state);
    }
  }
  if (!take_values(input,&state,80,v->final,WHIR_END)) return PROOF_INVALID;
  queries(&state,v,WHIR_STAGES-1);
  if (!read_bytes(input,digest.b,HASH_SIZE)) return PROOF_INVALID;
  return PROOF_OK;
}

/* The verifier sees the restricted weights only. Start at each shift's
 * insertion point, omitting the bits already fixed by that stage. */
static int openings(Reader *in, const Whir *v, unsigned tag, unsigned start,
                    RecWeight *extra, E *added) {
  unsigned j, after = start + whir_shape[tag].bits;
  const WhirStage *next = tag+1 < WHIR_STAGES ? v->stage+tag+1 : NULL;
  E factor = base(0);
  if (next) {
    factor = next->gamma;
    *added = emul(factor,next->reply);
    whir_constraint(extra,WHIR_END,next->outside,factor,v->point+after,WHIR_ROUNDS-after);
  }
  for (j = 0; j < whir_shape[tag].queries; j++) {
    F x;
    E lanes[MAX_ARITY], answer;
    if (!whir_authenticate(in,v,tag,j,lanes)) return 0;
    answer = whir_fold(tag,v->stage[tag].index[j],lanes,v->point+start,&x);
    if (next) {
      factor = emul(factor,next->gamma);
      *added = eadd(*added,emul(factor,answer));
      whir_constraint(extra,WHIR_END,base(x),factor,v->point+after,WHIR_ROUNDS-after);
    } else if (!eeq(answer,whir_polynomial(v->final,WHIR_END,base(x)))) return 0;
  }
  return 1;
}

int whir_decide(Reader *in, const Whir *v) {
  E added[WHIR_STAGES] = {0}, target;
  RecWeight weights[WHIR_END], extra[WHIR_END] = {0};
  Poseidon poseidon;
  unsigned tag, i, round = 0;
  for (tag = 0; tag < WHIR_STAGES; tag++) {
    if (!openings(in,v,tag,round,extra,added+tag)) return 0;
    round += whir_shape[tag].bits;
  }
  if (in->left) return 0;
  poseidon_init(&poseidon);
  target = esub(base(0),rec_evaluate(&poseidon,&v->inner,v->mix,v->point,weights));
  round = 0;
  for (tag = 0; tag < WHIR_STAGES; tag++) {
    if (tag) target = eadd(target,added[tag-1]);
    for (i = 0; i < whir_shape[tag].bits; i++, round++) {
      const E *h = v->sample[round];
      if (!eeq(target,eadd(h[0],h[1]))) return 0;
      target = sumcheck_value(h,v->point[round]);
    }
  }
  for (i = 0; i < WHIR_END; i++)
    weights[i].linear = eadd(weights[i].linear,extra[i].linear);
  return eeq(target,whir_total(v->final,weights,WHIR_END));
}

ProofStatus verify_whir(const Circuit *c, Hash statement, const unsigned char *buf, size_t len) {
  Reader input = {buf,len};
  Whir v = {0};
  ProofStatus status;
  if (!ready(c) || !buf || len > PROOF_CAP) return PROOF_INVALID;
  status = whir_read(c,statement,&input,&v);
  if (status != PROOF_OK) return status;
  return whir_decide(&input,&v) ? PROOF_OK : PROOF_INVALID;
}
