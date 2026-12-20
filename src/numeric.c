#include "circuit.h"
#include <string.h>

/* Finite presentations too large for the enumerated S3 fragment. Scalars
 * are signed representatives of a cyclic word quotient. Tensors are finite
 * graphs of nested depth-one observations in first-axis-fastest order. */
static Quotient *presentation(Kernel *k, NumericForm form) {
  Quotient *q = storage(k, sizeof(*q));
  q->numeric = storage(k, sizeof(Numeric));
  q->numeric->form = form;
  q->type = node(k, FINITE);
  q->type->as.finite = q;
  return q;
}

static Term type_term(Kernel *k, Quotient *q) {
  return (Term){universe(k, 0), q->type};
}

static int has_form(Quotient *q, NumericForm form) {
  return q->numeric && q->numeric->form == form;
}

int same_numeric(Kernel *k, Quotient *a, Quotient *b) {
  Numeric *x = a->numeric, *y = b->numeric;
  if (!x || !y || x->form != y->form) return 0;
  if (x->form == AXIS_TYPE) return a->size == b->size;
  if (x->form == FX_TYPE) return x->fx.bits == y->fx.bits && x->fx.scale == y->fx.scale;
  if (!same_shape(&x->shape, &y->shape) || !!x->element != !!y->element) return 0;
  if (!x->element) return x->encoding == y->encoding;
  return convert(k, x->element->type, y->element->type);
}

/* Parse only the requested literal, without evaluating a name or accepting
 * aliases such as 00 or -0. Limit before multiplying, even for huge tokens. */
static int integer(Kernel *k, Span span, int *out) {
  const char *s = k->program->source;
  size_t i = span.start.offset;
  int n = 0, minus = i < span.end && s[i] == '-';
  if (minus) i++;
  if (i >= span.end || (s[i] == '0' && (minus || i + 1 != span.end))) return 0;
  for (; i < span.end; i++) {
    int d = s[i] - '0';
    spend(k);
    if (d < 0 || d > 9 || n > (32767 + minus - d) / 10) return 0;
    n = 10 * n + d;
  }
  *out = minus ? -n : n;
  return 1;
}

static Term layout(Kernel *k, Expr *e) {
  Number *n = e->as.numeric.dims;
  int bits = 0, scale = 0;
  Quotient *q;
  if (!n->next || n->next->next || !integer(k, n->at, &bits) ||
      !integer(k, n->next->at, &scale) || bits < 2 || bits > 16 || scale >= bits)
    refuse(k, e->at.start, "FX_SCALE", "invalid fixed point layout",
           "use 2 to 16 bits and fewer fractional bits than total bits");
  q = presentation(k, FX_TYPE);
  q->numeric->fx = (FxFormat){(unsigned)bits, (unsigned)scale};
  return type_term(k, q);
}

static Quotient *scalar_type(Kernel *k, Binding *env, Expr *e) {
  Quotient *q = finite_type(k, env, e);
  if (!has_form(q, FX_TYPE))
    refuse(k, e->at.start, "FX_TYPE", "expected a fixed point quotient",
           "supply Fx with a bit width and a scale");
  return q;
}

Value *fx_scalar(Kernel *k, Quotient *q, Fx value) {
  Value *v = node(k, SCALAR);
  v->as.scalar.of = q;
  v->as.scalar.value = value;
  return v;
}

static int fits(Quotient *q, int x) {
  int magnitude = 1 << (q->numeric->fx.bits - 1);
  return x >= -magnitude && x < magnitude;
}

static void shape_error(Kernel *k, Expr *e) {
  refuse(k, e->at.start, "TENSOR_SHAPE", "invalid tensor shape",
         "use one to four positive axes with a product of at most 1024");
}

static Shape shape(Kernel *k, Expr *e) {
  Shape s = {0};
  Number *n;
  s.count = 1;
  for (n = e->as.numeric.dims; n; n = n->next) {
    int d = 0;
    if (s.rank == AXES || !integer(k, n->at, &d) || d < 1 ||
        (unsigned)d > TENSOR_LIMIT / s.count) shape_error(k, e);
    s.count *= (unsigned)d;
    s.dim[s.rank++] = (unsigned)d;
  }
  return s;
}

static Quotient *axis(Kernel *k, unsigned n) {
  Quotient *q = presentation(k, AXIS_TYPE);
  q->size = n;
  return q;
}

static Term coordinate(Kernel *k, Expr *e) {
  Shape s = shape(k, e);
  Quotient *q;
  int i;
  if (s.rank != 1) shape_error(k, e);
  q = axis(k, s.count);
  if (e->as.numeric.form == AXIS_TYPE) return type_term(k, q);
  if (!integer(k, e->as.numeric.literal, &i) || i < 0 || (unsigned)i >= s.count)
    refuse(k, e->as.numeric.literal.start, "COORD_RANGE", "coordinate is outside the axis",
           "use a zero-based coordinate below the axis size");
  return (Term){q->type, point(k, q, (unsigned)i)};
}

static Encoding encoding(Kernel *k, Span s) {
  const char *start = k->program->source + s.start.offset + 1;
  size_t n = s.end - s.start.offset - 2;
  if (n == 3 && !memcmp(start, "F32", n)) return ENCODED_F32;
  if (n == 3 && !memcmp(start, "F16", n)) return ENCODED_F16;
  if (n == 4 && !memcmp(start, "BF16", n)) return ENCODED_BF16;
  if (n == 4 && !memcmp(start, "Q8_0", n)) return ENCODED_Q8_0;
  refuse(k, s.start, "UNSUPPORTED_GGML_TYPE", "unsupported ggml tensor type",
         "use F32, F16, BF16 or Q8_0");
  return ENCODED_F32;
}

static Term tensor_type(Kernel *k, Binding *env, Expr *e) {
  Quotient *q = presentation(k, TENSOR_TYPE);
  Numeric *t = q->numeric;
  t->shape = shape(k, e);
  if (e->as.numeric.target) t->element = scalar_type(k, env, e->as.numeric.target);
  else {
    t->encoding = encoding(k, e->as.numeric.literal);
    if (t->encoding == ENCODED_Q8_0 && t->shape.dim[0] % 32) shape_error(k, e);
  }
  return type_term(k, q);
}

static Operation *operation(Kernel *k, NumericForm form, Quotient *q, unsigned n) {
  Operation *op = storage(k, sizeof(*op));
  op->kind = NUMERIC;
  op->form = form;
  op->q = q;
  op->n = n;
  return op;
}

/* Each parameter is an ordinary binder with a known finite domain. Keep
 * the domain of each operand for sound splitting of open coordinates. */
static Term function(Kernel *k, Operation *op, Quotient *result) {
  Value **args = storage(k, op->n * sizeof(Value *));
  Value *body, *type = result->type;
  unsigned i;
  for (i = 0; i < op->n; i++) args[i] = fresh(k);
  body = compute_data(k, op, args);
  while (i) {
    Value *domain = op->domains[--i]->type;
    body = bind_value(k, FUNCTION, domain, args[i], body);
    type = arrow(k, domain, type);
  }
  return (Term){type, body};
}

static Term arithmetic(Kernel *k, Binding *env, Expr *e) {
  NumericForm form = e->as.numeric.form;
  Quotient *q = scalar_type(k, env, e->as.numeric.source), *result = q;
  Span literal = e->as.numeric.literal;
  Operation *op;
  if (form == FX_LITERAL) {
    int n;
    if (!integer(k, literal, &n) || !fits(q, n))
      refuse(k, literal.start, "FX_LITERAL", "invalid fixed point literal",
             "write a canonical signed numerator in the declared range");
    return (Term){q->type, fx_scalar(k, q, fx_from(n))};
  }
  op = operation(k, form, q, (form == FX_NEG || form == FX_DIV) ? 1 : 2);
  op->domains = storage(k, op->n * sizeof(Quotient *));
  op->domains[0] = q;
  if (op->n == 2) op->domains[1] = q;
  if (form == FX_DIV && (!integer(k, literal, &op->literal) || !op->literal))
    refuse(k, literal.start, "DIV_LITERAL", "division needs a nonzero integer literal",
           "use a signed integer from -32768 to 32767 other than zero");
  if (form == FX_LT || form == FX_EQ) {
    Expr *truth = e->as.numeric.target;
    result = finite_type(k, env, truth);
    if (!result->monoid || result->size != 2 || result->count != 2 ||
        result->labels[0].arity || result->labels[1].arity ||
        result->labels[0].input || result->labels[1].input)
      refuse(k, truth->at.start, "FX_TRUTH", "comparison needs a two-class cell quotient",
             "supply two distinct nullary cells ordered false then true");
    op->other = result;
  }
  return function(k, op, result);
}

static Term lookup(Kernel *k, Binding *env, Expr *e) {
  Quotient *q = finite_type(k, env, e->as.numeric.source);
  NumericForm form = e->as.numeric.form;
  Operation *op = operation(k, form, q, form == FX_LOOKUP_D ? 3 : 2);
  int step = 0;
  if (q->depth != 1 || q->count != 1 || !q->labels[0].input ||
      !has_form(q->labels[0].answer, FX_TYPE) ||
      !integer(k, e->as.numeric.literal, &op->literal) ||
      !fits(q->labels[0].answer, op->literal) || !integer(k, e->as.numeric.step, &step) ||
      step < 1)
    refuse(k, e->at.start, "FX_TABLE", "expected a finite table of fixed point answers",
           "use a depth-one cocell with one indexed Fx test and a positive step");
  op->step = (unsigned)step;
  op->domains = storage(k, op->n * sizeof(Quotient *));
  op->domains[0] = q;
  if (form == FX_LOOKUP_D) op->domains[1] = q;
  op->domains[op->n-1] = q->labels[0].answer;
  op->projection = storage(k, sizeof(Operation));
  op->projection->kind = OBSERVE;
  op->projection->q = q;
  op->projection->n = 2;
  op->projection->length = 1;
  return function(k, op, q->labels[0].answer);
}

Operation *tensor_projection(Kernel *k, Quotient *q) {
  Shape *s = &q->numeric->shape;
  Operation *op = operation(k, TENSOR_AT, q, s->rank + 1);
  unsigned i;
  op->domains = storage(k, op->n * sizeof(Quotient *));
  op->domains[0] = q;
  for (i = 0; i < s->rank; i++) op->domains[i+1] = axis(k, s->dim[i]);
  return op;
}

static Term tensor(Kernel *k, Binding *env, Expr *e) {
  Expr *source = e->as.numeric.source;
  Quotient *q = finite_type(k, env, source);
  Numeric *t = q->numeric;
  unsigned i;
  Operation *op;
  Clause *c;
  Value **args;
  if (!has_form(q, TENSOR_TYPE) || !t->element)
    refuse(k, source->at.start, "TENSOR_TYPE", "expected a tensor of fixed point values",
           "use a Tensor with an Fx element type");
  if (e->as.numeric.form == TENSOR_AT)
    return function(k, tensor_projection(k, q), t->element);
  op = operation(k, TENSOR_LITERAL, q, t->shape.count);
  args = storage(k, op->n * sizeof(Value *));
  c = e->as.numeric.entries;
  for (i = 0; c && i < op->n; i++, c = c->next)
    args[i] = evaluate(k, env, c->body, t->element->type).value;
  if (c || i != op->n)
    refuse(k, e->at.start, "TENSOR_SIZE", "tensor literal has the wrong number of elements",
           "supply exactly one Fx value per coordinate");
  return (Term){q->type, compute_data(k, op, args)};
}

static Numeric *encoded(Value *type) {
  Quotient *q;
  if (type && type->kind == FINITE) {
    q = type->as.finite;
    if (has_form(q, TENSOR_TYPE) && !q->numeric->element) return q->numeric;
  }
  return NULL;
}

int weight_name(const char *name, size_t length) {
  size_t i;
  if (!length || length > 64) return 0;
  for (i = 0; i < length; i++) {
    char c = name[i];
    if ((c < 'a' || c > 'z') && (c < 'A' || c > 'Z') && (c < '0' || c > '9') &&
        c != '.' && c != '_' && c != '-' && c != '/') return 0;
  }
  return 1;
}

static Term weights(Kernel *k, Expr *e, Value *want) {
  Span s = e->as.numeric.literal;
  const char *name = k->program->source + s.start.offset + 1;
  size_t length = s.end - s.start.offset - 2;
  Numeric *t = encoded(want);
  const Weight *w;
  Value *v;
  if (!t)
    refuse(k, e->at.start, "WEIGHT_TYPE", "weights need an encoded tensor type",
           "supply the Tensor shape and storage encoding here");
  if (!weight_name(name, length))
    refuse(k, s.start, "WEIGHT_NAME", "invalid tensor name",
           "use 1 to 64 ASCII letters, digits, dots, underscores, hyphens or slashes");
  if (!k->model)
    refuse(k, e->at.start, "MODEL_REQUIRED", "weights need a bound model",
           "pass --gguf FILE before the command");
  w = gguf_find(k->model, name, length);
  if (!w)
    refuse(k, s.start, "TENSOR_MISSING", "tensor name is absent from the model",
           "check the tensor name and the bound GGUF file");
  if (!same_shape(&t->shape, &w->shape))
    refuse(k, s.start, "WEIGHT_SHAPE", "tensor dimensions do not match",
           "declare the exact GGUF dimensions in file order");
  if (w->encoding != t->encoding)
    refuse(k, s.start, "WEIGHT_ENCODING", "tensor encoding does not match",
           "declare the stored ggml encoding");
  v = node(k, STORED);
  v->as.weight = w;
  return (Term){want, v};
}

static Term dequant(Kernel *k, Binding *env, Expr *e) {
  Quotient *element = scalar_type(k, env, e->as.numeric.source);
  Expr *input = e->as.numeric.target;
  Term raw = evaluate(k, env, input, NULL);
  Numeric *t = encoded(raw.type);
  Quotient *q;
  Operation *op;
  Value **args;
  if (!t)
    refuse(k, input->at.start, "STORAGE_TYPE", "expected an encoded tensor",
           "use a Tensor with a supported storage encoding");
  q = presentation(k, TENSOR_TYPE);
  q->numeric->element = element;
  q->numeric->shape = t->shape;
  op = operation(k, DEQUANT, raw.type->as.finite, 1);
  op->other = q;
  args = storage(k, sizeof(Value *));
  args[0] = raw.value;
  return (Term){q->type, compute_data(k, op, args)};
}

Term numeric_term(Kernel *k, Binding *env, Expr *e, Value *want) {
  switch (e->as.numeric.form) {
    case FX_TYPE: return layout(k, e);
    case FX_LITERAL: case FX_ADD: case FX_SUB: case FX_NEG: case FX_MUL:
    case FX_DIV: case FX_MAX: case FX_LT: case FX_EQ: return arithmetic(k, env, e);
    case FX_LOOKUP: case FX_LOOKUP_D: return lookup(k, env, e);
    case GRAD: return gradient(k, env, e);
    case AXIS_TYPE: case COORD: return coordinate(k, e);
    case TENSOR_TYPE: return tensor_type(k, env, e);
    case TENSOR_LITERAL: case TENSOR_AT: return tensor(k, env, e);
    case WEIGHTS: return weights(k, e, want);
    case DEQUANT: return dequant(k, env, e);
  }
  return (Term){0};
}

static Value *decoded(Kernel *k, Quotient *q, const Weight *w) {
  Quotient *element = q->numeric->element;
  Operation *op = operation(k, TENSOR_LITERAL, q, q->numeric->shape.count);
  Value **values = storage(k, op->n * sizeof(Value *));
  unsigned i;
  for (i = 0; i < op->n; i++) {
    values[i] = fx_scalar(k, element, gguf_value(w, i, element->numeric->fx));
    if (k->circuit) circuit_weight(k, values[i], w, i);
  }
  return compute_data(k, op, values);
}

Value *sample_table(Kernel *k, Operation *op, Value *table, unsigned index) {
  Value **query = storage(k, 2 * sizeof(Value *));
  query[0] = table;
  query[1] = point(k, op->q->labels[0].input, index);
  return compute_data(k, op->projection, query);
}

static Value *lookup_value(Kernel *k, Operation *op, Value **args) {
  Label *l = op->q->labels;
  Value *arg = args[op->n-1];
  int delta;
  unsigned index;
  if (arg->kind != SCALAR) return NULL;
  delta = fx_raw(arg->as.scalar.value) - op->literal;
  index = delta <= 0 ? 0 : (unsigned)delta / op->step;
  if (index >= l->width) index = l->width - 1;
  {
    Value *sample = sample_table(k, op, args[0], index);
    if (k->circuit) circuit_lookup(k, op, arg, sample);
    return sample;
  }
}

static Value *coordinate_value(Operation *op, Value **args) {
  Shape *s = &op->q->numeric->shape;
  unsigned i, index = 0;
  Value *v = args[0];
  if (v->kind != SUSPENDED || v->as.suspended.op->kind != NUMERIC ||
      v->as.suspended.op->form != TENSOR_LITERAL) return NULL;
  for (i = s->rank; i; i--) {
    if (args[i]->kind != POINT) return NULL;
    index = index * s->dim[i-1] + args[i]->as.point.index;
  }
  return v->as.suspended.args[index];
}

/* Return NULL for a neutral computation or a tensor constructor. The
 * generic suspension keeps every open operand for substitution. */
Value *compute_numeric(Kernel *k, Operation *op, Value **args) {
  Quotient *q = op->q;
  FxFormat fmt;
  Fx x, y;
  if (op->form == TENSOR_LITERAL) return NULL;
  if (op->form == TENSOR_AT) return coordinate_value(op, args);
  if (op->form == DEQUANT)
    return args[0]->kind == STORED ? decoded(k, op->other, args[0]->as.weight) : NULL;
  if (op->form == FX_LOOKUP || op->form == FX_LOOKUP_D) return lookup_value(k, op, args);
  if (op->form == GRAD) return pullback(k, op, args);
  /* A signed lane is in range already. Adding zero on either side and
   * subtracting zero cannot round or saturate, even on open inputs. */
  if (op->form == FX_ADD || op->form == FX_SUB) {
    if (args[1]->kind == SCALAR && !fx_raw(args[1]->as.scalar.value)) return args[0];
    if (op->form == FX_ADD && args[0]->kind == SCALAR && !fx_raw(args[0]->as.scalar.value))
      return args[1];
  }
  /* A product vanishes even if the other factor is a rigid gain.
   * The signed zero has a unique representative at this layout. */
  if (op->form == FX_MUL) {
    if (args[0]->kind == SCALAR && !fx_raw(args[0]->as.scalar.value)) return args[0];
    if (args[1]->kind == SCALAR && !fx_raw(args[1]->as.scalar.value)) return args[1];
  }
  if (op->n == 2 && args[0] == args[1]) {
    if (op->form == FX_SUB) return fx_scalar(k, q, fx_from(0));
    if (op->form == FX_LT || op->form == FX_EQ)
      return point(k, op->other, op->form == FX_EQ);
    if (op->form == FX_MAX) return args[0];
  }
  /* Two evaluations of an open score can have distinct addresses. Check
   * their operation and operands before deciding the comparison. */
  if (op->form == FX_LT && args[0]->kind == SUSPENDED && args[1]->kind == SUSPENDED &&
      same_data(k, args[0], args[1])) return point(k, op->other, 0);
  if (args[0]->kind != SCALAR) return NULL;
  x = args[0]->as.scalar.value;
  fmt = q->numeric->fx;
  if (op->form == FX_NEG) return fx_scalar(k, q, fx_neg(fmt, x));
  if (op->form == FX_DIV) return fx_scalar(k, q, fx_div(fmt, x, op->literal));
  if (args[1]->kind != SCALAR) return NULL;
  y = args[1]->as.scalar.value;
  switch (op->form) {
    case FX_ADD: return fx_scalar(k, q, fx_add(fmt, x, y));
    case FX_SUB: return fx_scalar(k, q, fx_sub(fmt, x, y));
    case FX_MUL: return fx_scalar(k, q, fx_mul(fmt, x, y));
    case FX_MAX: return fx_scalar(k, q, fx_max(x, y));
    case FX_LT: return point(k, op->other, fx_lt(x, y));
    case FX_EQ: return point(k, op->other, fx_eq(x, y));
    default: return NULL;
  }
}
