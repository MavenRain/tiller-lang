/* Black-box compiler round trips plus independent checks of the wire
 * contract. Keep every write in a fresh directory and reopen each file. */
#define _POSIX_C_SOURCE 200809L
#include "coefficients.h"
#include "../src/gguf.h"
#include "../src/sha3.h"
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __APPLE__
extern char *mkdtemp(char *);
#endif

#define LLAMA TEST_BUILD "/llama.gguf"
#define EDIT TEST_BUILD "/llama-edit.gguf"
#define TINY TEST_BUILD "/tiny.gguf"
#define BASE "--gguf", LLAMA
#define LIBS "--prelude", TEST_ROOT "/prelude/llama.tl", "--prelude", TEST_ROOT "/prelude/control.tl"
#define STIMULUS TEST_ROOT "/examples/control.tl"
#define OLD TEST_ROOT "/test/s5/model.tl"
#define RENAMED TEST_ROOT "/test/s7/portable.tl"
#define NAMES "direction", "beforeBlock", "afterBlock", "baseline", "earlyScores", "steered", \
              "beforeToken", "afterToken", "nextPiece", "following", "outputLength"
#define COMMAND(status, error, ...) \
  run(status, error, (const char *const[]){"langc", __VA_ARGS__, NULL})

static char dir[] = TEST_BUILD "/artifact-XXXXXX";
static char reply[65536], expected[65536];
static unsigned written, refused;

static void require(int ok, const char *what) {
  if (ok) return;
  fprintf(stderr, "artifact: %s (see %s/out and err)\n", what, dir);
  exit(1);
}

static void read_text(const char *path, char *dst) {
  FILE *f = fopen(path, "rb");
  size_t n;
  require(f != NULL, path);
  n = fread(dst, 1, sizeof(reply)-1, f);
  require(!ferror(f) && feof(f) && !fclose(f), path);
  dst[n] = 0;
}

static void run(int status, const char *error, const char *const args[]) {
  pid_t pid = fork();
  int result;
  require(pid >= 0, "fork");
  if (!pid) {
    if (!freopen("out", "wb", stdout) || !freopen("err", "wb", stderr)) _exit(126);
    execv(TEST_BUILD "/langc", (char *const *)args);
    _exit(127);
  }
  require(waitpid(pid, &result, 0) == pid && WIFEXITED(result) && WEXITSTATUS(result) == status,
          error ? error : "successful command");
  read_text("err", reply);
  require(error ? strstr(reply, error) != NULL : !reply[0], error ? error : "unexpected stderr");
  read_text("out", reply);
  require(strstr(reply, status ? "\"ok\":false" : "\"ok\":true") != NULL, "JSON status");
  if (status) {
    require(strstr(reply, error) != NULL, "diagnostic");
    if (strstr(reply, "tiller-run-v1")) require(strstr(reply, "\"trace\":[]") != NULL, "empty trace");
    refused++;
  }
}

static void open_model(Model *m, const char *path) {
  require(gguf_load(m, path) == MODEL_OK, path);
}

static void save(const char *path, const void *bytes, size_t size) {
  FILE *f = fopen(path, "wb");
  require(f && fwrite(bytes, 1, size, f) == size && !fclose(f), path);
}

static const Metadata *field(const Model *m, const char *key, unsigned tag) {
  const Metadata *f = gguf_field(m, key);
  require(f && f->tag == tag, key);
  return f;
}

static uint64_t number(const unsigned char *p, unsigned n) {
  uint64_t x = 0;
  while (n) x = x*256 + p[--n];
  return x;
}

static void string(const Model *m, const char *key, const char *value) {
  const Metadata *f = field(m, key, 8);
  size_t n = strlen(value);
  require(f->length == n+8 && number(f->value, 8) == n && !memcmp(f->value+8, value, n), key);
}

static int same_field(const Model *a, const Model *b, const char *key, unsigned tag) {
  const Metadata *x = field(a, key, tag), *y = field(b, key, tag);
  return x->length == y->length && !memcmp(x->value, y->value, x->length);
}

/* Rebuild the model commitment from the coefficient specification,
 * independent of the writer, descriptor parser and stored bytes. */
static unsigned char *little(unsigned char *p, uint64_t n, unsigned width) {
  while (width--) {
    *p++ = (unsigned char)(n % 256);
    n /= 256;
  }
  return p;
}

static void llama_commitment(char digest[DIGEST_SIZE]) {
  static const unsigned ids[] = {KEY, ATTN_GAIN, MIX, QUERY, VALUE, DOWN, GATE,
                                 FFN_GAIN, UP, HEAD, FINAL_GAIN, EMBEDDING};
  unsigned char bytes[4096], *p = bytes;
  unsigned i, j;
  memcpy(p, "TWT1", 4);
  p = little(p+4, MATRIX_COUNT, 4);
  for (i = 0; i < MATRIX_COUNT; i++) {
    const Coefficients *w = &coefficients[ids[i]];
    size_t n = strlen(w->name), len = w->inputs*(w->outputs ? w->outputs : 1);
    unsigned char data[128];
    char hash[DIGEST_SIZE];
    require(len <= 32 && n <= 64 && sizeof(float) == 4, "coefficient bounds");
    if (i) require(strcmp(coefficients[ids[i-1]].name, w->name) < 0, "tensor order");
    p = little(p, n, 8);
    memcpy(p, w->name, n);
    p = little(p+n, 0, 4);
    p = little(p, w->outputs ? 2 : 1, 4);
    p = little(p, w->inputs, 8);
    if (w->outputs) p = little(p, w->outputs, 8);
    p = little(p, 4*len, 8);
    for (j = 0; j < len; j++) {
      float v = w->ticks[j]/64.0f;
      uint32_t bits;
      memcpy(&bits, &v, 4);
      little(data+4*j, bits, 4);
    }
    sha3_256(data, 4*len, hash);
    memcpy(p, hash, 64);
    p += 64;
  }
  sha3_256(bytes, (size_t)(p-bytes), digest);
}

static void artifact(Model *m, const char *path, const char *base, const char *mode,
                     unsigned count) {
  char digest[DIGEST_SIZE];
  const Metadata *in, *ir, *out;
  const char *model = base ? base : LLAMA;
  Model original = {0};
  open_model(m, path);
  open_model(&original, model);
  require(number(field(m, "tiller.version", 4)->value, 4) == 1, "wire version");
  string(m, "tiller.mode", mode);
  sha3_256(original.source, original.length, digest);
  string(m, "tiller.base.sha3_256", digest);
  if (!strcmp(model, LLAMA)) {
    llama_commitment(digest);
    string(m, "tiller.weights.commitment", digest);
  }
  in = field(m, "tiller.entry.inputs", 9);
  out = field(m, "tiller.entry.outputs", 9);
  require(in->length == 12 && number(in->value, 4) == 8 && !number(in->value+4, 8), "inputs");
  require(number(out->value, 4) == 8 && number(out->value+4, 8) == count, "outputs");
  ir = field(m, "tiller.program.ir", 9);
  require(number(ir->value, 4) == 0 && ir->length > 12+8+68*count &&
          !memcmp(ir->value+12, "TIR1", 4) && number(ir->value+16, 4) == count, "graph header");
  sha3_256(ir->value+12, ir->length-12, digest);
  string(m, "tiller.program.root", digest);
  if (!strcmp(mode, "bundle")) {
    size_t i;
    require(m->count == original.count && m->field_count == original.field_count+8, "bundle");
    for (i = 0; i < m->count; i++) {
      const Weight *x = m->items+i, *y = original.items+i;
      require(!strcmp(x->name, y->name) && x->encoding == y->encoding &&
              same_shape(&x->shape, &y->shape) && x->bytes == y->bytes &&
              x->offset == y->offset && !memcmp(x->data, y->data, x->bytes), "bundled tensor");
    }
    require(original.metadata_end >= 24 &&
            !memcmp(m->source+24, original.source+24, original.metadata_end-24), "base metadata");
    COMMAND(0, NULL, "run", "--artifact", path);
  } else {
    if (!strcmp(mode, "overlay")) require(m->count == 0 && m->field_count == 8, "overlay");
    COMMAND(0, NULL, "--gguf", base, "run", "--artifact", path);
  }
  require(strstr(reply, "\"schema\":\"tiller-run-v1\"") && !strcmp(reply, expected), path);
  gguf_free(&original);
  written++;
}

static void damage(const Model *m, const unsigned char *p, const char *code) {
  size_t pos = (size_t)(p-m->source);
  require(pos < m->length, "mutation offset");
  m->owned[pos] ^= 1;
  save("bad.gguf", m->source, m->length);
  m->owned[pos] ^= 1;
  COMMAND(1, code, BASE, "run", "--artifact", "bad.gguf");
}

/* Mutate the IR with a matching envelope hash. The loader must actually
 * check and canonicalize the graph, not just validate the outer digest. */
static void change_graph(const Model *m, size_t index, const char *code) {
  const Metadata *ir = field(m, "tiller.program.ir", 9);
  const Metadata *root = field(m, "tiller.program.root", 8);
  unsigned char *p = m->owned + (ir->value+12-m->source);
  unsigned char *hash = m->owned + (root->value+8-m->source);
  char original[64], new_hash[DIGEST_SIZE];
  unsigned char old;
  require(index < ir->length-12, "IR position");
  old = p[index];
  memcpy(original, hash, 64);
  p[index] = old == '0' ? '1' : '0';
  sha3_256(p, ir->length-12, new_hash);
  memcpy(hash, new_hash, 64);
  save("bad.gguf", m->source, m->length);
  memcpy(hash, original, 64);
  p[index] = old;
  COMMAND(1, code, BASE, "run", "--artifact", "bad.gguf");
}

static void check_vector(void) {
  static const int raw[] = {3190, 1566, -1559, 899};
  Model m = {0};
  const Weight *w;
  unsigned j;
  COMMAND(0, NULL, BASE, LIBS, "run", STIMULUS, "direction");
  strcpy(expected, reply);
  COMMAND(0, NULL, BASE, LIBS, "compile", "--control", STIMULUS, "v.gguf", "direction");
  artifact(&m, "v.gguf", LLAMA, "controlvector", 1);
  string(&m, "general.architecture", "controlvector");
  string(&m, "controlvector.model_hint", "llama");
  require(!gguf_field(&m, "adapter.type") &&
          number(field(&m, "controlvector.layer_count", 5)->value, 4) == 1, "layer count");
  w = gguf_find(&m, "direction.1", 11);
  require(w && m.count == 1 && w->shape.rank == 1 && w->shape.dim[0] == 4 &&
          w->encoding == ENCODED_F32 && !w->offset && w->bytes == 16, "direction layout");
  for (j = 0; j < 4; j++) {
    uint32_t word = (uint32_t)number(w->data + 4*j, 4);
    float x;
    memcpy(&x, &word, sizeof(x));
    require(x == raw[j]/2048.0, "exact direction lane");
  }
  damage(&m, w->data+3, "ARTIFACT_FORMAT");
  damage(&m, m.source+m.metadata_end+8+10, "ARTIFACT_FORMAT");
  damage(&m, field(&m, "controlvector.layer_count", 5)->value, "ARTIFACT_FORMAT");
  damage(&m, m.source+m.length-1, "ARTIFACT_FORMAT");
  gguf_free(&m);
}

static void comparison(void) {
  Model a = {0}, b = {0}, copy = {0}, edit = {0}, base = {0};
  const Metadata *out, *arch;
  static const char prefix[] = "direction Tensor[4] Fx[16,11] ";
  read_text(TEST_ROOT "/examples/control.run.json", expected);
  COMMAND(0, NULL, BASE, LIBS, "compile", STIMULUS, "overlay.gguf", NAMES);
  artifact(&a, "overlay.gguf", LLAMA, "overlay", 11);
  out = field(&a, "tiller.entry.outputs", 9);
  require(number(out->value+12, 8) == strlen(prefix)+64 &&
          !memcmp(out->value+20, prefix, strlen(prefix)), "output description");
  COMMAND(0, NULL, BASE, LIBS, "compile", "--bundle", STIMULUS, "bundle.gguf", NAMES);
  artifact(&b, "bundle.gguf", LLAMA, "bundle", 11);
  require(same_field(&a, &b, "tiller.program.ir", 9) &&
          same_field(&a, &b, "tiller.program.root", 8) &&
          same_field(&a, &b, "tiller.entry.outputs", 9), "bundle graph");
  COMMAND(0, NULL, BASE, LIBS, "compile", STIMULUS, "copy.gguf", NAMES);
  artifact(&copy, "copy.gguf", LLAMA, "overlay", 11);
  require(a.length == copy.length && !memcmp(a.source, copy.source, a.length), "deterministic bytes");
  gguf_free(&copy);

  COMMAND(1, "MODEL_REQUIRED", "run", "--artifact", "overlay.gguf");
  COMMAND(1, "ARTIFACT_BASE", "--gguf", EDIT, "run", "--artifact", "overlay.gguf");
  COMMAND(1, "ARTIFACT_BASE", BASE, "run", "--artifact", "bundle.gguf");
  COMMAND(1, "ARTIFACT_FORMAT", "run", "--artifact", LLAMA);
  COMMAND(2, "IO", BASE, LIBS, "compile", STIMULUS, "overlay.gguf", "direction");
  open_model(&copy, "overlay.gguf");
  require(a.length == copy.length && !memcmp(a.source, copy.source, a.length), "exclusive output");
  gguf_free(&copy);
  damage(&a, field(&a, "tiller.version", 4)->value, "ARTIFACT_FORMAT");
  damage(&a, field(&a, "tiller.program.root", 8)->value+8, "ARTIFACT_FORMAT");
  damage(&a, field(&a, "tiller.weights.commitment", 8)->value+8, "ARTIFACT_FORMAT");
  damage(&a, field(&a, "tiller.base.sha3_256", 8)->value+8, "ARTIFACT_BASE");
  damage(&a, field(&a, "tiller.entry.inputs", 9)->value, "ARTIFACT_FORMAT");
  damage(&a, out->value+20+strlen(prefix), "ARTIFACT_FORMAT");
  damage(&a, field(&a, "tiller.program.ir", 9)->value+13, "ARTIFACT_FORMAT");
  change_graph(&a, 12, "ARTIFACT_FORMAT");
  change_graph(&a, 8+68*11, "ARTIFACT_GRAPH");
  save("truncated.gguf", a.source, a.metadata_end-1);
  COMMAND(1, "GGUF_FORMAT", BASE, "run", "--artifact", "truncated.gguf");
  if (a.length > a.metadata_end) {
    save("truncated.gguf", a.source, a.length-1);
    COMMAND(1, "ARTIFACT_FORMAT", BASE, "run", "--artifact", "truncated.gguf");
  }

  /* Preserve all tensors while changing the architecture metadata. */
  open_model(&base, LLAMA);
  arch = field(&base, "general.architecture", 8);
  base.owned[arch->value+8-base.source] = 'L';
  save("alternate.gguf", base.source, base.length);
  gguf_free(&base);
  COMMAND(1, "ARTIFACT_BASE", "--gguf", "alternate.gguf", "run", "--artifact", "overlay.gguf");
  COMMAND(0, NULL, "--gguf", "alternate.gguf", LIBS, "compile", STIMULUS, "meta.gguf", NAMES);
  artifact(&edit, "meta.gguf", "alternate.gguf", "overlay", 11);
  require(same_field(&a, &edit, "tiller.weights.commitment", 8) &&
          !same_field(&a, &edit, "tiller.base.sha3_256", 8) &&
          !same_field(&a, &edit, "tiller.program.root", 8), "metadata-only change");
  gguf_free(&edit);
  COMMAND(0, NULL, "--gguf", EDIT, LIBS, "run", STIMULUS, NAMES);
  strcpy(expected, reply);
  COMMAND(0, NULL, "--gguf", EDIT, LIBS, "compile", STIMULUS, "edit.gguf", NAMES);
  artifact(&edit, "edit.gguf", EDIT, "overlay", 11);
  require(!same_field(&a, &edit, "tiller.weights.commitment", 8) &&
          !same_field(&a, &edit, "tiller.program.root", 8), "coefficient change");
  gguf_free(&edit);
  gguf_free(&a);
  gguf_free(&b);
}

/* Keep the original single-prelude reading path. Include an axis
 * twice so repeated selections share a node and retain both positions. */
static void reading(void) {
  const char *lib = TEST_ROOT "/prelude/llama.tl", *source = TEST_ROOT "/examples/read.tl";
  static const char prefix[] = "prompt Axis[8] ";
  Model m = {0};
  const Metadata *out, *ir;
  COMMAND(0, NULL, BASE, "--prelude", lib, "run", source,
          "prompt", "hidden", "score", "threshold", "vote", "prompt");
  strcpy(expected, reply);
  COMMAND(0, NULL, BASE, "--prelude", lib, "compile", source, "reading.gguf",
          "prompt", "hidden", "score", "threshold", "vote", "prompt");
  artifact(&m, "reading.gguf", LLAMA, "overlay", 6);
  out = field(&m, "tiller.entry.outputs", 9);
  require(out->length >= 20+strlen(prefix)+64 && number(out->value+12, 8) == strlen(prefix)+64 &&
          !memcmp(out->value+20, prefix, strlen(prefix)), "axis description");
  ir = field(&m, "tiller.program.ir", 9);
  require(!memcmp(ir->value+20, ir->value+20+5*68, 68), "same node in both positions");
  gguf_free(&m);
  require(!remove("reading.gguf"), "remove reading overlay");
}

static void portable(void) {
  Model a = {0}, b = {0}, c = {0};
  COMMAND(0, NULL, "--gguf", TINY, "run", OLD, "score", "decoded");
  strcpy(expected, reply);
  COMMAND(0, NULL, "--gguf", TINY, "compile", "--bundle", OLD, "mixed.gguf", "score", "decoded");
  artifact(&a, "mixed.gguf", TINY, "bundle", 2);
  COMMAND(0, NULL, "--gguf", TINY, "run", RENAMED, "renamed", "values");
  strcpy(expected, reply);
  COMMAND(0, NULL, "--gguf", TINY, "compile", RENAMED, "alias.gguf", "renamed", "values");
  artifact(&b, "alias.gguf", TINY, "overlay", 2);
  require(same_field(&a, &b, "tiller.program.ir", 9) &&
          same_field(&a, &b, "tiller.program.root", 8) &&
          !same_field(&a, &b, "tiller.entry.outputs", 9), "alpha and closure invariance");
  COMMAND(0, NULL, "--gguf", TINY, "run", RENAMED, "values", "renamed");
  strcpy(expected, reply);
  COMMAND(0, NULL, "--gguf", TINY, "compile", RENAMED, "order.gguf", "values", "renamed");
  artifact(&c, "order.gguf", TINY, "overlay", 2);
  require(!same_field(&b, &c, "tiller.program.root", 8), "ordered roots");
  gguf_free(&a);
  gguf_free(&b);
  gguf_free(&c);
}

/* Vary only the descriptor used for the output count. This exercises
 * two physical slots without pretending to have a two-block forward pass. */
static void two_slots(void) {
  static const int raw[2][4] = {{3190, 1566, -1559, 899}, {523, -151, -12, 251}};
  Model base = {0}, wire = {0};
  const Metadata *blocks;
  unsigned i, j;
  open_model(&base, LLAMA);
  blocks = field(&base, "llama.block_count", 4);
  little(base.owned+(blocks->value-base.source), 2, 4);
  save("two.gguf", base.source, base.length);
  gguf_free(&base);
  COMMAND(0, NULL, "--gguf", "two.gguf", LIBS, "run", STIMULUS, "direction", "afterBlock");
  strcpy(expected, reply);
  COMMAND(0, NULL, "--gguf", "two.gguf", LIBS, "compile", "--control", STIMULUS,
          "slots.gguf", "direction", "afterBlock");
  artifact(&wire, "slots.gguf", "two.gguf", "controlvector", 2);
  require(wire.count == 2 &&
          number(field(&wire, "controlvector.layer_count", 5)->value, 4) == 2, "two vectors");
  for (i = 0; i < 2; i++) {
    const Weight *w = gguf_find(&wire, i ? "direction.2" : "direction.1", 11);
    require(w && w->offset == 32*i && w->encoding == ENCODED_F32 && w->bytes == 16 &&
            w->shape.rank == 1 && w->shape.dim[0] == 4, "layer offset and shape");
    for (j = 0; j < 4; j++) {
      uint32_t bits = (uint32_t)number(w->data+4*j, 4);
      float x;
      memcpy(&x, &bits, sizeof(x));
      require(x == raw[i][j]/2048.0, "ordered layer output");
    }
  }
  gguf_free(&wire);
}

static void trace_limit(void) {
  const char *args[76] = {"langc", BASE, LIBS, "compile", TEST_ROOT "/test/s7/prompts.tl",
                          "all.gguf"};
  char labels[64][4];
  Model m = {0};
  unsigned i;
  for (i = 0; i < 64; i++) {
    snprintf(labels[i], 4, "g%u%u", i/8, i%8);
    args[10+i] = labels[i];
  }
  read_text(TEST_ROOT "/test/s7/pairs.run.json", expected);
  run(0, NULL, args);
  artifact(&m, "all.gguf", LLAMA, "overlay", 64);
  gguf_free(&m);
  args[9] = "none.gguf";
  args[74] = labels[0];
  run(1, "RUN_COUNT", args);
}

static void bad_requests(void) {
  COMMAND(1, "MODEL_REQUIRED", "compile", TEST_ROOT "/test/s7/open.tl", "none.gguf", "nilOffset");
  COMMAND(1, "RUN_COUNT", BASE, LIBS, "compile", STIMULUS, "none.gguf");
  COMMAND(1, "RUN_NAME", BASE, LIBS, "compile", STIMULUS, "none.gguf", "absent");
  COMMAND(1, "RUN_OUTPUT", BASE, LIBS, "compile", STIMULUS, "none.gguf", "direction", "twoPass");
  COMMAND(1, "CONTROL_SHAPE", BASE, LIBS, "compile", "--control", STIMULUS, "none.gguf", "steered");
  COMMAND(1, "CONTROL_SHAPE", BASE, LIBS, "compile", "--control", STIMULUS, "none.gguf", "strength");
  COMMAND(1, "CONTROL_MODEL", BASE, LIBS, "compile", "--control", STIMULUS, "none.gguf",
          "direction", "afterBlock");
  COMMAND(1, "CONTROL_MODEL", "--gguf", TINY, "compile", "--control", OLD, "none.gguf", "decoded");
  COMMAND(1, "ARTIFACT_BASE", "--gguf", "bundle.gguf", LIBS, "compile", STIMULUS,
          "none.gguf", "direction");
  COMMAND(1, "PATH_BOUNDARY", BASE, "compile", TEST_ROOT "/test/s7/distinct.tl",
          "none.gguf", "S");
  require(access("none.gguf", F_OK) != 0, "failed compile left a file");
}

/* Interrupt only the child while writing a bundle. A completed path
 * must be absent and immediately reusable even after a fatal signal. */
static void interrupted_write(void) {
  const char *source = TEST_ROOT "/test/s7/open.tl";
  const char *args[] = {"langc", BASE, "compile", "--bundle", source, "retry.gguf", "nilOffset", NULL};
  Model m = {0};
  int status;
  pid_t pid = fork();
  require(pid >= 0, "fork interrupted writer");
  if (!pid) {
    const struct rlimit limit = {1024, 1024}, none = {0, 0};
    if (setrlimit(RLIMIT_CORE, &none) || setrlimit(RLIMIT_FSIZE, &limit) ||
        signal(SIGXFSZ, SIG_DFL) == SIG_ERR) _exit(126);
    execv(TEST_BUILD "/langc", (char *const *)args);
    _exit(127);
  }
  require(waitpid(pid, &status, 0) == pid && WIFSIGNALED(status) &&
          WTERMSIG(status) == SIGXFSZ, "file limit must interrupt writer");
  require(access("retry.gguf", F_OK) != 0, "interrupted write exposed final path");
  /* SIGXFSZ prevented normal cleanup. This fresh directory belongs
   * entirely to the test and the interrupted writer was its first user. */
  {
    DIR *d = opendir(".");
    struct dirent *entry;
    require(d != NULL, "open interruption directory");
    while ((entry = readdir(d)) != NULL)
      if (!strncmp(entry->d_name, ".tiller-", 8))
        require(!remove(entry->d_name), "remove interrupted scratch file");
    require(!closedir(d), "close interruption directory");
  }
  COMMAND(0, NULL, BASE, "run", source, "nilOffset");
  strcpy(expected, reply);
  run(0, NULL, args);
  artifact(&m, "retry.gguf", LLAMA, "bundle", 1);
  gguf_free(&m);
  {
    struct stat st;
    mode_t mask = umask(0);
    umask(mask);
    require(!stat("retry.gguf", &st) && (st.st_mode & 0777) == (mode_t)(0666 & ~mask),
            "artifact mode must follow the umask");
  }
  require(!remove("retry.gguf"), "remove retried bundle");
}

static void cleanup(void) {
  static const char *const files[] = {
    "v.gguf", "overlay.gguf", "bundle.gguf", "copy.gguf", "alternate.gguf",
    "bad.gguf", "truncated.gguf", "meta.gguf", "edit.gguf", "mixed.gguf",
    "alias.gguf", "order.gguf", "two.gguf", "slots.gguf", "all.gguf", "out", "err"
  };
  size_t i;
  for (i = 0; i < sizeof(files)/sizeof(*files); i++) require(!remove(files[i]), files[i]);
  require(!chdir(TEST_BUILD) && !rmdir(dir), "remove temporary directory");
}

int main(void) {
  require(mkdtemp(dir) && !chdir(dir), "fresh directory");
  interrupted_write();
  comparison();
  check_vector();
  reading();
  portable();
  two_slots();
  trace_limit();
  bad_requests();
  cleanup();
  printf("s7 artifacts: %u files reloaded, %u refusals, graph and tensor identities ok\n",
         written, refused);
  return 0;
}
