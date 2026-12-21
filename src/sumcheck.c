/* WHIR sumcheck over multilinear extensions of coefficient tables.
 * Bit j represents the coefficient index contribution 2^j. */
#include "sumcheck.h"
#include "parallel.h"

static E seventh(E x) {
  E x3 = emul(emul(x,x),x);
  return emul(emul(x3,x3),x);
}

static E weighted(E x, RecWeight w) {
  if (eeq(x,base(0))) return base(0);
  if (!x.c[1] && !x.c[2]) {
    F a = x.c[0], cube = fmul(fmul(a,a),a);
    return eadd(scale(w.linear,a),scale(w.seventh,fmul(fmul(cube,cube),a)));
  }
  return eadd(emul(w.linear,x),emul(w.seventh,seventh(x)));
}

E whir_polynomial(const E *values, unsigned n, E x) {
  E value = base(0);
  while (n) value = eadd(emul(value,x),values[--n]);
  return value;
}

E whir_total(const E *values, const RecWeight *w, unsigned n) {
  E sum = base(0);
  unsigned i;
  for (i = 0; i < n; i++) sum = eadd(sum,weighted(values[i],w[i]));
  return sum;
}

typedef struct {
  const E *value;
  const RecWeight *weight;
  E sums[PROVER_THREADS][WHIR_SAMPLES];
} SumJob;

static void sums(void *context, unsigned first, unsigned end, unsigned slot) {
  SumJob *job = context;
  E *acc = job->sums[slot];
  unsigned i, j;
  for (i = first; i < end; i++) {
    E x = job->value[2*i], right = job->value[2*i+1];
    RecWeight w = job->weight[2*i], other = job->weight[2*i+1];
    E dx = esub(right,x), dl = esub(other.linear,w.linear);
    E dh = esub(other.seventh,w.seventh);
    if (eeq(x,base(0)) && eeq(right,base(0))) continue;
    for (j = 0; j < WHIR_SAMPLES; j++) {
      acc[j] = eadd(acc[j],weighted(x,w));
      x = eadd(x,dx);
      w.linear = eadd(w.linear,dl);
      w.seventh = eadd(w.seventh,dh);
    }
  }
}

void sumcheck_message(const E *v, const RecWeight *w, unsigned n, E *samples) {
  unsigned i, j;
  SumJob job = {0};
  job.value = v;
  job.weight = w;
  prove_ranges(n/2,sums,&job);
  for (j = 0; j < WHIR_SAMPLES; j++) {
    samples[j] = base(0);
    for (i = 0; i < PROVER_THREADS; i++) samples[j] = eadd(samples[j],job.sums[i][j]);
  }
}

/* Lagrange evaluation at x using samples at 0 through 8. */
E sumcheck_value(const E *samples, E x) {
  E result = base(0);
  unsigned i, j;
  for (i = 0; i < WHIR_SAMPLES; i++) {
    E numerator = samples[i];
    F denominator = 1;
    for (j = 0; j < WHIR_SAMPLES; j++) if (i != j) {
      numerator = emul(numerator,esub(x,base(j)));
      denominator = fmul(denominator,fsub(i,j));
    }
    result = eadd(result,scale(numerator,finv(denominator)));
  }
  return result;
}

static E restrict_bit(E l, E r, E point) {
  return eadd(l,emul(point,esub(r,l)));
}

void sumcheck_reduce(E *v, RecWeight *w, unsigned n, E point) {
  unsigned i;
  for (i = 0; i < n/2; i++) {
    RecWeight l = w[2*i], r = w[2*i+1];
    v[i] = restrict_bit(v[2*i],v[2*i+1],point);
    w[i].linear = restrict_bit(l.linear,r.linear,point);
    w[i].seventh = restrict_bit(l.seventh,r.seventh,point);
  }
}

/* Interpolate the even and odd coefficient polynomials at x^2 using
 * f(x) and f(-x). The multilinear restriction is (1-a) even + a odd. */
E whir_fold(unsigned tag, unsigned index, E *lanes, const E *point, F *shift) {
  const WhirShape *s = whir_shape+tag;
  unsigned n = 1u << s->bits, i;
  F x = fmul(OFFSET,fpow(root_of(s->count*s->rate),index));
  F half = (PRIME+1)/2;
  while (n > 1) {
    F back = finv(root_of(n)), inv = finv(x);
    n >>= 1;
    for (i = 0; i < n; i++) {
      E l = lanes[i], r = lanes[i+n];
      E even = scale(eadd(l,r),half);
      E odd = scale(esub(l,r),fmul(half,inv));
      lanes[i] = restrict_bit(even,odd,*point);
      inv = fmul(inv,back);
    }
    point++;
    x = fmul(x,x);
  }
  *shift = x;
  return lanes[0];
}

/* A univariate evaluation at z is the linear constraint with weights
 * z^i. The verifier only needs these after all remaining restrictions.
 * Each restricted bit contributes (1-a)+a*z^(2^j). */
void whir_constraint(RecWeight *w, unsigned n, E z, E factor,
                     const E *restriction, unsigned bits) {
  unsigned i;
  for (i = 0; i < bits; i++) {
    factor = emul(factor,restrict_bit(base(1),z,restriction[i]));
    z = emul(z,z);
  }
  for (i = 0; i < n; i++) {
    w[i].linear = eadd(w[i].linear,factor);
    factor = z.c[1] || z.c[2] ? emul(factor,z) : scale(factor,z.c[0]);
  }
}
