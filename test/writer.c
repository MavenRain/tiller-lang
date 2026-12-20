/* A deterministic, little-endian GGUF v3 fixture. No compiler headers. */
#include "writer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void write_number(Fixture *f, size_t at, uint64_t n, unsigned width) {
  unsigned i;
  if (at > sizeof(f->bytes) || width > sizeof(f->bytes) - at) abort();
  for (i = 0; i < width; i++, n >>= 8) f->bytes[at+i] = (unsigned char)n;
}

static size_t number(Fixture *f, uint64_t n, unsigned width) {
  size_t pos = f->length;
  write_number(f, pos, n, width);
  f->length += width;
  return pos;
}

static size_t string(Fixture *f, const char *s) {
  size_t size = strlen(s), pos = number(f, size, 8);
  if (size > sizeof(f->bytes) - f->length) abort();
  memcpy(f->bytes + f->length, s, size);
  f->length += size;
  return pos;
}

static size_t key(Fixture *f, const char *s, unsigned type) {
  string(f, s);
  return number(f, type, 4);
}

static size_t descriptor(Fixture *f, const char *name, unsigned x, unsigned y,
                         unsigned format, unsigned offset) {
  size_t start = string(f, name);
  number(f, y ? 2 : 1, 4);
  number(f, x, 8);
  if (y) number(f, y, 8);
  number(f, format, 4);
  number(f, offset, 8);
  return start;
}

void tiny_model(Fixture *f, unsigned alignment) {
  static const uint32_t single[] = {
    0x80000000, 0x3fc00000, 0xc0100000, 0x3b000000,
    0x3bc00000, 0xbc200000, 0x7f7fffff, 1
  };
  static const unsigned half[] = {1, 0x3c00, 0xbe00, 0x7bff, 0xfbff, 0x1d00};
  static const unsigned brain[] = {0x3f80, 0xbf00, 0x3b00, 0xbbc0, 0x7f7f, 0x8001};
  static const int lanes[] = {
    -128, -127, -126, -125, -100, -99, -64, -33, -17, -15, -9, -7, -5, -3, -2, -1,
    0, 1, 2, 3, 4, 5, 7, 9, 15, 17, 31, 32, 63, 64, 126, 127
  };
  unsigned i, j, stride = alignment ? alignment : 32;
  if (stride < 32) abort();
  memset(f, 0, sizeof(*f));
  memcpy(f->bytes, "GGUF", 4);
  f->length = 4;
  number(f, 3, 4);
  number(f, 5, 8);
  number(f, alignment ? 6 : 5, 8);
  if (alignment) {
    f->align_type = key(f, "general.alignment", 4);
    f->alignment = number(f, alignment, 4);
  }
  f->key = f->length;
  key(f, "tiny.enabled", 7);
  f->boolean = number(f, 1, 1);
  key(f, "tiny.caption", 8);
  f->text = string(f, "tiller \xe2\x98\x80");
  key(f, "tiny.weights", 9);
  f->array = number(f, 6, 4);
  number(f, 2, 8);
  number(f, 0x3f800000, 4);
  number(f, 0, 4);
  key(f, "tiny.labels", 9);
  number(f, 9, 4);
  number(f, 1, 8);
  f->nested = number(f, 8, 4);
  number(f, 2, 8);
  string(f, "one");
  string(f, "");
  key(f, "tiny.padding", 10);
  number(f, 123, 8);

  f->info = f->length;
  f->name = string(f, "blk.0.f32");
  f->rank = number(f, 2, 4);
  f->dim = number(f, 2, 8);
  number(f, 4, 8);
  f->type = number(f, 0, 4);
  f->offset = number(f, 0, 8);
  f->other = descriptor(f, "blk.0.f16", 2, 3, 1, stride);
  descriptor(f, "blk.0.bf16", 6, 0, 30, 2 * stride);
  descriptor(f, "blk.0.other", 2, 4, 0, 3 * stride);
  string(f, "blk.0.q8");
  number(f, 2, 4);
  f->qdim = number(f, 32, 8);
  number(f, 2, 8);
  number(f, 8, 4);
  f->qoffset = number(f, 4 * stride, 8);
  f->padding = f->length;
  while (f->length % stride) number(f, 0, 1);
  f->data = f->length;
  for (i = 0; i < 8; i++) number(f, single[i], 4);
  f->length = f->data + stride;
  for (i = 0; i < 6; i++) number(f, half[i], 2);
  f->length = f->data + 2 * stride;
  for (i = 0; i < 6; i++) number(f, brain[i], 2);
  f->length = f->data + 3 * stride;
  for (i = 0; i < 8; i++) number(f, i ? single[i] : 0, 4);
  f->length = f->data + 4 * stride;
  for (j = 0; j < 2; j++) {
    number(f, j ? 0xa800 : 0x1800, 2);
    for (i = 0; i < 32; i++) number(f, (unsigned char)lanes[i], 1);
  }
}

/* Preserve a valid payload on both sides of the aggregate metadata
 * boundary. The array itself and the alignment each cost one value. */
unsigned char *budget_model(unsigned entries, int align_first, size_t *length) {
  Fixture f = {0};
  size_t gap, end;
  unsigned char *bytes;
  if (entries > TEST_VALUES) abort();
  memcpy(f.bytes, "GGUF", 4);
  f.length = 4;
  number(&f, 3, 4);
  number(&f, 1, 8);
  number(&f, 2, 8);
  if (align_first) {
    key(&f, "general.alignment", 4);
    number(&f, 32, 4);
  }
  key(&f, "tiny.tokens", 9);
  number(&f, 0, 4);
  number(&f, entries, 8);
  gap = f.length;
  if (!align_first) {
    key(&f, "general.alignment", 4);
    number(&f, 32, 4);
  }
  descriptor(&f, "blk.0.f32", 2, 4, 0, 0);
  end = f.length + entries;
  *length = (end + 31) / 32 * 32 + 8 * 4;
  bytes = calloc(*length, 1);
  if (!bytes) abort();
  memcpy(bytes, f.bytes, gap);
  memcpy(bytes + gap + entries, f.bytes + gap, f.length - gap);
  return bytes;
}

#ifdef TEST_BUILD
#include "coefficients.h"

static void binary32(Fixture *f, float x) {
  uint32_t u;
  if (sizeof(x) != sizeof(u)) abort();
  memcpy(&u, &x, sizeof(u));
  number(f, u, 4);
}

static void u32_key(Fixture *f, const char *name, unsigned value) {
  key(f, name, 4);
  number(f, value, 4);
}

static void vocab_array(Fixture *f, const char *name, unsigned type) {
  key(f, name, 9);
  number(f, type, 4);
  number(f, 8, 8);
}

/* One causal block, one full-width head, no biases or tied weights. */
static void llama_model(Fixture *f) {
  static const char *vocab[] = {
    "<unk>", "<s>", "</s>", "red", "gold", "blue", "ink", "gray"
  };
  unsigned i, j, offset = 0;
  memset(f, 0, sizeof(*f));
  memcpy(f->bytes, "GGUF", 4);
  f->length = 4;
  number(f, 3, 4);
  number(f, MATRIX_COUNT, 8);
  number(f, 21, 8);
  key(f, "general.architecture", 8);
  string(f, "llama");
  key(f, "general.name", 8);
  string(f, "Tiller S6");
  u32_key(f, "general.file_type", 0);
  u32_key(f, "llama.context_length", 2);
  u32_key(f, "llama.embedding_length", 4);
  u32_key(f, "llama.block_count", 1);
  u32_key(f, "llama.feed_forward_length", 8);
  u32_key(f, "llama.attention.head_count", 1);
  u32_key(f, "llama.attention.head_count_kv", 1);
  key(f, "llama.attention.layer_norm_rms_epsilon", 6);
  binary32(f, 1.0f / 2048);
  u32_key(f, "llama.rope.dimension_count", 4);
  key(f, "llama.rope.freq_base", 6);
  binary32(f, 10000.0f);
  u32_key(f, "llama.vocab_size", 8);
  key(f, "tokenizer.ggml.model", 8);
  string(f, "llama");
  vocab_array(f, "tokenizer.ggml.tokens", 8);
  for (i = 0; i < 8; i++) string(f, vocab[i]);
  vocab_array(f, "tokenizer.ggml.scores", 6);
  for (i = 0; i < 8; i++) binary32(f, 0);
  vocab_array(f, "tokenizer.ggml.token_type", 5);
  for (i = 0; i < 8; i++) number(f, !i ? 2 : i < 3 ? 3 : 1, 4);
  u32_key(f, "tokenizer.ggml.unknown_token_id", 0);
  u32_key(f, "tokenizer.ggml.bos_token_id", 1);
  u32_key(f, "tokenizer.ggml.eos_token_id", 2);
  key(f, "tokenizer.ggml.add_bos_token", 7);
  number(f, 1, 1);
  for (i = 0; i < MATRIX_COUNT; i++) {
    const Coefficients *c = coefficients + i;
    descriptor(f, c->name, c->inputs, c->outputs, 0, offset);
    offset += c->inputs * (c->outputs ? c->outputs : 1) * 4;
    offset = (offset + 31u) & ~31u;
  }
  while (f->length % 32) number(f, 0, 1);
  f->data = f->length;
  for (i = 0; i < MATRIX_COUNT; i++) {
    const Coefficients *c = coefficients + i;
    if (i == HEAD) f->other = f->length;
    for (j = 0; j < c->inputs * (c->outputs ? c->outputs : 1); j++)
      binary32(f, c->ticks[j] / 64.0f);
    while (f->length % 32) number(f, 0, 1);
  }
  if (f->length != f->data + offset) abort();
}
static void save_bytes(const unsigned char *bytes, size_t length, const char *path) {
  FILE *out = fopen(path, "wb");
  if (!out || fwrite(bytes, 1, length, out) != length || fclose(out)) {
    fprintf(stderr, "cannot write %s\n", path);
    exit(1);
  }
}

static void save(const Fixture *f, const char *path) {
  save_bytes(f->bytes, f->length, path);
}

int main(void) {
  Fixture f;
  tiny_model(&f, 64);
  save(&f, TEST_BUILD "/tiny.gguf");
  f.length--;
  save(&f, TEST_BUILD "/truncated.gguf");
  f.length++;
  write_number(&f, f.type, 2, 4);
  save(&f, TEST_BUILD "/unsupported.gguf");
  write_number(&f, f.type, 0xffffffffu, 4);
  save(&f, TEST_BUILD "/unknown.gguf");
  write_number(&f, f.type, 0, 4);
  write_number(&f, f.data + 4, 0x7fc00001, 4);
  save(&f, TEST_BUILD "/nonfinite.gguf");
  write_number(&f, f.data + 4, 0x40000000, 4);
  save(&f, TEST_BUILD "/changed.gguf");
  {
    size_t length;
    unsigned char *bytes = budget_model(TEST_VALUES - 1, 0, &length);
    save_bytes(bytes, length, TEST_BUILD "/metadata-limit.gguf");
    free(bytes);
  }
  llama_model(&f);
  save(&f, TEST_BUILD "/llama.gguf");
  /* Change only the first vocabulary logit's first coefficient to +1. */
  write_number(&f, f.other, 0x3f800000, 4);
  save(&f, TEST_BUILD "/llama-edit.gguf");
  return 0;
}
#endif
