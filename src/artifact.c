/* Closed checked graphs in GGUF v3. The encoder and the loader share
 * a bounded scratch arena, not a database or a persisted type verdict. */
#define _POSIX_C_SOURCE 200809L
#include "artifact.h"
#include "store.h"
#include "finite.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { U8 = 0, U32 = 4, I32 = 5, STRING = 8, ARRAY = 9, FIELD_COUNT = 8 };
static const char *const modes[] = {"overlay", "bundle", "controlvector"};

typedef struct {
  int count;
  char **labels;
  const Value *values[TRACE_LIMIT];
} Outputs;

typedef struct {
  Buffer bytes;
  char root[DIGEST_SIZE], commitment[DIGEST_SIZE];
} Image;

typedef struct {
  Store scratch;
  Model wire;
  char *names[TRACE_LIMIT], *labels[TRACE_LIMIT];
  Outputs out;
} Artifact;

static void invalid(Store *s) {
  fail_store(s, 1, "ARTIFACT_FORMAT", "inconsistent augmented GGUF",
             "use an intact artifact from this compiler");
}

static void check_model(Store *s, ModelIssue issue) {
  Diagnostic error = {0};
  int status = model_diagnostic(&error, issue);
  if (status) fail_store(s, status, error.code, error.message, error.hint);
}

/* All readers below operate on fixed-width fields of validated GGUF
 * entries or explicitly length-checked graph headers. */
static uint64_t read_le(const unsigned char *p, unsigned width) {
  uint64_t n = 0;
  unsigned i;
  for (i = 0; i < width; i++) n |= (uint64_t)p[i] << (8*i);
  return n;
}

static void put(Store *s, Buffer *b, uint64_t n, unsigned width) {
  unsigned char data[8];
  unsigned i;
  for (i = 0; i < width; i++) data[i] = (unsigned char)(n >> (8*i));
  append_bytes(s, b, (const char *)data, width);
}

static void string(Store *s, Buffer *b, const char *text) {
  put(s, b, strlen(text), 8);
  append_str(s, b, text);
}

static void key(Store *s, Buffer *b, const char *name, unsigned tag) {
  string(s, b, name);
  put(s, b, tag, 4);
}

static void text_field(Store *s, Buffer *b, const char *name, const char *value) {
  key(s, b, name, STRING);
  string(s, b, value);
}

static void array(Store *s, Buffer *b, const char *name, unsigned tag, size_t count) {
  key(s, b, name, ARRAY);
  put(s, b, tag, 4);
  put(s, b, count, 8);
}

static void pad(Store *s, Buffer *b, unsigned alignment) {
  static const char zeroes[4096] = {0};
  size_t n = (alignment - b->size % alignment) % alignment;
  if (n) append_bytes(s, b, zeroes, n);
}

static int text_is(const Model *model, const char *name, const char *text) {
  const Metadata *f = gguf_field(model, name);
  size_t n = strlen(text);
  return f && f->tag == STRING && f->length == n+8 && !memcmp(f->value+8, text, n);
}

static uint64_t unsigned_field(const Model *model, const char *name) {
  const Metadata *f = gguf_field(model, name);
  return f && f->tag == U32 ? read_le(f->value, 4) : 0;
}

/* The reader has sorted tensor names by byte order. Bind every tensor,
 * even an unused one. The independent base pin covers metadata and gaps. */
static void commit_weights(Store *s, const Model *base, char *root) {
  static const unsigned types[] = {0, 1, 30, 8};
  Buffer manifest = {0};
  size_t i;
  append_str(s, &manifest, "TWT1");
  put(s, &manifest, base->count, 4);
  for (i = 0; i < base->count; i++) {
    const Weight *w = base->items+i;
    char hash[DIGEST_SIZE];
    unsigned j;
    string(s, &manifest, w->name);
    put(s, &manifest, types[w->encoding], 4);
    put(s, &manifest, w->shape.rank, 4);
    for (j = 0; j < w->shape.rank; j++) put(s, &manifest, w->shape.dim[j], 8);
    put(s, &manifest, w->bytes, 8);
    sha3_256(w->data, w->bytes, hash);
    append_str(s, &manifest, hash);
  }
  sha3_256(manifest.data, manifest.size, root);
}

static void describe(Store *s, Buffer *fields, const char *label, const Value *v,
                     const char *type_hash) {
  char shape[128];
  if (v->kind == POINT) {
    Quotient *q = v->as.point.of;
    snprintf(shape, sizeof(shape), "%s[%u]", q->numeric ? "Axis" : "Class", q->size);
  } else {
    FxFormat f;
    size_t n = 0;
    if (v->kind == SCALAR) f = v->as.scalar.of->numeric->fx;
    else {
      const Numeric *t = v->as.suspended.op->q->numeric;
      unsigned i;
      f = t->element->numeric->fx;
      n = (size_t)snprintf(shape, sizeof(shape), "Tensor[");
      for (i = 0; i < t->shape.rank; i++)
        n += (size_t)snprintf(shape+n, sizeof(shape)-n, "%u%s", t->shape.dim[i],
                              i+1 == t->shape.rank ? "] " : ",");
    }
    snprintf(shape+n, sizeof(shape)-n, "Fx[%u,%u]", f.bits, f.scale);
  }
  put(s, fields, strlen(label) + 1 + strlen(shape) + 1 + 64, 8);
  append_str(s, fields, label);
  append_str(s, fields, " ");
  append_str(s, fields, shape);
  append_str(s, fields, " ");
  append_str(s, fields, type_hash);
}

static Buffer program_fields(Store *s, const Model *base, const Program *p, char **names,
                             const Outputs *out, ArtifactMode mode, Image *image) {
  Buffer code = {0}, ir = {0}, fields = {0};
  RowInfo *roots[TRACE_LIMIT];
  size_t j;
  int i;
  for (j = 0; j < base->field_count; j++) {
    const Metadata *f = &base->fields[j];
    if (f->key_length >= 7 && !memcmp(f->key, "tiller.", 7))
      fail_store(s, 1, "ARTIFACT_BASE", "base GGUF already contains tiller metadata",
                 "supply the original model");
  }
  sha3_256(base->source, base->length, s->model_hash);
  commit_weights(s, base, image->commitment);
  entry_graph(s, p, (size_t)out->count, names, &code, roots);
  append_str(s, &ir, "TIR1");
  put(s, &ir, out->count, 4);
  for (i = 0; i < out->count; i++) {
    put(s, &ir, roots[i]->id, 4);
    append_str(s, &ir, roots[i]->hash);
  }
  append_bytes(s, &ir, code.data, code.size);
  sha3_256(ir.data, ir.size, image->root);

  key(s, &fields, "tiller.version", U32);
  put(s, &fields, 1, 4);
  text_field(s, &fields, "tiller.mode", modes[mode]);
  text_field(s, &fields, "tiller.base.sha3_256", s->model_hash);
  text_field(s, &fields, "tiller.program.root", image->root);
  array(s, &fields, "tiller.program.ir", U8, ir.size);
  append_bytes(s, &fields, ir.data, ir.size);
  text_field(s, &fields, "tiller.weights.commitment", image->commitment);
  array(s, &fields, "tiller.entry.inputs", STRING, 0);
  array(s, &fields, "tiller.entry.outputs", STRING, out->count);
  for (i = 0; i < out->count; i++)
    describe(s, &fields, out->labels[i], out->values[i], roots[i]->type_hash);
  return fields;
}

static void header(Store *s, Buffer *file, size_t tensors, size_t fields) {
  append_str(s, file, "GGUF");
  put(s, file, 3, 4);
  put(s, file, tensors, 8);
  put(s, file, fields, 8);
}

/* Only the metadata count and header padding change. The marker
 * tiller.version is the first added key. Removing the suffix recovers
 * the original descriptor order, tensor gaps and any trailing bytes. */
static Buffer bundle(Store *s, const Model *m, const Buffer *extra) {
  Buffer file = {0};
  size_t end = m->metadata_end, count = m->field_count;
  if (extra) count += FIELD_COUNT;
  else {
    const Metadata *first = gguf_field(m, "tiller.version");
    if (!first || count < FIELD_COUNT || first->offset < 24 || first->offset >= end)
      invalid(s);
    end = first->offset;
    count -= FIELD_COUNT;
  }
  if (extra && extra->size + m->length > MODEL_LIMIT + m->alignment)
    fail_store(s, 2, "IO_SIZE", "bundle exceeds 16 MiB", "use an overlay");
  file.capacity = m->length + (extra ? extra->size : 0) + m->alignment + 1;
  file.data = reserve(s, file.capacity, 1);
  header(s, &file, m->count, count);
  append_bytes(s, &file, (const char *)m->source+24, end-24);
  if (extra) append_bytes(s, &file, extra->data, extra->size);
  append_bytes(s, &file, (const char *)m->source+m->metadata_end, m->info_end-m->metadata_end);
  if (m->count) pad(s, &file, m->alignment);
  append_bytes(s, &file, (const char *)m->source+m->data_start, m->length-m->data_start);
  return file;
}

/* Every accepted Fx has at most 16 significant bits. A nonzero
 * numerator times 2^-scale is a normal binary32 with no rounding. */
static uint32_t binary32(const Value *v) {
  int raw = fx_raw(v->as.scalar.value);
  unsigned scale = v->as.scalar.of->numeric->fx.scale;
  uint32_t x = (uint32_t)(raw < 0 ? -raw : raw);
  unsigned exponent = 127 + 23 - scale;
  if (!x) return 0;
  while (x < (1u << 23)) { x <<= 1; exponent--; }
  return (raw < 0 ? 0x80000000u : 0) | (exponent << 23) | (x & 0x7fffffu);
}

static void directions(Store *s, Buffer *file, const Model *base, const Outputs *out) {
  uint64_t width = unsigned_field(base, "llama.embedding_length");
  unsigned stride;
  int i;
  if (!text_is(base, "general.architecture", "llama") || !width || width > TENSOR_LIMIT ||
      unsigned_field(base, "llama.block_count") < (unsigned)out->count)
    fail_store(s, 1, "CONTROL_MODEL", "incompatible control vector model",
               "use a llama model with embedding length and enough blocks");
  stride = ((unsigned)width * 4 + 31) & ~31u;
  text_field(s, file, "general.architecture", "controlvector");
  text_field(s, file, "controlvector.model_hint", "llama");
  key(s, file, "controlvector.layer_count", I32);
  put(s, file, out->count, 4);
  for (i = 0; i < out->count; i++) {
    const Value *v = out->values[i];
    char name[32];
    if (v->kind != SUSPENDED || v->as.suspended.op->q->numeric->shape.rank != 1 ||
        v->as.suspended.op->n != width)
      fail_store(s, 1, "CONTROL_SHAPE", "control output is not an embedding-width vector",
                 "select one rank-one Fx tensor for each layer");
    snprintf(name, sizeof(name), "direction.%d", i+1);
    string(s, file, name);
    put(s, file, 1, 4);
    put(s, file, width, 8);
    put(s, file, 0, 4);
    put(s, file, (unsigned)i*stride, 8);
  }
  pad(s, file, 32);
  for (i = 0; i < out->count; i++) {
    unsigned j;
    for (j = 0; j < width; j++)
      put(s, file, binary32(out->values[i]->as.suspended.args[j]), 4);
    pad(s, file, 32);
  }
}

static void encode(Store *s, Image *image, const Model *base, const Program *p,
                   char **names, const Outputs *out, ArtifactMode mode) {
  Buffer extra = program_fields(s, base, p, names, out, mode, image);
  Buffer *file = &image->bytes;
  if (mode == BUNDLE) *file = bundle(s, base, &extra);
  else {
    int steer = mode == CONTROL_VECTOR;
    header(s, file, steer ? out->count : 0, FIELD_COUNT + (steer ? 3 : 0));
    append_bytes(s, file, extra.data, extra.size);
    if (steer) directions(s, file, base, out);
    else pad(s, file, 32);
  }
  if (file->size > MODEL_LIMIT)
    fail_store(s, 2, "IO_SIZE", "augmented GGUF exceeds 16 MiB", "reduce the closure or use an overlay");
}

static const Model *resolve_base(Artifact *a, ArtifactMode mode, const Model *given,
                                 const char *path) {
  Store *s = &a->scratch;
  char pin[DIGEST_SIZE], commitment[DIGEST_SIZE];
  const Model *base = given;
  if (mode == BUNDLE) {
    Buffer bytes;
    if (path) fail_store(s, 1, "ARTIFACT_BASE", "a bundle already contains its base",
                         "omit --gguf when running a bundle");
    bytes = bundle(s, &a->wire, NULL);
    check_model(s, gguf_parse(&s->model, (const unsigned char *)bytes.data, bytes.size));
    base = &s->model;
  } else if (!base) {
    if (!path) fail_store(s, 1, "MODEL_REQUIRED", "overlay requires a base GGUF",
                          "pass --gguf FILE before run");
    check_model(s, gguf_load(&s->model, path));
    base = &s->model;
  }
  sha3_256(base->source, base->length, pin);
  if (!text_is(&a->wire, "tiller.base.sha3_256", pin))
    fail_store(s, 1, "ARTIFACT_BASE", "base GGUF pin does not match", "use the exact original model");
  commit_weights(s, base, commitment);
  if (!text_is(&a->wire, "tiller.weights.commitment", commitment)) invalid(s);
  return base;
}

/* The generic reader already walked all strings and length prefixes.
 * Labels are metadata only. Re-encoding checks the entire description. */
static void output_labels(Artifact *a) {
  Store *s = &a->scratch;
  const Metadata *f = gguf_field(&a->wire, "tiller.entry.outputs");
  const unsigned char *p;
  int i;
  if (!f || f->tag != ARRAY || read_le(f->value, 4) != STRING ||
      read_le(f->value+4, 8) != (unsigned)a->out.count) invalid(s);
  p = f->value+12;
  a->out.labels = a->labels;
  for (i = 0; i < a->out.count; i++) {
    size_t length = (size_t)read_le(p, 8);
    const unsigned char *space;
    p += 8;
    space = memchr(p, ' ', length);
    if (!space || space == p || memchr(p, 0, length)) invalid(s);
    a->labels[i] = copy_bytes(s, (const char *)p, (size_t)(space-p));
    check_name(s, a->labels[i]);
    p += length;
  }
}

static void recheck(Artifact *a, const Model *base) {
  Store *s = &a->scratch;
  const Metadata *f = gguf_field(&a->wire, "tiller.program.ir");
  const unsigned char *ir;
  char root[DIGEST_SIZE];
  size_t size, header;
  uint64_t count;
  int i;
  if (!f || f->tag != ARRAY || read_le(f->value, 4) != U8 || f->length < 20)
    invalid(s);
  ir = f->value+12;
  size = f->length-12;
  sha3_256(ir, size, root);
  if (!text_is(&a->wire, "tiller.program.root", root) || memcmp(ir, "TIR1", 4))
    invalid(s);
  count = read_le(ir+4, 4);
  if (!count || count > TRACE_LIMIT) invalid(s);
  header = 8 + (size_t)count*68;
  if (header >= size || size-header > SOURCE_CAP) invalid(s);
  a->out.count = (int)count;
  output_labels(a);
  for (i = 0; i < a->out.count; i++) {
    unsigned id = (unsigned)read_le(ir+8+68*i, 4);
    char name[32];
    snprintf(name, sizeof(name), "g%u", id);
    a->names[i] = copy_bytes(s, name, strlen(name));
  }
  s->kernel.model = base;
  parse(&s->program, copy_bytes(s, (const char *)ir+header, size-header), size-header);
  if (!s->program.error.code) check_definitions(&s->kernel, &s->program);
  if (!s->program.error.code)
    select_values(&s->kernel, &s->program, a->out.count, a->names, a->out.values);
  if (s->program.error.code) {
    Diagnostic e = s->program.error;
    if (!strcmp(e.code, "OOM")) fail_store(s, 2, e.code, e.message, e.hint);
    fail_store(s, 1, "ARTIFACT_GRAPH", "compiled graph did not check",
               "compile a checked source and select concrete observations");
  }
}

static void decode(Artifact *a, const Model *given, const char *path) {
  Store *s = &a->scratch;
  const Model *base;
  Image expected = {0};
  ArtifactMode mode = OVERLAY;
  if (unsigned_field(&a->wire, "tiller.version") != 1) invalid(s);
  if (text_is(&a->wire, "tiller.mode", modes[BUNDLE])) mode = BUNDLE;
  else if (text_is(&a->wire, "tiller.mode", modes[CONTROL_VECTOR])) mode = CONTROL_VECTOR;
  else if (!text_is(&a->wire, "tiller.mode", modes[OVERLAY])) invalid(s);
  base = resolve_base(a, mode, given, path);
  recheck(a, base);
  /* This checks the complete IR, including root ordinals and definition
   * digests, canonical source, descriptions, padding and tensor bytes. */
  encode(s, &expected, base, &s->program, a->names, &a->out, mode);
  if (expected.bytes.size != a->wire.length ||
      memcmp(expected.bytes.data, a->wire.source, a->wire.length)) invalid(s);
}

static void cleanup(Artifact *a) {
  Store *s = &a->scratch;
  free_kernel(&s->kernel);
  free_program(&s->program);
  gguf_free(&s->model);
  gguf_free(&a->wire);
  release_memory(s);
}

static int load(Artifact *a, const char *path, const char *base) {
  Store *s = &a->scratch;
  if (setjmp(s->stop)) return s->status;
  check_model(s, gguf_load(&a->wire, path));
  decode(a, NULL, base);
  print_trace(a->out.count, a->labels, a->out.values);
  return 0;
}

int execute_artifact(const char *path, const char *base, Diagnostic *error) {
  Artifact a = {0};
  int status = load(&a, path, base);
  if (status) *error = a.scratch.error;
  cleanup(&a);
  return status;
}

static int same_result(const Value *x, const Value *y) {
  unsigned i;
  if (x->kind != y->kind) return 0;
  if (x->kind == POINT)
    return x->as.point.index == y->as.point.index &&
           x->as.point.of->size == y->as.point.of->size &&
           !!x->as.point.of->numeric == !!y->as.point.of->numeric;
  if (x->kind == SCALAR) {
    FxFormat a = x->as.scalar.of->numeric->fx, b = y->as.scalar.of->numeric->fx;
    return a.bits == b.bits && a.scale == b.scale && fx_eq(x->as.scalar.value, y->as.scalar.value);
  }
  if (!same_shape(&x->as.suspended.op->q->numeric->shape,
                  &y->as.suspended.op->q->numeric->shape)) return 0;
  for (i = 0; i < x->as.suspended.op->n; i++)
    if (!same_result(x->as.suspended.args[i], y->as.suspended.args[i])) return 0;
  return 1;
}

static void create_file(Store *s, const char *path, Buffer bytes) {
  const char *slash = strrchr(path, '/');
  const char *base = slash ? slash+1 : path;
  size_t dir = (size_t)(base-path), done = 0;
  char *temp = reserve(s, dir + sizeof(".tiller-XXXXXX"), 1);
  int fd, failed;
  mode_t mask;
  /* Keep the requested path absent until the data is on disk. Even a
   * destination named like our scratch file gets a distinct prefix. */
  memcpy(temp, path, dir);
  strcpy(temp+dir, *base == '.' ? "_tiller-XXXXXX" : ".tiller-XXXXXX");
  fd = mkstemp(temp);
  if (fd < 0) fail_store(s, 2, "IO", "cannot create temporary file", "choose a writable directory");
  while (done < bytes.size) {
    ssize_t n = write(fd, bytes.data+done, bytes.size-done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    done += (size_t)n;
  }
  /* mkstemp gives mode 0600; give the mode a plain create would give.
   * fsync before link, so a crash cannot expose a short final file. */
  mask = umask(0);
  umask(mask);
  failed = done != bytes.size || fchmod(fd, (mode_t)(0666 & ~mask)) || fsync(fd);
  failed = close(fd) || failed;
  /* link creates the destination exclusively, including under races. */
  if (!failed) failed = link(temp, path);
  unlink(temp);
  if (failed) fail_store(s, 2, "IO", "cannot finish artifact", "choose a fresh writable path");
}

static int build(Artifact *a, const Model *base, Program *p, ArtifactMode mode,
                 const char *path, Outputs *out) {
  Store *s = &a->scratch;
  Image image = {0};
  int i;
  if (setjmp(s->stop)) return s->status;
  if (!base)
    fail_store(s, 1, "MODEL_REQUIRED", "compilation requires a base GGUF", "pass --gguf FILE");
  encode(s, &image, base, p, out->labels, out, mode);
  check_model(s, gguf_parse(&a->wire, (const unsigned char *)image.bytes.data, image.bytes.size));
  decode(a, base, NULL);
  if (a->out.count != out->count) invalid(s);
  for (i = 0; i < out->count; i++)
    if (!same_result(out->values[i], a->out.values[i])) invalid(s);
  create_file(s, path, image.bytes);
  printf("{\"schema\":\"tiller-compile-v1\",\"ok\":true,\"mode\":\"%s\","
         "\"program_root\":\"%s\",\"weights_commitment\":\"%s\","
         "\"base_sha3_256\":\"%s\",\"outputs\":%d,\"bytes\":%zu,\"diagnostics\":[]}\n",
         modes[mode], image.root, image.commitment, s->model_hash, out->count, image.bytes.size);
  return 0;
}

int compile_artifact(const Kernel *k, Program *p, ArtifactMode mode, const char *path,
                     int count, char **names) {
  Artifact a = {0};
  Outputs out = {0};
  int status;
  out.count = count;
  out.labels = names;
  select_values(k, p, count, names, out.values);
  if (p->error.code) return 1;
  status = build(&a, k->model, p, mode, path, &out);
  if (status) p->error = a.scratch.error;
  cleanup(&a);
  return status;
}
