/* Interpolation, trace blinding and composition. All FFTs use the same
 * primitive generator, so taking every other point gives a nested coset. */
#include "air.h"
#include <stdlib.h>
#include <string.h>

static void scatter(Matrix *m, unsigned col, const F *v) {
  unsigned i;
  for (i = 0; i < m->rows; i++) row(m,i)[col] = v[i];
}

/* Both public and masked polynomials agree with the original rows on H.
 * With coins, add (X^n-1) times an independent degree < n polynomial. */
int extend_coset(const Matrix *h, Matrix *d, Coins *mask) {
  unsigned j, i, n = h->rows;
  F *v = malloc(d->rows*sizeof(F));
  if (!v) return 0;
  for (j = 0; j < h->width; j++) {
    memset(v,0,d->rows*sizeof(F));
    for (i = 0; i < n; i++) v[i] = h->data[(size_t)i*h->width+j];
    fft(v,n,1,1);
    if (mask) {
      for (i = 0; i < n; i++) {
        v[n+i] = random_field(mask);
        v[i] = fsub(v[i],v[n+i]);
      }
    }
    fft(v,d->rows,OFFSET,0);
    scatter(d,j,v);
  }
  free(v);
  return 1;
}

/* Lagrange basis on a coset of size n. A non-base challenge is never
 * one of these points. The samples can be a larger nested evaluation. */
int interpolate_at(const Matrix *samples, unsigned n, F coset, E z,
                   int extended, E *out) {
  unsigned step = samples->rows/n, width = samples->width/(extended ? 3 : 1);
  unsigned i, j;
  F x = coset, g = root_of(n), shift = fpow(coset,n);
  E factor = scale(esub(epow(z,n),base(shift)),finv(fmul(n,shift)));
  E *inv = malloc(2*(size_t)n*sizeof(E));
  if (!inv) return 0;
  for (i = 0; i < n; i++, x = fmul(x,g)) inv[i] = esub(z,base(x));
  if (!invert_batch(inv,inv+n,n)) {
    free(inv);
    return 0;
  }
  memset(out,0,width*sizeof(E));
  x = coset;
  for (i = 0; i < n; i++, x = fmul(x,g)) {
    const F *r = samples->data + (size_t)i*step*samples->width;
    E l = scale(emul(factor,inv[i]),x);
    for (j = 0; j < width; j++)
      out[j] = eadd(out[j],extended ? emul(l,load_ext(r+3*j)) : scale(l,r[j]));
  }
  free(inv);
  return 1;
}

/* A degree < 6n numerator divided by X^n-1 has degree < 5n. Evaluate
 * on 8n points, interpolate and reject any nonzero high coefficient. */
static void composition(const Air *air, Matrix *program, Matrix *main, Matrix *aux, F *q) {
  unsigned size = program->rows, n = size/8, stride = main->rows/size;
  unsigned i, j;
  F inverses[8], x = fpow(OFFSET,n), step = root_of(8);
  for (i = 0; i < 8; i++, x = fmul(x,step)) inverses[i] = finv(fsub(x,1));
  for (i = 0; i < size; i++) {
    unsigned idx = stride*i;
    E p[FIXED], w[MAIN], a[AUX], next, value;
    unfold_row(p,row(program,i),FIXED,0);
    unfold_row(w,row(main,idx),MAIN,0);
    unfold_row(a,row(aux,idx),AUX,1);
    next = load_ext(row(aux,(idx+EXPANSION)%main->rows)+3*SUM);
    value = scale(air_constraints(air,p,w,a,next),inverses[i%8]);
    for (j = 0; j < 3; j++) q[(size_t)j*size+i] = value.c[j];
  }
}

/* Split each cubic coordinate into blocks. A random overlap cancels
 * between neighbors in the recombined polynomial. The sixth column
 * independently blinds the entire FRI input after DEEP batching. */
static int chunks(unsigned n, F *q, Coins *coins, Matrix *pieces, F *v) {
  unsigned i, j, part, size = pieces->rows;
  for (j = 0; j < 3; j++, q += 8*n) {
    fft(q,8*n,OFFSET,1);
    for (i = PARTS*n; i < 8*n; i++) if (q[i]) return 0;
    for (part = 0; part < PARTS; part++) {
      memset(v,0,size*sizeof(F));
      for (i = 0; i < n; i++) {
        v[i] = q[part*n+i];
        if (part+1 < PARTS) {
          unsigned next = (part+1)*n+i;
          v[n+i] = random_field(coins);
          q[next] = fsub(q[next],v[n+i]);
        }
      }
      fft(v,size,OFFSET,0);
      scatter(pieces,3*part+j,v);
    }
    memset(v,0,size*sizeof(F));
    for (i = 0; i < 2*n; i++) v[i] = random_field(coins);
    fft(v,size,OFFSET,0);
    scatter(pieces,3*MASK+j,v);
  }
  return 1;
}

ProofStatus quotient_columns(const Air *air, const Matrix *program, Matrix *main,
                             Matrix *aux, Coins *coins, Matrix *pieces) {
  Matrix fixed = {0};
  unsigned n = program->rows;
  F *v = malloc((size_t)main->rows*sizeof(F));
  F *q = malloc(3*8*(size_t)n*sizeof(F));
  ProofStatus status = PROOF_MEMORY;
  if (v && q && matrix(&fixed,8*n,FIXED) && extend_coset(program,&fixed,NULL)) {
    composition(air,&fixed,main,aux,q);
    free(fixed.data);
    fixed.data = NULL;
    if (matrix(pieces,main->rows,3*PIECES))
      status = chunks(n,q,coins,pieces,v) ? PROOF_OK : PROOF_RELATION;
  }
  free(v);
  free(q);
  free(fixed.data);
  return status;
}

int air_identity(const Air *air, const Matrix *fixed, E z, const Evaluations *claims) {
  E p[FIXED], zn = epow(z,fixed->rows), q = base(0), value;
  const E *w = claims->at, *a = w+MAIN, *parts = a+AUX;
  unsigned j;
  if (!interpolate_at(fixed,fixed->rows,1,z,0,p)) return -1;
  value = air_constraints(air,p,w,a,claims->next);
  for (j = PARTS; j; j--) q = eadd(parts[j-1],emul(q,zn));
  return eeq(value,emul(q,esub(zn,base(1))));
}
