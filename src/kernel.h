#ifndef TILLER_KERNEL_H
#define TILLER_KERNEL_H

#include "front.h"
#include "gguf.h"
#include <setjmp.h>

/* Semantic contents are immutable. A memo is scratch. A variable's identity
 * is its address, never its spelling. A closure binds one fresh variable
 * in an open semantic body. */
typedef struct Value Value;
typedef struct Assignment Assignment;
typedef struct System System;
typedef struct Binding Binding;
typedef struct Kernel Kernel;
typedef struct Monoid Monoid;
typedef struct Quotient Quotient;
typedef struct Operation Operation;
typedef struct Equivalence Equivalence;

typedef enum { TO_ONE, TO_ZERO } Direction;
typedef enum { FORWARD, INVERSE, SECTION, RETRACT, COHERENCE, EQ_FIELDS } EquivField;

typedef enum {
  SORT, UNIVERSE, INTERVAL, ZERO, ONE,
  VARIABLE, FUNCTION, PRODUCT, PATH_TYPE, NEUTRAL_APP,
  MEET, JOIN, COERCION, COMPOSITION,
  MONOID, FINITE, POINT, SUSPENDED, SCALAR, STORED,
  TW_INTERVAL, LEFT_LEG, RIGHT_LEG, APEX, SWAPPED, TWISTED_TYPE, TWISTED,
  EQUIV_TYPE, EQUIVALENCE, PROJECTION, INDUCED, EQUIV_KAN,
  CHART, GLUE_TYPE, GLUED, UNGLUED
} Kind;

struct Value {
  Kind kind;
  unsigned stamp; /* newest variable that can occur in this value */
  union {
    unsigned level;
    Monoid *monoid; /* compile-time declaration only */
    Quotient *finite;
    struct { Quotient *of; unsigned index, wire; } point;
    struct { Quotient *of; Fx value; unsigned wire; } scalar;
    const Weight *weight;
    struct {
      Operation *op;
      Value **args;
      struct Specialization *memo;
      Value *compared;
    } suspended;
    struct { Value *domain, *var, *body; } bind;
    struct { Value *family, *start, *end; } path;
    struct {
      Value *fn, *arg, *path, *arg_type;
      unsigned delayed : 1, span : 1, index : 1;
    } app;
    struct { Value *left, *right; } op;
    struct { Value *type, *base; System *walls; Direction dir; } kan;
    struct { Value *left, *right, *middle; } twist;
    struct { Value *original, *path; } swap;
    Value *coordinate;
    struct { Value *source, *target, *universe; } equivalence;
    Equivalence *equiv;
    struct { Value *value; EquivField field; } projection;
    struct { Value *line, *universe; Direction dir; } induced;
    struct { Value *type, *value, *tube; } chart;
  } as;
};

struct Equivalence {
  Value *type;
  Value *field[EQ_FIELDS];
};

/* A face is a simultaneous assignment to dimension generators. NULL is
 * the whole cube. A system is a union of such faces, possibly empty. */
struct Assignment {
  Value *key, *value;
  Assignment *next;
  uint64_t serial; /* unique closure environment, zero for face or case splits */
};

struct System {
  Assignment *face;
  Value *tube; /* NULL when representing just a cofibration */
  System *next;
};

typedef struct { Value *type, *value; } Term;

struct Binding {
  Span name;
  Term term;
  Binding *next;
};

/* A store batch interns identical resolved signatures for the lifetime
 * of this kernel. A link step needs an earlier parametric verdict. */
typedef struct {
  Value **signature;
  int cached, reused, relink, simple, law;
} CheckStep;

struct Kernel {
  CheckStep *steps, *record;
  int reuse_table;
  Program *program;
  const Model *model;
  struct Circuit *circuit;
  Definition *def;
  Binding **globals;
  size_t slots;
  struct Block *blocks;
  unsigned fuel, depth, stamp, blocks_used;
  uint64_t substitutions;
  jmp_buf stop;
};

extern Value interval, zero, one, sort;

void refuse(Kernel *k, Position at, const char *code, const char *message, const char *hint);
void spend(Kernel *k);
void enter(Kernel *k);
void leave(Kernel *k);
void *allocate(Kernel *k);
void *storage(Kernel *k, size_t bytes);
/* Start with a zeroed kernel. The caller owns the checked environment
 * until free_kernel, including on refusal. */
void check_definitions(Kernel *k, Program *p);
void free_kernel(Kernel *k);

Value *node(Kernel *k, Kind kind);
Value *fresh(Kernel *k);
Value *universe(Kernel *k, unsigned level);
Value *bind_value(Kernel *k, Kind kind, Value *domain, Value *var, Value *body);
Value *arrow(Kernel *k, Value *a, Value *b);
Value *constant(Kernel *k, Value *body);
Value *path_type(Kernel *k, Value *family, Value *start, Value *end);
Value *lattice(Kernel *k, Kind kind, Value *left, Value *right);
Value *apply(Kernel *k, Value *fn, Value *arg, Value *path);
Value *instantiate(Kernel *k, Value *binder, Value *arg);
Value *substitute(Kernel *k, Value *v, Assignment *env);
int convert_at(Kernel *k, Value *type, Value *a, Value *b);
int convert(Kernel *k, Value *a, Value *b);

Assignment *equation(Kernel *k, Value *key, Value *value, Assignment *next);
System *wall(Kernel *k, Assignment *face, Value *tube, System *next);
System *split(Kernel *k, Value *dim, Value *end);
System *intersect(Kernel *k, System *a, System *b);
int same_system(Kernel *k, System *a, System *b);
int compatible(Kernel *k, System *walls, Assignment *face, Value *tube);
System *restrict_system(Kernel *k, System *walls, Assignment *env);

Value *transport(Kernel *k, Value *family, Value *base);
Value *compose(Kernel *k, Value *type, System *walls, Value *base);

#endif
