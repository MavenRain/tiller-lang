#ifndef TILLER_HTTP_H
#define TILLER_HTTP_H

#include "mcp_json.h"
#include "sha3.h"
#include "run.h"

/* One exchange per process. Only the operator supplies the mock ledger. */
#define HEAD_CAP 16384u
#define BODY_CAP (16u * 1024 * 1024)
#define CLAIM_CAP (4u * 1024 * 1024)
#define RESPONSE_CAP (4u * 1024 * 1024)
#define TERMS_CAP 4096
#define MODEL_TINY "cbea3f61c4a8986b0f5d67a27f163294d5b3ea68e24d812007473ebbe1a57a68"
#define MODEL_LLAMA "b2bdf4519b640b00b0db21b1394a0aa2c45593029250abf9f1b06b5b5ad34e92"
#define MODEL_LLAMA_EDIT "3fa49eb083fa8a154778df53a33540973ddbb8305af64c27e9fc8e3181034407"

typedef enum { UNKNOWN, CHECK_SOURCE, VERIFY_PROOF } Endpoint;
typedef enum { MOCK, DECLINE, FAIL_SETTLEMENT } Policy;

typedef struct {
  Endpoint op;
  const char *model, *base;
  char *prelude[2], *source, *names[TRACE_LIMIT], *claim;
  int libraries, count, whir;
  unsigned char *proof;
  size_t proof_size;
  Json *pins;
  char *payment;
  char request[DIGEST_SIZE], id[DIGEST_SIZE], ticket[DIGEST_SIZE];
} Request;

typedef struct {
  int status;
  const char *code;
  char *receipt;
  char required[TERMS_CAP], settlement[TERMS_CAP];
} Reply;

int fields(Json *obj, const char *const *keys, size_t count);
int equal_text(Json *obj, const char *key, const char *value);
int decode64(char *s, size_t *size);
int parse_body(Request *req, Json *obj);
int read_http(Request *req, Reply *reply);
int write_http(const Reply *reply);
int payment(Request *req, Reply *reply);
int exchange(const char *path, const Request *req, Reply *reply, Policy policy);
int report_traffic(const char *path);
void settled(const Request *req, Reply *reply, int success);
int price(Endpoint op);
void fingerprint(Request *req, const char *body, size_t bytes);
int compile_request(const Request *req, Reply *reply);
int match_pins(const Request *req, Json *receipt);

#endif
