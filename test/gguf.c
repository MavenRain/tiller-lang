/* Black-box v3 reader tests. Binary32 is read by memcpy into a host float.
 * The half reference uses the independent arithmetic definition of binary16.
 * No numeric routines from langc determine an expected answer. */
#include "../src/gguf.h"
#include "writer.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned rejected, decoded;

static void require(int ok, const char *reason) {
  if (!ok) {
    fprintf(stderr, "gguf oracle: %s\n", reason);
    exit(1);
  }
}

static void inspect(const Fixture *f, size_t length, ModelIssue issue, const char *label) {
  Model model = {0};
  ModelIssue result = gguf_parse(&model, f->bytes, length);
  if (result != issue) {
    fprintf(stderr, "gguf oracle: %s (length %zu) got %d expected %d\n",
            label, length, (int)result, (int)issue);
    exit(1);
  }
  if (issue != MODEL_OK) rejected++;
  gguf_free(&model);
}

static void corrupt(Fixture f, size_t offset, uint64_t value, unsigned width,
                    ModelIssue issue, const char *what) {
  write_number(&f, offset, value, width);
  inspect(&f, f.length, issue, what);
}

#define BAD(at, value, width) corrupt(f, (at), (value), (width), MODEL_FORMAT, #at)
#define FLOAT(at, value, width) corrupt(f, (at), (value), (width), MODEL_NONFINITE, #at)

static void malformed(void) {
  Fixture f, copy;
  size_t i;
  tiny_model(&f, 0);
  inspect(&f, f.length, MODEL_OK, "default alignment");
  tiny_model(&f, 64);
  inspect(&f, f.length, MODEL_OK, "explicit alignment");
  for (i = 0; i < f.length; i++) inspect(&f, i, MODEL_FORMAT, "prefix");
  BAD(0, 0, 4);
  BAD(4, 2, 4);
  BAD(4, 0x03000000, 4);
  BAD(8, UINT64_MAX, 8);
  BAD(16, UINT64_MAX, 8);
  BAD(24, UINT64_MAX, 8);
  BAD(f.align_type, 5, 4);
  BAD(f.alignment, 0, 4);
  BAD(f.alignment, 7, 4);
  BAD(f.alignment, 24, 4);
  BAD(f.alignment, 0xfffffff8u, 4);
  BAD(f.key, 0, 8);
  BAD(f.key + 8, '.', 1);
  BAD(f.key + 8, 128, 1);
  BAD(f.key + 8, 'X', 1);
  BAD(f.boolean, 2, 1);
  BAD(f.boolean - 4, 13, 4);
  BAD(f.text, UINT64_MAX, 8);
  BAD(f.text + 8, 0xff, 1);
  BAD(f.text + 8, 0x80c0, 2);
  BAD(f.text + 8, 0x80a0ed, 3);
  BAD(f.text + 8, 0x808090f4, 4);
  BAD(f.array, 99, 4);
  BAD(f.array + 4, UINT64_MAX, 8);
  BAD(f.nested, 99, 4);
  BAD(f.nested + 4, UINT64_MAX, 8);
  copy = f;
  memcpy(copy.bytes + copy.text - 16, "tiny.enabled", 12);
  inspect(&copy, copy.length, MODEL_FORMAT, "duplicate key");
  BAD(f.name, 0, 8);
  BAD(f.name, 65, 8);
  BAD(f.name, UINT64_MAX, 8);
  BAD(f.name + 8, 0, 1);
  copy = f;
  memcpy(copy.bytes + copy.other + 8, "blk.0.f32", 9);
  inspect(&copy, copy.length, MODEL_FORMAT, "duplicate tensor");
  BAD(f.rank, 0, 4);
  BAD(f.rank, 5, 4);
  BAD(f.dim, 0, 8);
  BAD(f.dim, UINT64_MAX, 8);
  BAD(f.dim, UINT64_C(1) << 62, 8);
  BAD(f.dim + 8, 0, 8);
  BAD(f.offset, 1, 8);
  BAD(f.offset, 64, 8);
  BAD(f.offset, UINT64_MAX - 63, 8);
  BAD(f.qdim, 16, 8);
  BAD(f.qdim, 33, 8);
  BAD(f.qoffset, 320, 8);
  BAD(f.qoffset, 0, 8);
  require(f.padding < f.data, "fixture has alignment padding");
  BAD(f.padding, 1, 1);
  corrupt(f, f.type, 2, 4, MODEL_UNSUPPORTED, "unsupported Q4_0");
  corrupt(f, f.type, UINT32_MAX, 4, MODEL_UNSUPPORTED, "unknown type");
  corrupt(f, f.qoffset - 4, 2, 4, MODEL_UNSUPPORTED, "unsupported final descriptor");
  FLOAT(f.data, 0x7f800000, 4);
  FLOAT(f.data + 28, 0xffc00000, 4);
  FLOAT(f.data + 64, 0x7c00, 2);
  FLOAT(f.data + 128, 0xff80, 2);
  FLOAT(f.data + 256 + 34, 0x7e00, 2);
}

/* One key with one value at each level, followed by a boolean. The
 * aggregate here is tiny, so only the depth bound distinguishes 8 from 9. */
static void metadata_depth(void) {
  unsigned depth;
  for (depth = 8; depth <= 9; depth++) {
    unsigned i;
    Fixture f = {0};
    memcpy(f.bytes, "GGUF", 4);
    write_number(&f, 4, 3, 4);
    write_number(&f, 16, 1, 8);
    write_number(&f, 24, 1, 8);
    f.bytes[32] = 'k';
    write_number(&f, 33, 9, 4);
    f.length = 37;
    for (i = 0; i < depth; i++) {
      write_number(&f, f.length, i + 1 == depth ? 7 : 9, 4);
      write_number(&f, f.length + 4, 1, 8);
      f.length += 12;
    }
    f.bytes[f.length++] = 1;
    inspect(&f, f.length, depth == 8 ? MODEL_OK : MODEL_FORMAT, "array nesting");
  }
}

static void metadata_budget(void) {
  int first;
  for (first = 0; first <= 1; first++) {
    unsigned n;
    for (n = TEST_VALUES - 2; n <= TEST_VALUES - 1; n++) {
      Model model = {0};
      size_t length;
      unsigned char *bytes = budget_model(n, first, &length);
      ModelIssue expected = n == TEST_VALUES - 2 ? MODEL_OK : MODEL_FORMAT;
      require(gguf_parse(&model, bytes, length) == expected,
              first ? "aggregate limit with alignment first" : "aggregate limit with alignment last");
      if (expected == MODEL_FORMAT) rejected++;
      else require(gguf_find(&model, "blk.0.f32", 9) != NULL, "tensor at metadata limit");
      gguf_free(&model);
      free(bytes);
    }
  }
}

static uint32_t little(const unsigned char *p, unsigned n) {
  uint32_t x = 0;
  while (n) x = 256 * x + p[--n];
  return x;
}

static double half(unsigned n) {
  unsigned exponent = (n / 1024) % 32;
  double fraction = (n % 1024) / 1024.0;
  double x = exponent ? ldexp(1.0 + fraction, (int)exponent - 15) : ldexp(fraction, -14);
  return n >= 32768 ? -x : x;
}

static double single(uint32_t bits) {
  float f;
  require(sizeof(f) == sizeof(bits), "host binary32");
  memcpy(&f, &bits, sizeof(bits));
  return f;
}

static double sample(const unsigned char *p, unsigned type, unsigned i) {
  if (type == 0) return single(little(p + i * 4, 4));
  if (type == 1) return half(little(p + i * 2, 2));
  if (type == 30) return single(little(p + i * 2, 2) << 16);
  p += (i / 32) * 34;
  {
    int q = p[2 + i % 32];
    return half(little(p, 2)) * (q >= 128 ? q - 256 : q);
  }
}

static double distance(const Weight *w, unsigned i, double ref, FxFormat fmt) {
  double scale = (double)(1u << fmt.scale), x = ref * scale;
  double lo = -(double)(1u << (fmt.bits - 1)), hi = -lo - 1;
  double actual = fx_raw(gguf_value(w, i, fmt));
  double clipped = x < lo ? lo : x > hi ? hi : x;
  double err = fabs(actual - clipped);
  require(actual >= lo && actual <= hi && err <= 0.5, "wrong rounded value");
  require(err != 0.5 || (int)actual % 2 == 0, "tie must be even");
  decoded++;
  return err / scale;
}

static void reference(void) {
  static const struct { const char *name; unsigned type, count, offset; } cases[] = {
    {"blk.0.f32", 0, 8, 0}, {"blk.0.f16", 1, 6, 64},
    {"blk.0.bf16", 30, 6, 128}, {"blk.0.q8", 8, 64, 256}
  };
  Fixture f;
  Model model = {0};
  FxFormat fmt = {16, 8};
  unsigned i, j;
  tiny_model(&f, 64);
  require(gguf_parse(&model, f.bytes, f.length) == MODEL_OK, "load model");
  require(!gguf_find(&model, "blk.0", 5), "prefix is not a name");
  for (j = 0; j < sizeof(cases)/sizeof(cases[0]); j++) {
    const char *name = cases[j].name;
    const Weight *w = gguf_find(&model, name, strlen(name));
    const unsigned char *bytes = f.bytes + f.data + cases[j].offset;
    double peak = 0, absolute = 0;
    unsigned saturated = 0;
    require(w && w->shape.count == cases[j].count, name);
    for (i = 0; i < cases[j].count; i++) {
      double ref = sample(bytes, cases[j].type, i);
      double error = distance(w, i, ref, fmt);
      double raw = fabs(fx_raw(gguf_value(w, i, fmt)) / 256.0 - ref);
      if (ref > 32767.0/256 || ref < -128.0) saturated++;
      if (error > peak) peak = error;
      if (raw > absolute) absolute = raw;
    }
    printf("  %s n=%u clipped=%u max_abs=%.9g max_after_clamp=%.9g\n",
           name, cases[j].count, saturated, absolute, peak);
  }
  gguf_free(&model);
}

/* Sweep every finite half and bfloat16 bit pattern at three scales. Use
 * the same wire positions as the valid fixture, replacing only finite data. */
static void sweep(void) {
  Fixture f;
  Model model = {0};
  const Weight *h, *b;
  unsigned n, j;
  FxFormat formats[] = {{16, 15}, {16, 0}, {8, 4}};
  tiny_model(&f, 64);
  require(gguf_parse(&model, f.bytes, f.length) == MODEL_OK, "sweep model");
  h = gguf_find(&model, "blk.0.f16", 9);
  b = gguf_find(&model, "blk.0.bf16", 10);
  require(h && b, "named sweep tensors");
  for (n = 0; n < 65536; n++) {
    if ((n & 0x7c00) != 0x7c00) {
      write_number(&f, f.data + 64, n, 2);
      for (j = 0; j < 3; j++) distance(h, 0, half(n), formats[j]);
    }
    if ((n & 0x7f80) != 0x7f80) {
      write_number(&f, f.data + 128, n, 2);
      for (j = 0; j < 3; j++) distance(b, 0, single((uint32_t)n << 16), formats[j]);
    }
  }
  gguf_free(&model);
}

/* Exercise both signs and all finite binary32 exponents near bin
 * boundaries. Check all 256 Q8 codes with normal and subnormal scales. */
static void strata(void) {
  static const unsigned fractions[] = {0, 1, 0x3fffff, 0x400000, 0x400001, 0x7fffff};
  static const unsigned scales[] = {0, 1, 0x3ff, 0x1800, 0xa800, 0xfbff, 0x7bff};
  Fixture f;
  Model model = {0};
  const Weight *w, *q;
  unsigned sign, exp, i, n;
  FxFormat fmt = {16, 8}, fine = {16, 15};
  tiny_model(&f, 64);
  require(gguf_parse(&model, f.bytes, f.length) == MODEL_OK, "strata model");
  w = gguf_find(&model, "blk.0.f32", 9);
  q = gguf_find(&model, "blk.0.q8", 8);
  require(w && q, "named F32 and Q8 tensors");
  for (sign = 0; sign < 2; sign++)
    for (exp = 0; exp < 255; exp++)
      for (i = 0; i < sizeof(fractions)/sizeof(*fractions); i++) {
        uint32_t bits = (sign << 31) | (exp << 23) | fractions[i];
        write_number(&f, f.data, bits, 4);
        distance(w, 0, single(bits), fmt);
      }
  for (i = 0; i < sizeof(scales)/sizeof(*scales); i++) {
    write_number(&f, f.data + 256, scales[i], 2);
    for (n = 0; n < 256; n++) {
      double ref = half(scales[i]) * ((int)n - 128);
      write_number(&f, f.data + 258, (unsigned char)((int)n - 128), 1);
      distance(q, 0, ref, fmt);
      distance(q, 0, ref, fine);
    }
  }
  gguf_free(&model);
}

int main(void) {
  malformed();
  metadata_depth();
  metadata_budget();
  reference();
  sweep();
  strata();
  printf("gguf: %u malformed inputs refused, %u reference values ok\n", rejected, decoded);
  return 0;
}
