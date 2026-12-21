/* WHIR on monomial coefficients. The Boolean table is stored in order
 * of increasing binary index. One leaf holds one whole folding coset. */
#include "whir_tree.h"
#include "parallel.h"
#include <stdlib.h>
#include <string.h>

const WhirShape whir_shape[WHIR_STAGES] = {
  {TAPE_SIZE,4,8,96}, {131072,3,16,72}, {16384,3,32,58},
  {2048,3,64,48}, {256,3,128,42}
};

static WhirTree layout(unsigned tag) {
  const WhirShape *s = whir_shape+tag;
  unsigned length = s->count*s->rate;
  return (WhirTree){tag,length,1u << s->bits,length >> s->bits,tag ? 3u : 1u,
                    NULL,NULL,NULL};
}

size_t whir_length(void) {
  unsigned i;
  size_t length = WHIR_HEADER;
  for (i = 0; i < WHIR_STAGES; i++) {
    WhirTree t = layout(i);
    unsigned nodes = t.leaves, bytes = HASH_SIZE+8*t.width*t.arity;
    while (nodes > WHIR_CAP) {
      bytes += HASH_SIZE;
      nodes >>= 1;
    }
    length += (size_t)bytes * whir_shape[i].queries;
  }
  return length;
}

void whir_parameters(Sha3 *h) {
  unsigned i;
  absorb_word(h,TAPE_SIZE);
  absorb_word(h,STRIDE);
  absorb_word(h,PWIDTH);
  absorb_word(h,BOXES);
  absorb_word(h,GROUPS);
  absorb_word(h,WHIR_STAGES);
  absorb_word(h,WHIR_CAP);
  absorb_word(h,WHIR_SAMPLES);
  absorb_word(h,WHIR_END);
  for (i = 0; i < WHIR_STAGES; i++) {
    const WhirShape *s = whir_shape+i;
    absorb_word(h,s->count);
    absorb_word(h,s->bits);
    absorb_word(h,s->rate);
    absorb_word(h,s->queries);
  }
}

static Hash salt(const WhirTree *t, unsigned index) {
  Sha3 h = {0};
  Hash digest;
  sha3_absorb(&h,"TPW1/outer/salt",15);
  sha3_absorb(&h,t->key->b,HASH_SIZE);
  absorb_word(&h,t->tag);
  absorb_word(&h,index);
  digest = hash_end(&h);
  wipe_bytes(&h,sizeof(h));
  return digest;
}

static Hash leaf(unsigned tag, unsigned index, const unsigned char *payload, size_t length) {
  Sha3 h = {0};
  sha3_absorb(&h,"TPW1/outer/leaf",15);
  absorb_word(&h,tag);
  absorb_word(&h,index);
  sha3_absorb(&h,payload,length);
  return hash_end(&h);
}

static Hash parent(unsigned tag, Hash left, Hash right) {
  Sha3 h = {0};
  sha3_absorb(&h,"TPW1/outer/node",15);
  absorb_word(&h,tag);
  sha3_absorb(&h,left.b,HASH_SIZE);
  sha3_absorb(&h,right.b,HASH_SIZE);
  return hash_end(&h);
}

/* Coordinate-major FFT buffers. Rows are interleaved on the wire. */
static size_t payload(const WhirTree *t, unsigned index, unsigned char *out, E *values) {
  Hash s = salt(t,index);
  unsigned i, j;
  size_t pos = HASH_SIZE;
  memcpy(out,s.b,HASH_SIZE);
  for (i = 0; i < t->arity; i++) {
    E x = base(0);
    for (j = 0; j < t->width; j++, pos += 8) {
      x.c[j] = t->code[(size_t)j*t->length+i*t->leaves+index];
      put64(out+pos,x.c[j]);
    }
    if (values) values[i] = x;
  }
  return pos;
}

typedef struct { const WhirTree *tree; unsigned level; } HashJob;

static void hash_layer(void *ctx, unsigned first, unsigned end, unsigned slot) {
  HashJob *job = ctx;
  const WhirTree *t = job->tree;
  unsigned i;
  (void)slot;
  for (i = first; i < end; i++) {
    unsigned node = job->level+i;
    if (job->level == t->leaves) {
      unsigned char data[HASH_SIZE+24*MAX_ARITY];
      size_t n = payload(t,i,data,NULL);
      t->nodes[node] = leaf(t->tag,i,data,n);
    } else {
      t->nodes[node] = parent(t->tag,t->nodes[2*node],t->nodes[2*node+1]);
    }
  }
}

int whir_commit(WhirTree *tree, unsigned tag, const Hash *key, const E *coeff) {
  unsigned i, j;
  HashJob job;
  *tree = layout(tag);
  tree->key = key;
  tree->code = calloc((size_t)tree->length*tree->width,sizeof(F));
  tree->nodes = malloc(2*(size_t)tree->leaves*sizeof(Hash));
  if (!tree->code || !tree->nodes) return 0;
  for (j = 0; j < tree->width; j++) {
    F *v = tree->code+(size_t)j*tree->length;
    for (i = 0; i < whir_shape[tag].count; i++) v[i] = coeff[i].c[j];
    fft(v,tree->length,OFFSET,0);
  }
  job.tree = tree;
  for (job.level = tree->leaves; job.level >= WHIR_CAP; job.level /= 2)
    prove_ranges(job.level,hash_layer,&job);
  return 1;
}

void whir_release(WhirTree *tree) {
  free(tree->nodes);
  free(tree->code);
  *tree = (WhirTree){0};
}

int whir_open(Proof *out, const WhirTree *tree, unsigned index, E *values) {
  unsigned char data[HASH_SIZE+24*MAX_ARITY];
  unsigned node;
  size_t n = payload(tree,index,data,values);
  if (!proof_bytes(out,data,n)) return 0;
  for (node = index+tree->leaves; node >= 2*WHIR_CAP; node >>= 1)
    if (!proof_bytes(out,tree->nodes[node^1].b,HASH_SIZE)) return 0;
  return 1;
}

int whir_authenticate(Reader *in, const Whir *v, unsigned stage, unsigned query, E *values) {
  if (stage >= WHIR_STAGES || query >= whir_shape[stage].queries) return 0;
  WhirTree t = layout(stage);
  const WhirStage *round = v->stage+stage;
  unsigned i, j, node, index = round->index[query];
  size_t size = HASH_SIZE+8*t.width*t.arity;
  Hash digest;
  if (index >= t.leaves || in->left < size) return 0;
  digest = leaf(stage,index,in->s,size);
  in->s += HASH_SIZE;
  in->left -= size;
  for (i = 0; i < t.arity; i++) {
    values[i] = base(0);
    for (j = 0; j < t.width; j++, in->s += 8) {
      values[i].c[j] = get64(in->s);
      if (values[i].c[j] >= PRIME) return 0;
    }
  }
  for (node = t.leaves+index; node >= 2*WHIR_CAP; node >>= 1) {
    Hash sibling;
    if (!read_bytes(in,sibling.b,HASH_SIZE)) return 0;
    digest = node & 1 ? parent(stage,sibling,digest) : parent(stage,digest,sibling);
  }
  return !memcmp(digest.b,round->cap[node-WHIR_CAP].b,HASH_SIZE);
}
