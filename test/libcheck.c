/* Optional CPU measurement against llama.cpp 1.1.0. The portable gate
 * compares the same frozen rows with the Tiller CLI and C99 equations. */
#include <llama.h>
#include <gguf.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char trace[16384];
typedef struct {
  double peak, after;
  unsigned clipped, count;
} Measurement;

static void require(int ok, const char *why) {
  if (!ok) {
    fprintf(stderr, "libcheck: %s\n", why);
    exit(1);
  }
}

static void messages(enum ggml_log_level level, const char *msg, void *unused) {
  (void)unused;
  if (level == GGML_LOG_LEVEL_ERROR) fputs(msg, stderr);
}

static double bound(double y, unsigned *count) {
  if (y < -16.0) {
    (*count)++;
    return -16.0;
  }
  if (y > 32767.0/2048) {
    (*count)++;
    return 32767.0/2048;
  }
  return y;
}

static void check_bounds(void) {
  unsigned n = 0;
  require(bound(-17, &n) == -16.0 && bound(16, &n) == 32767.0/2048 && n == 2,
          "out-of-range clipping");
  require(bound(-16, &n) == -16.0 && bound(32767.0/2048, &n) == 32767.0/2048 &&
          bound(-0.5, &n) == -0.5 && bound(0, &n) == 0 && n == 2, "inside range");
}

/* This reader is specific to the canonical, checked-in output file. */
static void compare(Measurement *m, const char *name, const float *logits) {
  char key[128], *at;
  int i;
  snprintf(key, sizeof(key), "\"name\":\"%s\",\"bits\":16,\"scale\":11,\"shape\":[8],\"raw\":[", name);
  at = strstr(trace, key);
  require(at && logits && !strstr(at+1, key), name);
  at += strlen(key);
  printf("%s", name);
  for (i = 0; i < 8; i++) {
    char *end;
    long n = strtol(at, &end, 10);
    double x = n / 2048.0, y = logits[i], limited, d;
    require(end != at && *end == (i == 7 ? ']' : ',') && n >= -32768 && n <= 32767, "logit row");
    require(isfinite(y), "nonfinite llama.cpp output");
    at = end + 1;
    limited = bound(y, &m->clipped);
    m->count++;
    d = fabs(x-y);
    if (d > m->peak) m->peak = d;
    d = fabs(x-limited);
    if (d > m->after) m->after = d;
    printf(" %.9g", y);
  }
  putchar('\n');
}

static void run(Measurement *m, struct llama_model *model, int pairs) {
  static const char *names[] = {
    "redLogits", "goldLogits", "blueLogits", "inkLogits", "alternateLogits"
  };
  struct llama_context_params cp = llama_context_default_params();
  struct llama_context *ctx;
  struct llama_batch_ext *batch;
  int i;
  cp.n_ctx = 2;
  cp.n_batch = cp.n_ubatch = 2;
  cp.n_threads = cp.n_threads_batch = 1;
  cp.type_k = cp.type_v = GGML_TYPE_F32;
  cp.offload_kqv = cp.op_offload = false;
  cp.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_DISABLED;
  ctx = llama_init_from_model(model, cp);
  require(ctx != NULL, "context");
  batch = llama_batch_ext_init(ctx);
  require(batch != NULL, "batch");
  for (i = 0; i < (pairs ? 64 : 5); i++) {
    int p = pairs ? i/8 : (i == 4 ? 7 : 1);
    int q = pairs ? i%8 : (i == 4 ? 3 : 3+i);
    char label[4];
    llama_pos pos;
    llama_memory_clear(llama_get_memory(ctx), true);
    llama_batch_ext_clear(batch);
    for (pos = 0; pos < 2; pos++) {
      int id = pos ? q : p;
      int idx = llama_batch_ext_add_token(batch, 0, id);
      require(idx == pos && llama_batch_ext_set_pos(batch, idx, &pos) &&
              llama_batch_ext_set_output_logits(batch, idx, true), "token position");
    }
    require(llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch) == 0, "forward pass");
    if (!i && !pairs) compare(m, "firstLogits", llama_get_logits_ith(ctx, 0));
    snprintf(label, sizeof(label), "p%d%d", p, q);
    compare(m, pairs ? label : names[i], llama_get_logits_ith(ctx, 1));
  }
  llama_batch_ext_free(batch);
  llama_free(ctx);
}

/* Exercise the actual ggml file reader without starting inference.
 * The one-block fixture has no active llama.cpp control slot. */
static void vector_file(const char *path) {
  static const int raw[] = {3190, 1566, -1559, 899};
  struct ggml_context *data = NULL;
  struct gguf_init_params params = {false, &data};
  struct gguf_context *gguf = gguf_init_from_file(path, params);
  struct ggml_tensor *v;
  int64_t layers, arch, hint;
  int i;
  require(gguf && data && gguf_get_version(gguf) == 3, "read control vector");
  layers = gguf_find_key(gguf, "controlvector.layer_count");
  arch = gguf_find_key(gguf, "general.architecture");
  hint = gguf_find_key(gguf, "controlvector.model_hint");
  require(layers >= 0 && gguf_get_kv_type(gguf, layers) == GGUF_TYPE_INT32 &&
          gguf_get_val_i32(gguf, layers) == 1, "layer count");
  require(arch >= 0 && gguf_get_kv_type(gguf, arch) == GGUF_TYPE_STRING &&
          !strcmp(gguf_get_val_str(gguf, arch), "controlvector"), "architecture");
  require(hint >= 0 && gguf_get_kv_type(gguf, hint) == GGUF_TYPE_STRING &&
          !strcmp(gguf_get_val_str(gguf, hint), "llama"), "model hint");
  require(gguf_get_n_tensors(gguf) == 1 && gguf_find_tensor(gguf, "direction.1") == 0,
          "one-based direction");
  v = ggml_get_tensor(data, "direction.1");
  require(v && v->data && v->type == GGML_TYPE_F32 && ggml_n_dims(v) == 1 &&
          ggml_nelements(v) == 4, "direction shape");
  for (i = 0; i < 4; i++) require(((const float *)v->data)[i] == raw[i]/2048.0f, "control lane");
  gguf_free(gguf);
  ggml_free(data);
  puts("ggml: controlvector, llama, 1 layer, direction.1 F32[4] exact");
}

/* ggml can report a trailing singleton as a rank-one shape. Check both
 * extents explicitly. The portable gate also checks the stored ranks. */
static void adapter_file(const char *path) {
  static const char *keys[] = {"general.type", "general.architecture", "adapter.type"};
  static const char *values[] = {"adapter", "llama", "lora"};
  static const char *names[] = {"blk.0.attn_output.weight.lora_a", "blk.0.attn_output.weight.lora_b"};
  static const int raw[][4] = {{1102,1098,-1080,1120}, {754,383,-296,293}};
  struct ggml_context *data = NULL;
  struct gguf_init_params params = {false, &data};
  struct gguf_context *file = gguf_init_from_file(path, params);
  int64_t key;
  int i, j;
  require(file && data && gguf_get_version(file) == 3 && gguf_get_n_tensors(file) == 2,
          "read one adapter pair");
  for (i = 0; i < 3; i++) {
    key = gguf_find_key(file, keys[i]);
    require(key >= 0 && gguf_get_kv_type(file, key) == GGUF_TYPE_STRING &&
            !strcmp(gguf_get_val_str(file, key), values[i]), keys[i]);
  }
  key = gguf_find_key(file, "adapter.lora.alpha");
  require(key >= 0 && gguf_get_kv_type(file, key) == GGUF_TYPE_FLOAT32 &&
          gguf_get_val_f32(file, key) == 1.0f, "adapter alpha");
  for (i = 0; i < 2; i++) {
    struct ggml_tensor *v = ggml_get_tensor(data, names[i]);
    require(gguf_find_tensor(file, names[i]) == i && v && v->data && v->type == GGML_TYPE_F32 &&
            v->ne[0] == (i ? 1 : 4) && v->ne[1] == (i ? 4 : 1) && ggml_nelements(v) == 4,
            names[i]);
    for (j = 0; j < 4; j++)
      require(((const float *)v->data)[j] == raw[i][j]/2048.0f, "adapter coefficient");
  }
  gguf_free(file);
  ggml_free(data);
  puts("ggml: llama LoRA adapter, alpha 1, F32[4,1] and F32[1,4] exact");
}

int main(int argc, char **argv) {
  Measurement stats = {0};
  ggml_backend_dev_t no_offload[] = {NULL};
  struct llama_model_params mp;
  struct llama_model *model;
  size_t n;
  FILE *f;
  int pairs = argc == 4 && !strcmp(argv[3], "--pairs");
  if (argc == 3 && !strcmp(argv[1], "--adapter")) {
    adapter_file(argv[2]);
    return fflush(stdout) || ferror(stdout) ? 1 : 0;
  }
  if (argc == 3 && !strcmp(argv[1], "--control")) {
    vector_file(argv[2]);
    return fflush(stdout) || ferror(stdout) ? 1 : 0;
  }
  require(argc == 3 || pairs, "usage: libcheck MODEL TRACE [--pairs] | --control FILE | --adapter FILE");
  f = fopen(argv[2], "rb");
  require(f != NULL, "open trace");
  n = fread(trace, 1, sizeof(trace), f);
  require(n && n < sizeof(trace) && !ferror(f) && !fclose(f), "read trace");
  trace[n] = 0;
  check_bounds();
  llama_log_set(messages, NULL);
  llama_backend_init();
  mp = llama_model_default_params();
  mp.devices = no_offload;
  mp.n_gpu_layers = 0;
  mp.use_extra_bufts = false;
  model = llama_model_load_from_file(argv[1], mp);
  require(model && llama_vocab_n_tokens(llama_model_get_vocab(model)) == 8, "expected eight tokens");
  run(&stats, model, pairs);
  llama_model_free(model);
  llama_backend_free();
  printf("llama.cpp: n=%u clipped=%u max_abs=%.10g max_after_clamp=%.10g\n",
         stats.count, stats.clipped, stats.peak, stats.after);
  require(stats.count == (pairs ? 512u : 48u) && !stats.clipped &&
          stats.peak < (pairs ? 0.004 : 0.003), "logit error");
  return fflush(stdout) || ferror(stdout) ? 1 : 0;
}
