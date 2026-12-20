#ifndef TILLER_CIRCUIT_H
#define TILLER_CIRCUIT_H

#include "finite.h"

/* Row numbers are one-based. Zero on an input means a read from the
 * public literal, specialized table or GGUF column of this instruction.
 * A zero on a value means it has not needed a wire yet. */
#define CIRCUIT_LIMIT 262144u
typedef struct { unsigned id; int value; } Signal;

typedef enum {
  G_COPY, G_RANK, G_WEIGHT, G_KNOT, G_SLOPE, G_GUARD, G_ARITHMETIC
} GateKind;

/* Check m*x*y + a*x + b*y + c*z + d in [0, span] or, when wide,
 * [0, 2^32-1]. Also z = u*x + v*y + w + step*t with 0 <= t <= max.
 * These coefficients are public. x, y, z and the byte limbs are witness. */
typedef struct {
  int64_t m, a, b, c, d, span, wide, u, v, w, step, max;
} Rule;

typedef struct {
  GateKind kind;
  Signal x, y;
  int z;
  Rule rule;
  unsigned uses;
  int pinned, output;
} Gate;

typedef struct Circuit {
  size_t rows, capacity;
  int record, oom;
  Gate *gates;
} Circuit;

void circuit_binding(Kernel *k, Value *v);
void circuit_choice(Kernel *k, Value *v);
void circuit_weight(Kernel *k, Value *v, const Weight *w, unsigned lane);
void circuit_numeric(Kernel *k, Operation *op, Value **args, Value *result);
void circuit_lookup(Kernel *k, Operation *op, Value *arg, Value *sample);
void circuit_gradient(Kernel *k, Operation *op, Value **args, Value *slope, Value *result);
Signal circuit_signal(const Value *v);
int circuit_pin(Circuit *c, Signal s);

#endif
