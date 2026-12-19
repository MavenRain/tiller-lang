#include "finite.h"
#include <string.h>

void enumeration_error(Kernel *k, Position at) {
  refuse(k, at, "FINITE_ENUM", "a compact quotient has no small enumeration here",
         "use a small index, generator parameter or unfolding state and depth one for compact answers");
}

static void signature_error(Kernel *k, Position at) {
  refuse(k, at, "SIGNATURE", "invalid finite signature",
         "use distinct labels, finite fields and a generating cell or a typed test");
}

static void relation_error(Kernel *k, Position at) {
  refuse(k, at, "QUOT_EQUATION", "equation is not respected",
         "check the two history images or the types of the identified tests");
}

static Expr *bare(Expr *e) {
  while (e->kind == GROUP) e = e->as.group;
  return e;
}

Quotient *finite_type(Kernel *k, Binding *env, Expr *e) {
  Value *v = evaluate(k, env, e, NULL).value;
  if (v->kind != FINITE)
    refuse(k, bare(e)->at.start, "FINITE_TYPE", "expected a known finite quotient",
           "give a checked cell or cocell quotient at this site");
  return v->as.finite;
}

unsigned find_label(Kernel *k, Quotient *q, Span name) {
  unsigned i;
  for (i = 0; i < q->count; i++)
    if (same(k, q->labels[i].name, name)) break;
  return i;
}

static void signature(Kernel *k, Binding *env, Expr *e, Quotient *q) {
  Field *f;
  unsigned count = 0;
  int base = 0;
  for (f = e->as.quot.fields; f; f = f->next)
    if (++count > FIELD_LIMIT) bound_error(k, f->name.start);
  if (!count) signature_error(k, e->as.quot.start);
  q->labels = storage(k, count * sizeof(Label));
  for (f = e->as.quot.fields; f; f = f->next) {
    Label *l = &q->labels[q->count];
    if (find_label(k, q, f->name) != q->count) signature_error(k, f->name.start);
    l->name = f->name;
    l->alias = q->count++;
    if (e->as.quot.dual) {
      Expr *a;
      if (!f->type)
        refuse(k, f->name.start, "COCELL_TYPE", "test needs a finite answer type",
               "write label : Answer or label : Index -> Answer");
      if (f->arity.end || f->images) signature_error(k, f->name.start);
      a = bare(f->type);
      if (a->kind == ARROW) {
        l->input = finite_type(k, env, a->as.binary.left);
        a = a->as.binary.right;
      }
      l->answer = finite_type(k, env, a);
    } else {
      if (f->type) l->input = finite_type(k, env, f->type);
      if (f->arity.end) l->arity = numeral(k, f->arity, ARITY_LIMIT);
      if (!l->arity) base = 1;
    }
    if (l->input && (!l->input->size || l->input->size > CLASS_LIMIT)) {
      Expr *site = bare(f->type);
      if (site->kind == ARROW) site = site->as.binary.left;
      enumeration_error(k, site->at.start);
    }
    l->width = l->input ? l->input->size : 1;
  }
  if (!e->as.quot.dual && !base) signature_error(k, e->as.quot.start);
}

static Observer observer(Kernel *k, Binding *env, Expr *e, Quotient *q, Span *bound) {
  Expr *head = bare(e->as.quot.observer), *arg = NULL;
  Observer kind;
  if (head->kind == APPLY) {
    arg = bare(head->as.binary.right);
    head = bare(head->as.binary.left);
  }
  if (head->kind != NAME) observation_error(k, head->at.start);
  kind = observer_name(k, head->at);
  if (kind == NAMED) {
    Term m = resolve(k, env, head->at);
    if (m.value->kind != MONOID) observation_error(k, head->at.start);
    q->monoid = m.value->as.monoid;
  }
  if ((kind == DEPTH) != e->as.quot.dual) observation_error(k, head->at.start);
  if (kind == NAMED || kind == TAGS) {
    if (arg) observation_error(k, arg->at.start);
    *bound = head->at;
  } else {
    if (!arg || arg->kind != NUMBER) observation_error(k, arg ? arg->at.start : head->at.start);
    *bound = arg->at;
  }
  return kind;
}

static void images(Kernel *k, Expr *e, Quotient *q, Observer kind, Span bound) {
  Field *f;
  unsigned i, j, offset = 0, n = 0, alphabet = 0;
  if (kind == TAGS) {
    for (i = 0; i < q->count; i++) n += q->labels[i].width;
  } else if (kind != NAMED) {
    n = numeral(k, bound, MONOID_LIMIT);
    if (kind == LAST) {
      if (q->count != 2 || q->labels[0].arity || q->labels[0].input ||
          q->labels[1].arity != 1 || !q->labels[1].input)
        observation_error(k, e->as.quot.observer->at.start);
      alphabet = q->labels[1].width;
    }
  }
  if (kind != NAMED) q->monoid = recipe(k, kind, n, alphabet, bound.start);
  for (i = 0, f = e->as.quot.fields; f; i++, f = f->next) {
    Label *label = &q->labels[i];
    Number *p = f->images;
    label->image = storage(k, label->width);
    for (j = 0; j < label->width; j++) {
      unsigned image;
      spend(k);
      if (kind == TAGS) image = offset++;
      else if (kind == LAST) image = i && n ? j + 1 : 0;
      else {
        if (!p) observation_error(k, f->name.start);
        image = numeral(k, p->at, MONOID_LIMIT);
        if (image >= q->monoid->size) observation_error(k, p->at.start);
        p = p->next;
      }
      label->image[j] = (unsigned char)image;
    }
    if (p) observation_error(k, p->at.start);
  }
}

static unsigned history(Kernel *k, Quotient *q, Letter *word) {
  unsigned state = 0;
  for (; word; word = word->next) {
    unsigned i = find_label(k, q, word->label), x = 0;
    Label *label;
    if (i == q->count) relation_error(k, word->label.start);
    label = &q->labels[i];
    if (!!label->input != !!word->index.end) relation_error(k, word->label.start);
    if (label->input) {
      x = numeral(k, word->index, CLASS_LIMIT);
      if (x >= label->width) relation_error(k, word->index.start);
    }
    state = q->monoid->product[state][label->image[x]];
  }
  return state;
}

static int same_type(Kernel *k, Quotient *a, Quotient *b) {
  return a == b || (a && b && convert(k, a->type, b->type));
}

/* An equation on dual labels identifies both tests and continuations.
 * Choose the first label in each class, independently of equation order. */
static void identify(Kernel *k, Quotient *q, Letter *a, Letter *b) {
  unsigned i = find_label(k, q, a->label), j = find_label(k, q, b->label), t;
  if (i == q->count || j == q->count || a->next || b->next || a->index.end || b->index.end ||
      !same_type(k, q->labels[i].input, q->labels[j].input) ||
      !same_type(k, q->labels[i].answer, q->labels[j].answer))
    relation_error(k, a->label.start);
  i = q->labels[i].alias;
  j = q->labels[j].alias;
  for (t = 0; t < q->count; t++) {
    spend(k);
    if (q->labels[t].alias == i || q->labels[t].alias == j)
      q->labels[t].alias = i < j ? i : j;
  }
}

/* For each independent query choose its answer and its continuation.
 * Check the bound before multiplying, including before expanding tables. */
static void test_tree(Kernel *k, Quotient *q, Span bound) {
  unsigned d, i, j;
  q->depth = numeral(k, bound, DEPTH_MAX);
  if (!q->depth) bound_error(k, bound.start);
  /* A depth-one product with a compact component is already represented
   * by its finite graph. Never multiply by a sentinel cardinality. */
  {
    unsigned queries = 0;
    int compact = 0;
    for (i = 0; i < q->count; i++) {
      Label *l = &q->labels[i];
      if (l->alias != i) continue;
      if (l->width > TEST_LIMIT - queries) bound_error(k, bound.start);
      queries += l->width;
      if (!l->answer->size) compact = 1;
    }
    if (compact) {
      if (q->depth != 1) enumeration_error(k, bound.start);
      return;
    }
  }
  q->card[0] = 1;
  for (d = 1; d <= q->depth; d++) {
    unsigned size = 1;
    for (i = 0; i < q->count; i++) {
      Label *l = &q->labels[i];
      unsigned choices;
      if (i != l->alias) continue;
      choices = l->answer->size * q->card[d - 1];
      for (j = 0; j < l->width; j++) {
        spend(k);
        if (size > CLASS_LIMIT / choices) bound_error(k, bound.start);
        size *= choices;
      }
    }
    q->card[d] = size;
  }
  q->size = q->card[q->depth];
}

/* A cell appends its letter to the ordered child histories. Multiplication
 * in M makes this action independent of the children's representatives. */
unsigned generate(Quotient *q, Label *label, unsigned input, const unsigned *children) {
  unsigned i, word = 0;
  for (i = 0; i < label->arity; i++)
    word = q->monoid->product[word][q->states[children[i]]];
  return q->monoid->product[word][label->image[input]];
}

static void check_branch(Kernel *k, Operation *op, unsigned label, Value *branch,
                         unsigned input, const unsigned *children, unsigned rank,
                         int seen, Position at) {
  Label *l = &op->q->labels[label];
  unsigned j;
  if (l->input) branch = apply(k, branch, point(k, l->input, input), NULL);
  for (j = 0; j < l->arity; j++)
    branch = apply(k, branch, op->results[children[j]], NULL);
  if (branch->kind != POINT && branch->kind != SCALAR && branch->kind != STORED)
    refuse(k, at, "FOLD_RESPECT", "fold branch did not compute a concrete class",
           "make each specialized branch return a known finite value");
  if (seen && !convert(k, branch, op->results[rank]))
    refuse(k, at, "FOLD_RESPECT", "algebra does not descend to the quotient",
           "give the same finite result on every representative of a class");
  op->results[rank] = branch;
}

/* Least generated subalgebra. The first round visits only nullary labels.
 * Later rounds visit a tuple when its last child becomes available.
 * Fold replays the same order, so each child result is already known. */
void traverse(Kernel *k, Quotient *q, Operation *fold, Value **cases, Position at) {
  unsigned known = 0, previous = 0, before;
  if (!fold) memset(q->rank, ABSENT, sizeof(q->rank));
  do {
    unsigned i;
    before = known;
    for (i = 0; i < q->count; i++) {
      Label *l = &q->labels[i];
      unsigned input, j, t, tuples = 1;
      if (!l->arity && before) continue;
      for (j = 0; j < l->arity; j++) tuples *= before;
      for (input = 0; input < l->width; input++) {
        for (t = 0; t < tuples; t++) {
          unsigned children[ARITY_LIMIT], tmp = t, word, rank;
          int new_tuple = !l->arity;
          spend(k);
          for (j = 0; j < l->arity; j++) {
            spend(k);
            children[j] = tmp % before;
            tmp /= before;
            if (children[j] >= previous) new_tuple = 1;
          }
          if (!new_tuple) {
            /* Skip the old prefix of this run. The first digit varies fastest. */
            t += previous - children[0] - 1;
            continue;
          }
          word = generate(q, l, input, children);
          rank = q->rank[word];
          if (fold) {
            check_branch(k, fold, i, cases[i], input, children, rank, rank < known, at);
            if (rank == known) known++;
          } else if (rank == ABSENT) {
            q->states[known] = (unsigned char)word;
            q->rank[word] = (unsigned char)known++;
          }
        }
      }
    }
    previous = before;
  } while (known != before);
  if (!fold) q->size = known;
}

Term quotient(Kernel *k, Binding *env, Expr *e) {
  Quotient *q = storage(k, sizeof(*q));
  Span bound;
  Observer obs = observer(k, env, e, q, &bound);
  Relation *r;
  signature(k, env, e, q);
  if (!e->as.quot.dual) images(k, e, q, obs, bound);
  for (r = e->as.quot.relations; r; r = r->next) {
    if (q->monoid) {
      unsigned x = history(k, q, r->left);
      unsigned y = history(k, q, r->right);
      if (!equivalent(k, q->monoid, x, y)) relation_error(k, r->left->label.start);
    } else identify(k, q, r->left, r->right);
  }
  /* The unit context distinguishes distinct monoid images. Ranking images
   * is therefore exactly the two-sided quotient, including for non-onto h. */
  if (q->monoid) traverse(k, q, NULL, NULL, e->at.start);
  else test_tree(k, q, bound);
  q->type = node(k, FINITE);
  q->type->as.finite = q;
  return (Term){universe(k, 0), q->type};
}

int same_quotient(Kernel *k, Quotient *a, Quotient *b) {
  unsigned i;
  if (a->numeric || b->numeric) return same_numeric(k, a, b);
  if (a->count != b->count || a->depth != b->depth || a->size != b->size) return 0;
  if (a->monoid && (a->monoid->size != b->monoid->size ||
      memcmp(a->monoid->product, b->monoid->product, sizeof(a->monoid->product)))) return 0;
  for (i = 0; i < a->count; i++) {
    Label *x = &a->labels[i], *y = &b->labels[i];
    if (!same(k, x->name, y->name) || x->alias != y->alias || x->arity != y->arity ||
        !same_type(k, x->input, y->input) || !same_type(k, x->answer, y->answer)) return 0;
    if (a->monoid && memcmp(x->image, y->image, x->width)) return 0;
  }
  return 1;
}
