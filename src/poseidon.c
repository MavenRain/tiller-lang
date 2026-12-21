/* Goldilocks Poseidon2, Plonky3 width 12 parameters and MDSMat4.
 * See the inner protocol in docs/WHIR.md for parameters and rounds. */
#include "poseidon.h"
#include <string.h>

typedef struct { unsigned bit[80], at; } Grain;

static void seed(Grain *g, unsigned n, unsigned v) {
  while (n) g->bit[g->at++] = (v >> --n) & 1;
}

static unsigned tick(Grain *g) {
  unsigned i = g->at;
  unsigned b = g->bit[i] ^ g->bit[(i+13)%80] ^ g->bit[(i+23)%80] ^
               g->bit[(i+38)%80] ^ g->bit[(i+51)%80] ^ g->bit[(i+62)%80];
  g->bit[i] = b;
  g->at = (i+1)%80;
  return b;
}

/* Public round constants only. Never used to sample prover coins. */
void poseidon_init(Poseidon *p) {
  Grain g = {0};
  unsigned i, j;
  seed(&g,2,1);
  seed(&g,4,0);
  seed(&g,12,64);
  seed(&g,12,PWIDTH);
  seed(&g,10,8);
  seed(&g,10,22);
  seed(&g,30,0x3fffffff);
  g.at = 0;
  for (i = 0; i < 160; i++) tick(&g);
  for (i = 0; i < BOXES;) {
    F word = 0;
    for (j = 0; j < 64; j++) {
      while (!tick(&g)) tick(&g);
      word = (word << 1) | tick(&g);
    }
    if (word < PRIME) p->constants[i++] = word;
  }
}

static void external(F *s) {
  unsigned i;
  for (i = 0; i < PWIDTH; i += 4) {
    F *p = s+i;
    F a = fadd(p[0],p[1]), b = fadd(p[2],p[3]), all = fadd(a,b);
    F y = fadd(fadd(all,p[1]),fadd(p[2],p[2]));
    F w = fadd(fadd(all,p[3]),fadd(p[0],p[0]));
    p[0] = fadd(fadd(all,a),p[1]);
    p[2] = fadd(fadd(all,b),p[3]);
    p[1] = y;
    p[3] = w;
  }
  for (i = 0; i < 4; i++) {
    F sum = fadd(fadd(s[i],s[i+4]),s[i+8]);
    s[i] = fadd(s[i],sum);
    s[i+4] = fadd(s[i+4],sum);
    s[i+8] = fadd(s[i+8],sum);
  }
}

static void internal(F *s) {
  static const F diag[PWIDTH] = {
    PRIME-2, 1, 2, (PRIME+1)/2, 3, 4, (PRIME-1)/2, PRIME-3, PRIME-4,
    UINT64_C(0xbfffffff40000001), UINT64_C(0x3fffffffc0000000),
    UINT64_C(0xdfffffff20000001)
  };
  unsigned i;
  F sum = 0;
  for (i = 0; i < PWIDTH; i++) sum = fadd(sum,s[i]);
  for (i = 0; i < PWIDTH; i++) s[i] = fadd(sum,fmul(s[i],diag[i]));
}

static F seventh(F x) {
  F x2 = fmul(x,x), x3 = fmul(x2,x);
  return fmul(fmul(x3,x3),x);
}

static void run_rounds(const Poseidon *p, F *s, F *inputs, const F *powers) {
  unsigned r, i, k = 0;
  external(s);
  for (r = 0; r < 30; r++) {
    unsigned width = r < 4 || r >= 26 ? PWIDTH : 1;
    for (i = 0; i < width; i++, k++) {
      F x = fadd(s[i],p->constants[k]);
      if (inputs) inputs[k] = x;
      s[i] = powers ? powers[k] : seventh(x);
    }
    if (width == 1) internal(s);
    else external(s);
  }
}

void poseidon_permute(const Poseidon *p, F *state, F *boxes) {
  run_rounds(p,state,boxes,NULL);
}

void poseidon_affine(const Poseidon *p, const F *initial, const F *powers,
                     F *inputs, F *out) {
  memcpy(out,initial,PWIDTH*sizeof(F));
  run_rounds(p,out,inputs,powers);
}
