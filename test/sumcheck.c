/* Small independent polynomial and Boolean-cube checks for WHIR. */
#include "../src/sumcheck.h"
#include <stdio.h>
#include <stdlib.h>

static void need(int valid, const char *what) {
  if (!valid) {
    fprintf(stderr,"sumcheck: %s\n",what);
    exit(1);
  }
}

static E ext(unsigned i) {
  return (E){{i+11,fsub(0,i+1),i*i+123}};
}

static E basis(unsigned i, const E *point, unsigned n) {
  unsigned j;
  E v = base(1);
  for (j = 0; j < n; j++) {
    E b = (i >> j) & 1 ? point[j] : esub(base(1),point[j]);
    v = emul(v,b);
  }
  return v;
}

static E lerp(E a, E b, E t) {
  return eadd(emul(esub(base(1),t),a),emul(t,b));
}

static void sumcheck(void) {
  E coeff[64], samples[9], t = ext(336), sum = base(0);
  RecWeight weights[64];
  unsigned i;
  for (i = 0; i < 64; i++) {
    coeff[i] = ext(i);
    weights[i] = (RecWeight){ext(i+120),ext(i+761)};
  }
  sumcheck_message(coeff,weights,64,samples);
  need(eeq(eadd(samples[0],samples[1]),whir_total(coeff,weights,64)),"endpoints");
  for (i = 0; i < 64; i += 2) {
    E x = lerp(coeff[i],coeff[i+1],t);
    E a = lerp(weights[i].linear,weights[i+1].linear,t);
    E b = lerp(weights[i].seventh,weights[i+1].seventh,t);
    sum = eadd(sum,eadd(emul(x,a),emul(epow(x,7),b)));
  }
  need(eeq(sum,sumcheck_value(samples,t)),"degree-eight interpolation");
  sumcheck_reduce(coeff,weights,64,t);
  need(eeq(sum,whir_total(coeff,weights,32)),"restrictions");
  for (i = 0; i < 9; i++) {
    E original = samples[i];
    samples[i] = eadd(original,base(1));
    need(!eeq(sum,sumcheck_value(samples,t)),"altered degree-eight sample");
    samples[i] = original;
  }
}

static void cosets(unsigned tag) {
  const WhirShape *s = &whir_shape[tag];
  unsigned i, j, n = 1u<<s->bits, size = s->count*s->rate, leaves = size/n;
  E point[4] = {ext(4),ext(5),ext(6),ext(7)};
  for (i = 0; i < 6; i++) {
    E values[MAX_ARITY], folded = base(0), actual;
    unsigned index = i == 5 ? leaves-1 : 53*i;
    F x = fmul(OFFSET,fpow(root_of(size),index)), shift;
    F u = fpow(x,n);
    for (j = 0; j < n; j++) {
      unsigned k;
      F at = fmul(OFFSET,fpow(root_of(size),index+j*leaves));
      values[j] = base(0);
      for (k = 0; k < 63; k++)
        values[j] = eadd(values[j],scale(ext(k),fpow(at,k)));
    }
    for (j = 0; j < 63; j++) {
      E restricted = emul(ext(j),basis(j,point,s->bits));
      folded = eadd(folded,scale(restricted,fpow(u,j/n)));
    }
    actual = whir_fold(tag,index,values,point,&shift);
    need(shift == u && eeq(folded,actual),"coset and shifted polynomial");
  }
}

static void shifts(E z) {
  RecWeight w[4] = {0};
  E point[4] = {ext(75),ext(24),ext(9),ext(66)}, factor = ext(2);
  unsigned j, k;
  whir_constraint(w,4,z,factor,point,4);
  for (j = 0; j < 4; j++) {
    E expected = base(0);
    for (k = 0; k < 16; k++)
      expected = eadd(expected,emul(basis(k,point,4),epow(z,j*16+k)));
    need(eeq(w[j].linear,emul(factor,expected)) && eeq(w[j].seventh,base(0)),
         "shifted restriction");
  }
}

int main(void) {
  unsigned i, count = TAPE_SIZE;
  sumcheck();
  for (i = 0; i < WHIR_STAGES; i++) {
    const WhirShape *s = whir_shape+i;
    need(s->count == count && (1u<<s->bits) <= MAX_ARITY && s->queries <= WHIR_QUERIES,
         "dimensions");
    need(s->rate == (8u<<i) && s->queries*(3+i) >= 288,"rate and repetitions");
    cosets(i);
    count >>= s->bits;
  }
  need(count == WHIR_END && whir_length() == 189876,"terminal degree and wire length");
  shifts(base(53));
  shifts(ext(31));
  puts("WHIR: degree-eight sumcheck, 30 cosets, both shift types and fixed size ok");
  return 0;
}
