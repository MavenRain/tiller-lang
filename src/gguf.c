/* Bounded little-endian GGUF v3. All offsets are relative to a checked
 * slice. No packed structures, unaligned reads or host float conversions. */
#include "gguf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECORDS 4096u
#define ELEMENTS 1048576u
#define ARRAY_DEPTH 8u

typedef struct {
  const unsigned char *data;
  size_t length, pos;
  unsigned remaining, alignment;
} Reader;

typedef struct { const unsigned char *p; size_t n; } Slice;

static const unsigned char *take(Reader *r, size_t n) {
  const unsigned char *p;
  if (n > r->length - r->pos) return NULL;
  p = r->data + r->pos;
  r->pos += n;
  return p;
}

static uint64_t le(const unsigned char *p, unsigned n) {
  uint64_t x = 0;
  unsigned i;
  for (i = 0; i < n; i++) x |= (uint64_t)p[i] << (8 * i);
  return x;
}

static int number(Reader *r, unsigned n, uint64_t *out) {
  const unsigned char *p = take(r, n);
  if (!p) return 0;
  *out = le(p, n);
  return 1;
}

/* Reject incomplete sequences, overlong forms, surrogates and code points
 * above U+10FFFF. The slice has no sentinel at the end. */
static int utf8(Slice s) {
  size_t i = 0;
  while (i < s.n) {
    unsigned c = s.p[i++], n, min = 0x80, max = 0xbf;
    if (c < 128) continue;
    if (c < 0xc2 || c > 0xf4) return 0;
    n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    if (c == 0xe0) min = 0xa0;
    if (c == 0xed) max = 0x9f;
    if (c == 0xf0) min = 0x90;
    if (c == 0xf4) max = 0x8f;
    if (n > s.n - i || s.p[i] < min || s.p[i] > max) return 0;
    while (n--) if ((s.p[i++] & 0xc0) != 0x80) return 0;
  }
  return 1;
}

static int string(Reader *r, Slice *s, size_t cap) {
  uint64_t n;
  if (!number(r, 8, &n) || n > cap) return 0;
  s->n = (size_t)n;
  s->p = take(r, s->n);
  return s->p && utf8(*s);
}

static int key_name(Slice key) {
  size_t i;
  int segment = 0;
  for (i = 0; i < key.n; i++) {
    unsigned c = key.p[i];
    if (c == '.' && segment) segment = 0;
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') segment = 1;
    else return 0;
  }
  return segment;
}

static int key_order(const void *x, const void *y) {
  const Metadata *a = x, *b = y;
  size_t n = a->key_length, m = b->key_length;
  int cmp = memcmp(a->key, b->key, n < m ? n : m);
  return cmp ? cmp : (n > m) - (n < m);
}

const Metadata *gguf_field(const Model *m, const char *key) {
  Metadata query = {0};
  query.key = (const unsigned char *)key;
  query.key_length = strlen(key);
  return m->field_count ? bsearch(&query, m->fields, m->field_count, sizeof(query), key_order) : NULL;
}

static int charge(Reader *r, uint64_t n) {
  if (n > r->remaining) return 0;
  r->remaining -= (unsigned)n;
  return 1;
}

/* The aggregate element budget also counts nested and empty arrays.
 * For fixed-width entries, check the full range before a single read. */
static int values(Reader *r, uint64_t tag, uint64_t n, unsigned depth) {
  static const unsigned width[] = {1, 1, 2, 2, 4, 4, 4, 1, 0, 0, 8, 8, 8};
  if (tag >= sizeof(width)/sizeof(width[0]) || !charge(r, n)) return 0;
  if (width[tag]) {
    const unsigned char *p;
    if (n > (r->length - r->pos) / width[tag]) return 0;
    p = take(r, (size_t)n * width[tag]);
    if (tag == 7) while (n--) if (*p++ > 1) return 0;
    return 1;
  }
  if (tag == 9 && depth >= ARRAY_DEPTH) return 0;
  while (n--) {
    if (tag == 8) {
      Slice text;
      if (!string(r, &text, MODEL_LIMIT)) return 0;
    } else {
      uint64_t type, count;
      if (!number(r, 4, &type) || !number(r, 8, &count) ||
          !values(r, type, count, depth + 1)) return 0;
    }
  }
  return 1;
}

static int metadata(Reader *r, Metadata *keys, size_t count) {
  size_t i;
  for (i = 0; i < count; i++) {
    uint64_t type, a;
    Slice key;
    size_t start;
    keys[i].offset = r->pos;
    if (!string(r, &key, 65535) || !key_name(key) || !number(r, 4, &type))
      return 0;
    start = r->pos;
    if (key.n == 17 && !memcmp(key.p, "general.alignment", 17)) {
      if (type != 4 || !charge(r, 1) || !number(r, 4, &a) ||
          a < 8 || a > 4096 || (a & (a - 1))) return 0;
      r->alignment = (unsigned)a;
    } else if (!values(r, type, 1, 0)) return 0;
    keys[i].key = key.p;
    keys[i].key_length = key.n;
    keys[i].tag = (unsigned)type;
    keys[i].value = r->data + start;
    keys[i].length = r->pos - start;
  }
  qsort(keys, count, sizeof(*keys), key_order);
  for (i = 1; i < count; i++) if (!key_order(keys + i - 1, keys + i)) return 0;
  return 1;
}

static ModelIssue descriptor(Reader *r, Weight *w) {
  Slice name;
  uint64_t n, type, offset;
  unsigned i, width, blocks;
  if (!string(r, &name, 64) || !name.n || memchr(name.p, 0, name.n)) return MODEL_FORMAT;
  memcpy(w->name, name.p, name.n);
  if (!number(r, 4, &n) || !n || n > AXES) return MODEL_FORMAT;
  w->shape.rank = (unsigned)n;
  w->shape.count = 1;
  for (i = 0; i < w->shape.rank; i++) {
    if (!number(r, 8, &n) || !n || n > MODEL_LIMIT / w->shape.count) return MODEL_FORMAT;
    w->shape.dim[i] = (unsigned)n;
    w->shape.count *= (unsigned)n;
  }
  if (!number(r, 4, &type) || !number(r, 8, &offset)) return MODEL_FORMAT;
  if (offset > r->length || offset % r->alignment) return MODEL_FORMAT;
  w->offset = (size_t)offset;
  blocks = w->shape.count;
  switch (type) {
    case 0: w->encoding = ENCODED_F32; width = 4; break;
    case 1: w->encoding = ENCODED_F16; width = 2; break;
    case 30: w->encoding = ENCODED_BF16; width = 2; break;
    case 8:
      if (w->shape.dim[0] % 32) return MODEL_FORMAT;
      w->encoding = ENCODED_Q8_0;
      blocks /= 32;
      width = 34;
      break;
    default: return MODEL_UNSUPPORTED;
  }
  if (blocks > (r->length - w->offset) / width) return MODEL_FORMAT;
  w->bytes = (size_t)blocks * width;
  return MODEL_OK;
}

static int offset_order(const void *a, const void *b) {
  size_t x = ((const Weight *)a)->offset, y = ((const Weight *)b)->offset;
  return (x > y) - (x < y);
}

static int name_order(const void *a, const void *b) {
  return strcmp(((const Weight *)a)->name, ((const Weight *)b)->name);
}

static int finite_payload(const Weight *w) {
  unsigned size = w->encoding == ENCODED_F32 ? 4 : 2;
  unsigned stride = w->encoding == ENCODED_Q8_0 ? 34 : size;
  unsigned mask = w->encoding == ENCODED_F32 ? 0x7f800000u :
                  w->encoding == ENCODED_BF16 ? 0x7f80u : 0x7c00u;
  size_t i;
  for (i = 0; i < w->bytes; i += stride)
    if ((le(w->data + i, size) & mask) == mask) return 0;
  return 1;
}

static ModelIssue payloads(Reader *r, Model *m) {
  size_t i, end = 0, available;
  while (r->pos % r->alignment) {
    const unsigned char *pad = take(r, 1);
    if (!pad || *pad) return MODEL_FORMAT;
  }
  m->data_start = r->pos;
  available = r->length - r->pos;
  qsort(m->items, m->count, sizeof(Weight), offset_order);
  for (i = 0; i < m->count; i++) {
    Weight *w = m->items + i;
    if (w->offset < end || w->offset > available || w->bytes > available - w->offset)
      return MODEL_FORMAT;
    end = w->offset + w->bytes;
    w->data = r->data + r->pos + w->offset;
  }
  qsort(m->items, m->count, sizeof(Weight), name_order);
  for (i = 0; i < m->count; i++) {
    if (i && !name_order(m->items + i - 1, m->items + i)) return MODEL_FORMAT;
    if (!finite_payload(m->items + i)) return MODEL_NONFINITE;
  }
  return MODEL_OK;
}

ModelIssue gguf_parse(Model *m, const unsigned char *bytes, size_t length) {
  Reader r = {bytes, length, 0, ELEMENTS, 32};
  uint64_t version, tensors, count;
  size_t i;
  if (length > MODEL_LIMIT) return MODEL_SIZE;
  if (length < 24 || memcmp(take(&r, 4), "GGUF", 4) ||
      !number(&r, 4, &version) || version != 3 ||
      !number(&r, 8, &tensors) || tensors > RECORDS ||
      !number(&r, 8, &count) || count > RECORDS) return MODEL_FORMAT;
  if (count) {
    m->fields = calloc((size_t)count, sizeof(*m->fields));
    if (!m->fields) return MODEL_OOM;
    if (!metadata(&r, m->fields, (size_t)count)) return MODEL_FORMAT;
  }
  m->field_count = (size_t)count;
  m->alignment = r.alignment;
  m->metadata_end = m->info_end = m->data_start = r.pos;
  m->source = bytes;
  m->length = length;
  if (!tensors) return MODEL_OK;
  m->items = calloc((size_t)tensors, sizeof(Weight));
  if (!m->items) return MODEL_OOM;
  m->count = (size_t)tensors;
  for (i = 0; i < m->count; i++) {
    ModelIssue result = descriptor(&r, &m->items[i]);
    if (result != MODEL_OK) return result;
  }
  m->info_end = r.pos;
  return payloads(&r, m);
}

ModelIssue gguf_load(Model *m, const char *file) {
  size_t n;
  int failed;
  FILE *in = fopen(file, "rb");
  if (!in) return MODEL_IO;
  m->owned = malloc(MODEL_LIMIT + 1);
  if (!m->owned) {
    fclose(in);
    return MODEL_OOM;
  }
  n = fread(m->owned, 1, MODEL_LIMIT + 1, in);
  failed = ferror(in);
  if (fclose(in) || failed) return MODEL_IO;
  return gguf_parse(m, m->owned, n);
}

void gguf_free(Model *m) {
  free(m->items);
  free(m->fields);
  free(m->owned);
  memset(m, 0, sizeof(*m));
}

const Weight *gguf_find(const Model *m, const char *name, size_t length) {
  size_t lo = 0, hi = m->count;
  char key[65];
  if (!length || length > 64 || memchr(name, 0, length)) return NULL;
  memcpy(key, name, length);
  key[length] = 0;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    int order = strcmp(key, m->items[mid].name);
    if (order < 0) hi = mid;
    else if (order > 0) lo = mid + 1;
    else return &m->items[mid];
  }
  return NULL;
}

int same_shape(const Shape *a, const Shape *b) {
  unsigned i;
  if (a->rank != b->rank) return 0;
  for (i = 0; i < a->rank; i++) if (a->dim[i] != b->dim[i]) return 0;
  return 1;
}

/* The parser rejects all nonfinite exponents. Combine each signed quant
 * with the exact half significand before rounding, including subnormals. */
Fx gguf_value(const Weight *w, unsigned i, FxFormat fmt) {
  const unsigned char *p = w->data;
  unsigned bits, width, fraction, expbits, exponent, unit;
  int coefficient, bias, multiplier = 1;
  if (w->encoding == ENCODED_Q8_0) {
    p += (i / 32) * 34;
    multiplier = p[2 + i % 32];
    if (multiplier >= 128) multiplier -= 256;
    i = 0;
  }
  width = w->encoding == ENCODED_F32 ? 4 : 2;
  fraction = w->encoding == ENCODED_F32 ? 23 : w->encoding == ENCODED_BF16 ? 7 : 10;
  expbits = width * 8 - fraction - 1;
  bias = (1 << (expbits - 1)) - 1;
  bits = (unsigned)le(p + i * width, width);
  unit = 1u << fraction;
  exponent = (bits >> fraction) & ((1u << expbits) - 1);
  coefficient = (int)(bits & (unit - 1));
  if (exponent) coefficient += (int)unit;
  else exponent = 1;
  if (bits >> (width * 8 - 1)) coefficient = -coefficient;
  return fx_binary(fmt, coefficient * multiplier, (int)exponent - bias - (int)fraction);
}
