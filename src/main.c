/* tiller-lang CLI. Formatting needs only a successful parse. */
#include "store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LANGC_VERSION "0.5.0-s5"

typedef enum { CHECK, JSON, FMT, FMT_CHECK } Mode;
typedef enum { ACCEPT = 0, REFUSE = 1, FAULT = 2 } Verdict;

static void issue(Diagnostic *e, const char *code, const char *message, const char *hint) {
  e->code = code;
  e->message = message;
  e->hint = hint;
}

char *load_source(const char *file, Program *p) {
  int failed;
  size_t length;
  FILE *f = fopen(file, "rb");
  char *source;
  if (!f) {
    issue(&p->error, "IO", "cannot read the source file", "check the path");
    return NULL;
  }
  source = malloc(SOURCE_CAP + 1);
  if (!source) {
    fclose(f);
    issue(&p->error, "OOM", "cannot allocate source buffer", "free memory and retry");
    return NULL;
  }
  length = fread(source, 1, SOURCE_CAP + 1, f);
  failed = ferror(f);
  if (fclose(f) || failed) {
    issue(&p->error, "IO", "cannot read the source file", "check the path");
  } else if (length > SOURCE_CAP) {
    issue(&p->error, "IO_SIZE", "the source file is larger than 1 MiB",
          "split the program into smaller files");
  } else {
    parse(p, source, length);
    return source;
  }
  free(source);
  return NULL;
}

static void json(const Program *p) {
  const Diagnostic *e = &p->error;
  printf("{\"schema\":\"tiller-check-v1\",\"ok\":%s,\"counts\":{\"parsed\":%zu,"
         "\"typed\":%zu,\"laws_discharged\":%zu,\"tests_passed\":%zu,\"circuit_rows\":0},"
         "\"diagnostics\":[", e->code ? "false" : "true", p->parsed, p->typed, p->laws, p->tests);
  if (e->code) {
    size_t start = e->name.start.offset;
    printf("{\"code\":\"%s\",\"def\":", e->code);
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

static Verdict process(const char *file, Mode mode, const char *path) {
  Program p = {0};
  char *source = load_source(file, &p);
  Diagnostic *e = &p.error;
  Verdict v = ACCEPT;
  if (!source) v = FAULT;
  else if (e->code) v = strcmp(e->code, "OOM") == 0 ? FAULT : REFUSE;
  else if (mode == FMT || mode == FMT_CHECK) v = print_source(&p, mode);
  else {
    Model model = {0};
    Kernel k = {0};
    if (path) {
      v = (Verdict)model_diagnostic(e, gguf_load(&model, path));
      k.model = &model;
    }
    if (v == ACCEPT) {
      check_definitions(&k, &p);
      if (e->code) v = !strcmp(e->code, "OOM") ? FAULT : REFUSE;
    }
    free_kernel(&k);
    gguf_free(&model);
  }
  if (mode == JSON) json(&p);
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
  const char *model = NULL;
  if (argc == 2 && strcmp(argv[1], "--version") == 0) {
    puts("tiller langc " LANGC_VERSION);
    return finish(ACCEPT);
  }
  if (argc > 2 && !strcmp(argv[1], "--gguf")) {
    model = argv[2];
    argv += 2;
    argc -= 2;
  }
  if (argc == 3 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") != 0)
    return process(argv[2], CHECK, model);
  if (argc == 4 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") == 0)
    return process(argv[3], JSON, model);
  if (!model && argc == 3 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") != 0)
    return process(argv[2], FMT, NULL);
  if (!model && argc == 4 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") == 0)
    return process(argv[3], FMT_CHECK, NULL);
  {
    int status = store_command(argc, argv, model);
    if (status >= 0) return finish((Verdict)status);
  }
  fputs("usage: langc --version\n"
        "       langc [--gguf FILE] check [--json] FILE\n"
        "       langc fmt [--check] FILE\n"
        "       langc [--gguf FILE] [--db PATH] add|update|affected FILE\n"
        "       langc [--db PATH] rename OLD NEW\n"
        "       langc [--db PATH] export DIR\n"
        "       langc [--gguf FILE] [--db PATH] query affected FILE\n"
        "       langc [--db PATH] query FORM ARG\n", stderr);
  return FAULT;
}
