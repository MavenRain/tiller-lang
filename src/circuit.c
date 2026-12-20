/* Lower concrete reductions as they happen, including specialization in
 * the checker. This side trace never changes a semantic value, memo key,
 * arena allocation or fuel charge. Only prove and verify retain the rows. */
#include "circuit.h"
#include <stdlib.h>

static Signal literal(int n) {
  return (Signal){0, n};
}

Signal circuit_signal(const Value *v) {
  if (v->kind == SCALAR)
    return (Signal){v->as.scalar.wire, fx_raw(v->as.scalar.value)};
  return (Signal){v->as.point.wire, (int)v->as.point.index};
}

static void remember(Value *v, unsigned id) {
  if (v->kind == SCALAR) v->as.scalar.wire = id;
  else v->as.point.wire = id;
}

static unsigned emit(Circuit *c, GateKind tag, Signal x, Signal y, int z, Rule rule) {
  size_t n = c->rows++;
  if (c->record && !c->oom && n < CIRCUIT_LIMIT) {
    if (n == c->capacity) {
      size_t next = n ? n * 2 : 256;
      Gate *p = realloc(c->gates, next * sizeof(*p));
      if (p) {
        c->gates = p;
        c->capacity = next;
      } else c->oom = 1;
    }
    if (!c->oom) {
      c->gates[n] = (Gate){tag, x, y, z, rule, 0, 0, 0};
      if (x.id) c->gates[x.id-1].uses++;
      if (y.id) c->gates[y.id-1].uses++;
    }
  }
  /* Count mode and over-limit programs still track the presence of wires. */
  return n < CIRCUIT_LIMIT ? (unsigned)n + 1 : CIRCUIT_LIMIT + 1;
}

int circuit_pin(Circuit *c, Signal s) {
  Gate *g;
  if (!s.id || s.id > c->rows || c->oom || !c->record || c->rows > CIRCUIT_LIMIT)
    return 0;
  g = c->gates + s.id - 1;
  if (g->pinned && g->output != s.value) return 0;
  g->pinned = 1;
  g->output = s.value;
  return 1;
}

static unsigned copy(Circuit *c, GateKind tag, Signal x, int z) {
  return emit(c, tag, x, literal(0), z, (Rule){.u = 1});
}

static void expose(Kernel *k, Value *v) {
  Signal s = circuit_signal(v);
  if (!s.id)
    remember(v, copy(k->circuit, v->kind == POINT ? G_RANK : G_COPY, s, s.value));
}

void circuit_binding(Kernel *k, Value *v) {
  unsigned i;
  if (v->kind == SCALAR || v->kind == POINT) expose(k, v);
  else if (v->kind == SUSPENDED) {
    Operation *op = v->as.suspended.op;
    if (op->kind != NUMERIC || op->form != TENSOR_LITERAL) return;
    for (i = 0; i < op->n; i++)
      if (v->as.suspended.args[i]->kind == SCALAR) expose(k, v->as.suspended.args[i]);
  }
}

/* Specialization, finite tables and rank encoding are public compiler
 * work. Whenever they consume a computed selector, constrain that branch. */
void circuit_choice(Kernel *k, Value *v) {
  if (k->circuit && (v->kind == POINT || v->kind == SCALAR)) {
    Signal s = circuit_signal(v);
    if (s.id) emit(k->circuit, G_GUARD, s, literal(0), s.value,
                   (Rule){.a = 1, .d = -s.value, .u = 1});
  }
}

void circuit_weight(Kernel *k, Value *v, const Weight *w, unsigned lane) {
  FxFormat fmt = v->as.scalar.of->numeric->fx;
  int expected = fx_raw(gguf_value(w, lane, fmt));
  remember(v, copy(k->circuit, G_WEIGHT, literal(expected), fx_raw(v->as.scalar.value)));
}

/* Both strict orders have a 16-bit nonnegative difference after subtracting
 * one. A tie has zero width. This partition also decides max's pullback. */
static Rule comparison(NumericForm form, int x, int y) {
  Rule r = {0};
  r.a = x < y ? -1 : 1;
  r.b = -r.a;
  if (x != y) {
    r.d = -1;
    r.span = 65534;
  }
  if (form == FX_MAX) {
    r.u = x >= y;
    r.v = x < y;
  } else r.w = form == FX_LT ? x < y : x == y;
  return r;
}

/* Write N = m*x*y + a*x + b*y with a positive denominator D. A rounded
 * integer z satisfies |2(N-Dz)| < D, or equality with even z. The extreme
 * positive midpoint clips up, the negative midpoint rounds to -half.
 * For clipping, a nonnegative 32-bit distance proves the threshold. */
static Rule arithmetic(NumericForm op, FxFormat fmt, int divisor, int x, int y) {
  int64_t half = 1 << (fmt.bits - 1), den = 1, n, rem;
  Rule r = {0};
  if (op == FX_LT || op == FX_EQ || op == FX_MAX) return comparison(op, x, y);
  switch (op) {
    case FX_ADD: r.a = 1; r.b = 1; break;
    case FX_SUB: r.a = 1; r.b = -1; break;
    case FX_NEG: r.a = -1; break;
    case FX_DIV:
      r.a = divisor < 0 ? -1 : 1;
      den = divisor < 0 ? -divisor : divisor;
      break;
    case FX_MUL: r.m = 1; den = 1 << fmt.scale; break;
    default: break;
  }
  n = r.m*x*y + r.a*x + r.b*y;
  if (2*n >= (2*half-1)*den || 2*n < -(2*half+1)*den) {
    int sign = n < 0 ? -1 : 1;
    r.m *= 2*sign;
    r.a *= 2*sign;
    r.b *= 2*sign;
    r.w = sign > 0 ? half-1 : -half;
    r.d = sign > 0 ? -(2*half-1)*den : -(2*half+1)*den-1;
    r.wide = 1;
    return r;
  }
  r.c = -den;
  r.w = -half;
  rem = (n < 0 ? -n : n) % den;
  if (2*rem == den) {
    r.d = den/2;
    r.span = den;
    r.step = 2;
    r.max = half - 1;
  } else {
    r.d = (den-1)/2;
    r.span = 2*r.d;
    r.step = 1;
    r.max = 2*half - 1;
  }
  return r;
}

void circuit_numeric(Kernel *k, Operation *op, Value **args, Value *result) {
  Circuit *c = k->circuit;
  Signal x, y;
  unsigned i;
  if (!c || !result) return;
  if (op->form == TENSOR_AT) {
    for (i = 1; i < op->n; i++) circuit_choice(k, args[i]);
    return;
  }
  if (op->form < FX_ADD || op->form > FX_EQ) return;
  if (args[0]->kind != SCALAR || (op->n == 2 && args[1]->kind != SCALAR)) {
    /* Known zero in an otherwise open sum or product. */
    for (i = 0; i < op->n; i++) circuit_choice(k, args[i]);
    return;
  }
  x = circuit_signal(args[0]);
  y = op->n == 2 ? circuit_signal(args[1]) : literal(0);
  remember(result, emit(c, G_ARITHMETIC, x, y, circuit_signal(result).value,
                        arithmetic(op->form, op->q->numeric->fx, op->literal, x.value, y.value)));
}

/* At a fixed selected knot the verifier knows an entire permitted input
 * interval. A clamped value extends to the edge of the layout. A derivative
 * instead vanishes strictly outside the two endpoint knots. */
static Signal knot(Circuit *c, Operation *op, Value *arg, Value *sample, int derivative) {
  Signal x = circuit_signal(arg);
  Signal y = sample && sample->kind == SCALAR ? circuit_signal(sample) : literal(0);
  Label *table = op->q->labels;
  int half = 1 << (table->answer->numeric->fx.bits - 1);
  int a = op->literal, step = (int)op->step, last = a + ((int)table->width-1)*step;
  int lo = -half, hi = half-1;
  unsigned id;
  if (derivative && x.value < a) hi = a-1;
  else if (derivative && x.value > last) lo = last+1;
  else {
    int base = x.value <= a ? a : a + ((x.value-a)/step)*step;
    if (base > last) base = last;
    if (derivative || base != a) lo = base;
    if (base < last && base+step-1 < hi) hi = base+step-1;
    if (derivative && base == last) hi = last;
  }
  id = emit(c, derivative ? G_SLOPE : G_KNOT, x, y, y.value,
            (Rule){.a = 1, .d = -lo, .span = hi-lo, .v = 1});
  return (Signal){id, y.value};
}

void circuit_lookup(Kernel *k, Operation *op, Value *arg, Value *sample) {
  Signal read = knot(k->circuit, op, arg, sample, 0);
  /* A handler still waiting for a binder is specialized by the kernel.
   * Only its choice of knot has happened so far. */
  if (sample->kind == SCALAR) remember(sample, read.id);
}

static int primal(NumericForm op, FxFormat f, int d, Fx x, Fx y) {
  switch (op) {
    case FX_ADD: return fx_raw(fx_add(f, x, y));
    case FX_SUB: return fx_raw(fx_sub(f, x, y));
    case FX_NEG: return fx_raw(fx_neg(f, x));
    case FX_DIV: return fx_raw(fx_div(f, x, d));
    case FX_MUL: return fx_raw(fx_mul(f, x, y));
    case FX_MAX: return fx_raw(fx_max(x, y));
    default: return 0;
  }
}

void circuit_gradient(Kernel *k, Operation *op, Value **args, Value *slope, Value *result) {
  Circuit *c = k->circuit;
  Value *bar = args[op->n-1];
  FxFormat f = bar->as.scalar.of->numeric->fx;
  Signal s = circuit_signal(bar), factor = literal(0);
  NumericForm form = (NumericForm)op->label;
  int z = fx_raw(result->as.scalar.value), d = op->literal;
  if (!s.value) {
    circuit_choice(k, bar);
    return;
  }
  if (form == FX_LOOKUP_D) {
    factor = knot(c, op, args[2], slope, 1);
    form = FX_MUL;
  } else {
    Signal x = circuit_signal(args[0]);
    Signal y = op->n == 3 ? circuit_signal(args[1]) : literal(0);
    Rule r = arithmetic(form, f, d, x.value, y.value);
    int discard = r.wide || (form == FX_MAX && (unsigned)(x.value < y.value) != op->left);
    emit(c, G_ARITHMETIC, x, y, primal(form, f, d, fx_from(x.value), fx_from(y.value)), r);
    if (discard || form == FX_ADD || form == FX_MAX || (form == FX_SUB && !op->left)) {
      remember(result, copy(c, G_COPY, discard ? literal(0) : s, z));
      return;
    }
    if (form == FX_SUB) form = FX_NEG;
    if (form == FX_MUL) factor = op->left ? x : y;
  }
  remember(result, emit(c, G_ARITHMETIC, s, factor, z,
                        arithmetic(form, f, d, s.value, factor.value)));
}
