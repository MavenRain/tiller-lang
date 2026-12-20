#ifndef TILLER_GGUF_H
#define TILLER_GGUF_H

#include "fx.h"
#include <stddef.h>

#define MODEL_LIMIT (16u * 1024u * 1024u)
#define AXES 4u
#define TENSOR_LIMIT 1024u

typedef enum { ENCODED_F32, ENCODED_F16, ENCODED_BF16, ENCODED_Q8_0 } Encoding;
typedef struct { unsigned rank, dim[AXES], count; } Shape;

typedef struct {
  char name[65];
  Shape shape;
  Encoding encoding;
  size_t offset, bytes;
  const unsigned char *data;
} Weight;

typedef enum {
  MODEL_OK, MODEL_IO, MODEL_SIZE, MODEL_OOM, MODEL_FORMAT, MODEL_UNSUPPORTED,
  MODEL_NONFINITE
} ModelIssue;

/* A validated metadata payload excludes its tag and retains length
 * prefixes. These slices borrow the same snapshot as the tensors. */
typedef struct {
  const unsigned char *key, *value;
  size_t key_length, length, offset;
  unsigned tag;
} Metadata;

typedef struct Model {
  unsigned char *owned;
  const unsigned char *source;
  size_t length, count;
  Weight *items;
  Metadata *fields;
  size_t field_count, metadata_end, info_end, data_start;
  unsigned alignment;
} Model;

/* Start with a zeroed Model. Parse borrows immutable bytes, load owns them.
 * On both success and failure the caller ends the lifetime with gguf_free. */
ModelIssue gguf_parse(Model *m, const unsigned char *bytes, size_t length);
ModelIssue gguf_load(Model *m, const char *file);
void gguf_free(Model *m);
const Weight *gguf_find(const Model *m, const char *name, size_t length);
const Metadata *gguf_field(const Model *m, const char *key);
Fx gguf_value(const Weight *w, unsigned i, FxFormat fmt);
int same_shape(const Shape *a, const Shape *b);

#endif
