#ifndef TILLER_INNER_TREE_H
#define TILLER_INNER_TREE_H

#include "inner.h"

typedef struct {
  const Poseidon *permutation;
  const InnerShape *shape;
  const Matrix *matrix;
  const Hash *key;
  Digest *node;
} InnerTree;

int inner_commit(InnerTree *tree, Hash *root);
void inner_path(const InnerTree *tree, unsigned index, F *tape);

#endif
