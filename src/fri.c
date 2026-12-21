/* Binary FRI on one DEEP batch. A leaf holds f(x) and f(-x).
 * The first layer is obtained from the three authenticated matrices. */
#include "fri.h"
#include <stdlib.h>
#include <string.h>

void batch_weights(Batch *b, Hash *state, const Evaluations *evals) {
  E rho = challenge(state), power = rho;
  unsigned i;
  b->eta = challenge(state);
  b->constant = base(0);
  for (i = 0; i < DEEP; i++) {
    b->weight[i] = power;
    b->constant = esub(b->constant,emul(power,evals->at[i]));
    power = emul(power,rho);
  }
  b->weight[DEEP] = power;
  b->next = evals->next;
}

/* Combining evaluations at z and at g*z binds both the current and
 * shifted accumulator. The affine factor restores the degree lost in
 * division. The independent last column hides the folding transcript. */
E deep_value(const Batch *b, F x, const F *w, const F *a, const F *q) {
  E sum = b->constant, other, batch, pt = base(x);
  unsigned i;
  for (i = 0; i < MAIN; i++) sum = eadd(sum,scale(b->weight[i],w[i]));
  for (i = 0; i < AUX; i++)
    sum = eadd(sum,emul(b->weight[MAIN+i],load_ext(a+3*i)));
  for (i = 0; i < PARTS; i++)
    sum = eadd(sum,emul(b->weight[MAIN+AUX+i],load_ext(q+3*i)));
  other = emul(b->weight[DEEP],esub(load_ext(a+3*SUM),b->next));
  batch = eadd(emul(sum,einv(esub(pt,b->z))),emul(other,einv(esub(pt,b->shifted))));
  return eadd(load_ext(q+3*MASK),emul(batch,eadd(base(1),scale(b->eta,x))));
}

E fold_pair(E left, E right, E coin, F inverse) {
  E odd = scale(esub(left,right),inverse);
  return scale(eadd(eadd(left,right),emul(coin,odd)),(PRIME+1)/2);
}

static E from_matrices(Commitment *trees, const Batch *b, unsigned index, F x) {
  return deep_value(b,x,row(&trees[0].matrix,index),row(&trees[1].matrix,index),
                 row(&trees[2].matrix,index));
}

/* Only the first eight coefficients are sent. Check the high part here
 * as a separate diagnostic for prover errors. */
int finish_fold(Matrix *last, F offset, Proof *out, Hash *state) {
  F v[FINAL*EXPANSION/2];
  E coefficients[FINAL];
  size_t begin = out->len;
  unsigned i, j;
  if (last->rows != FINAL*EXPANSION/2) return 0;
  for (j = 0; j < 3; j++) {
    for (i = 0; i < last->rows; i++) v[i] = row(last,i)[j];
    fft(v,last->rows,offset,1);
    for (i = 0; i < FINAL; i++) coefficients[i].c[j] = v[i];
    for (i = FINAL; i < last->rows; i++) if (v[i]) return 0;
  }
  for (i = 0; i < FINAL; i++) if (!send_ext(out,coefficients[i])) return 0;
  bind_hash(state,6,out->data+begin,out->len-begin);
  return 1;
}

int fri_commit(Commitment *trees, unsigned n, Batch *batch, Coins *coins, Proof *out, Hash *state) {
  unsigned length = EXPANSION*n, level = 0;
  F offset = OFFSET;
  while (length > FINAL*EXPANSION/2) {
    unsigned i, half = length/2;
    E coin = challenge(state);
    F step = root_of(length), x = offset, inverse = finv(x), back = finv(step);
    Commitment *dst = trees+3+level;
    if (!matrix(&dst->matrix,half,3)) return -1;
    for (i = 0; i < half; i++) {
      E a, b;
      if (!level) {
        a = from_matrices(trees,batch,i,x);
        b = from_matrices(trees,batch,i+half,fsub(0,x));
      } else {
        a = load_ext(row(&(dst-1)->matrix,i));
        b = load_ext(row(&(dst-1)->matrix,i+half));
      }
      store_ext(row(&dst->matrix,i),fold_pair(a,b,coin,inverse));
      x = fmul(x,step);
      inverse = fmul(inverse,back);
    }
    length = half;
    offset = fmul(offset,offset);
    if (length == FINAL*EXPANSION/2) return finish_fold(&dst->matrix,offset,out,state);
    if (!commit(dst,coins,3+level)) return -1;
    if (!proof_bytes(out,dst->nodes[1].b,HASH_SIZE)) return 0;
    bind_hash(state,5,dst->nodes[1].b,HASH_SIZE);
    level++;
  }
  return 0;
}

int fri_receive(Reader *in, Verifier *v, Hash *state) {
  unsigned length = EXPANSION*v->n, level = 0, j;
  const unsigned char *begin;
  while (length > FINAL*EXPANSION/2) {
    if (level >= MAX_FOLDS) return 0;
    v->fold[level] = challenge(state);
    length /= 2;
    if (length != FINAL*EXPANSION/2) {
      Hash *d = v->roots+3+level;
      if (!read_bytes(in,d->b,HASH_SIZE)) return 0;
      bind_hash(state,5,d->b,HASH_SIZE);
    }
    level++;
  }
  v->rounds = level;
  begin = in->s;
  for (j = 0; j < FINAL; j++) if (!read_ext(in,v->final+j)) return 0;
  bind_hash(state,6,begin,(size_t)(in->s-begin));
  return 1;
}

int fri_send(Proof *out, const Commitment *trees, unsigned n, Hash *state) {
  unsigned t, j;
  for (t = 0; t < QUERIES; t++) {
    unsigned length = EXPANSION*n, index = query_index(state,length/2);
    for (j = 0; j < 3; j++) if (!open_pair(out,trees+j,index)) return 0;
    for (length /= 2; length > FINAL*EXPANSION/2; length /= 2) {
      index %= length/2;
      if (!open_pair(out,trees+j++,index)) return 0;
    }
  }
  return 1;
}

static int query(Reader *in, const Verifier *v, unsigned index) {
  unsigned level, length = EXPANSION*v->n;
  F w[2*MAIN], a[6*AUX], q[6*PIECES], pair[6];
  F x = fmul(OFFSET,fpow(root_of(length),index));
  E left, right, want;
  if (!authenticate(in,v->roots[0],0,length,MAIN,index,w) ||
      !authenticate(in,v->roots[1],1,length,3*AUX,index,a) ||
      !authenticate(in,v->roots[2],2,length,3*PIECES,index,q)) return 0;
  left = deep_value(&v->batch,x,w,a,q);
  right = deep_value(&v->batch,fsub(0,x),w+MAIN,a+3*AUX,q+3*PIECES);
  for (level = 0; level < v->rounds; level++) {
    want = fold_pair(left,right,v->fold[level],finv(x));
    x = fmul(x,x);
    length /= 2;
    if (level+1 == v->rounds) {
      E y = base(0);
      unsigned j;
      for (j = FINAL; j; j--) y = eadd(scale(y,x),v->final[j-1]);
      return eeq(want,y);
    }
    if (!authenticate(in,v->roots[3+level],3+level,length,3,index%(length/2),pair))
      return 0;
    left = load_ext(pair);
    right = load_ext(pair+3);
    if (index >= length/2) {
      if (!eeq(right,want)) return 0;
      index -= length/2;
      x = fsub(0,x);
    } else if (!eeq(left,want)) return 0;
  }
  return 0;
}

int fri_verify(Reader *in, const Verifier *v, Hash *state) {
  unsigned t;
  for (t = 0; t < QUERIES; t++)
    if (!query(in,v,query_index(state,EXPANSION*v->n/2))) return 0;
  return in->left == 0;
}
