/* Check the integer relation emitted by the compiler, independently of
 * field interpolation, the witness splitter and the Fx implementation.
 * The real-valued operations here are only the test oracle. */
#include "../src/circuit.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static Circuit tape;
static unsigned long cases;

static void need(int ok, const char *what) {
  if (!ok) {
    fprintf(stderr,"constraint reference: %s after %lu cases\n",what,cases);
    exit(1);
  }
}

static int permits(const Rule *r, int x, int y, int z) {
  int64_t d = r->m*x*y + r->a*x + r->b*y + r->c*z + r->d;
  int64_t t = z-r->u*x-r->v*y-r->w;
  if (r->wide != 0 && r->wide != 1) return 0;
  if (!r->wide && (r->span < 0 || r->span > 65535)) return 0;
  if (r->max < 0 || r->max > 65535) return 0;
  if (d < 0 || d > (r->wide ? (int64_t)UINT32_MAX : r->span)) return 0;
  if (!r->step) return t == 0;
  return t >= 0 && t%r->step == 0 && t/r->step <= r->max;
}

static int out_of_branch(const Rule *r, int x, int y) {
  int64_t z = r->u*x + r->v*y + r->w;
  return !permits(r,x,y,(int)z);
}

static Value scalar(Quotient *q, int n) {
  Value v = {0};
  v.kind = SCALAR;
  v.as.scalar.of = q;
  v.as.scalar.value = fx_from(n);
  return v;
}

static void check(Kernel *k, Quotient *q, NumericForm op, int x, int y, int divisor) {
  int half = 1 << (q->numeric->fx.bits-1);
  Value a = scalar(q,x), b = scalar(q,y), z, *args[] = {&a,&b};
  Operation code = {0};
  double r;
  int want, i;
  const Rule *rule;
  code.form = op;
  code.q = q;
  code.literal = divisor;
  code.n = op == FX_DIV || op == FX_NEG ? 1 : 2;
  switch (op) {
    case FX_MUL: r = ldexp((double)x*y,-(int)q->numeric->fx.scale); break;
    case FX_NEG: r = -x; break;
    case FX_DIV: r = (double)x/divisor; break;
    case FX_ADD: r = x+y; break;
    case FX_SUB: r = x-y; break;
    case FX_LT: r = x < y; break;
    case FX_EQ: r = x == y; break;
    case FX_MAX: r = x > y ? x : y; break;
    default: exit(1);
  }
  r = nearbyint(r);
  want = r < -half ? -half : r >= half ? half-1 : (int)r;
  z = scalar(q,want);
  tape.rows = 0;
  circuit_numeric(k,&code,args,&z);
  need(!tape.oom && tape.rows == 1,"emit one arithmetic gate");
  rule = &tape.gates[0].rule;
  if (code.n == 1) y = 0;
  need(rule->wide == (r < -half || r >= half),"clipping branch");
  need(permits(rule,x,y,want),"correct result");
  if (half <= 8) {
    for (i = -half-1; i <= half; i++)
      need(permits(rule,x,y,i) == (i == want),"unique small result");
  } else {
    for (i = -2; i <= 2; i++)
      need(permits(rule,x,y,want+i) == (i == 0),"wrong neighbor");
  }
  if (!rule->c && !rule->step) {
    if (op == FX_LT || op == FX_EQ || op == FX_MAX) {
      if (x < y) {
        need(out_of_branch(rule,x,x) && out_of_branch(rule,y,x),"comparison excludes tie/reverse");
      } else if (x > y) {
        need(out_of_branch(rule,x,x+1) && out_of_branch(rule,y,x),"comparison excludes reversed");
        if (op == FX_EQ) need(out_of_branch(rule,x,x),"neq excludes tie");
      } else {
        need(out_of_branch(rule,x,x+1),"tie excludes greater y");
        if (op == FX_EQ) need(out_of_branch(rule,x+1,x),"eq excludes greater x");
      }
    } else if (rule->wide) {
      int den = op == FX_MUL ? (1 << q->numeric->fx.scale) :
                op == FX_DIV ? (divisor < 0 ? -divisor : divisor) : 1;
      int thresh = want == half-1 ? ((2*half-1)*den - 1)/2 : -(((2*half+1)*den)/2);
      int bx = op == FX_MUL ? 1 :
               op == FX_NEG ? -thresh :
               op == FX_DIV && divisor < 0 ? -thresh : thresh;
      int by = op == FX_MUL ? thresh : 0;
      need(out_of_branch(rule,0,0),"clip excludes zero");
      need(out_of_branch(rule,bx,by),"clip excludes threshold");
    }
  }
  cases++;
}

static void sweep(Kernel *k, Quotient *q, int half, int x, int y) {
  static const NumericForm forms[] = {FX_ADD, FX_SUB, FX_MUL, FX_MAX, FX_LT, FX_EQ};
  unsigned i;
  if (x < -half || x >= half || y < -half || y >= half) return;
  for (i = 0; i < sizeof(forms)/sizeof(forms[0]); i++) check(k,q,forms[i],x,y,0);
  check(k,q,FX_NEG,x,0,0);
  if (y) check(k,q,FX_DIV,x,0,y);
}

/* Walk the knots in order. Check the exact accepted interval of each
 * public selector, including a single knot and unreachable upper knots.
 * A unit seed makes the expected pullback equal to its selected slope. */
static unsigned long intervals;

static void interval_rule(const Gate *g, int value, int lo, int hi) {
  const Rule *r = &g->rule;
  need(g->y.value == value && g->z == value,"selected cell");
  need(permits(r,lo,value,value) && permits(r,hi,value,value),"included endpoints");
  need(!permits(r,lo-1,value,value) && !permits(r,hi+1,value,value),"excluded neighbors");
  need(!permits(r,lo,value,value+1),"lookup output");
  intervals++;
}

static void table_rules(Kernel *k, Quotient *q, int origin, int stride, unsigned count) {
  Quotient table = {0};
  Label label = {0};
  Operation op = {0};
  int half = 1 << (q->numeric->fx.bits-1);
  int knots[32], stop, x;
  unsigned i, index = 0;
  need(count && count <= 32,"test table size");
  knots[0] = origin;
  for (i = 1; i < count; i++) knots[i] = knots[i-1]+stride;
  stop = knots[count-1];
  table.labels = &label;
  label.answer = q;
  label.width = count;
  op.q = &table;
  op.literal = origin;
  op.step = (unsigned)stride;
  op.n = 4;
  op.label = FX_LOOKUP_D;
  for (x = -half; x < half; x++) {
    Value query = scalar(q,x), unit = scalar(q,2), sample, result;
    Value *args[] = {NULL,NULL,&query,&unit};
    int lo, hi, cell, outside = x < origin || x > stop;
    if (index+1 < count && x == knots[index+1]) index++;
    lo = index ? knots[index] : -half;
    hi = index+1 < count && knots[index+1] < half ? knots[index+1]-1 : half-1;
    cell = (int)index+1;
    sample = scalar(q,cell);
    tape.rows = 0;
    circuit_lookup(k,&op,&query,&sample);
    need(tape.rows == 1 && tape.gates[0].kind == G_KNOT,"forward read");
    interval_rule(tape.gates,cell,lo,hi);
    if (x < origin) hi = origin-1;
    else if (x > stop) lo = stop+1;
    else {
      if (lo < origin) lo = origin;
      if (hi > stop) hi = stop;
    }
    if (outside) cell = 0;
    result = sample = scalar(q,cell);
    tape.rows = 0;
    circuit_gradient(k,&op,args,outside ? NULL : &sample,&result);
    need(tape.rows == 2 && tape.gates[0].kind == G_SLOPE && tape.gates[1].y.id == 1,
         "slope read feeds multiplication");
    interval_rule(tape.gates,cell,lo,hi);
    need(permits(&tape.gates[1].rule,2,cell,cell),"slope under unit seed");
  }
}

int main(void) {
  Kernel k = {0};
  Quotient q = {0};
  Numeric numeric = {0};
  unsigned bits, scale, i, j, layouts = 0;
  int d;
  k.circuit = &tape;
  tape.record = 1;
  q.numeric = &numeric;
  numeric.form = FX_TYPE;
  for (bits = 2; bits <= 16; bits++) {
    int half = 1 << (bits-1);
    int xs[] = {-half,-half+1,-half/2,-5,-3,-2,-1,0,1,2,3,5,half/2,half-2,half-1};
    for (scale = 0; scale < bits; scale++) {
      numeric.fx = (FxFormat){bits,scale};
      if (bits <= 4) {
        int x, y;
        for (x = -half; x < half; x++)
          for (y = -half; y < half; y++) sweep(&k,&q,half,x,y);
      } else {
        for (i = 0; i < sizeof(xs)/sizeof(xs[0]); i++)
          for (j = 0; j < sizeof(xs)/sizeof(xs[0]); j++) sweep(&k,&q,half,xs[i],xs[j]);
      }
      layouts++;
    }
  }
  for (d = -32768; d <= 32767; d++) if (d) {
    int m = d < 0 ? -d : d;
    int xs[] = {-32768,32767,-m/2,m/2,-m/2-1,m/2+1};
    for (i = 0; i < sizeof(xs)/sizeof(xs[0]); i++) check(&k,&q,FX_DIV,xs[i],0,d);
  }
  need(layouts == 135,"every layout");
  printf("AIR arithmetic: %u layouts, 65535 divisors, %lu relations ok\n",layouts,cases);
  numeric.fx = (FxFormat){16,1};
  table_rules(&k,&q,0,1,1);
  table_rules(&k,&q,-4,4,3);
  table_rules(&k,&q,-32768,32767,32);
  table_rules(&k,&q,32767,1,2);
  printf("AIR lookup: %lu value and slope intervals ok\n",intervals);
  free(tape.gates);
  return 0;
}
