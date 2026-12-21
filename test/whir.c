/* TPW1 honest proofs, relation errors, and full mutation coverage. */
#include "proof_fixture.h"
#include "proof_statement.h"
#include "../src/whir.h"

static void flip(const Circuit *c, Hash statement, Proof proof, size_t offset) {
  proof.data[offset] ^= 1;
  need(verify_whir(c,statement,proof.data,proof.len) == PROOF_INVALID,"TPW1 mutation");
  proof.data[offset] ^= 1;
}

static void every_byte(const Circuit *c, Hash statement, Proof proof) {
  Whir v = {0};
  Reader in = {proof.data,proof.len};
  size_t bytes, i;
  unsigned tag, count = 0;
  need(whir_read(c,statement,&in,&v)==PROOF_OK,"header");
  {
    E data[MAX_ARITY];
    need(!whir_authenticate(&in,&v,WHIR_STAGES,0,data),"no extra stage");
    need(!whir_authenticate(&in,&v,1,whir_shape[1].queries,data),"no extra query");
  }
  bytes = proof.len-in.left;
  need(bytes == WHIR_HEADER,"header accounting");
  for (i = 0; i < bytes; i++) flip(c,statement,proof,i);
  for (tag = 0; tag < WHIR_STAGES; tag++) {
    unsigned j;
    for (j = 0; j < whir_shape[tag].queries; j++) {
      Reader before = in;
      E values[MAX_ARITY];
      size_t start = proof.len-in.left;
      need(whir_authenticate(&in,&v,tag,j,values),"original opening");
      flip(c,statement,proof,start+HASH_SIZE);
      count++;
      for (i = start; i < proof.len-in.left; i++) {
        Reader trial = before;
        proof.data[i] ^= 1;
        need(!whir_authenticate(&trial,&v,tag,j,values),"modified opening");
        proof.data[i] ^= 1;
        bytes++;
      }
    }
  }
  need(!in.left && bytes == proof.len,"all proof bytes");
  printf("TPW1: every byte refused (%zu positions, %u full opening trials)\n",bytes,count);
}

/* Hold all outer authentication challenges and paths fixed. */
static void equations(const Circuit *c, Hash statement, Proof proof) {
  Whir v = {0};
  Reader in = {proof.data,proof.len};
  unsigned i;
  need(whir_read(c,statement,&in,&v)==PROOF_OK,"public transcript");
  for (i = 0; i < v.inner.v.rounds+WHIR_ROUNDS+13; i++) {
    unsigned first = v.inner.v.rounds;
    Reader paths = in;
    E *x;
    if (i < first) x = &v.inner.v.fold[i];
    else if (i < first+WHIR_ROUNDS) x = &v.sample[i-first][2];
    else {
      E *changes[] = {v.inner.v.final,&v.inner.v.batch.next,&v.inner.v.batch.eta,
                      &v.stage[1].gamma,&v.stage[2].reply,&v.stage[3].outside,
                      v.final,&v.mix.box,&v.mix.block,&v.mix.fold,&v.mix.start,
                      &v.inner.v.batch.weight[DEEP],&v.sample[0][1]};
      x = changes[i-first-WHIR_ROUNDS];
    }
    *x = eadd(*x,base(1));
    need(!whir_decide(&paths,&v),"held-path algebra mutation");
    *x = esub(*x,base(1));
  }
  for (i = 0; i < INNER_TREES; i++) {
    Reader paths = in;
    v.inner.v.roots[i].b[0] ^= 1;
    need(!whir_decide(&paths,&v),"held outer paths, changed inner root");
    v.inner.v.roots[i].b[0] ^= 1;
  }
  need(whir_decide(&in,&v),"restored equations");
  puts("TPW1: inner folds, DEEP, terminal, mixing, WHIR shifts and sumchecks ok");
}

/* Recompute the public framing checksum after deliberate changes. */
static void reframe(Proof proof) {
  Sha3 h = {0};
  sha3_absorb(&h,"TPW1/header",11);
  sha3_absorb(&h,proof.data,WHIR_HEADER-HASH_SIZE);
  sha3_finish(&h,proof.data+WHIR_HEADER-HASH_SIZE);
}

static Hash outer_leaf(unsigned tag, unsigned index, const unsigned char *payload, size_t len) {
  Sha3 h = {0};
  sha3_absorb(&h,"TPW1/outer/leaf",15);
  absorb_word(&h,tag);
  absorb_word(&h,index);
  sha3_absorb(&h,payload,len);
  return hash_end(&h);
}

static Hash outer_node(unsigned tag, Hash left, Hash right) {
  Sha3 h = {0};
  sha3_absorb(&h,"TPW1/outer/node",15);
  absorb_word(&h,tag);
  sha3_absorb(&h,left.b,HASH_SIZE);
  sha3_absorb(&h,right.b,HASH_SIZE);
  return hash_end(&h);
}

static size_t stage_opening_size(unsigned stage) {
  const WhirShape *s = whir_shape+stage;
  unsigned leaves = (s->count*s->rate) >> s->bits;
  unsigned width = stage ? 3u : 1u, arity = 1u << s->bits;
  size_t bytes = HASH_SIZE+8u*width*arity;
  while (leaves > WHIR_CAP) {
    bytes += HASH_SIZE;
    leaves >>= 1;
  }
  return bytes;
}

static void recompute_cap(Whir *v, unsigned stage, unsigned query, const unsigned char *opening) {
  const WhirShape *s = whir_shape+stage;
  unsigned leaves = (s->count*s->rate) >> s->bits;
  unsigned width = stage ? 3u : 1u, arity = 1u << s->bits;
  unsigned index = v->stage[stage].index[query], node;
  size_t leaf_size = HASH_SIZE+8u*width*arity;
  Hash digest = outer_leaf(stage,index,opening,leaf_size);
  const unsigned char *p = opening+leaf_size;
  for (node = leaves+index; node >= 2*WHIR_CAP; node >>= 1, p += HASH_SIZE) {
    Hash sibling;
    memcpy(sibling.b,p,HASH_SIZE);
    digest = node & 1 ? outer_node(stage,sibling,digest) : outer_node(stage,digest,sibling);
  }
  v->stage[stage].cap[node-WHIR_CAP] = digest;
}

/* Exercise whir_authenticate() canonicality checks on validly-hashed leaves. */
static void noncanonical_opening(const Circuit *c, Hash statement, Proof proof) {
  Whir v = {0};
  Reader in = {proof.data,proof.len};
  size_t offset = WHIR_HEADER;
  unsigned stage;
  need(whir_read(c,statement,&in,&v)==PROOF_OK,"header for opening canonicality");
  for (stage = 0; stage < 2; stage++) {
    size_t size = stage_opening_size(stage);
    unsigned width = stage ? 3u : 1u, j;
    unsigned char copy[1024];
    need(size <= sizeof(copy),"opening buffer");
    for (j = 0; j < width; j++) {
      F cases[3] = {PRIME-1, PRIME, UINT64_MAX};
      unsigned k;
      for (k = 0; k < 3; k++) {
        Whir trial = v;
        E values[MAX_ARITY];
        Reader r;
        int ok;
        memcpy(copy,proof.data+offset,size);
        put64(copy+HASH_SIZE+8u*j,cases[k]);
        recompute_cap(&trial,stage,0,copy);
        r = (Reader){copy,size};
        ok = whir_authenticate(&r,&trial,stage,0,values);
        need(k == 0 ? ok : !ok,"outer opening canonicality");
      }
    }
    offset += size*whir_shape[stage].queries;
  }
}

static void reframe_flip(const Circuit *c, Hash statement, Proof proof, size_t at) {
  proof.data[at] ^= 128;
  reframe(proof);
  need(verify_whir(c,statement,proof.data,proof.len)==PROOF_INVALID,"reframed header");
  proof.data[at] ^= 128;
}

static void reframe_prime(const Circuit *c, Hash statement, Proof proof, size_t at) {
  unsigned char *p = proof.data+at;
  F saved = get64(p);
  Reader in = {proof.data,proof.len};
  Whir v = {0};
  put64(p,PRIME);
  reframe(proof);
  need(whir_read(c,statement,&in,&v)==PROOF_INVALID,"noncanonical header word");
  put64(p,saved);
}

static void framing(const Circuit *c, Hash statement, Proof proof) {
  Whir v = {0};
  Reader in = {proof.data,proof.len};
  unsigned i, tag;
  size_t pos;
  unsigned char *extra = malloc(proof.len+1);
  need(extra != NULL,"extended proof");
  memcpy(extra,proof.data,proof.len);
  extra[proof.len] = 0;
  need(verify_whir(c,statement,proof.data,proof.len-1)==PROOF_INVALID,"truncated");
  need(verify_whir(c,statement,extra,proof.len+1)==PROOF_INVALID,"trailing byte");
  free(extra);
  need(whir_read(c,statement,&in,&v)==PROOF_OK,"framing baseline");
  reframe_flip(c,statement,proof,0);
  reframe_flip(c,statement,proof,4);
  for (i = 0; i < 3; i++) {
    size_t root_at = 36u+(size_t)i*HASH_SIZE;
    reframe_flip(c,statement,proof,root_at);
    reframe_prime(c,statement,proof,root_at);
  }
  reframe_flip(c,statement,proof,132);
  reframe_prime(c,statement,proof,132);
  for (i = 0; i < 4; i++) {
    size_t root_at = INNER_BYTES-24u*FINAL-4u*HASH_SIZE+(size_t)i*HASH_SIZE;
    reframe_flip(c,statement,proof,root_at);
    reframe_prime(c,statement,proof,root_at);
  }
  reframe_flip(c,statement,proof,INNER_BYTES-1);
  reframe_prime(c,statement,proof,INNER_BYTES-24);
  pos = INNER_BYTES;
  for (tag = 0; tag < WHIR_STAGES; tag++) {
    reframe_flip(c,statement,proof,pos);
    if (tag+1 == WHIR_STAGES) {
      unsigned seen[WHIR_CAP] = {0}, slot, q;
      unsigned leaves = (whir_shape[tag].count*whir_shape[tag].rate) >> whir_shape[tag].bits;
      unsigned per_cap = leaves/WHIR_CAP;
      for (q = 0; q < whir_shape[tag].queries; q++) seen[v.stage[tag].index[q]/per_cap] = 1;
      for (slot = 0; slot < WHIR_CAP && seen[slot]; slot++);
      need(slot < WHIR_CAP,"unqueried stage-4 cap slot");
      reframe_flip(c,statement,proof,pos+(size_t)slot*HASH_SIZE);
    }
    pos += WHIR_CAP*HASH_SIZE;
    if (tag > 0) {
      reframe_flip(c,statement,proof,pos);
      reframe_prime(c,statement,proof,pos);
      pos += 24;
    }
    for (i = 0; i < whir_shape[tag].bits; i++) {
      reframe_flip(c,statement,proof,pos);
      reframe_prime(c,statement,proof,pos);
      pos += 24u*WHIR_SAMPLES;
    }
  }
  reframe_flip(c,statement,proof,pos);
  reframe_prime(c,statement,proof,pos);
  reframe_flip(c,statement,proof,pos+24u*(WHIR_END/2));
  reframe_prime(c,statement,proof,pos+24u*(WHIR_END/2));
  reframe_flip(c,statement,proof,pos+24u*WHIR_END-1);
  reframe_prime(c,statement,proof,pos+24u*(WHIR_END-1));
  pos += 24u*WHIR_END;
  need(pos == WHIR_HEADER-HASH_SIZE,"header region accounting");
  reframe(proof);
}

int main(void) {
  Circuit c = {0};
  Proof proof = {0};
  Hash key = {{123}}, statement = fixture_statement("test/s10/model.verify.json");
  unsigned i;
  checked_fixture(&c);
  need(prove_whir(&c,statement,NULL,&proof)==PROOF_RELATION,"missing randomness");
  c.gates[8].z++;
  need(prove_whir(&c,statement,&key,&proof)==PROOF_RELATION && !proof.data,"wrong product");
  c.gates[8].z--;
  need(prove_whir(&c,statement,&key,&proof)==PROOF_OK && proof.len==189876,"TPW1 issuance");
  for (i = 0; i < c.rows; i++) {
    Gate *g = c.gates+i;
    if (g->x.id) g->x.value = 0;
    if (g->y.id) g->y.value = 0;
    g->z = 0;
  }
  need(verify_whir(&c,statement,proof.data,proof.len)==PROOF_OK,"TPW1 erasure");
  need(verify_whir(&c,key,proof.data,proof.len)==PROOF_INVALID,"wrong statement");
  need(verify_execution(&c,statement,proof.data,proof.len)==PROOF_INVALID,"FRI separation");
  c.gates[8].x.id++;
  need(verify_whir(&c,statement,proof.data,proof.len)==PROOF_INVALID,"different wiring");
  c.gates[8].x.id--;
  c.gates[0].x.value++;
  need(verify_whir(&c,statement,proof.data,proof.len)==PROOF_INVALID,"public input");
  c.gates[0].x.value--;
  c.gates[8].output++;
  need(verify_whir(&c,statement,proof.data,proof.len)==PROOF_INVALID,"changed pin");
  c.gates[8].output--;
  framing(&c,statement,proof);
  noncanonical_opening(&c,statement,proof);
  equations(&c,statement,proof);
  every_byte(&c,statement,proof);
  need(verify_whir(&c,statement,proof.data,proof.len)==PROOF_OK,"restored proof");
  free(proof.data);
  free(c.gates);
  puts("TPW1: honest erased proof and false relations checked");
  return 0;
}
