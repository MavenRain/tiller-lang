#ifndef TILLER_WHIR_TREE_H
#define TILLER_WHIR_TREE_H

#include "whir.h"

typedef struct {
  unsigned tag, length, arity, leaves, width;
  const Hash *key;
  F *code;
  Hash *nodes;
} WhirTree;

int whir_commit(WhirTree *tree, unsigned tag, const Hash *key, const E *coeff);
int whir_open(Proof *out, const WhirTree *tree, unsigned index, E *values);
void whir_release(WhirTree *tree);

#endif
