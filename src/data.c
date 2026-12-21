#include "circuit.h"

Value *point(Kernel *k, Quotient *q, unsigned i) {
  Value *v = node(k, POINT);
  v->as.point.of = q;
  v->as.point.index = i;
  return v;
}

static void operation_error(Kernel *k, Position at) {
  refuse(k, at, "QUOT_OPERATION", "operation is not defined on this quotient",
         "check the signature, labels and closure of the reachable classes");
}

static void answer_error(Kernel *k, Position at) {
  refuse(k, at, "COCELL_ANSWER", "inconsistent observation answers",
         "give total finite answers and matching continuations for equal tests");
}

static void depth_error(Kernel *k, Position at) {
  refuse(k, at, "OBSERVE_DEPTH", "test exceeds the observation depth",
         "choose a nonempty test path within the declared depth");
}

static Value *handler_type(Kernel *k, Operation *op, Label *l, int step) {
  Value *result;
  unsigned i;
  if (op->kind == FOLD) {
    result = op->other->type;
    for (i = 0; i < l->arity; i++) result = arrow(k, op->other->type, result);
  } else result = step ? op->other->type : l->answer->type;
  if (l->input) result = arrow(k, l->input->type, result);
  if (op->kind == UNFOLD) result = arrow(k, op->other->type, result);
  return result;
}

static void handlers(Kernel *k, Binding *env, Operation *op, Clause *c,
                     Value **args, int step, Position at) {
  Quotient *q = op->q;
  unsigned n = 0;
  for (; c; c = c->next) {
    unsigned i = find_label(k, q, c->label);
    Value *type;
    if (i == q->count || args[i]) operation_error(k, c->label.start);
    type = handler_type(k, op, &q->labels[i], step);
    args[i] = evaluate(k, env, c->body, type).value;
    n++;
  }
  if (n != q->count) operation_error(k, at);
}

static void check_aliases(Kernel *k, Operation *op, Clause *c, Value **args) {
  Quotient *q = op->q;
  for (; c; c = c->next) {
    unsigned i = find_label(k, q, c->label), j = q->labels[i].alias;
    if (i != j && !convert(k, args[i], args[j])) answer_error(k, c->label.start);
  }
}

/* Multiplication and an individual Tw(M) arrow family need not preserve
 * the generated carrier. Check every input before publishing a function. */
static void closed(Kernel *k, Operation *op, Expr *e) {
  Quotient *q = op->q;
  Monoid *m = q->monoid;
  unsigned i, j;
  if (op->kind == CONTEXT) {
    op->left = numeral(k, e->as.data.left, m->size - 1);
    op->right = numeral(k, e->as.data.right, m->size - 1);
    for (i = 0; i < q->size; i++) {
      spend(k);
      if (q->rank[action(m, op->left, q->states[i], op->right)] == ABSENT)
        operation_error(k, e->at.start);
    }
  } else {
    for (i = 0; i < q->size; i++)
      for (j = 0; j < q->size; j++) {
        spend(k);
        if (q->rank[m->product[q->states[i]][q->states[j]]] == ABSENT)
          operation_error(k, e->at.start);
      }
  }
}

static Value *fold_node(Kernel *k, Operation *op, Value **args, Value *v) {
  Operation *make = v->as.suspended.op;
  Value **xs = v->as.suspended.args;
  Value *result = args[make->label];
  Label *l = &op->q->labels[make->label];
  unsigned i;
  if (l->input) result = apply(k, result, *xs++, NULL);
  for (i = 0; i < l->arity; i++) {
    Value **child = storage(k, op->n * sizeof(Value *));
    unsigned j;
    for (j = 0; j < op->q->count; j++) child[j] = args[j];
    child[j] = xs[i];
    result = apply(k, result, compute_data(k, op, child), NULL);
  }
  return result;
}

static Value *cells(Kernel *k, Operation *op, Value **args) {
  Quotient *q = op->q;
  Value *x = op->n ? args[op->n - 1] : NULL;
  unsigned i, word;
  if (op->kind == FOLD) {
    if (x->kind == POINT) return op->results[x->as.point.index];
    if (x->kind == SUSPENDED && x->as.suspended.op->kind == MAKE)
      return fold_node(k, op, args, x);
    return NULL;
  }
  for (i = 0; i < op->n; i++)
    if (args[i]->kind != POINT) return NULL;
  if (op->kind == MAKE) {
    Label *l = &q->labels[op->label];
    unsigned input = 0, children[ARITY_LIMIT];
    if (l->input) input = (*args++)->as.point.index;
    for (i = 0; i < l->arity; i++) children[i] = args[i]->as.point.index;
    word = generate(q, l, input, children);
  } else if (op->kind == MULTIPLY) {
    word = q->monoid->product[q->states[args[0]->as.point.index]][q->states[x->as.point.index]];
  } else word = action(q->monoid, op->left, q->states[x->as.point.index], op->right);
  return point(k, q, q->rank[word]);
}

/* A transcript is a mixed-radix numeral in declaration and query order.
 * Each digit is a pair (answer, child transcript). Depth zero has one
 * transcript. The bounds in test_tree cover every intermediate product. */
static Value *response(Kernel *k, Value *fn, Value *state, Value *input) {
  if (state) fn = apply(k, fn, state, NULL);
  return input ? apply(k, fn, input, NULL) : fn;
}

static int encode(Kernel *k, Quotient *q, Value **args, Value *state,
                  unsigned depth, unsigned char *previous) {
  unsigned i, j, n = 0, stride = 1;
  for (i = 0; i < q->count; i++) {
    Label *l = &q->labels[i];
    if (l->alias != i) continue;
    for (j = 0; j < l->width; j++) {
      Value *input = l->input ? point(k, l->input, j) : NULL;
      Value *answer = response(k, args[i], state, input);
      unsigned digit;
      spend(k);
      if (answer->kind != POINT) return -1;
      if (k->circuit) circuit_choice(k, answer);
      digit = answer->as.point.index;
      if (state) {
        Value *next = response(k, args[q->count + i], state, input);
        if (next->kind != POINT) return -1;
        if (k->circuit) circuit_choice(k, next);
        digit += l->answer->size * previous[next->as.point.index];
      }
      n += digit * stride;
      stride *= l->answer->size * q->card[depth - 1];
    }
  }
  return (int)n;
}

static void coalgebra(Kernel *k, Operation *op, Value **args, Position at) {
  unsigned d, i;
  unsigned char *previous = storage(k, op->other->size);
  for (d = 1; d <= op->q->depth; d++) {
    unsigned char *table = storage(k, op->other->size);
    for (i = 0; i < op->other->size; i++) {
      Value *seed = point(k, op->other, i);
      int code = encode(k, op->q, args, seed, d, previous);
      if (code < 0) answer_error(k, at);
      table[i] = (unsigned char)code;
    }
    previous = table;
  }
  op->map = previous;
}

static unsigned digit_at(Kernel *k, Quotient *q, unsigned depth, unsigned n,
                         unsigned label, unsigned input) {
  unsigned i, j;
  for (i = 0; i <= label; i++) {
    Label *l = &q->labels[i];
    if (l->alias != i) continue;
    for (j = 0; j < (i == label ? input : l->width); j++) {
      spend(k);
      n /= l->answer->size * q->card[depth - 1];
    }
  }
  return n % (q->labels[label].answer->size * q->card[depth - 1]);
}

static Value *project(Kernel *k, Operation *op, Value **args) {
  Quotient *q = op->q;
  Value *v = *args++, **handlers = NULL, *state = NULL;
  unsigned t, code = 0;
  if (v->kind == POINT) code = v->as.point.index;
  else if (v->kind == SUSPENDED) {
    Operation *intro = v->as.suspended.op;
    if (intro->kind != PACK && intro->kind != UNFOLD) return NULL;
    handlers = v->as.suspended.args;
    if (intro->kind == UNFOLD) state = handlers[intro->n - 1];
  } else return NULL;
  for (t = 0; t < op->length; t++) {
    unsigned i = op->tests[t];
    Label *l = &q->labels[i];
    Value *input = l->input ? *args++ : NULL;
    if (handlers) {
      if (t + 1 == op->length) return response(k, handlers[i], state, input);
      state = response(k, handlers[q->count + i], state, input);
    } else {
      if (input && input->kind != POINT) return NULL;
      code = digit_at(k, q, q->depth - t, code, i, input ? input->as.point.index : 0);
      if (t + 1 == op->length) return point(k, l->answer, code % l->answer->size);
      code /= l->answer->size;
    }
  }
  return NULL;
}

Value *compute_data(Kernel *k, Operation *op, Value **args) {
  Value *v = NULL;
  enter(k);
  if (op->kind == NUMERIC) v = compute_numeric(k, op, args);
  else if (op->q->monoid) v = cells(k, op, args);
  else if (op->kind == PACK) {
    if (op->q->size) {
      int code = encode(k, op->q, args, NULL, 1, NULL);
      if (code >= 0) v = point(k, op->q, (unsigned)code);
    }
  } else if (op->kind == UNFOLD) {
    Value *seed = args[op->n - 1];
    if (seed->kind == POINT) v = point(k, op->q, op->map[seed->as.point.index]);
  } else v = project(k, op, args);
  if (v && k->circuit) {
    if (op->kind == NUMERIC) circuit_numeric(k, op, args, v);
    else {
      unsigned i;
      for (i = 0; i < op->n; i++)
        if (args[i]->kind == POINT) circuit_choice(k, args[i]);
    }
  }
  if (!v) {
    v = node(k, SUSPENDED);
    v->as.suspended.op = op;
    v->as.suspended.args = args;
  }
  leave(k);
  return v;
}

/* Elaborate an operation as an ordinary curried function. The explicit
 * handler arguments precede the rigid variables in its semantic body. */
Term data_term(Kernel *k, Binding *env, Expr *e) {
  Operation *op = storage(k, sizeof(*op));
  Quotient *q = finite_type(k, env, e->as.data.source);
  Value *domains[DEPTH_MAX + 1], **args, *type = q->type, *body;
  unsigned parameters = 0, fixed = 0, i;
  Position at = e->at.start;
  Clause *cases = e->as.data.cases;
  op->kind = e->kind;
  op->q = q;
  if (q->numeric) operation_error(k, at);
  if (!!q->monoid != (e->kind == MAKE || e->kind == MULTIPLY ||
                      e->kind == CONTEXT || e->kind == FOLD)) operation_error(k, at);
  if (e->kind == MAKE) {
    Label *l;
    op->label = find_label(k, q, e->as.data.label);
    if (op->label == q->count) operation_error(k, e->as.data.label.start);
    l = &q->labels[op->label];
    if (l->input) domains[parameters++] = l->input->type;
    for (i = 0; i < l->arity; i++) domains[parameters++] = q->type;
  } else if (e->kind == CONTEXT || e->kind == MULTIPLY) {
    closed(k, op, e);
    domains[parameters++] = q->type;
    if (e->kind == MULTIPLY) domains[parameters++] = q->type;
  } else if (e->kind == OBSERVE) {
    Clause *c;
    domains[parameters++] = q->type;
    if (!cases)
      refuse(k, at, "OBSERVE_DEPTH", "empty observation path", "supply at least one test label");
    for (c = cases; c; c = c->next) {
      Label *l;
      if (op->length == q->depth) depth_error(k, c->label.start);
      i = find_label(k, q, c->label);
      if (i == q->count) operation_error(k, c->label.start);
      l = &q->labels[i];
      op->tests[op->length++] = l->alias;
      if (l->input) domains[parameters++] = l->input->type;
      type = l->answer->type;
    }
  } else {
    fixed = q->count;
    if (e->kind == PACK) {
      if (q->depth != 1) operation_error(k, at);
    } else {
      op->other = finite_type(k, env, e->as.data.target);
      if (e->kind == FOLD) {
        domains[parameters++] = q->type;
        type = op->other->type;
      } else {
        if (!q->size || !op->other->size || op->other->size > CLASS_LIMIT)
          enumeration_error(k, at);
        fixed += q->count;
        domains[parameters++] = op->other->type;
      }
    }
  }
  op->n = fixed + parameters;
  args = op->n ? storage(k, op->n * sizeof(Value *)) : NULL;
  if (fixed) {
    handlers(k, env, op, cases, args, 0, at);
    if (e->kind == FOLD) {
      op->results = storage(k, q->size * sizeof(Value *));
      traverse(k, q, op, args, at);
    } else {
      check_aliases(k, op, cases, args);
      if (e->kind == UNFOLD) {
        Value **steps = args + q->count;
        handlers(k, env, op, e->as.data.steps, steps, 1, at);
        check_aliases(k, op, e->as.data.steps, steps);
        coalgebra(k, op, args, at);
      }
    }
  }
  for (i = 0; i < parameters; i++) args[fixed + i] = fresh(k);
  body = compute_data(k, op, args);
  while (parameters) {
    i = --parameters;
    body = bind_value(k, FUNCTION, domains[i], args[fixed + i], body);
    type = arrow(k, domains[i], type);
  }
  return (Term){type, body};
}

/* A shared numeric node can occur in many lanes or repeated Newton
 * steps. Retain only its most recent reduction. The serial identifies
 * the whole substitution, including any binder renaming. Never keep a
 * pointer to the stack environment. A hit still went through enter(). */
struct Specialization {
  uint64_t serial;
  Value *result;
};

Value *specialize_data(Kernel *k, Value *v, Assignment *env) {
  Operation *op = v->as.suspended.op;
  int share = op->kind == NUMERIC && env->serial != 0;
  struct Specialization *memo = v->as.suspended.memo;
  Value **args, *result;
  unsigned i;
  if (share && memo && memo->serial == env->serial) return memo->result;
  args = storage(k, op->n * sizeof(Value *));
  for (i = 0; i < op->n; i++) args[i] = substitute(k, v->as.suspended.args[i], env);
  result = compute_data(k, op, args);
  if (share) {
    memo = v->as.suspended.memo;
    if (!memo) v->as.suspended.memo = memo = allocate(k);
    *memo = (struct Specialization){env->serial, result};
  }
  return result;
}

int same_data(Kernel *k, Value *a, Value *b) {
  Operation *x = a->as.suspended.op, *y = b->as.suspended.op;
  unsigned i;
  /* A logit graph revisits pairs of shared subexpressions. Both nodes
   * live in the file arena and substitution makes new nodes. Remember
   * only a completed equality, never a pending comparison or mismatch. */
  if (a->as.suspended.compared == b) return 1;
  if (x->kind != y->kind || x->n != y->n || x->label != y->label ||
      x->length != y->length || x->left != y->left || x->right != y->right ||
      !convert(k, x->q->type, y->q->type)) return 0;
  if (x->form != y->form || x->literal != y->literal || x->step != y->step) return 0;
  if (!!x->other != !!y->other || (x->other && !convert(k, x->other->type, y->other->type)))
    return 0;
  for (i = 0; i < x->length; i++)
    if (x->tests[i] != y->tests[i]) return 0;
  for (i = 0; i < x->n; i++)
    if (!convert(k, a->as.suspended.args[i], b->as.suspended.args[i])) return 0;
  if (x->kind == NUMERIC) a->as.suspended.compared = b;
  return 1;
}

/* A rigid finite operand can be split without guessing a function,
 * a dimension or a path. Only descend through the data arguments of
 * checked operations. In particular never take a variable from under
 * a handler's binder. */
static Term operand(Kernel *k, Value *v, Quotient *type) {
  Term found = {0};
  Operation *op;
  Value **args;
  Quotient *q;
  unsigned i, j;
  if (type && type->size && (v->kind == VARIABLE || v->kind == NEUTRAL_APP))
    return (Term){type->type, v};
  if (v->kind != SUSPENDED) return found;
  enter(k);
  op = v->as.suspended.op;
  args = v->as.suspended.args;
  q = op->q;
  if (op->kind == NUMERIC) {
    for (i = 0; i < op->n && !found.value; i++) {
      spend(k);
      found = operand(k, args[i], op->domains ? op->domains[i] : NULL);
    }
  } else if (op->kind == OBSERVE) {
    j = 1;
    for (i = 0; i < op->length && !found.value; i++) {
      Quotient *input = q->labels[op->tests[i]].input;
      if (input) found = operand(k, args[j++], input);
    }
    if (!found.value) found = operand(k, args[0], q);
  } else if (op->kind == PACK) {
    for (i = 0; i < q->count && !found.value; i++)
      if (!q->labels[i].input) found = operand(k, args[i], q->labels[i].answer);
  } else if (op->kind == UNFOLD || op->kind == FOLD) {
    found = operand(k, args[op->n - 1], op->kind == FOLD ? q : op->other);
  } else {
    for (i = 0; i < op->n && !found.value; i++) {
      Quotient *input = op->kind == MAKE && !i ? q->labels[op->label].input : NULL;
      found = operand(k, args[i], input ? input : q);
    }
  }
  leave(k);
  return found;
}

/* A pack also tells us the type of its comparison partner. In particular
 * a table variable can occur solely under the binder of an indexed field.
 * Split the whole table in that case, never the bound index. */
static Quotient *packed_type(Value *v) {
  if (v->kind != SUSPENDED || v->as.suspended.op->kind != PACK) return NULL;
  return v->as.suspended.op->q;
}

/* Compare unranked records by every independent test. This also supplies
 * eta for a rigid table when its sole occurrence is under an index binder. */
static int same_record(Kernel *k, Quotient *q, Value *a, Value *b) {
  unsigned i, j;
  for (i = 0; i < q->count; i++) {
    Label *l = q->labels + i;
    Operation *op;
    if (l->alias != i) continue;
    op = storage(k, sizeof(*op));
    op->kind = OBSERVE;
    op->q = q;
    op->n = l->input ? 2 : 1;
    op->length = 1;
    op->tests[0] = i;
    for (j = 0; j < l->width; j++) {
      Value **x = storage(k, op->n * sizeof(Value *));
      Value **y = storage(k, op->n * sizeof(Value *));
      Value *left, *right;
      x[0] = a;
      y[0] = b;
      if (l->input) x[1] = y[1] = point(k, l->input, j);
      left = compute_data(k, op, x);
      right = compute_data(k, op, y);
      if (!convert(k, left, right)) return 0;
    }
  }
  return 1;
}

/* A tensor is a depth-one observation at every coordinate. Only expand
 * a comparison against a literal. Two literals have already compared
 * their layouts and corresponding lanes in same_data. */
static Quotient *literal_tensor(Value *v) {
  Operation *op;
  if (v->kind != SUSPENDED) return NULL;
  op = v->as.suspended.op;
  return op->kind == NUMERIC && op->form == TENSOR_LITERAL ? op->q : NULL;
}

static int tensor_eta(Kernel *k, Quotient *q, Value *literal, Value *other) {
  Operation *at = tensor_projection(k, q);
  Shape *shape = &q->numeric->shape;
  unsigned lane;
  for (lane = 0; lane < shape->count; lane++) {
    unsigned axis, offset = lane;
    Value **args = storage(k, at->n * sizeof(Value *));
    args[0] = other;
    for (axis = 0; axis < shape->rank; axis++) {
      args[axis + 1] = point(k, at->domains[axis + 1], offset % shape->dim[axis]);
      offset /= shape->dim[axis];
    }
    if (!convert(k, literal->as.suspended.args[lane], compute_data(k, at, args))) return 0;
  }
  return 1;
}

/* Rigid applications use the same whole-atom substitution as face
 * restrictions. Compare at every class, with the normal depth and fuel
 * bounds on each specialization. A counterexample ends the search. */
int finite_cases(Kernel *k, Value *a, Value *b) {
  Term atom;
  Quotient *q = packed_type(a);
  unsigned i;
  if (literal_tensor(a) && !literal_tensor(b)) return tensor_eta(k, literal_tensor(a), a, b);
  if (literal_tensor(b) && !literal_tensor(a)) return tensor_eta(k, literal_tensor(b), b, a);
  if (!q) q = packed_type(b);
  if (q && !q->size) return same_record(k, q, a, b);
  atom = operand(k, a, packed_type(b));
  if (!atom.value) atom = operand(k, b, packed_type(a));
  if (!atom.value) return 0;
  q = atom.type->as.finite;
  for (i = 0; i < q->size; i++) {
    Assignment test = {atom.value, point(k, q, i), NULL, 0};
    Value *left = substitute(k, a, &test);
    Value *right = substitute(k, b, &test);
    if (!convert(k, left, right)) return 0;
  }
  return 1;
}
