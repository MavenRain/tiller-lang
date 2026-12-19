/* tiller-lang CLI. S1 parses and formats. No definitions are typed yet. */
#include "front.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LANGC_VERSION "0.1.0-s1"

typedef enum { CHECK, JSON, FMT, FMT_CHECK } Mode;
typedef enum { ACCEPT = 0, REFUSE = 1, FAULT = 2 } Verdict;

static void issue(Diagnostic *e, const char *code, const char *message, const char *hint) {
  e->code = code;
  e->message = message;
  e->hint = hint;
}

static char *load(const char *file, Program *p) {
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
         "\"typed\":0,\"laws_discharged\":0,\"tests_passed\":0,\"circuit_rows\":0},"
         "\"diagnostics\":[", e->code ? "false" : "true", p->parsed);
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

static Verdict process(const char *file, Mode mode) {
  Program p = {0};
  char *source = load(file, &p);
  Diagnostic *e = &p.error;
  Verdict v = ACCEPT;
  if (!source) v = FAULT;
  else if (e->code) v = strcmp(e->code, "OOM") == 0 ? FAULT : REFUSE;
  else if (mode == FMT || mode == FMT_CHECK) v = print_source(&p, mode);
  else if (p.first) {
    issue(e, "NOT_YET_TYPED", "definitions have been parsed but not type checked",
          "use langc fmt to inspect the syntax until S2");
    e->name = p.first->name;
    e->at = p.first->at.start;
    v = REFUSE;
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
  if (argc == 2 && strcmp(argv[1], "--version") == 0) {
    puts("tiller langc " LANGC_VERSION);
    return finish(ACCEPT);
  }
  if (argc == 3 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") != 0)
    return process(argv[2], CHECK);
  if (argc == 4 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") == 0)
    return process(argv[3], JSON);
  if (argc == 3 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") != 0)
    return process(argv[2], FMT);
  if (argc == 4 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") == 0)
    return process(argv[3], FMT_CHECK);
  fputs("usage: langc --version\n"
        "       langc check [--json] FILE\n"
        "       langc fmt [--check] FILE\n", stderr);
  return FAULT;
}
