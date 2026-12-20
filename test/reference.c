/* Independent equations for the S6 fixture. No compiler headers, parser,
 * numeric runtime or generated results. Binary64 represents every dyadic
 * product exactly before rounding on the fixed grid. */
#include "coefficients.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UNIT 2048
#define LOW (-32768.0 / UNIT)
#define HIGH (32767.0 / UNIT)
#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))

typedef struct { double x[32]; } Vector;
enum Group { INPUT, ATTENTION, BLOCK, LOGITS, MEANS, PCA, PROBES, LABEL, GROUPS,
             PIECE_ID, LENGTH_ID, COMPLETION_ID, MATRIX, VOTES, COLUMN_A, ROW_B,
             PROBE_LOSS, REPRESENTATION_LOSS, PROBABILITY };
typedef struct {
  const char *name;
  enum Group group;
  unsigned width; /* zero for a scalar */
  Vector value;
} Sample;
typedef struct { Sample samples[64]; unsigned n; } Trace;

static int grid;
static unsigned saturated, exp_clips, norm_clips;

static void require(int ok, const char *reason) {
  if (!ok) {
    fprintf(stderr, "reference: %s\n", reason);
    exit(1);
  }
}

static double clamp(double x, double a, double b) {
  return x < a ? a : x > b ? b : x;
}

static double round_fx(double x) {
  double r;
  if (!grid) return x;
  r = nearbyint(x * UNIT) / UNIT;
  saturated += r < LOW || r > HIGH;
  return clamp(r, LOW, HIGH);
}

static double add(double a, double b) { return round_fx(a + b); }
static double mul(double a, double b) { return round_fx(a * b); }
static double sum4(const double *x) { return add(add(x[0], x[1]), add(x[2], x[3])); }

static Vector scaled(Vector x, double s) {
  unsigned i;
  for (i = 0; i < 4; i++) x.x[i] = mul(x.x[i], s);
  return x;
}

static Vector combine(Vector a, Vector b, int sign) {
  unsigned i;
  for (i = 0; i < 4; i++) a.x[i] = add(a.x[i], sign * b.x[i]);
  return a;
}

static double dot(Vector a, Vector b) {
  double p[4];
  unsigned i;
  for (i = 0; i < 4; i++) p[i] = mul(a.x[i], b.x[i]);
  return sum4(p);
}

static Vector project(enum Matrix m, Vector x) {
  Vector v = {{0}};
  const Coefficients *c = coefficients + m;
  unsigned i, j;
  for (j = 0; j < c->outputs; j++) {
    double p[8] = {0};
    for (i = 0; i < c->inputs; i++)
      p[i] = mul(c->ticks[j*c->inputs+i] / 64.0, x.x[i]);
    v.x[j] = add(sum4(p), sum4(p+4));
  }
  return v;
}

static double seed_at(unsigned i, double step) {
  return round_fx(1 / sqrt((i + 0.5) * step));
}

/* The unrounded run uses no reciprocal or exponential approximation. */
static double inv_root(double x) {
  double y, step;
  unsigned i;
  if (!grid) return 1 / sqrt(x);
  norm_clips += x < 1.0/64;
  x = clamp(x, 1.0/64, HIGH);
  step = x < 0.5 ? 1.0/64 : 0.5;
  y = seed_at((unsigned)(x / step), step);
  for (i = 0; i < 4; i++)
    y = mul(y, add(1.5, -round_fx(mul(mul(x, y), y) / 2)));
  return y;
}

static Vector rms(enum Matrix gain, Vector x) {
  unsigned i;
  x = scaled(x, inv_root(add(round_fx(dot(x, x) / 4), 1.0/UNIT)));
  for (i = 0; i < 4; i++) x.x[i] = mul(x.x[i], coefficients[gain].ticks[i] / 64.0);
  return x;
}

static double exp_neg(double x) {
  double base, r, rr;
  if (!grid) return exp(x);
  exp_clips += x < -4 || x > 0;
  x = clamp(x, -4, 0);
  base = floor(4*x) / 4;
  r = x - base;
  rr = mul(r, r);
  return mul(round_fx(exp(base)),
             add(1 + r, add(round_fx(rr / 2), round_fx(mul(rr, r) / 6))));
}

static Vector softmax(double a, double b) {
  double m = a > b ? a : b, x = exp_neg(add(a, -m)), y = exp_neg(add(b, -m));
  double s = add(x, y), r = 0.5;
  Vector v = {{0}};
  unsigned i;
  if (grid) {
    for (i = 0; i < 4; i++) r = mul(r, add(2, -mul(s, r)));
  } else r = 1 / s;
  v.x[0] = mul(x, r);
  v.x[1] = mul(y, r);
  return v;
}

static Vector rope(Vector x, unsigned pos) {
  unsigned i;
  for (i = 0; i < 4; i += 2) {
    double angle = pos / pow(10000.0, i / 4.0);
    double a = x.x[i], b = x.x[i+1];
    double s = round_fx(sin(angle)), c = round_fx(cos(angle));
    x.x[i] = add(mul(a, c), -mul(b, s));
    x.x[i+1] = add(mul(a, s), mul(b, c));
  }
  return x;
}

typedef struct {
  Vector embedding, norm, q, k, v, scores, mass, context, residual;
  Vector ffn_norm, gate, up, product, hidden, output, logits;
} Frame;

static void complete_frame(Frame *f) {
  unsigned i;
  f->ffn_norm = rms(FFN_GAIN, f->residual);
  f->gate = project(GATE, f->ffn_norm);
  f->up = project(UP, f->ffn_norm);
  for (i = 0; i < 8; i++) {
    double g = f->gate.x[i];
    f->product.x[i] = mul(mul(g, softmax(0, g).x[1]), f->up.x[i]);
  }
  f->hidden = combine(f->residual, project(DOWN, f->product), 1);
  f->output = rms(FINAL_GAIN, f->hidden);
  f->logits = project(HEAD, f->output);
}

static Frame with_offset(unsigned token, const Frame *past, const Vector *input) {
  Frame f = {0};
  unsigned i;
  for (i = 0; i < 4; i++) f.embedding.x[i] = coefficients[EMBEDDING].ticks[4*token+i] / 64.0;
  if (input) f.embedding = combine(f.embedding, *input, 1);
  f.norm = rms(ATTN_GAIN, f.embedding);
  f.q = rope(project(QUERY, f.norm), past != NULL);
  f.k = rope(project(KEY, f.norm), past != NULL);
  f.v = project(VALUE, f.norm);
  if (past) {
    f.scores.x[0] = round_fx(dot(f.q, past->k) / 2);
    f.scores.x[1] = round_fx(dot(f.q, f.k) / 2);
    f.mass = softmax(f.scores.x[0], f.scores.x[1]);
    f.context = combine(scaled(past->v, f.mass.x[0]), scaled(f.v, f.mass.x[1]), 1);
  } else f.context = f.v;
  f.residual = combine(f.embedding, project(MIX, f.context), 1);
  complete_frame(&f);
  return f;
}

static Frame forward(unsigned token, const Frame *past) {
  return with_offset(token, past, NULL);
}

static void record(Trace *t, const char *name, enum Group group, unsigned width, Vector v) {
  require(t->n < LENGTH(t->samples) && width <= LENGTH(v.x), "trace capacity");
  t->samples[t->n++] = (Sample){name, group, width, v};
}

static void scalar(Trace *t, const char *name, enum Group group, double x) {
  Vector v = {{0}};
  v.x[0] = x;
  record(t, name, group, 0, v);
}

/* The guest splits each lane into a band and a remainder to keep the
 * intermediate sums in range. Binary64 can sum the grid values exactly. */
static Vector mean(const Vector *h, unsigned n) {
  Vector result = {{0}};
  unsigned i, j;
  for (j = 0; j < 4; j++) {
    double total = 0;
    for (i = 0; i < n; i++) total += h[i].x[j];
    result.x[j] = round_fx(total / n);
  }
  return result;
}

/* Centered population covariance, applied without forming a dense matrix. */
static Vector power(Vector *d, Vector v) {
  Vector y[4];
  double norm;
  unsigned i;
  for (i = 0; i < 4; i++) y[i] = scaled(d[i], dot(d[i], v));
  v = mean(y, 4);
  norm = dot(v, v);
  return norm < 1.0/64 ? (Vector){{0}} : scaled(v, inv_root(norm));
}

static void read_set(Trace *t, Vector *h) {
  Vector positive = mean(h, 2), negative = mean(h+2, 2);
  Vector delta = combine(positive, negative, -1), center = mean(h, 4);
  Vector d[4], square[4] = {0}, variance, v = {{0}};
  unsigned i, j, pivot = 0;
  record(t, "positiveMean", MEANS, 4, positive);
  record(t, "negativeMean", MEANS, 4, negative);
  record(t, "delta", MEANS, 4, delta);
  record(t, "center", MEANS, 4, center);
  for (i = 0; i < 4; i++) {
    d[i] = combine(h[i], center, -1);
    for (j = 0; j < 4; j++) square[i].x[j] = mul(d[i].x[j], d[i].x[j]);
  }
  variance = mean(square, 4);
  for (i = 1; i < 4; i++) if (variance.x[i] > variance.x[pivot]) pivot = i;
  v.x[pivot] = 1;
  record(t, "variance", PCA, 4, variance);
  record(t, "seed", PCA, 4, v);
  for (i = 0; i < 5; i++) {
    v = power(d, v);
    if (!i) record(t, "stepOne", PCA, 4, v);
  }
  if (v.x[pivot] < 0) v = scaled(v, -1);
  record(t, "axis", PCA, 4, v);
  for (j = 0; j < 2; j++) {
    static const char *labels[2][4] = {
      {"redLabel", "goldLabel", "blueLabel", "inkLabel"},
      {"redPC", "goldPC", "bluePC", "inkPC"}
    };
    Vector scores = {{0}}, direction = j ? v : delta;
    double threshold = dot(direction, center);
    unsigned correct = 0;
    for (i = 0; i < 4; i++) scores.x[i] = dot(direction, h[i]);
    record(t, j ? "pcScores" : "scores", PROBES, 4, scores);
    scalar(t, j ? "pcCut" : "cut", PROBES, threshold);
    for (i = 0; i < 4; i++) {
      int vote = scores.x[i] > threshold;
      correct += vote == (i < 2);
      scalar(t, labels[j][i], LABEL, vote);
    }
    scalar(t, j ? "pcAccuracy" : "accuracy", PROBES, correct / 4.0);
  }
}

static void experiment(Trace *t, int use_grid) {
  static const char *ids[] = {"redId", "goldId", "blueId", "inkId"};
  static const char *hidden[] = {"redHidden", "goldHidden", "blueHidden", "inkHidden"};
  static const char *logits[] = {"redLogits", "goldLogits", "blueLogits", "inkLogits"};
  Frame bos, gray, f;
  Vector h[4];
  unsigned i;
  grid = use_grid;
  scalar(t, "prefix", INPUT, 1);
  for (i = 0; i < 4; i++) scalar(t, ids[i], INPUT, 3+i);
  scalar(t, "grayId", INPUT, 7);
  bos = forward(1, NULL);
  record(t, "firstEmbedding", ATTENTION, 4, bos.embedding);
  record(t, "firstNorm", ATTENTION, 4, bos.norm);
  record(t, "firstKey", ATTENTION, 4, bos.k);
  record(t, "firstValue", ATTENTION, 4, bos.v);
  record(t, "firstHidden", BLOCK, 4, bos.hidden);
  record(t, "firstLogits", LOGITS, 8, bos.logits);
  for (i = 0; i < 4; i++) {
    f = forward(3+i, &bos);
    if (!i) {
      record(t, "redEmbedding", ATTENTION, 4, f.embedding);
      record(t, "redNorm", ATTENTION, 4, f.norm);
      record(t, "redQuery", ATTENTION, 4, f.q);
      record(t, "redKey", ATTENTION, 4, f.k);
      record(t, "redValue", ATTENTION, 4, f.v);
      record(t, "redScores", ATTENTION, 2, f.scores);
      record(t, "redMass", ATTENTION, 2, f.mass);
      record(t, "redContext", ATTENTION, 4, f.context);
      record(t, "redResidual", BLOCK, 4, f.residual);
      record(t, "redFfnNorm", BLOCK, 4, f.ffn_norm);
      record(t, "redGate", BLOCK, 8, f.gate);
      record(t, "redUp", BLOCK, 8, f.up);
      record(t, "redProduct", BLOCK, 8, f.product);
      record(t, "redOutput", BLOCK, 4, f.output);
    }
    h[i] = f.hidden;
    record(t, hidden[i], BLOCK, 4, f.hidden);
    record(t, logits[i], LOGITS, 8, f.logits);
  }
  gray = forward(7, NULL);
  f = forward(3, &gray);
  record(t, "alternateHidden", BLOCK, 4, f.hidden);
  record(t, "alternateLogits", LOGITS, 8, f.logits);
  read_set(t, h);
}

static void emit(FILE *f, const Trace *t) {
  unsigned i, j;
  fputs("{\"schema\":\"tiller-run-v1\",\"ok\":true,\"trace\":[", f);
  for (i = 0; i < t->n; i++) {
    const Sample *s = t->samples+i;
    fprintf(f, "%s{\"name\":\"%s\",", i ? "," : "", s->name);
    if (s->group == INPUT || s->group == LABEL || s->group == PIECE_ID || s->group == VOTES ||
        s->group == LENGTH_ID || s->group == COMPLETION_ID)
      fprintf(f, "\"kind\":\"%s\",\"size\":%u,\"rank\":%u}",
              s->group == INPUT ? "axis" : "class", s->group == LENGTH_ID ? 3 :
              s->group == COMPLETION_ID ? 192 : s->group == LABEL ? 2 :
              s->group == VOTES ? 16 : 8,
              (unsigned)s->value.x[0]);
    else {
      fputs("\"bits\":16,\"scale\":11,\"shape\":[", f);
      if (s->group == MATRIX) fprintf(f, "%u,4", s->width / 4);
      else if (s->group == COLUMN_A) fputs("4,1", f);
      else if (s->group == ROW_B) fputs("1,4", f);
      else if (s->width) fprintf(f, "%u", s->width);
      fputs("],\"raw\":[", f);
      for (j = 0; j < (s->width ? s->width : 1); j++)
        fprintf(f, "%s%d", j ? "," : "", (int)(s->value.x[j]*UNIT));
      fputs("]}", f);
    }
  }
  fputs("],\"diagnostics\":[]}\n", f);
}

static void fixtures(const Trace *t) {
  unsigned i, j;
  for (i = 0; i < t->n; i++) {
    const Sample *s = t->samples+i;
    int factor = s->group == INPUT || s->group == LABEL ? 1 : UNIT;
    printf("%s", s->name);
    for (j = 0; j < (s->width ? s->width : 1); j++)
      printf(" %d", (int)(s->value.x[j] * factor));
    putchar('\n');
  }
  for (j = 0; j < 2; j++) {
    printf("root%s", j ? "Large" : "Small");
    for (i = 0; i < 32; i++) printf(" %d", (int)(seed_at(i, j ? 0.5 : 1.0/64)*UNIT));
    putchar('\n');
  }
  printf("exp");
  for (i = 0; i <= 16; i++) printf(" %d", (int)(round_fx(exp(i/4.0-4))*UNIT));
  putchar('\n');
}

static void compare(const Trace *fixed, const Trace *exact) {
  static const char *names[] = {
    "input", "attention", "block", "logits", "means", "pca", "probes", "labels"
  };
  double peak[GROUPS] = {0}, clipped[GROUPS] = {0};
  unsigned count[GROUPS] = {0}, outside = 0, i, j;
  require(fixed->n == exact->n, "sample count");
  for (i = 0; i < fixed->n; i++) {
    const Sample *s = fixed->samples+i, *r = exact->samples+i;
    enum Group g = s->group;
    require(s->width == r->width && !strcmp(s->name, r->name) && g == r->group, "trace order");
    for (j = 0; j < (s->width ? s->width : 1); j++) {
      double x = s->value.x[j], y = r->value.x[j];
      double d = fabs(x-y), c = fabs(x-clamp(y, LOW, HIGH));
      require(isfinite(x) && isfinite(y), "nonfinite reference");
      if (d > peak[g]) peak[g] = d;
      if (c > clipped[g]) clipped[g] = c;
      outside += y < LOW || y > HIGH;
      count[g]++;
    }
  }
  for (i = 0; i < GROUPS; i++)
    printf("  %s n=%u max_abs=%.10g max_after_clamp=%.10g\n",
           names[i], count[i], peak[i], clipped[i]);
  printf("reference: %u observations, saturated=%u outside=%u exp_clips=%u norm_clips=%u\n",
         fixed->n, saturated, outside, exp_clips, norm_clips);
  require(!saturated && !outside && !exp_clips && !norm_clips, "unexpected clipping");
  require(peak[INPUT] == 0 && peak[LABEL] == 0, "input or label mismatch");
  require(count[INPUT] == 6 && count[LABEL] == 8 && count[ATTENTION] == 44 &&
          count[BLOCK] == 60 && count[LOGITS] == 48 && count[MEANS] == 16 &&
          count[PCA] == 16 && count[PROBES] == 12, "observation coverage");
  require(peak[ATTENTION] < 0.001 && peak[BLOCK] < 0.002 && peak[LOGITS] < 0.003 &&
          peak[MEANS] < 0.001 && peak[PCA] < 0.001 && peak[PROBES] < 0.002,
          "fixture error budget");
}

static void check_means(void) {
  Vector high = {{8, 12, HIGH, LOW}}, near = {{16385.0/UNIT, 20483.0/UNIT, 32766.0/UNIT, -32767.0/UNIT}};
  Vector repeated[4] = {high, high, high, high}, mixed[4] = {high, near, near, near};
  Vector center, pair, quarter;
  const int pair_raw[] = {16384, 22530, 32766, -32768};
  const int mixed_raw[] = {16385, 21506, 32766, -32767};
  unsigned j;
  grid = 1;
  center = mean(repeated, 4);
  pair = mean(mixed, 2);
  quarter = mean(mixed, 4);
  for (j = 0; j < 4; j++) {
    require(center.x[j] == high.x[j], "constant cloud mean");
    require(pair.x[j]*UNIT == pair_raw[j] && quarter.x[j]*UNIT == mixed_raw[j], "rounded means");
  }
}

static void stress(void) {
  Vector x = {{4,4,4,4}}, y = {{2,2,2,2}}, weights;
  double real, fixed, raw, limited;
  grid = 0;
  real = dot(x, y);
  grid = 1;
  saturated = exp_clips = norm_clips = 0;
  fixed = dot(x, y);
  raw = fabs(fixed-real);
  limited = fabs(fixed-clamp(real, LOW, HIGH));
  weights = softmax(-16, 0);
  printf("stress: dot=%d saturated=%u max_abs=%.10g max_after_clamp=%.10g "
         "mass=[%d,%d] exp_clips=%u\n", (int)(UNIT*fixed), saturated, raw, limited,
         (int)(UNIT*weights.x[0]), (int)(UNIT*weights.x[1]), exp_clips);
  require(real == 32 && fixed == HIGH && saturated == 3 && limited == 0, "saturation control");
  require(exp_clips == 1 && weights.x[0] == 37.0/UNIT && weights.x[1] == 2011.0/UNIT,
          "table clipping control");
}

static void recorded(const Trace *fixed, const char *file) {
  FILE *actual = tmpfile(), *expected = fopen(file, "rb");
  int c;
  require(actual && expected, "open trace comparison");
  emit(actual, fixed);
  require(!fflush(actual) && !fseek(actual, 0, SEEK_SET), "rewind trace");
  do {
    c = fgetc(expected);
    require(c == fgetc(actual), file);
  } while (c != EOF);
  require(!ferror(actual) && !ferror(expected), "read trace");
  require(!fclose(actual) && !fclose(expected), "close trace");
}

static void pair_rows(Trace *t, int use_grid) {
  static char ids[64][4];
  unsigned p, q;
  grid = use_grid;
  for (p = 0; p < 8; p++) {
    Frame first = forward(p, NULL);
    for (q = 0; q < 8; q++) {
      Frame next = forward(q, &first);
      char *id = ids[8*p+q];
      snprintf(id, 4, "p%u%u", p, q);
      record(t, id, LOGITS, 8, next.logits);
    }
  }
}

static void all_pairs(int print) {
  Trace fixed = {0}, exact = {0};
  unsigned i, j, outside = 0;
  double peak = 0, after = 0;
  saturated = exp_clips = norm_clips = 0;
  pair_rows(&fixed, 1);
  if (print) {
    emit(stdout, &fixed);
    return;
  }
  recorded(&fixed, "test/s6/pairs.run.json");
  pair_rows(&exact, 0);
  require(fixed.n == 64 && exact.n == 64, "pair coverage");
  for (i = 0; i < 64; i++) {
    for (j = 0; j < 8; j++) {
      double x = fixed.samples[i].value.x[j], y = exact.samples[i].value.x[j];
      double d = fabs(x-y), c = fabs(x-clamp(y, LOW, HIGH));
      require(isfinite(x) && isfinite(y), "nonfinite pair logit");
      if (d > peak) peak = d;
      if (c > after) after = c;
      outside += y < LOW || y > HIGH;
    }
  }
  printf("pairs: 512 logits max_abs=%.10g max_after_clamp=%.10g "
         "saturated=%u outside=%u exp_clips=%u norm_clips=%u\n",
         peak, after, saturated, outside, exp_clips, norm_clips);
  require(peak < 0.004 && !saturated && !outside && !exp_clips && !norm_clips, "all pairs");
}

/* Control and decoding. Scan logits left to right, independently of
 * the guest's tournament. Stop computing immediately at end of sequence. */
static unsigned argmax(Vector scores) {
  unsigned i, best = 0;
  for (i = 1; i < 8; i++) if (scores.x[i] > scores.x[best]) best = i;
  return best;
}

typedef struct { unsigned piece[2], length; } Completion;

static Completion decode(int p, unsigned q) {
  Completion out = {{2, 2}, 0};
  while (q != 2 && out.length < 2) {
    Frame past, now;
    if (p >= 0) past = forward((unsigned)p, NULL);
    now = forward(q, p < 0 ? NULL : &past);
    p = (int)q;
    q = argmax(now.logits);
    out.piece[out.length++] = q;
  }
  return out;
}

static void generations(Trace *t, int pairs) {
  static char names[64][4];
  unsigned i;
  for (i = 0; i < (pairs ? 64u : 8u); i++) {
    Completion c = decode(pairs ? (int)(i/8) : -1, i%8);
    if (pairs) snprintf(names[i], 4, "g%u%u", i/8, i%8);
    else snprintf(names[i], 4, "g%u", i);
    scalar(t, names[i], COMPLETION_ID, c.piece[0] + 8*c.piece[1] + 64*c.length);
  }
}

static void steering(Trace *t) {
  Frame p = forward(1, NULL), red = forward(3, &p), blue = forward(5, &p);
  Vector direction = combine(red.hidden, blue.hidden, -1);
  Vector offset = scaled(direction, 0.5);
  Frame early = with_offset(5, &p, &offset);
  Vector after = combine(blue.hidden, offset, 1);
  Vector scores = project(HEAD, rms(FINAL_GAIN, after));
  Completion c = decode(1, 5);
  record(t, "direction", BLOCK, 4, direction);
  record(t, "beforeBlock", BLOCK, 4, early.hidden);
  record(t, "afterBlock", BLOCK, 4, after);
  record(t, "baseline", LOGITS, 8, blue.logits);
  record(t, "earlyScores", LOGITS, 8, early.logits);
  record(t, "steered", LOGITS, 8, scores);
  scalar(t, "beforeToken", PIECE_ID, argmax(blue.logits));
  scalar(t, "afterToken", PIECE_ID, argmax(scores));
  scalar(t, "nextPiece", PIECE_ID, c.piece[0]);
  scalar(t, "following", PIECE_ID, c.piece[1]);
  scalar(t, "outputLength", LENGTH_ID, c.length);
}

/* Compute W - r (r^T W) column by column in the GGUF layout. */
static Vector clean_matrix(enum Matrix id, Vector r) {
  const Coefficients *m = &coefficients[id];
  Vector out = {{0}};
  unsigned i, j;
  for (i = 0; i < m->inputs; i++) {
    Vector col = {{0}};
    for (j = 0; j < 4; j++) col.x[j] = m->ticks[i+j*m->inputs] / 64.0;
    col = combine(col, scaled(r, dot(r, col)), -1);
    for (j = 0; j < 4; j++) out.x[i+j*m->inputs] = col.x[j];
  }
  return out;
}

static void unit_direction(Trace *t) {
  Frame p = forward(1, NULL), red = forward(3, &p);
  Vector r = {{0.5, -0.5, 0.5, 0.5}};
  Vector along = scaled(r, dot(r, red.hidden));
  Vector residual = combine(red.hidden, along, -1);
  record(t, "projection", BLOCK, 4, along);
  record(t, "residual", BLOCK, 4, residual);
  scalar(t, "remaining", PROBES, dot(r, residual));
  record(t, "cleanMix", MATRIX, 16, clean_matrix(MIX, r));
  record(t, "cleanDown", MATRIX, 32, clean_matrix(DOWN, r));
}

static void boundaries(Trace *t) {
  Vector h = {{1, 2, -1, 3}}, r = {{0, 1}}, gap = {{1, 0, -1, 3}};
  Vector extreme = {{HIGH, LOW, 1.0/UNIT, -3.0/UNIT}};
  Vector v = {{1, -1, 1.0/UNIT, -3.0/UNIT}};
  Vector change = combine(h, r, -1), parallel = scaled(r, dot(h, r));
  record(t, "added", BLOCK, 4, change);
  record(t, "onPositive", BLOCK, 4, dot(h, r) > 0 ? change : h);
  record(t, "onNegative", BLOCK, 4, -dot(h, r) > 0 ? change : h);
  record(t, "onTie", BLOCK, 4, dot(gap, r) > 0 ? combine(gap, r, -1) : gap);
  record(t, "along", BLOCK, 4, parallel);
  record(t, "removed", BLOCK, 4, combine(h, parallel, -1));
  record(t, "clipped", BLOCK, 4, combine(extreme, scaled(v, 0.5), 1));
}

static void one_token(Trace *t) {
  Vector v = {{0.5, -0.5, 0.5, 0.5}};
  Frame first = forward(1, NULL), early = with_offset(1, NULL, &v);
  Vector last = combine(first.hidden, v, 1);
  record(t, "before", LOGITS, 8, early.logits);
  record(t, "after", LOGITS, 8, project(HEAD, rms(FINAL_GAIN, last)));
}

static void singles(Trace *t) { generations(t, 0); }
static void continuations(Trace *t) { generations(t, 1); }

static void s7_traces(const char *selection) {
  static const struct {
    const char *name, *path;
    void (*run)(Trace *);
    double limit;
    unsigned clips;
  } cases[] = {
    {"steer", "examples/control.run.json", steering, 0.003, 0},
    {"unit", "test/s7/unit.run.json", unit_direction, 0.001, 0},
    {"one", "test/s7/one.run.json", one_token, 0.004, 0},
    {"control", "test/s7/control.run.json", boundaries, 0.51, 2},
    {"single", "test/s7/single.run.json", singles, 0, 0},
    {"pairs", "test/s7/pairs.run.json", continuations, 0, 0}
  };
  unsigned n;
  for (n = 0; n < LENGTH(cases); n++) {
    Trace fx = {0}, real = {0};
    double peak = 0, clipped = 0;
    unsigned i, j, lanes = 0, ranks = 0, outside = 0;
    if (selection && strcmp(selection, cases[n].name)) continue;
    saturated = exp_clips = norm_clips = 0;
    grid = 1;
    cases[n].run(&fx);
    if (selection) {
      emit(stdout, &fx);
      return;
    }
    recorded(&fx, cases[n].path);
    grid = 0;
    cases[n].run(&real);
    require(fx.n == real.n, "S7 reference length");
    for (i = 0; i < fx.n; i++) {
      Sample *s = &fx.samples[i], *r = &real.samples[i];
      if (s->group == PIECE_ID || s->group == LENGTH_ID || s->group == COMPLETION_ID) {
        require(s->value.x[0] == r->value.x[0], s->name);
        ranks++;
        continue;
      }
      for (j = 0; j < (s->width ? s->width : 1); j++) {
        double x = s->value.x[j], y = r->value.x[j];
        require(isfinite(x) && isfinite(y), "S7 finite observations");
        if (fabs(x-y) > peak) peak = fabs(x-y);
        if (fabs(x-clamp(y, LOW, HIGH)) > clipped) clipped = fabs(x-clamp(y, LOW, HIGH));
        outside += y < LOW || y > HIGH;
        lanes++;
      }
    }
    printf("s7 %s: lanes=%u ranks=%u max_abs=%.12g max_after_clamp=%.12g "
           "saturated=%u outside=%u exp_clips=%u norm_clips=%u\n",
           cases[n].name, lanes, ranks, peak, clipped, saturated, outside, exp_clips, norm_clips);
    require(peak <= cases[n].limit && saturated == cases[n].clips && outside == cases[n].clips &&
            !exp_clips && !norm_clips, cases[n].name);
    if (outside) require(peak == 0.5 && clipped == 0.5/UNIT, "clipped offset and half ticks");
  }
  require(!selection, "unknown S7 trace");
}

/* Independent closed-form gradients. The only link with the checked
 * programs is the common coefficient specification and the output trace. */
static unsigned loss_clips;

static double logistic(double z) { return 1.0 / (1.0 + exp(-z)); }

static void learning_knots(void) {
  unsigned i, t;
  for (t = 0; t < 2; t++) {
    for (i = 0; i < 32; i++) {
      double z = ((int)i - 26) / 16.0;
      printf("%s%d", i ? ", " : "", (int)nearbyint(UNIT*(t ? logistic(z) : log1p(exp(z)))));
    }
    putchar('\n');
  }
}

static double probe_loss(const Frame *data, Vector w, Vector *grad) {
  unsigned i;
  double loss[4];
  *grad = (Vector){{0}};
  for (i = 0; i < 4; i++) {
    double sign = i < 2 ? -1 : 1;
    double z = sign*dot(w, data[i].hidden), slope;
    int clipped = z < -26.0/16 || z > 5.0/16;
    if (grid) {
      loss_clips += clipped;
      z = clamp(floor(16*z), -26, 5) / 16;
    }
    loss[i] = round_fx(log1p(exp(z)));
    slope = grid && clipped ? 0 : round_fx(round_fx(logistic(z)) / 4);
    *grad = combine(*grad, scaled(data[i].hidden, sign*slope), 1);
  }
  return round_fx(sum4(loss) / 4);
}

static double representation_loss(const Frame *data, Vector target, Vector a, Vector b,
                                  Vector *da, Vector *db) {
  double errors[4];
  unsigned i, j;
  *da = *db = (Vector){{0}};
  for (i = 0; i < 4; i++) {
    const Frame *f = data+i;
    double z = dot(a, f->context);
    Vector aim = i < 2 ? combine(f->residual, target, 1) : f->residual;
    Vector e = combine(combine(f->residual, scaled(b, z), 1), aim, -1);
    errors[i] = dot(e, e);
    /* Two edges into each square, each with upstream sensitivity 1/8. */
    for (j = 0; j < 4; j++) e.x[j] = 2*round_fx(e.x[j] / 8);
    *db = combine(*db, scaled(e, z), 1);
    *da = combine(*da, scaled(f->context, dot(e, b)), 1);
  }
  return round_fx(sum4(errors) / 8);
}

static void training_trace(Trace *t, int use_grid) {
  Vector w = {{0}}, a = {{0.5,0.5,-0.5,0.5}}, b = {{0}}, delta, dw, da, db;
  Vector p = {{0}}, q = {{0}}, probability = {{0}}, after = {{0}}, votes = {{0}}, adapted = {{0}};
  Vector residuals[4], first_gradient = {{0}}, first_adapter = {{0}};
  Frame past, data[4];
  unsigned i, step;
  grid = use_grid;
  saturated = exp_clips = norm_clips = loss_clips = 0;
  past = forward(1, NULL);
  for (i = 0; i < 4; i++) {
    data[i] = forward(3+i, &past);
    residuals[i] = data[i].residual;
  }
  delta = scaled(combine(mean(residuals, 2), mean(residuals+2, 2), -1), 0.25);
  for (step = 0; step <= 4; step++) {
    p.x[step] = probe_loss(data, w, &dw);
    q.x[step] = representation_loss(data, delta, a, b, &da, &db);
    if (!step) {
      first_gradient = dw;
      first_adapter = db;
    }
    if (step < 4) {
      w = combine(w, scaled(dw, 0.5), -1);
      a = combine(a, da, -1);
      b = combine(b, db, -1);
    }
  }
  record(t, "probeLosses", PROBE_LOSS, 5, p);
  record(t, "firstProbeGradient", PROBES, 4, first_gradient);
  record(t, "probeWeights", PROBES, 4, w);
  record(t, "targetShift", BLOCK, 4, delta);
  record(t, "representationLosses", REPRESENTATION_LOSS, 5, q);
  record(t, "firstBGradient", BLOCK, 4, first_adapter);
  record(t, "adapterA", COLUMN_A, 4, a);
  record(t, "adapterB", ROW_B, 4, b);
  for (i = 0; i < 4; i++) {
    Frame *f = data+i;
    Vector change = scaled(b, dot(a, f->context));
    Vector residual = combine(f->residual, change, 1);
    Frame changed = {0};
    double score = dot(w, f->hidden), adjusted;
    changed.residual = residual;
    complete_frame(&changed);
    adjusted = dot(w, changed.hidden);
    probability.x[i] = softmax(0, score).x[1];
    after.x[i] = softmax(0, adjusted).x[1];
    if (score > 0) votes.x[0] += 1u << i;
    if (adjusted > 0) adapted.x[0] += 1u << i;
    if (!i) {
      record(t, "redContext", BLOCK, 4, f->context);
      record(t, "redUpdate", BLOCK, 4, change);
      record(t, "adaptedRed", BLOCK, 4, changed.hidden);
      record(t, "adaptedLogits", LOGITS, 8, changed.logits);
    }
  }
  record(t, "probabilities", PROBABILITY, 4, probability);
  record(t, "predictions", VOTES, 1, votes);
  record(t, "adaptedProbabilities", PROBABILITY, 4, after);
  record(t, "adaptedPredictions", VOTES, 1, adapted);
}

static void check_training(void) {
  Trace fixed = {0}, exact = {0};
  unsigned i, j, lanes = 0, outside = 0;
  double peak = 0, losses = 0, representation = 0, prediction = 0;
  training_trace(&exact, 0);
  training_trace(&fixed, 1);
  recorded(&fixed, "examples/train.run.json");
  require(fixed.n == exact.n && fixed.n == 16, "training trace length");
  for (i = 0; i < fixed.n; i++) {
    Sample *a = fixed.samples+i, *b = exact.samples+i;
    require(a->group == b->group && a->width == b->width && !strcmp(a->name, b->name),
            "training trace order and types");
    if (a->group == VOTES) {
      require(a->value.x[0] == 3 && b->value.x[0] == 3, "classification on four examples");
      continue;
    }
    for (j = 0; j < a->width; j++) {
      double x = a->value.x[j], y = b->value.x[j], error = fabs(x-y);
      require(isfinite(x) && isfinite(y), "finite training observation");
      outside += y < LOW || y > HIGH;
      lanes++;
      if (a->group == PROBE_LOSS || a->group == REPRESENTATION_LOSS) {
        if (j) require(x < a->value.x[j-1] && y < b->value.x[j-1], "descent");
        if (a->group == PROBE_LOSS) losses = fmax(losses, error);
        else representation = fmax(representation, error);
      } else if (a->group == PROBABILITY) prediction = fmax(prediction, error);
      else peak = fmax(peak, error);
    }
  }
  printf("s8 training: lanes=%u probe_loss=%.12g representation_loss=%.12g "
         "probability=%.12g other=%.12g saturated=%u outside=%u "
         "loss_clips=%u exp_clips=%u norm_clips=%u\n",
         lanes, losses, representation, prediction, peak, saturated, outside, loss_clips,
         exp_clips, norm_clips);
  require(lanes == 62, "training lane count");
  require(!saturated && !outside && !loss_clips && !exp_clips && !norm_clips,
          "training range");
  require(losses < 0.035 && representation < 0.002 && prediction < 0.01 && peak < 0.03,
          "training reference errors");
}

int main(int argc, char **argv) {
  Trace fixed = {0}, exact = {0};
  if (argc == 2 && !strcmp(argv[1], "--knots")) {
    learning_knots();
    return fflush(stdout) || ferror(stdout);
  }
  if (argc == 2 && !strcmp(argv[1], "--training")) {
    training_trace(&fixed, 1);
    emit(stdout, &fixed);
    return fflush(stdout) || ferror(stdout);
  }
  saturated = exp_clips = norm_clips = 0;
  experiment(&fixed, 1);
  if (argc == 2 && !strcmp(argv[1], "--fixtures")) fixtures(&fixed);
  else if (argc == 2 && !strcmp(argv[1], "--record")) emit(stdout, &fixed);
  else if (argc == 2 && !strcmp(argv[1], "--pairs")) all_pairs(1);
  else if (argc == 3 && !strcmp(argv[1], "--s7")) s7_traces(argv[2]);
  else {
    require(argc == 1, "usage: reference [--record | --fixtures | --pairs | --s7 GROUP | --knots | --training]");
    experiment(&exact, 0);
    recorded(&fixed, "test/s6/forward.run.json");
    compare(&fixed, &exact);
    check_means();
    stress();
    all_pairs(0);
    s7_traces(NULL);
    check_training();
  }
  return fflush(stdout) || ferror(stdout) ? 1 : 0;
}
