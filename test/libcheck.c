/* Optional CPU measurement against llama.cpp 1.1.0. The portable gate
 * compares the same frozen rows with the Tiller CLI and C99 equations. */
#include <llama.h>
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

int main(int argc, char **argv) {
  Measurement stats = {0};
  ggml_backend_dev_t no_offload[] = {NULL};
  struct llama_model_params mp;
  struct llama_model *model;
  size_t n;
  FILE *f;
  int pairs = argc == 4 && !strcmp(argv[3], "--pairs");
  require(argc == 3 || pairs, "usage: libcheck MODEL TRACE [--pairs]");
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
