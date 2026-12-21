#ifndef TILLER_INNER_H
#define TILLER_INNER_H

#include "fri.h"
#include "poseidon.h"

/* Five sets of FRI equations. Three source trees and four folded trees.
 * Every shape, including the number of private advice slots, is public. */
enum {
  GROUPS = 5, INNER_TREES = 3+GROUPS-1, MAX_ARITY = 16,
  STRIDE = 128, TAPE_BITS = 21, TAPE_SIZE = 1u << TAPE_BITS,
  INNER_BYTES = 4 + (1+INNER_TREES)*HASH_SIZE + 24*(DEEP+1+FINAL)
};

typedef struct {
  unsigned tag, rows, width, bits, arity, leaves, height, blocks;
} InnerShape;

typedef struct {
  Verifier v;
  InnerShape tree[INNER_TREES];
  unsigned index[QUERIES];
} Inner;

typedef struct { F word[DIGEST_WORDS]; } Digest;

void inner_shapes(Inner *inner, unsigned n);
void inner_domain(const InnerShape *s, unsigned node, F *capacity);
unsigned path_index(const Inner *inner, unsigned query, unsigned tag);
unsigned tape_used(const Inner *inner);
ProofStatus inner_prove(const Circuit *c, const Poseidon *p, Coins *coins,
                        Hash *state, Proof *out, F *tape);
ProofStatus inner_read(const Circuit *c, Hash *state, Reader *input, Inner *inner);

#endif
