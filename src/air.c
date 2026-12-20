/* Specialization gives a public instruction and two read addresses at
 * each row. A LogUp bus connects reads to earlier writes and public ROM.
 * Address zero is reserved for a byte. */
#include "air.h"

unsigned domain_size(const Circuit *c) {
  unsigned n = 512;
  while (n < c->rows) n *= 2;
  return n;
}

static const Gate *instruction(const Circuit *c, unsigned i) {
  static const Gate pad = {0};
  return i < c->rows ? c->gates+i : &pad;
}

static unsigned address(unsigned n, unsigned i, unsigned port) {
  return n+1+2*i+port;
}

int air_program(const Circuit *c, Matrix *fixed) {
  unsigned n = domain_size(c), i;
  if (!matrix(fixed,n,FIXED)) return 0;
  for (i = 0; i < n; i++) {
    const Gate *g = instruction(c,i);
    const Rule *r = &g->rule;
    F *p = row(fixed,i);
    p[MUL] = residue(r->m);
    p[CX] = residue(r->a);
    p[CY] = residue(r->b);
    p[CZ] = residue(r->c);
    p[BIAS] = residue(r->d);
    p[SPAN] = residue(r->span);
    p[WIDE] = residue(r->wide);
    p[OX] = residue(r->u);
    p[OY] = residue(r->v);
    p[BOTTOM] = residue(r->w);
    p[STEP] = residue(r->step);
    p[WIDTH] = residue(r->max);
    p[X_ADDR] = g->x.id ? g->x.id : address(n,i,0);
    p[Y_ADDR] = g->y.id ? g->y.id : address(n,i,1);
    p[Z_ADDR] = i+1;
    p[READS] = g->uses;
    p[BYTE] = i%256;
    p[PIN] = g->pinned;
    p[CLAIM] = residue(g->output);
  }
  return 1;
}

static void split_word(F *w, unsigned u) {
  w[0] = u & 255;
  w[1] = (u >> 8) & 255;
}

int air_trace(const Circuit *c, Matrix *main) {
  unsigned n = domain_size(c), i, j;
  if (!matrix(main,n,MAIN)) return 0;
  for (i = 0; i < n; i++) {
    const Gate *g = instruction(c,i);
    const Rule *r = &g->rule;
    int64_t x = g->x.value, y = g->y.value, z = g->z;
    int64_t v = r->m*x*y + r->a*x + r->b*y + r->c*z + r->d;
    int64_t t = z - r->u*x - r->v*y - r->w;
    F *w = row(main,i);
    if (v < 0 || (r->wide ? v > UINT32_MAX : v > r->span)) return 0;
    if (!r->step ? t != 0 : t % r->step != 0) return 0;
    if (r->step) t /= r->step;
    if (t < 0 || t > r->max) return 0;
    w[X] = residue(x);
    w[Y] = residue(y);
    w[Z] = residue(z);
    split_word(w+LIMBS,(unsigned)v);
    split_word(w+LIMBS+2,(unsigned)(r->wide ? v >> 16 : r->span-v));
    split_word(w+LIMBS+4,(unsigned)t);
    split_word(w+LIMBS+6,(unsigned)(r->max-t));
    for (j = 0; j < 8; j++) row(main,(unsigned)w[LIMBS+j])[FREQ]++;
  }
  return 1;
}

static E denom(const Air *a, E addr, E value) {
  return eadd(a->beta,eadd(emul(a->gamma,addr),value));
}

/* The public part is known to both parties. Subtract its mean in each
 * transition, so the running sum has one cyclic boundary condition. */
void air_challenges(const Circuit *c, Hash *state, Air *a) {
  unsigned i, n = domain_size(c);
  E sum = base(0);
  a->gamma = challenge(state);
  do {
    a->beta = challenge(state);
    /* 1, gamma and beta independent over F imply no poles on H. */
  } while (fmul(a->gamma.c[1],a->beta.c[2]) == fmul(a->gamma.c[2],a->beta.c[1]));
  for (i = 0; i < n; i++) {
    const Gate *g = instruction(c,i);
    if (!g->x.id)
      sum = eadd(sum,einv(denom(a,base(address(n,i,0)),base(residue(g->x.value)))));
    if (!g->y.id)
      sum = eadd(sum,einv(denom(a,base(address(n,i,1)),base(residue(g->y.value)))));
  }
  a->average = scale(sum,finv(n));
}

static E increment(const Air *air, const E *a) {
  E sum = esub(esub(a[INPUTS],a[WRITES]),a[TABLE]);
  unsigned j;
  for (j = 0; j < 4; j++) sum = eadd(sum,a[PAIRS+j]);
  return esub(sum,air->average);
}

int air_lookups(const Matrix *fixed, const Matrix *main, const Air *air, Matrix *aux) {
  unsigned i, j, n = main->rows;
  E acc = base(0);
  if (!matrix(aux,n,3*AUX)) return 0;
  for (i = 0; i < n; i++) {
    const F *p = fixed->data + (size_t)i*FIXED;
    const F *w = main->data + (size_t)i*MAIN;
    E a[AUX], terms[12], scratch[12];
    terms[0] = denom(air,base(p[X_ADDR]),base(w[X]));
    terms[1] = denom(air,base(p[Y_ADDR]),base(w[Y]));
    terms[2] = denom(air,base(p[Z_ADDR]),base(w[Z]));
    terms[3] = eadd(air->beta,base(p[BYTE]));
    for (j = 0; j < 8; j++) terms[4+j] = eadd(air->beta,base(w[LIMBS+j]));
    if (!invert_batch(terms,scratch,12)) return 0;
    a[INPUTS] = eadd(terms[0],terms[1]);
    a[WRITES] = scale(terms[2],p[READS]);
    a[TABLE] = scale(terms[3],w[FREQ]);
    for (j = 0; j < 4; j++) a[PAIRS+j] = eadd(terms[4+2*j],terms[5+2*j]);
    a[SUM] = acc;
    acc = eadd(acc,increment(air,a));
    for (j = 0; j < AUX; j++) store_ext(row(aux,i)+3*j,a[j]);
  }
  return eeq(acc,base(0));
}

static E two_bytes(const E *w) {
  return eadd(w[0],scale(w[1],256));
}

static E fraction_pair(E sum, E x, E y) {
  return esub(emul(sum,emul(x,y)),eadd(x,y));
}

static E combine(const Air *air, E prev, E constraint) {
  return eadd(emul(air->alpha,prev),constraint);
}

/* The prover evaluates these same polynomials on the quotient coset,
 * the verifier at a fresh extension point after all roots are fixed. */
E air_constraints(const Air *air, const E *p, const E *w, const E *a, E next) {
  E x = w[X], y = w[Y], z = w[Z];
  E l = two_bytes(w+LIMBS), h = two_bytes(w+LIMBS+2);
  E t = two_bytes(w+LIMBS+4), u = two_bytes(w+LIMBS+6);
  E v = eadd(emul(p[MUL],emul(x,y)),p[BIAS]);
  E out = eadd(emul(p[OX],x),emul(p[OY],y));
  E acc;
  unsigned j;
  v = eadd(v,eadd(emul(p[CX],x),emul(p[CY],y)));
  v = eadd(v,emul(p[CZ],z));
  acc = esub(esub(v,l),scale(emul(p[WIDE],h),65536));
  acc = combine(air,acc,emul(esub(base(1),p[WIDE]),esub(p[SPAN],eadd(l,h))));
  out = eadd(out,eadd(p[BOTTOM],emul(p[STEP],t)));
  acc = combine(air,acc,esub(z,out));
  acc = combine(air,acc,esub(p[WIDTH],eadd(t,u)));
  acc = combine(air,acc,esub(emul(p[PIN],z),p[CLAIM]));
  acc = combine(air,acc,fraction_pair(a[INPUTS],denom(air,p[X_ADDR],x),
                                      denom(air,p[Y_ADDR],y)));
  acc = combine(air,acc,esub(emul(a[WRITES],denom(air,p[Z_ADDR],z)),p[READS]));
  for (j = 0; j < 4; j++) {
    E left = eadd(air->beta,w[LIMBS+2*j]);
    E right = eadd(air->beta,w[LIMBS+2*j+1]);
    acc = combine(air,acc,fraction_pair(a[PAIRS+j],left,right));
  }
  acc = combine(air,acc,esub(emul(a[TABLE],eadd(air->beta,p[BYTE])),w[FREQ]));
  return combine(air,acc,esub(esub(next,a[SUM]),increment(air,a)));
}

void unfold_row(E *dst, const F *src, unsigned count, int extended) {
  unsigned j;
  for (j = 0; j < count; j++) dst[j] = extended ? load_ext(src+3*j) : base(src[j]);
}
