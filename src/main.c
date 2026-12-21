/* tiller-lang CLI. Formatting needs only a successful parse. */
#include "cli.h"
#include "store.h"
#include "artifact.h"
#include "proof.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const char *model, *prelude[2];
  int libraries;
  int count;
  char **names;
  ArtifactMode mode;
  ProofFormat format;
  const char *output, *target, *claim;
} Inputs;

typedef enum { CHECK, JSON, FMT, FMT_CHECK, RUN, COMPILE, ARTIFACT, PROVE, VERIFY } Mode;
typedef enum { ACCEPT = 0, REFUSE = 1, FAULT = 2 } Verdict;

static void issue(Diagnostic *e, const char *code, const char *message, const char *hint) {
  e->code = code;
  e->message = message;
  e->hint = hint;
}

static void oversized(Program *p) {
  issue(&p->error, "IO_SIZE", "the source file is larger than 1 MiB",
        "split the program into smaller files");
}

static int read_part(const char *file, Program *p, char *source, size_t *length) {
  FILE *f = fopen(file, "rb");
  int failed;
  size_t n;
  if (!f) {
    issue(&p->error, "IO", "cannot read the source file", "check the path");
    return 0;
  }
  n = fread(source + *length, 1, SOURCE_CAP + 1 - *length, f);
  *length += n;
  failed = ferror(f);
  if (fclose(f) || failed)
    issue(&p->error, "IO", "cannot read the source file", "check the path");
  else if (*length > SOURCE_CAP) oversized(p);
  return !p->error.code;
}

/* A prelude is a source prefix. The shared cap includes a separating LF
 * when needed, so a trailing comment cannot swallow the first definition. */
static char *load_program(const Inputs *in, const char *file, Program *p) {
  int i;
  size_t length = 0, input_start;
  char *source = malloc(SOURCE_CAP + 1);
  if (!source) {
    issue(&p->error, "OOM", "cannot allocate source buffer", "free memory and retry");
    return NULL;
  }
  for (i = 0; in && i < in->libraries; i++) {
    if (!read_part(in->prelude[i], p, source, &length)) goto failure;
    if (length && source[length-1] != '\n') {
      if (length == SOURCE_CAP) {
        oversized(p);
        goto failure;
      }
      source[length++] = '\n';
    }
  }
  input_start = length;
  if (!read_part(file, p, source, &length)) goto failure;
  parse(p, source, length);
  p->input_start = input_start;
  return source;
failure:
  free(source);
  return NULL;
}

char *load_source(const char *file, Program *p) {
  return load_program(NULL, file, p);
}

static void json(const Program *p, Mode mode, int observation, ProofFormat format) {
  const Diagnostic *e = &p->error;
  if (mode == RUN || mode == ARTIFACT)
    fputs("{\"schema\":\"tiller-run-v1\",\"ok\":false,\"trace\":[],\"diagnostics\":[", stdout);
  else if (mode == PROVE || mode == VERIFY)
    printf("{\"schema\":\"tiller-%s-v%d\",\"ok\":false,\"diagnostics\":[",
           mode == PROVE ? "prove" : "verify", format == RECURSIVE_WHIR ? 2 : 1);
  else if (mode == COMPILE)
    fputs("{\"schema\":\"tiller-compile-v1\",\"ok\":false,\"diagnostics\":[", stdout);
  else printf("{\"schema\":\"tiller-check-v1\",\"ok\":%s,\"counts\":{\"parsed\":%zu,"
              "\"typed\":%zu,\"laws_discharged\":%zu,\"tests_passed\":%zu,\"circuit_rows\":%zu},"
              "\"diagnostics\":[", e->code ? "false" : "true", p->parsed, p->typed, p->laws,
              p->tests, p->circuit_rows);
  if (e->code) {
    size_t start = e->name.start.offset;
    printf("{\"code\":\"%s\",", e->code);
    if (observation) printf("\"observation\":%d,", observation);
    fputs("\"def\":", stdout);
    /* Only ASCII identifiers enter the JSON from the input. The remaining
     * strings are fixed compiler messages, with no interpolated source. */
    if (e->name.end > start)
      printf("\"%.*s\"", (int)(e->name.end - start), p->source + start);
    else
      fputs("null", stdout);
    printf(",\"line\":%u,\"col\":%u,\"message\":\"%s\",\"hint\":\"%s\"}",
           e->at.line, e->at.col, e->message, e->hint);
  }
  puts("]}");
}

static Verdict print_source(Program *p, Mode mode) {
  size_t length, same = 0;
  char *text = format(p, &length);
  Verdict v = ACCEPT;
  if (!text) return FAULT;
  if (mode == FMT) {
    if (fwrite(text, 1, length, stdout) != length) v = FAULT;
  } else {
    while (same < length && same < p->length && text[same] == p->source[same]) same++;
    if (same != length || same != p->length) {
      issue(&p->error, "FMT_DIFF", "source differs from canonical text", "run langc fmt FILE");
      p->error.at = after_prefix(p->source, same);
      v = REFUSE;
    }
  }
  free(text);
  return v;
}

static Verdict finish(Verdict result) {
  if (fflush(stdout) || ferror(stdout)) {
    fputs("langc: IO 0:0: cannot write stdout (hint: check the output stream)\n", stderr);
    return FAULT;
  }
  return result;
}

int model_diagnostic(Diagnostic *e, ModelIssue error) {
  switch (error) {
    case MODEL_OK: return 0;
    case MODEL_IO:
      issue(e, "IO", "cannot read the GGUF file", "check the model path");
      return 2;
    case MODEL_SIZE:
      issue(e, "IO_SIZE", "the GGUF file exceeds 16 MiB", "use a smaller model");
      return 2;
    case MODEL_OOM:
      issue(e, "OOM", "cannot allocate the GGUF reader", "free memory and retry");
      return 2;
    case MODEL_FORMAT:
      issue(e, "GGUF_FORMAT", "invalid or truncated GGUF v3 file",
            "check metadata, tensor dimensions, alignment, offsets and payloads");
      return 1;
    case MODEL_UNSUPPORTED:
      issue(e, "UNSUPPORTED_GGML_TYPE", "unsupported ggml tensor type",
            "use F32, F16, BF16 or Q8_0");
      return 1;
    case MODEL_NONFINITE:
      issue(e, "GGUF_NONFINITE", "nonfinite tensor value or block scale",
            "provide finite weights and Q8_0 scales");
      return 1;
  }
  return 2;
}

static Verdict process(const char *file, Mode mode, Inputs in) {
  Program p = {0};
  char *source = mode == ARTIFACT ? NULL : load_program(&in, file, &p);
  Diagnostic *e = &p.error;
  int observation = 0;
  Verdict v = ACCEPT;
  if (mode == ARTIFACT) v = (Verdict)execute_artifact(file, in.model, e);
  else if (!source) v = FAULT;
  else if (e->code) v = strcmp(e->code, "OOM") == 0 ? FAULT : REFUSE;
  else if (mode == FMT || mode == FMT_CHECK) v = print_source(&p, mode);
  else {
    Model model = {0};
    Kernel k = {0};
    Circuit circuit = {0};
    circuit.record = mode == PROVE || mode == VERIFY;
    if (mode == JSON || circuit.record) k.circuit = &circuit;
    if (in.model) {
      v = (Verdict)model_diagnostic(e, gguf_load(&model, in.model));
      k.model = &model;
    }
    if (v == ACCEPT) {
      check_definitions(&k, &p);
      if (!e->code) p.circuit_rows = circuit.rows;
      if (!e->code && mode == RUN) observation = write_trace(&k, &p, in.count, in.names);
      if (!e->code && circuit.record)
        v = (Verdict)proof_command(&k, &p, in.format, mode == VERIFY, in.output, in.claim,
                                   in.count, in.names, &observation);
      else if (!e->code && mode == COMPILE)
        v = (Verdict)compile_artifact(&k, &p, in.mode, in.output, in.target, in.count, in.names);
      else if (e->code) v = !strcmp(e->code, "OOM") ? FAULT : REFUSE;
    }
    free(circuit.gates);
    free_kernel(&k);
    gguf_free(&model);
  }
  if (mode == JSON || ((mode == RUN || mode == ARTIFACT || mode == COMPILE ||
                       mode == PROVE || mode == VERIFY) && e->code))
    json(&p, mode, observation, in.format);
  if (mode == CHECK && v == ACCEPT) puts("ok");
  if (e->code) {
    fprintf(stderr, "langc: %s %u:%u: %s (hint: %s)\n", e->code, e->at.line, e->at.col,
            e->message, e->hint);
  }
  free_program(&p);
  free(source);
  return finish(v);
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "mcp")) return mcp_serve(NULL);
  if (argc == 4 && !strcmp(argv[1], "--db") && !strcmp(argv[3], "mcp"))
    return mcp_serve(argv[2]);
  return tiller_cli(argc, argv);
}

int tiller_cli(int argc, char **argv) {
  Inputs in = {0};
  if (argc == 2 && strcmp(argv[1], "--version") == 0) {
    puts("tiller langc " LANGC_VERSION);
    return finish(ACCEPT);
  }
  if (argc > 2 && !strcmp(argv[1], "--gguf") && strncmp(argv[2], "--", 2)) {
    in.model = argv[2];
    argv += 2;
    argc -= 2;
  }
  while (argc > 2 && !strcmp(argv[1], "--prelude") && in.libraries < 2 &&
         strncmp(argv[2], "--", 2)) {
    in.prelude[in.libraries++] = argv[2];
    argv += 2;
    argc -= 2;
  }
  if (argc == 3 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") != 0)
    return process(argv[2], CHECK, in);
  if (argc == 4 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") == 0)
    return process(argv[3], JSON, in);
  if (argc >= 4 && (!strcmp(argv[1], "prove") || !strcmp(argv[1], "verify"))) {
    int start = 2, checking = !strcmp(argv[1], "verify");
    if (!strcmp(argv[start], "--whir")) {
      in.format = RECURSIVE_WHIR;
      start++;
    }
    if (checking && argc > start+1 && !strcmp(argv[start], "--claim") &&
        strncmp(argv[start+1], "--", 2)) {
      in.claim = argv[start+1];
      start += 2;
    }
    if (argc >= start+2 && strncmp(argv[start], "--", 2) &&
        strncmp(argv[start+1], "--", 2)) {
      in.output = argv[start+1];
      in.count = argc-start-2;
      in.names = argv+start+2;
      return process(argv[start], checking ? VERIFY : PROVE, in);
    }
  }
  if (argc >= 3 && !strcmp(argv[1], "compile")) {
    int start = 2;
    if (!strcmp(argv[start], "--bundle")) { in.mode = BUNDLE; start++; }
    else if (!strcmp(argv[start], "--control")) { in.mode = CONTROL_VECTOR; start++; }
    else if (!strcmp(argv[start], "--lora") && argc > start+1 &&
             strncmp(argv[start+1], "--", 2)) {
      in.mode = LORA_ADAPTER;
      in.target = argv[start+1];
      start += 2;
    }
    if (argc >= start + 2 && strncmp(argv[start], "--", 2) &&
        strncmp(argv[start + 1], "--", 2)) {
      in.output = argv[start + 1];
      in.count = argc - start - 2;
      in.names = argv + start + 2;
      return process(argv[start], COMPILE, in);
    }
  }
  if (argc >= 3 && !strcmp(argv[1], "run") && !strcmp(argv[2], "--artifact")) {
    if (argc == 4 && !in.libraries) return process(argv[3], ARTIFACT, in);
  } else if (argc >= 3 && !strcmp(argv[1], "run")) {
    in.count = argc - 3;
    in.names = argv + 3;
    return process(argv[2], RUN, in);
  }
  if (!in.libraries) {
    int status;
    if (!in.model && argc == 3 && !strcmp(argv[1], "fmt") && strcmp(argv[2], "--check"))
      return process(argv[2], FMT, in);
    if (!in.model && argc == 4 && !strcmp(argv[1], "fmt") && !strcmp(argv[2], "--check"))
      return process(argv[3], FMT_CHECK, in);
    status = store_command(argc, argv, in.model);
    if (status >= 0) return finish((Verdict)status);
  }
  fputs("usage: langc --version\n"
        "       langc [--db PATH] mcp\n"
        "       langc [--gguf FILE] [--prelude FILE] [--prelude FILE] check [--json] FILE\n"
        "       langc [--gguf FILE] [--prelude FILE] [--prelude FILE] run FILE NAME [NAME ...]\n"
        "       langc [--gguf FILE] [--prelude LIB] [--prelude LIB] prove [--whir] FILE OUT NAME [NAME ...]\n"
        "       langc [--gguf FILE] [--prelude LIB] [--prelude LIB] verify [--whir] [--claim JSON] FILE PROOF NAME [NAME ...]\n"
        "       langc --gguf BASE [--prelude LIB] [--prelude LIB] compile [--bundle|--control] FILE OUT NAME [NAME ...]\n"
        "       langc --gguf BASE [--prelude LIB] [--prelude LIB] compile --lora WEIGHT FILE OUT A B\n"
        "       langc [--gguf BASE] run --artifact OUT\n"
        "       langc fmt [--check] FILE\n"
        "       langc [--gguf FILE] [--db PATH] add|update|affected FILE\n"
        "       langc [--db PATH] rename OLD NEW\n"
        "       langc [--db PATH] export DIR\n"
        "       langc [--gguf FILE] [--db PATH] query affected FILE\n"
        "       langc [--db PATH] query FORM ARG\n", stderr);
  return FAULT;
}
