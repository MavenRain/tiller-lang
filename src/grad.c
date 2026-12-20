#include "circuit.h"

/* Transform f at a fresh tensor variable. The temporary graph orders the
 * reverse sweep only. The result is an ordinary semantic closure containing
 * projections, Fx additions and local pullbacks, with no tape to serialize. */
typedef struct Lane Lane;
typedef struct Visit Visit;

struct Lane {
  Value *primal, *bar;
  Lane *arg[2], *previous, *collision;
  unsigned id, ordered;
};

struct Visit {
  Value *value;
  Lane *lane;
  Visit *next;
};

#define BUCKETS 257u
typedef struct {
  Kernel *k;
  Position at;
  Value *input;
  Lane **coordinates, *last, *unique[BUCKETS];
  Visit *visited[BUCKETS];
  Operation *add;
  unsigned serial;
} Graph;

static void body_error(Graph *g) {
  refuse(g->k, g->at, "GRAD_BODY", "operation outside the gradient fragment",
         "use a known tensor function with fixed projections, Fx arithmetic and paired tables");
}

static void table_error(Graph *g) {
  refuse(g->k, g->at, "GRAD_TABLE", "differentiation requires paired constant tables",
         "use fxLookupD with closed values and slopes of the same table type");
}

static Lane *leaf(Graph *g, Value *v) {
  Lane *l = storage(g->k, sizeof(*l));
  l->primal = v;
  return l;
}

static Lane *input_lane(Graph *g, Value *v, Operation *op, Value **args) {
  Shape *s = &op->q->numeric->shape;
  unsigned i, index = 0;
  if (args[0] != g->input) body_error(g);
  for (i = s->rank; i; i--) {
    if (args[i]->kind != POINT)
      refuse(g->k, g->at, "GRAD_INDEX", "gradient projection needs fixed input coordinates",
             "project the input at known coordinates before differentiating");
    index = index * s->dim[i-1] + args[i]->as.point.index;
  }
  if (!g->coordinates[index]) {
    g->coordinates[index] = leaf(g, v);
    g->coordinates[index]->id = ++g->serial;
  }
  return g->coordinates[index];
}

static Lane *visit(Graph *g, Value *v);

/* Intern equal nodes so that spelling out a shared expression twice never
 * introduces an extra rounding. Hashes only narrow the candidates. For
 * table lookups compare both complete tables including derivative entries. */
static Lane *intern(Graph *g, Value *v, Operation *op) {
  Kernel *k = g->k;
  Value **args = v->as.suspended.args, **canonical;
  Lane *a[2] = {NULL, NULL}, *l;
  unsigned i, j, h = op->form, start = 0;
  switch (op->form) {
    case FX_ADD: case FX_SUB: case FX_NEG: case FX_MUL: case FX_DIV: case FX_MAX:
      break;
    case FX_LOOKUP:
      start = 1;
      break;
    case FX_LOOKUP_D:
      start = 2;
      break;
    default: body_error(g); return NULL;
  }
  canonical = storage(k, op->n * sizeof(Value *));
  for (i = 0; i < start; i++) canonical[i] = args[i];
  for (i = start; i < op->n; i++) {
    Lane *operand = visit(g, args[i]);
    canonical[i] = operand->primal;
    if (canonical[i]->kind != SCALAR) a[i-start] = operand;
    h = h * 31u + (a[i-start] ? operand->id : (unsigned)fx_raw(canonical[i]->as.scalar.value));
  }
  if (op->form == FX_LOOKUP || op->form == FX_LOOKUP_D) {
    if (canonical[start]->kind == SCALAR)
      return visit(g, compute_data(k, op, canonical));
    if (op->form == FX_LOOKUP) { table_error(g); return NULL; }
    for (j = 0; j < 2; j++)
      for (i = 0; i < op->q->labels[0].width; i++)
        if (sample_table(k, op, args[j], i)->kind != SCALAR) table_error(g);
  }
  /* Reapply the usual open reductions after sharing. In particular
   * max(x,x) becomes x and x-x becomes zero before a parent decides
   * whether to combine its incoming sensitivities. */
  v = compute_data(k, op, canonical);
  if (v->kind == SCALAR) return leaf(g, v);
  for (i = 0; i < 2; i++)
    if (a[i] && v == a[i]->primal) return a[i];
  h %= BUCKETS;
  for (l = g->unique[h]; l; l = l->collision) {
    spend(k);
    if (l->arg[0] == a[0] && l->arg[1] == a[1] && same_data(k, v, l->primal))
      return l;
  }
  l = storage(k, sizeof(*l));
  l->id = ++g->serial;
  l->primal = v;
  l->arg[0] = a[0];
  l->arg[1] = a[1];
  l->collision = g->unique[h];
  g->unique[h] = l;
  return l;
}

static Lane *visit(Graph *g, Value *v) {
  Operation *op;
  Visit *seen;
  unsigned h;
  Kernel *k = g->k;
  spend(k);
  if (v->kind == SCALAR) return leaf(g, v);
  if (v->kind != SUSPENDED || v->as.suspended.op->kind != NUMERIC) body_error(g);
  op = v->as.suspended.op;
  if (op->form == TENSOR_AT) return input_lane(g, v, op, v->as.suspended.args);
  /* The stamp costs the same across runs, independent of arena addresses. */
  h = (v->stamp + 31u * op->form) % BUCKETS;
  for (seen = g->visited[h]; seen; seen = seen->next) {
    spend(k);
    if (seen->value == v) return seen->lane;
  }
  enter(k);
  seen = storage(k, sizeof(*seen));
  seen->value = v;
  seen->lane = intern(g, v, op);
  seen->next = g->visited[h];
  g->visited[h] = seen;
  leave(k);
  return seen->lane;
}

/* A cancelled subexpression can still occur in a later output. Only
 * its first live use determines the order of saturating additions. */
static void order_live(Graph *g, Lane *l) {
  if (!l || l->ordered || (!l->arg[0] && !l->arg[1])) return;
  spend(g->k);
  enter(g->k);
  order_live(g, l->arg[0]);
  order_live(g, l->arg[1]);
  leave(g->k);
  l->ordered = 1;
  l->previous = g->last;
  g->last = l;
}

static Value *sensitivity(Kernel *k, Operation *project, Value *seed, unsigned i) {
  Value **args = storage(k, project->n * sizeof(Value *));
  unsigned j;
  args[0] = seed;
  for (j = 1; j < project->n; j++) {
    Quotient *axis = project->domains[j];
    args[j] = point(k, axis, i % axis->size);
    i /= axis->size;
  }
  return compute_data(k, project, args);
}

static void accumulate(Graph *g, Lane *v, Value *s) {
  if (!v->bar) v->bar = s;
  else {
    Value **sum = storage(g->k, 2 * sizeof(Value *));
    sum[0] = v->bar;
    sum[1] = s;
    v->bar = compute_data(g->k, g->add, sum);
  }
}

/* The new instruction carries the primal opcode, operand slot and static
 * parameters. Every open operand, including the seed, is substitutable. */
static Value *contribution(Kernel *k, Lane *l, unsigned slot) {
  Operation *src = l->primal->as.suspended.op;
  Operation *op = storage(k, sizeof(*op));
  Value **args;
  unsigned i;
  *op = *src;
  op->form = GRAD;
  op->label = src->form;
  op->left = slot;
  op->n = src->n + 1;
  op->domains = storage(k, op->n * sizeof(Quotient *));
  args = storage(k, op->n * sizeof(Value *));
  for (i = 0; i < src->n; i++) {
    args[i] = l->primal->as.suspended.args[i];
    op->domains[i] = src->domains[i];
  }
  args[i] = l->bar;
  op->domains[i] = src->domains[i-1];
  return compute_data(k, op, args);
}

static Value *reverse_graph(Graph *g, Quotient *x, Quotient *y, Value *output, Value *seed) {
  Kernel *k = g->k;
  unsigned n = x->numeric->shape.count, i;
  Quotient *f = x->numeric->element;
  Value **lanes;
  Operation *project, *result;
  Lane *l;
  if (output == g->input) return seed;
  if (output->kind != SUSPENDED || output->as.suspended.op->kind != NUMERIC ||
      output->as.suspended.op->form != TENSOR_LITERAL) body_error(g);
  g->coordinates = storage(k, n * sizeof(Lane *));
  g->add = storage(k, sizeof(Operation));
  g->add->kind = NUMERIC;
  g->add->form = FX_ADD;
  g->add->q = f;
  g->add->n = 2;
  g->add->domains = storage(k, 2 * sizeof(Quotient *));
  g->add->domains[0] = g->add->domains[1] = f;
  project = tensor_projection(k, y);
  for (i = 0; i < y->numeric->shape.count; i++) {
    l = visit(g, output->as.suspended.args[i]);
    order_live(g, l);
    if (l->primal->kind != SCALAR) accumulate(g, l, sensitivity(k, project, seed, i));
  }
  for (l = g->last; l; l = l->previous) {
    for (i = 0; i < 2; i++)
      if (l->arg[i]) accumulate(g, l->arg[i], contribution(k, l, i));
  }
  result = storage(k, sizeof(*result));
  result->kind = NUMERIC;
  result->form = TENSOR_LITERAL;
  result->q = x;
  result->n = n;
  lanes = storage(k, n * sizeof(Value *));
  for (i = 0; i < n; i++) {
    l = g->coordinates[i];
    lanes[i] = l && l->bar ? l->bar : fx_scalar(k, f, fx_from(0));
  }
  return compute_data(k, result, lanes);
}

static Quotient *tensor_type_of(Value *v) {
  if (v->kind == FINITE) {
    Quotient *q = v->as.finite;
    if (q->numeric && q->numeric->form == TENSOR_TYPE && q->numeric->element) return q;
  }
  return NULL;
}

Term gradient(Kernel *k, Binding *env, Expr *e) {
  Expr *source = e->as.numeric.source, *fn = e->as.numeric.target;
  Quotient *x = tensor_type_of(evaluate(k, env, source, NULL).value), *y = NULL;
  Term f;
  Value *point_var, *seed, *out, *body;
  Graph *g;
  if (!x)
    refuse(k, source->at.start, "GRAD_TYPE", "gradient input must be an Fx tensor",
           "supply a Tensor with an explicit Fx layout");
  f = evaluate(k, env, fn, NULL);
  point_var = fresh(k);
  if (f.type->kind == PRODUCT && convert(k, f.type->as.bind.domain, x->type))
    y = tensor_type_of(instantiate(k, f.type, point_var));
  if (!y)
    refuse(k, fn->at.start, "GRAD_FUNCTION",
           "expected a function from the declared input to an Fx tensor",
           "annotate the function and return a tensor, even for one loss");
  if (!same_numeric(k, x->numeric->element, y->numeric->element))
    refuse(k, fn->at.start, "GRAD_SCALE", "gradient layouts differ",
           "use the same Fx width and scale for inputs and outputs");
  g = storage(k, sizeof(*g));
  g->k = k;
  g->at = fn->at.start;
  g->input = point_var;
  out = apply(k, f.value, point_var, NULL);
  seed = fresh(k);
  body = reverse_graph(g, x, y, out, seed);
  body = bind_value(k, FUNCTION, y->type, seed, body);
  return (Term){arrow(k, x->type, arrow(k, y->type, x->type)),
                bind_value(k, FUNCTION, x->type, point_var, body)};
}

/* Straight through rounding, zero through a saturated primal. Exact
 * endpoints stay active. Propagation itself uses the same saturated Fx
 * arithmetic as source programs, including ties to even on products. */
static Value *local_rule(Kernel *k, Operation *op, Value **args, Value **picked) {
  Value *bar = args[op->n-1];
  Quotient *q = op->domains[op->n-1];
  FxFormat fmt = q->numeric->fx;
  Fx s, x, y = fx_from(0), result;
  int half = 1 << (fmt.bits-1), raw = 0;
  if (bar->kind != SCALAR) return NULL;
  s = bar->as.scalar.value;
  if (!fx_raw(s)) return bar;
  if (op->label == FX_LOOKUP_D) {
    Label *table = op->q->labels;
    int d;
    Value *slope;
    if (args[2]->kind != SCALAR) return NULL;
    d = fx_raw(args[2]->as.scalar.value) - op->literal;
    if (d < 0 || (unsigned)d > (table->width-1) * op->step)
      return fx_scalar(k, q, fx_from(0));
    slope = sample_table(k, op, args[1], (unsigned)d / op->step);
    if (slope->kind != SCALAR) return NULL;
    *picked = slope;
    return fx_scalar(k, q, fx_mul(fmt, s, slope->as.scalar.value));
  }
  if (args[0]->kind != SCALAR) return NULL;
  x = args[0]->as.scalar.value;
  if (op->n == 3) {
    if (args[1]->kind != SCALAR) return NULL;
    y = args[1]->as.scalar.value;
  }
  switch (op->label) {
    case FX_ADD:
      raw = fx_raw(x) + fx_raw(y);
      result = s;
      break;
    case FX_SUB:
      raw = fx_raw(x) - fx_raw(y);
      result = op->left ? fx_neg(fmt, s) : s;
      break;
    case FX_MUL:
      raw = fx_product_raw(fmt, x, y);
      result = fx_mul(fmt, s, op->left ? x : y);
      break;
    case FX_NEG:
      raw = -fx_raw(x);
      result = fx_neg(fmt, s);
      break;
    case FX_DIV:
      /* Only division of the minimum by -1 can leave the range. */
      if (op->literal == -1) raw = -fx_raw(x);
      result = fx_div(fmt, s, op->literal);
      break;
    case FX_MAX:
      result = (unsigned)fx_lt(x, y) == op->left ? s : fx_from(0);
      break;
    default: return NULL;
  }
  if (raw < -half || raw >= half) result = fx_from(0);
  return fx_scalar(k, q, result);
}

Value *pullback(Kernel *k, Operation *op, Value **args) {
  Value *picked = NULL;
  Value *result = local_rule(k, op, args, &picked);
  if (result && k->circuit) circuit_gradient(k, op, args, picked, result);
  return result;
}
