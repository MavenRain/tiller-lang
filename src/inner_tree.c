/* Inner commitments. A leaf contains a complete folding coset. Each
 * authentication step, including absorption, is one or more Poseidon2
 * permutations and is recorded when constructing the recursive witness. */
#include "inner_tree.h"
#include "parallel.h"
#include <stdlib.h>
#include <string.h>

static unsigned log_size(unsigned n) {
  unsigned k = 0;
  while (n > 1) {
    n >>= 1;
    k++;
  }
  return k;
}

static InnerShape shape(unsigned tag, unsigned rows, unsigned width, unsigned bits) {
  unsigned arity = 1u << bits;
  unsigned blocks = (arity*width + DIGEST_WORDS + RATE-1)/RATE;
  return (InnerShape){tag,rows,width,bits,arity,rows/arity,log_size(rows/arity),blocks};
}

void inner_shapes(Inner *inner, unsigned n) {
  unsigned length = EXPANSION*n, tag, left = log_size(2*n/FINAL);
  inner->v.n = n;
  inner->v.rounds = left;
  inner->tree[0] = shape(0,length,MAIN,1);
  inner->tree[1] = shape(1,length,3*AUX,1);
  inner->tree[2] = shape(2,length,3*PIECES,1);
  length >>= 1;
  if (left) left--;
  for (tag = 3; tag < INNER_TREES; tag++) {
    unsigned need = INNER_TREES-1-tag;
    unsigned bits = left > need ? left-need : 1;
    if (bits > 4) bits = 4;
    if (bits > left) bits = left;
    inner->tree[tag] = shape(tag,length,3,bits);
    length >>= bits;
    left -= bits;
  }
}

unsigned path_index(const Inner *inner, unsigned query, unsigned tag) {
  return inner->index[query] % inner->tree[tag].leaves;
}

unsigned tape_used(const Inner *inner) {
  unsigned tag, total = 0;
  for (tag = 0; tag < INNER_TREES; tag++)
    total += inner->tree[tag].blocks + inner->tree[tag].height;
  return total*QUERIES*STRIDE;
}

void inner_domain(const InnerShape *s, unsigned node, F *capacity) {
  capacity[0] = node >= s->leaves ? 1 : 2;
  capacity[1] = s->tag;
  capacity[2] = node;
  capacity[3] = s->width*s->arity;
}

/* Derive salts by leaf address so parallel evaluation consumes no shared
 * counter. At least four canonical words complete the last rate block. */
static void salt(const InnerTree *tree, unsigned index, F *out, unsigned count) {
  unsigned n = 0, block = 0;
  while (n < count) {
    Sha3 h = {0};
    Hash words;
    unsigned i;
    sha3_absorb(&h,"Tiller/TPW1/salt",16);
    sha3_absorb(&h,tree->key->b,HASH_SIZE);
    absorb_word(&h,tree->shape->tag);
    absorb_word(&h,index);
    absorb_word(&h,block++);
    words = hash_end(&h);
    for (i = 0; i < 4 && n < count; i++) {
      F value = get64(words.b+8*i);
      if (value < PRIME) out[n++] = value;
    }
    wipe_bytes(&h,sizeof(h));
    wipe_bytes(&words,sizeof(words));
  }
}

static Digest leaf(const InnerTree *tree, unsigned index, F *tape) {
  const InnerShape *s = tree->shape;
  const Matrix *m = tree->matrix;
  F message[8*RATE], state[PWIDTH] = {0};
  Digest result;
  unsigned i, j, words = s->width*s->arity;
  for (i = 0; i < s->arity; i++)
    memcpy(message+i*s->width,m->data+(size_t)(index+i*s->leaves)*s->width,
           s->width*sizeof(F));
  salt(tree,index,message+words,s->blocks*RATE-words);
  inner_domain(s,s->leaves+index,state+RATE);
  for (i = 0; i < s->blocks; i++) {
    const F *part = message+i*RATE;
    for (j = 0; j < RATE; j++) state[j] = fadd(state[j],part[j]);
    if (tape) memcpy(tape,part,RATE*sizeof(F));
    poseidon_permute(tree->permutation,state,tape ? tape+RATE : NULL);
    if (tape) tape += STRIDE;
  }
  memcpy(result.word,state,sizeof(result));
  return result;
}

static Digest parent(const InnerTree *tree, unsigned node, F *tape) {
  F state[PWIDTH];
  Digest result;
  memcpy(state,tree->node[2*node].word,sizeof(Digest));
  memcpy(state+DIGEST_WORDS,tree->node[2*node+1].word,sizeof(Digest));
  inner_domain(tree->shape,node,state+RATE);
  poseidon_permute(tree->permutation,state,tape ? tape+RATE : NULL);
  memcpy(result.word,state,sizeof(result));
  return result;
}

typedef struct { InnerTree *tree; unsigned level; } Work;

static void hashes(void *ctx, unsigned first, unsigned end, unsigned slot) {
  Work *w = ctx;
  unsigned i;
  (void)slot;
  for (i = first; i < end; i++)
    w->tree->node[w->level+i] = w->level == w->tree->shape->leaves ?
      leaf(w->tree,i,NULL) : parent(w->tree,w->level+i,NULL);
}

int inner_commit(InnerTree *tree, Hash *root) {
  const InnerShape *s = tree->shape;
  Work work = {tree,s->leaves};
  unsigned i;
  if (s->blocks > 8 || tree->matrix->rows != s->rows ||
      tree->matrix->width != s->width) return 0;
  tree->node = malloc(2*(size_t)s->leaves*sizeof(Digest));
  if (!tree->node) return 0;
  for (; work.level; work.level >>= 1) prove_ranges(work.level,hashes,&work);
  for (i = 0; i < DIGEST_WORDS; i++) put64(root->b+8*i,tree->node[1].word[i]);
  return 1;
}

void inner_path(const InnerTree *tree, unsigned index, F *tape) {
  unsigned node = tree->shape->leaves + index;
  leaf(tree,index,tape);
  tape += tree->shape->blocks*STRIDE;
  for (; node > 1; node >>= 1) {
    memcpy(tape,tree->node[node^1].word,sizeof(Digest));
    parent(tree,node>>1,tape);
    tape += STRIDE;
  }
}
