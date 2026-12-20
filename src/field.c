#include "field.h"

#define EPS UINT64_C(0xffffffff)

F residue(int64_t a) {
  return a < 0 ? PRIME + (F)a : (F)a;
}

F fadd(F a, F b) {
  F sum = a+b;
  if (sum < a) return sum+EPS;
  return sum >= PRIME ? sum-PRIME : sum;
}

F fsub(F a, F b) {
  F diff = a-b;
  return a < b ? diff-EPS : diff;
}

/* Portable 32-bit limbs. A product has words lo, hi (little endian).
 * Since 2^64 = 2^32-1 and 2^96 = -1 in F, the two high limbs
 * reduce without a host integer wider than uint64_t. */
F fmul(F a, F b) {
  F a0 = a & EPS, a1 = a >> 32, b0 = b & EPS, b1 = b >> 32;
  F p = a0*b0, q = a0*b1, r = a1*b0;
  F carry = (p >> 32) + (q & EPS) + (r & EPS);
  F lo = (p & EPS) | (carry << 32);
  F hi = a1*b1 + (q >> 32) + (r >> 32) + (carry >> 32);
  if (lo >= PRIME) lo -= PRIME;
  return fadd(fsub(lo, hi >> 32), (hi & EPS)*EPS);
}

F fpow(F a, F exponent) {
  F b = 1;
  for (; exponent; exponent >>= 1) {
    if (exponent & 1) b = fmul(b,a);
    a = fmul(a,a);
  }
  return b;
}

F finv(F a) { return fpow(a, PRIME-2); }
F root_of(unsigned order) { return fpow(7, (PRIME-1)/order); }

E base(F a) { return (E){{a,0,0}}; }

E eadd(E a, E b) {
  unsigned i;
  for (i = 0; i < 3; i++) a.c[i] = fadd(a.c[i],b.c[i]);
  return a;
}

E esub(E a, E b) {
  unsigned i;
  for (i = 0; i < 3; i++) a.c[i] = fsub(a.c[i],b.c[i]);
  return a;
}

E scale(E a, F b) {
  unsigned i;
  for (i = 0; i < 3; i++) a.c[i] = fmul(a.c[i],b);
  return a;
}

int eeq(E a, E b) {
  return a.c[0] == b.c[0] && a.c[1] == b.c[1] && a.c[2] == b.c[2];
}

static F cross(F a, F b, F c, F d, F ac, F bd) {
  return fsub(fmul(fadd(a,b),fadd(c,d)),fadd(ac,bd));
}

E emul(E a, E b) {
  F *x = a.c, *y = b.c;
  F p = fmul(x[0],y[0]), q = fmul(x[1],y[1]), r = fmul(x[2],y[2]);
  E out;
  out.c[0] = fadd(p,fmul(7,cross(x[1],x[2],y[1],y[2],q,r)));
  out.c[1] = fadd(cross(x[0],x[1],y[0],y[1],p,q),fmul(7,r));
  out.c[2] = fadd(cross(x[0],x[2],y[0],y[2],p,r),q);
  return out;
}

E epow(E a, unsigned exponent) {
  E b = base(1);
  for (; exponent; exponent >>= 1) {
    if (exponent & 1) b = emul(b,a);
    a = emul(a,a);
  }
  return b;
}

E einv(E a) {
  F x = a.c[0], y = a.c[1], z = a.c[2];
  F p = fsub(fmul(x,x),fmul(7,fmul(y,z)));
  F q = fsub(fmul(7,fmul(z,z)),fmul(x,y));
  F r = fsub(fmul(y,y),fmul(x,z));
  F norm = fadd(fmul(x,p),fmul(7,fadd(fmul(y,r),fmul(z,q))));
  return scale((E){{p,q,r}},finv(norm));
}

int invert_batch(E *values, E *products, unsigned n) {
  E all = base(1);
  unsigned i;
  for (i = 0; i < n; i++) {
    products[i] = all;
    all = emul(all,values[i]);
  }
  if (eeq(all,base(0))) return 0;
  all = einv(all);
  while (i) {
    E original = values[--i];
    values[i] = emul(products[i],all);
    all = emul(all,original);
  }
  return 1;
}

static void twist(F *v, unsigned n, F initial, F ratio) {
  unsigned i;
  for (i = 0; i < n; i++) {
    v[i] = fmul(v[i],initial);
    initial = fmul(initial,ratio);
  }
}

void fft(F *v, unsigned n, F offset, int inverse) {
  unsigned i, j, half;
  F root = root_of(n);
  if (inverse) root = finv(root);
  else if (offset != 1) twist(v,n,1,offset);
  for (i = 1, j = 0; i < n; i++) {
    unsigned bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      F t = v[i];
      v[i] = v[j];
      v[j] = t;
    }
  }
  for (half = 1; half < n; half <<= 1) {
    unsigned width = half << 1;
    F step = fpow(root,(n/2)/half);
    for (i = 0; i < n; i += width) {
      F factor = 1;
      for (j = i; j < i+half; j++) {
        F a = v[j], b = fmul(v[j+half],factor);
        v[j] = fadd(a,b);
        v[j+half] = fsub(a,b);
        factor = fmul(factor,step);
      }
      if (width == n) break;
    }
  }
  if (inverse) twist(v,n,finv(n),finv(offset));
}
