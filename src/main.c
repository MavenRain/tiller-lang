/*
 * tiller-lang: langc, S0 stub.
 *
 * C99. TinyCC builds and gates it (make check).
 *
 * S0 accepts only an empty program (zero definitions). Each other program
 * gets the refusal NOT_YET at the position of its first byte that is not
 * white space. The parser lands in S1 (docs/PLAN.md).
 *
 * Exit codes: 0 accepted, 1 refused, 2 file fault or usage fault.
 */
#include <stdio.h>
#include <string.h>

#define LANGC_VERSION "0.0.0-s0"
#define SOURCE_CAP 1048576L

typedef enum { VERDICT_ACCEPT = 0, VERDICT_REFUSE = 1, VERDICT_FAULT = 2 } verdict;

typedef enum { SCAN_EMPTY, SCAN_CONTENT, SCAN_IO, SCAN_OVER_CAP } scan_kind;

typedef struct {
  long line;
  long col;
} position;

typedef struct {
  scan_kind kind;
  position first; /* first byte that is not white space; valid for SCAN_CONTENT */
} source_scan;

typedef enum { FORM_TEXT, FORM_JSON } output_form;

static int is_space_byte(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

static source_scan scan_source(const char *path) {
  source_scan scan;
  position here;
  long size = 0;
  int c = 0;
  int seen = 0;
  int read_fault = 0;
  FILE *f = fopen(path, "rb");
  scan.kind = SCAN_IO;
  scan.first.line = 0;
  scan.first.col = 0;
  here.line = 1;
  here.col = 1;
  if (f == NULL) {
    return scan;
  }
  while (size <= SOURCE_CAP && (c = fgetc(f)) != EOF) {
    size++;
    if (!seen && !is_space_byte(c)) {
      seen = 1;
      scan.first = here;
    }
    if (c == '\n') {
      here.line++;
      here.col = 1;
    } else {
      here.col++;
    }
  }
  read_fault = ferror(f);
  fclose(f);
  if (read_fault) {
    scan.kind = SCAN_IO;
  } else if (size > SOURCE_CAP) {
    scan.kind = SCAN_OVER_CAP;
  } else if (seen) {
    scan.kind = SCAN_CONTENT;
  } else {
    scan.kind = SCAN_EMPTY;
  }
  return scan;
}

static const char *ZERO_COUNTS =
    "\"counts\":{\"parsed\":0,\"typed\":0,\"laws_discharged\":0,\"tests_passed\":0,\"circuit_rows\":0}";

static void json_accept(void) {
  printf("{\"schema\":\"tiller-check-v1\",\"ok\":true,%s,\"diagnostics\":[]}\n", ZERO_COUNTS);
}

static void json_diagnostic(const char *code, position at, const char *message, const char *hint) {
  printf("{\"schema\":\"tiller-check-v1\",\"ok\":false,%s,\"diagnostics\":[{\"code\":\"%s\",\"def\":null,"
         "\"line\":%ld,\"col\":%ld,\"message\":\"%s\",\"hint\":\"%s\"}]}\n",
         ZERO_COUNTS, code, at.line, at.col, message, hint);
}

static void text_diagnostic(const char *code, position at, const char *message, const char *hint) {
  fprintf(stderr, "langc: %s %ld:%ld: %s (hint: %s)\n", code, at.line, at.col, message, hint);
}

static verdict report(output_form form, verdict v, const char *code, position at, const char *message,
                      const char *hint) {
  if (form == FORM_JSON) {
    json_diagnostic(code, at, message, hint);
  }
  text_diagnostic(code, at, message, hint);
  return v;
}

static verdict check_file(output_form form, const char *path) {
  source_scan scan = scan_source(path);
  position none;
  none.line = 0;
  none.col = 0;
  switch (scan.kind) {
    case SCAN_EMPTY:
      if (form == FORM_JSON) {
        json_accept();
      } else {
        printf("ok\n");
      }
      return VERDICT_ACCEPT;
    case SCAN_CONTENT:
      return report(form, VERDICT_REFUSE, "NOT_YET", scan.first, "the S0 langc accepts only an empty program",
                    "the parser lands in S1; see docs/PLAN.md");
    case SCAN_IO:
      return report(form, VERDICT_FAULT, "IO", none, "cannot read the source file", "check the path");
    case SCAN_OVER_CAP:
      return report(form, VERDICT_FAULT, "IO_SIZE", none, "the source file is larger than 1 MiB",
                    "split the program into smaller files");
  }
  return report(form, VERDICT_FAULT, "IO", none, "unknown scan result", "report this as a langc bug");
}

static verdict usage(void) {
  fprintf(stderr,
          "usage: langc --version\n"
          "       langc check [--json] FILE\n");
  return VERDICT_FAULT;
}

int main(int argc, char **argv) {
  if (argc == 2 && strcmp(argv[1], "--version") == 0) {
    printf("tiller langc %s\n", LANGC_VERSION);
    return VERDICT_ACCEPT;
  }
  if (argc == 3 && strcmp(argv[1], "check") == 0) {
    return check_file(FORM_TEXT, argv[2]);
  }
  if (argc == 4 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") == 0) {
    return check_file(FORM_JSON, argv[3]);
  }
  return usage();
}
