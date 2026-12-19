#include "finite.h"
#include <string.h>

void bound_error(Kernel *k, Position at) {
  refuse(k, at, "FINITE_BOUND", "finite construction exceeds its bounds",
         "check the numeric bounds and reduce the carrier, arity or depth");
}

void observation_error(Kernel *k, Position at) {
  refuse(k, at, "OBSERVATION", "invalid observation",
         "check the observer kind, bounds and each generator image");
}

/* The lexer has checked digits. Stop before multiplying an oversized
 * prefix. An absent span is never interpreted as the number zero. */
unsigned numeral(Kernel *k, Span number, unsigned max) {
  size_t i = number.start.offset;
  unsigned n = 0;
  const char *s = k->program->source;
  if (i >= number.end || (s[i] == '0' && i + 1 != number.end))
    bound_error(k, number.start);
  for (; i < number.end; i++) {
    unsigned d = (unsigned)(s[i] - '0');
    spend(k);
    if (d > max || n > (max - d) / 10) bound_error(k, number.start);
    n = n * 10 + d;
  }
  return n;
}

Observer observer_name(Kernel *k, Span name) {
  static const char *names[] = {"", "Tags", "Cyclic", "Sat", "Last", "Depth"};
  unsigned i;
  size_t n = name.end - name.start.offset;
  for (i = TAGS; i <= DEPTH; i++)
    if (n == strlen(names[i]) &&
        !memcmp(k->program->source + name.start.offset, names[i], n)) return (Observer)i;
  return NAMED;
}

static void bad_table(Kernel *k, Position at) {
  refuse(k, at, "MONOID_TABLE", "invalid multiplication table",
         "give a nonempty square table with entries inside its carrier");
}

static void bad_law(Kernel *k, Position at) {
  refuse(k, at, "MONOID_LAW", "multiplication is not a monoid",
         "check associativity and the two unit laws for element 0");
}

/* The same validation applies to literal tables and generated ones.
 * Check closure before any product is used as an index. */
static Monoid *validate(Kernel *k, Monoid *m, Position at) {
  unsigned i, j, h;
  for (i = 0; i < m->size; i++) {
    for (j = 0; j < m->size; j++) {
      spend(k);
      if (m->product[i][j] >= m->size) bad_table(k, at);
    }
    if (m->product[0][i] != i || m->product[i][0] != i) bad_law(k, at);
  }
  for (i = 0; i < m->size; i++)
    for (j = 0; j < m->size; j++)
      for (h = 0; h < m->size; h++) {
        spend(k);
        if (m->product[m->product[i][j]][h] != m->product[i][m->product[j][h]])
          bad_law(k, at);
      }
  return m;
}

Monoid *table_monoid(Kernel *k, Definition *d) {
  Monoid *m = storage(k, sizeof(*m));
  Row *r;
  unsigned i = 0;
  for (r = d->rows; r; r = r->next)
    if (++m->size > MONOID_LIMIT) bound_error(k, d->name.start);
  if (!m->size) bad_table(k, d->name.start);
  for (r = d->rows; r; r = r->next) {
    Number *entry;
    unsigned j = 0;
    for (entry = r->entries; entry; entry = entry->next) {
      unsigned n = numeral(k, entry->at, MONOID_LIMIT);
      if (j == m->size || n >= m->size) bad_table(k, entry->at.start);
      m->product[i][j++] = (unsigned char)n;
    }
    if (j != m->size) bad_table(k, d->name.start);
    i++;
  }
  /* The whole table is its interface. An unchanged checked table needs
   * only bounded decoding, not another cubic associativity proof. */
  return k->reuse_table ? m : validate(k, m, d->name.start);
}

/* Shortlex numbering: the empty word is 0 and snoc(w,a) is w*V+a+1.
 * Read from the right, stopping as soon as the suffix is full. */
static unsigned suffix(Kernel *k, unsigned x, unsigned y, unsigned limit, unsigned v) {
  unsigned letters[MONOID_LIMIT], n = 0, word = 0;
  while (n < limit && (x || y)) {
    unsigned *last = y ? &y : &x;
    spend(k);
    letters[n++] = (*last - 1) % v;
    *last = (*last - 1) / v;
  }
  while (n) word = v * word + letters[--n] + 1;
  return word;
}

Monoid *recipe(Kernel *k, Observer kind, unsigned n, unsigned alphabet, Position at) {
  Monoid *m = storage(k, sizeof(*m));
  unsigned i, j;
  if (kind == LAST) {
    m->size = 1;
    for (i = 0; i < n; i++) {
      if (!alphabet || m->size > (MONOID_LIMIT - 1) / alphabet) bound_error(k, at);
      m->size = 1 + alphabet * m->size;
    }
  } else {
    if (n > MONOID_LIMIT || (kind == SAT && n == MONOID_LIMIT)) bound_error(k, at);
    m->size = n + (kind == SAT);
  }
  if (!m->size) bound_error(k, at);
  for (i = 0; i < m->size; i++)
    for (j = 0; j < m->size; j++) {
      unsigned z = i + j;
      spend(k);
      if (kind == LAST) z = suffix(k, i, j, n, alphabet);
      else if (kind == SAT) z = z > n ? n : z;
      else z %= m->size;
      m->product[i][j] = (unsigned char)z;
    }
  return validate(k, m, at);
}

/* The arrow (left, x, right) in Tw(M) has this target. Both legs range
 * over M itself, even if the observation reaches a proper submonoid. */
unsigned action(const Monoid *m, unsigned left, unsigned x, unsigned right) {
  return m->product[m->product[left][x]][right];
}

int equivalent(Kernel *k, const Monoid *m, unsigned x, unsigned y) {
  unsigned u, v;
  for (u = 0; u < m->size; u++)
    for (v = 0; v < m->size; v++) {
      spend(k);
      if (action(m, u, x, v) != action(m, u, y, v)) return 0;
    }
  return 1;
}
