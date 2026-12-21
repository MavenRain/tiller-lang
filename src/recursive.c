/* Recursive verification of TPW1 inner openings.
 *
 * Once the public transcript is fixed, every fold and every DEEP term
 * is affine in the opened words. For a Poseidon2 permutation cut just
 * before each seventh power. Its 118 preimages must agree with the
 * affine computation from the incoming state and all seventh powers.
 * This leaves only monomials of degree 1 and 7 in individual tape words.
 * The prover commits the tape before the transcript sets equation weights. */
#include "recursive.h"
#include <string.h>

enum { MORE, LEFT, RIGHT, ROOT, KINDS };
typedef struct {
  E bias, input[PWIDTH], boxes[BOXES], power[KINDS][BOXES], root[DIGEST_WORDS];
  E at_input[3], at_boxes, at_power[KINDS];
} Template;

typedef struct {
  RecWeight *table;
  RecWeight value[REC_END];
  E basis[3][STRIDE];
  Template form;
  E constant, block, fold;
  Mixing mix;
  unsigned used;
} RecRelation;

Mixing rec_challenges(Hash *state) {
  Mixing mix;
  mix.box = challenge(state);
  mix.block = challenge(state);
  mix.fold = challenge(state);
  mix.start = challenge(state);
  return mix;
}

static E dot(const E *a, const F *b, unsigned n) {
  E sum = base(0);
  unsigned j;
  for (j = 0; j < n; j++) sum = eadd(sum,scale(a[j],b[j]));
  return sum;
}

/* Evaluate the linearized permutation on zero and each unit vector.
 * The matrix is common to all paths. The outgoing state is either
 * added into a new absorption, used as the left or right child of a
 * node, or checked against the four public words of a root. */
static void coefficients(Template *t, const Poseidon *p, Mixing mix) {
  Poseidon zero = {{0}};
  F input[PWIDTH] = {0}, powers[BOXES] = {0}, pre[BOXES], out[PWIDTH];
  E weight = base(1);
  unsigned j;
  for (j = 0; j < BOXES; j++) {
    t->boxes[j] = weight;
    weight = emul(weight,mix.box);
  }
  for (j = 0; j < DIGEST_WORDS; j++) {
    t->root[j] = weight;
    weight = emul(weight,mix.box);
  }
  poseidon_affine(p,input,powers,pre,out);
  t->bias = esub(base(0),dot(t->boxes,pre,BOXES));
  for (j = 0; j < PWIDTH; j++) {
    input[j] = 1;
    poseidon_affine(&zero,input,powers,pre,out);
    t->input[j] = esub(base(0),dot(t->boxes,pre,BOXES));
    input[j] = 0;
  }
  for (j = 0; j < BOXES; j++) {
    E local;
    powers[j] = 1;
    poseidon_affine(&zero,input,powers,pre,out);
    local = esub(base(0),dot(t->boxes,pre,BOXES));
    t->power[MORE][j] = eadd(local,emul(mix.block,dot(t->input,out,PWIDTH)));
    t->power[LEFT][j] = eadd(local,emul(mix.block,dot(t->input,out,4)));
    t->power[RIGHT][j] = eadd(local,emul(mix.block,dot(t->input+4,out,4)));
    t->power[ROOT][j] = eadd(local,dot(t->root,out,4));
    powers[j] = 0;
  }
}

/* Bit 0 folds first. Factor the equality basis into tables for 7, 7
 * and 2 bits. The last five bits index the terminal values directly. */
static void interpolate(RecRelation *r, const E *point) {
  Template *t = &r->form;
  unsigned i, j, k;
  for (i = 0; i < 3; i++) {
    E *v = r->basis[i];
    v[0] = base(1);
    unsigned size = i == 2 ? STRIDE/REC_END : STRIDE;
    for (j = 1; j < size; j *= 2, point++) {
      for (k = 0; k < j; k++) {
        v[j+k] = emul(v[k],*point);
        v[k] = esub(v[k],v[j+k]);
      }
    }
  }
  for (j = 0; j < BOXES; j++) {
    E b = r->basis[0][RATE+j];
    t->at_boxes = eadd(t->at_boxes,emul(b,t->boxes[j]));
    for (k = 0; k < KINDS; k++)
      t->at_power[k] = eadd(t->at_power[k],emul(b,t->power[k][j]));
  }
  for (i = 0; i < 3; i++) {
    unsigned count = i == MORE ? RATE : DIGEST_WORDS;
    for (j = 0; j < count; j++) {
      E w = t->input[j+(i == RIGHT ? DIGEST_WORDS : 0)];
      t->at_input[i] = eadd(t->at_input[i],emul(w,r->basis[0][j]));
    }
  }
}

static E high(const RecRelation *r, unsigned block) {
  return emul(r->basis[1][block%STRIDE],r->basis[2][block/STRIDE % (STRIDE/REC_END)]);
}

static RecWeight *terminal(RecRelation *r, unsigned block) {
  return r->value + block/(TAPE_SIZE/STRIDE/REC_END);
}

/* 'source' denotes the location of the free message or sibling words.
 * 'next' denotes how this permutation's output feeds the next one. */
static void permutation(RecRelation *r, unsigned source, unsigned next, E bias) {
  const Template *t = &r->form;
  if (r->table) {
    RecWeight *v = r->table + r->used*STRIDE;
    unsigned j, count = source == MORE ? RATE : DIGEST_WORDS;
    unsigned offset = source == RIGHT ? DIGEST_WORDS : 0;
    for (j = 0; j < count; j++) v[j].linear = emul(r->block,t->input[offset+j]);
    for (j = 0; j < BOXES; j++) {
      v[RATE+j].linear = emul(r->block,t->boxes[j]);
      v[RATE+j].seventh = emul(r->block,t->power[next][j]);
    }
  } else {
    E b = emul(r->block,high(r,r->used));
    RecWeight *v = terminal(r,r->used);
    v->linear = eadd(v->linear,emul(b,eadd(t->at_boxes,t->at_input[source])));
    v->seventh = eadd(v->seventh,emul(b,t->at_power[next]));
  }
  r->constant = eadd(r->constant,emul(r->block,eadd(t->bias,bias)));
  r->block = emul(r->block,r->mix.block);
  r->used++;
}

static E domain(const RecRelation *r, const InnerShape *s, unsigned node) {
  F iv[DIGEST_WORDS];
  inner_domain(s,node,iv);
  return dot(r->form.input+RATE,iv,DIGEST_WORDS);
}

static unsigned destination(unsigned node) {
  return node == 1 ? ROOT : node & 1 ? RIGHT : LEFT;
}

static void path(RecRelation *r, const InnerShape *s, unsigned index, const Hash *root) {
  unsigned j, node = s->leaves+index;
  F expected[DIGEST_WORDS];
  for (j = 0; j < DIGEST_WORDS; j++) expected[j] = get64(root->b+8*j);
  for (j = 0; j < s->blocks; j++) {
    unsigned next = j+1 == s->blocks ? destination(node) : MORE;
    permutation(r,MORE,next,j ? base(0) : domain(r,s,node));
  }
  while (node > 1) {
    unsigned sibling = node & 1 ? LEFT : RIGHT;
    E bias;
    node >>= 1;
    bias = domain(r,s,node);
    if (node == 1) bias = esub(bias,dot(r->form.root,expected,DIGEST_WORDS));
    permutation(r,sibling,destination(node),bias);
  }
}

/* Words are in the first eight slots of successive leaf permutations.
 * Each coefficient below multiplies one base-field coordinate, even
 * when its value is part of a cubic extension element. */
static void term(RecRelation *r, unsigned first, unsigned word, E coefficient) {
  unsigned block = first+word/RATE, slot = word%RATE;
  if (r->table) {
    RecWeight *w = r->table+block*STRIDE+slot;
    w->linear = eadd(w->linear,coefficient);
  } else {
    E b = emul(high(r,block),r->basis[0][slot]);
    RecWeight *v = terminal(r,block);
    v->linear = eadd(v->linear,emul(b,coefficient));
  }
}

static void extension(RecRelation *r, unsigned first, unsigned index, E weight) {
  /* u^3 = 7, so multiplying the weight by u rotates the coordinates. */
  unsigned j;
  for (j = 0; j < 3; j++) {
    term(r,first,3*index+j,weight);
    weight = (E){{fmul(7,weight.c[2]),weight.c[0],weight.c[1]}};
  }
}

static void deep(RecRelation *r, const unsigned *start, const Batch *b, unsigned lane,
                 F x, E weight) {
  E common = emul(weight,eadd(base(1),scale(b->eta,x)));
  E main = emul(common,einv(esub(base(x),b->z)));
  E shift = emul(emul(common,b->weight[DEEP]),einv(esub(base(x),b->shifted)));
  unsigned j;
  r->constant = eadd(r->constant,esub(emul(main,b->constant),emul(shift,b->next)));
  for (j = 0; j < MAIN; j++)
    term(r,start[0],lane*MAIN+j,emul(main,b->weight[j]));
  for (j = 0; j < AUX; j++) {
    E w = emul(main,b->weight[MAIN+j]);
    extension(r,start[1],lane*AUX+j,j == SUM ? eadd(w,shift) : w);
  }
  for (j = 0; j < PARTS; j++)
    extension(r,start[2],lane*PIECES+j,emul(main,b->weight[MAIN+AUX+j]));
  extension(r,start[2],lane*PIECES+MASK,weight);
}

/* Transpose the binary butterflies of a complete coset. For each lane
 * multiply the coefficients on its unique path through the folds. */
static F butterflies(E *factor, unsigned count, const E *coins, F x, E weight) {
  unsigned i, j;
  for (i = 0; i < count; i++) factor[i] = weight;
  for (j = count; j > 1; j /= 2, coins++) {
    F back = finv(root_of(j)), inv = finv(x);
    for (i = 0; i < j/2; i++) {
      E t = scale(*coins,inv);
      E left = scale(eadd(base(1),t),(PRIME+1)/2);
      E right = esub(base(1),left);
      unsigned k;
      for (k = i; k < count; k += j) {
        factor[k] = emul(factor[k],left);
        factor[k+j/2] = emul(factor[k+j/2],right);
      }
      inv = fmul(inv,back);
    }
    x = fmul(x,x);
  }
  return x;
}

static void query(RecRelation *r, const Inner *in, unsigned q) {
  unsigned start[INNER_TREES], tag, j, round = 0, index = in->index[q];
  E factor[MAX_ARITY], last = base(0);
  F offset = OFFSET, x = 0;
  for (tag = 0; tag < INNER_TREES; tag++) {
    const InnerShape *s = in->tree+tag;
    unsigned at = index%s->leaves;
    start[tag] = r->used;
    path(r,s,at,&in->v.roots[tag]);
    if (tag < 2) continue;
    x = fmul(offset,fpow(root_of(s->rows),at));
    if (tag == 2) {
      butterflies(factor,s->arity,in->v.fold,x,r->fold);
      deep(r,start,&in->v.batch,0,x,factor[0]);
      deep(r,start,&in->v.batch,1,fsub(0,x),factor[1]);
    } else {
      extension(r,start[tag],index/s->leaves,esub(base(0),r->fold));
      r->fold = emul(r->fold,r->mix.fold);
      x = butterflies(factor,s->arity,in->v.fold+round,x,r->fold);
      for (j = 0; j < s->arity; j++) extension(r,start[tag],j,factor[j]);
    }
    index = at;
    offset = fpow(offset,s->arity);
    round += s->bits;
  }
  for (j = FINAL; j; j--) last = eadd(scale(last,x),in->v.final[j-1]);
  r->constant = esub(r->constant,emul(r->fold,last));
  r->fold = emul(r->fold,r->mix.fold);
}

static E constraints(const Poseidon *p, const Inner *in, Mixing mix,
                     RecWeight *table, const E *point, RecWeight *at) {
  RecRelation r = {0};
  unsigned q;
  r.table = table;
  r.mix = mix;
  r.block = base(1);
  r.fold = mix.start;
  coefficients(&r.form,p,mix);
  if (!table) interpolate(&r,point);
  for (q = 0; q < QUERIES; q++) query(&r,in,q);
  if (at) memcpy(at,r.value,sizeof(r.value));
  return r.constant;
}

E rec_expand(const Poseidon *p, const Inner *in, Mixing mix, RecWeight *table) {
  return constraints(p,in,mix,table,NULL,NULL);
}

E rec_evaluate(const Poseidon *p, const Inner *in, Mixing mix, const E *point, RecWeight *at) {
  return constraints(p,in,mix,NULL,point,at);
}
