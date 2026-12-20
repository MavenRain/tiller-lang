#ifndef TILLER_FINITE_H
#define TILLER_FINITE_H

#include "kernel.h"

#define MONOID_LIMIT 32u
#define CLASS_LIMIT 256u
#define FIELD_LIMIT 32u
#define ARITY_LIMIT 4u
#define TEST_LIMIT 32u
#define DEPTH_MAX 8u
#define ABSENT MONOID_LIMIT

typedef enum { NAMED, TAGS, CYCLIC, SAT, LAST, DEPTH } Observer;

struct Monoid {
  unsigned size;
  unsigned char product[MONOID_LIMIT][MONOID_LIMIT];
};

typedef struct {
  Span name;
  Quotient *input; /* generator parameter or query index, NULL for none */
  Quotient *answer; /* dual only */
  unsigned width, arity;
  unsigned char *image; /* one letter per input */
  unsigned alias; /* canonical test label after the equations */
} Label;

/* Large finite presentations use component observations instead of a
 * transcript rank. Only an Axis has a small iterable carrier here. */
typedef struct {
  NumericForm form;
  FxFormat fx;
  Shape shape;
  Quotient *element; /* Fx tensor, otherwise NULL for encoded tensors */
  Encoding encoding;
} Numeric;

struct Quotient {
  Numeric *numeric;
  Value *type;
  unsigned size, count; /* size zero denotes a non-enumerated presentation */
  Label *labels;
  Monoid *monoid; /* NULL for a finite test tree */
  unsigned char states[MONOID_LIMIT], rank[MONOID_LIMIT];
  unsigned depth, card[DEPTH_MAX + 1];
};

/* Closed metadata for a fully applied computation. All operands, including
 * handler closures, live in the argument vector for substitution. */
struct Operation {
  ExprKind kind;
  Quotient *q, *other;
  unsigned n, label, left, right;
  unsigned length, tests[DEPTH_MAX];
  unsigned char *map;
  Value **results; /* typed results of a verified fold */
  NumericForm form;
  int literal;
  unsigned step;
  Quotient **domains; /* at most one tensor and its four indices */
  Operation *projection;
};

int same(Kernel *k, Span a, Span b);
Term resolve(Kernel *k, Binding *env, Span name);
Term evaluate(Kernel *k, Binding *env, Expr *e, Value *want);

void bound_error(Kernel *k, Position at);
void observation_error(Kernel *k, Position at);
unsigned numeral(Kernel *k, Span number, unsigned max);
Observer observer_name(Kernel *k, Span name);
Monoid *table_monoid(Kernel *k, Definition *d);
Monoid *recipe(Kernel *k, Observer kind, unsigned n, unsigned alphabet, Position at);
unsigned action(const Monoid *m, unsigned left, unsigned x, unsigned right);
int equivalent(Kernel *k, const Monoid *m, unsigned x, unsigned y);

Term quotient(Kernel *k, Binding *env, Expr *e);
Quotient *finite_type(Kernel *k, Binding *env, Expr *e);
int same_quotient(Kernel *k, Quotient *a, Quotient *b);
unsigned find_label(Kernel *k, Quotient *q, Span name);
unsigned generate(Quotient *q, Label *label, unsigned input, const unsigned *children);
void traverse(Kernel *k, Quotient *q, Operation *fold, Value **cases, Position at);

Term data_term(Kernel *k, Binding *env, Expr *e);
Value *compute_data(Kernel *k, Operation *op, Value **args);
void enumeration_error(Kernel *k, Position at);
Term numeric_term(Kernel *k, Binding *env, Expr *e, Value *want);
Term gradient(Kernel *k, Binding *env, Expr *e);
Value *pullback(Kernel *k, Operation *op, Value **args);
Value *fx_scalar(Kernel *k, Quotient *q, Fx value);
Operation *tensor_projection(Kernel *k, Quotient *q);
Value *sample_table(Kernel *k, Operation *op, Value *table, unsigned index);
Value *compute_numeric(Kernel *k, Operation *op, Value **args);
int same_numeric(Kernel *k, Quotient *a, Quotient *b);
Value *point(Kernel *k, Quotient *q, unsigned i);
Value *specialize_data(Kernel *k, Value *v, Assignment *env);
int same_data(Kernel *k, Value *a, Value *b);
int finite_cases(Kernel *k, Value *a, Value *b);

#endif
