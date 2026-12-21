/* Closed source proofs. The schedule and the statement are derived by
 * the verifier, never imported from the proof or a cached store verdict. */
#define _POSIX_C_SOURCE 200809L
#include "whir.h"
#include "artifact.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
  ProofFormat format;
  EntryIdentity entry;
  char source[DIGEST_SIZE], input[DIGEST_SIZE];
  Hash output, tables, statement;
} Public;

static int problem(Program *p, int status, const char *code, const char *message, const char *hint) {
  p->error.code = code;
  p->error.message = message;
  p->error.hint = hint;
  return status;
}

static int memory_error(Program *p) {
  return problem(p,2,"OOM","cannot allocate proof workspace","free memory or use a smaller trace");
}

static int bind_values(Circuit *c, int count, const Value **values) {
  int i;
  for (i = 0; i < count; i++) {
    const Value *v = values[i];
    if (v->kind == SUSPENDED) {
      unsigned j, n = v->as.suspended.op->n;
      for (j = 0; j < n; j++)
        if (!circuit_pin(c,circuit_signal(v->as.suspended.args[j]))) return 0;
    } else if (!circuit_pin(c,circuit_signal(v))) return 0;
  }
  return 1;
}

static void input_port(Sha3 *h, Signal port) {
  absorb_word(h,port.id);
  if (!port.id) absorb_word(h,residue(port.value));
}

static Hash schedule(const Circuit *c) {
  Sha3 h = {0};
  size_t i;
  sha3_absorb(&h,"TBL1",4);
  absorb_word(&h,c->rows);
  for (i = 0; i < c->rows; i++) {
    const Gate *g = c->gates+i;
    const Rule *r = &g->rule;
    const int64_t coeff[] = {r->m,r->a,r->b,r->c,r->d,r->span,r->wide,
                             r->u,r->v,r->w,r->step,r->max};
    unsigned j;
    absorb_word(&h,g->kind);
    input_port(&h,g->x);
    input_port(&h,g->y);
    for (j = 0; j < sizeof(coeff)/sizeof(coeff[0]); j++) absorb_word(&h,residue(coeff[j]));
    absorb_word(&h,g->uses);
    absorb_word(&h,g->pinned);
    absorb_word(&h,residue(g->output));
  }
  return hash_end(&h);
}

static void statement(const Kernel *k, Public *s, int count) {
  const Program *p = k->program;
  Sha3 h = {0};
  sha3_256(p->source,p->length,s->source);
  sha3_256(p->source+p->input_start,p->length-p->input_start,s->input);
  s->tables = schedule(k->circuit);
  sha3_absorb(&h,s->format == RECURSIVE_WHIR ? "Tiller/TPW1" : "Tiller/TPF1",11);
  absorb_word(&h,PRIME);
  absorb_word(&h,EXPANSION);
  absorb_word(&h,QUERIES);
  absorb_word(&h,FINAL);
  absorb_word(&h,k->circuit->rows);
  absorb_word(&h,domain_size(k->circuit));
  absorb_word(&h,k->model != NULL);
  absorb_word(&h,(unsigned)count);
  if (s->format == RECURSIVE_WHIR) whir_parameters(&h);
  sha3_absorb(&h,s->entry.program,64);
  sha3_absorb(&h,s->entry.weights,64);
  sha3_absorb(&h,s->entry.base,64);
  sha3_absorb(&h,s->source,64);
  sha3_absorb(&h,s->input,64);
  sha3_absorb(&h,s->output.b,HASH_SIZE);
  sha3_absorb(&h,s->tables.b,HASH_SIZE);
  s->statement = hash_end(&h);
}

/* The optional external claim must be exactly the ordered run line.
 * This bound includes 64 maximal names plus all tensor elements. */
static int check_claim(Program *p, const char *path, Hash output) {
  unsigned char buf[8192];
  size_t total = 0, n;
  const size_t limit = TRACE_LIMIT*(SOURCE_CAP+8*TENSOR_LIMIT+1024);
  FILE *f = fopen(path,"rb");
  Sha3 h = {0};
  Hash got;
  int failed;
  if (!f) return problem(p,2,"IO","cannot open output claim","check the claim path");
  while ((n = fread(buf,1,sizeof(buf),f)) != 0) {
    total += n;
    if (total > limit) break;
    sha3_absorb(&h,buf,n);
  }
  failed = ferror(f);
  if (fclose(f) || failed)
    return problem(p,2,"IO","cannot read output claim","check the claim path");
  got = hash_end(&h);
  if (total > limit || memcmp(got.b,output.b,HASH_SIZE))
    return problem(p,1,"PROOF_CLAIM","output claim differs from the checked observations",
                   "supply the exact run JSON with names in request order and a final LF");
  return 0;
}

static int load_proof(Program *p, const char *path, ProofFormat format, Proof *proof) {
  FILE *f;
  int failed;
  proof->data = malloc(PROOF_CAP+1);
  if (!proof->data) return memory_error(p);
  f = fopen(path,"rb");
  if (!f) return problem(p,2,"IO","cannot open execution proof","check the proof path");
  proof->len = fread(proof->data,1,PROOF_CAP+1,f);
  failed = ferror(f);
  if (fclose(f) || failed)
    return problem(p,2,"IO","cannot read execution proof","check the proof path");
  if (proof->len > PROOF_CAP)
    return problem(p,2,"IO_SIZE","execution proof exceeds 4 MiB",
                   format == RECURSIVE_WHIR ? "use a TPW1 proof" : "use a TPF1 proof");
  return 0;
}

static int fresh_secret(Hash *key) {
  int fd = open("/dev/urandom",O_RDONLY);
  size_t got = 0;
  if (fd < 0) return 0;
  while (got < HASH_SIZE) {
    ssize_t n = read(fd,key->b+got,HASH_SIZE-got);
    if (n < 0) {
      if (errno == EINTR) continue;
      break;
    }
    if (!n) break;
    got += (size_t)n;
  }
  if (close(fd) || got != HASH_SIZE) {
    wipe_bytes(key,sizeof(*key));
    return 0;
  }
  return 1;
}

static void hex_string(Hash h) {
  unsigned i;
  putchar('"');
  for (i = 0; i < HASH_SIZE; i++) printf("%02x",(unsigned)h.b[i]);
  putchar('"');
}

static void receipt(const Public *s, int verify, int count, const Kernel *k, size_t bytes) {
  printf("{\"schema\":\"tiller-%s-v%d\",\"ok\":true,\"program_root\":\"%s\","
         "\"weights_commitment\":\"%s\",\"base_sha3_256\":",
         verify ? "verify" : "prove",s->format == RECURSIVE_WHIR ? 2 : 1,
         s->entry.program,s->entry.weights);
  if (k->model) printf("\"%s\"",s->entry.base);
  else fputs("null",stdout);
  printf(",\"source_sha3_256\":\"%s\",\"input_sha3_256\":\"%s\",\"output_sha3_256\":",
         s->source,s->input);
  hex_string(s->output);
  fputs(",\"table_root\":",stdout);
  hex_string(s->tables);
  fputs(",\"statement\":",stdout);
  hex_string(s->statement);
  if (s->format == RECURSIVE_WHIR) {
    unsigned i;
    printf(",\"format\":\"TPW1\",\"recursion_slots\":%u,\"whir_queries\":[",TAPE_SIZE);
    for (i = 0; i < WHIR_STAGES; i++) printf("%s%u",i ? "," : "",whir_shape[i].queries);
    putchar(']');
  }
  printf(",\"outputs\":%d,\"circuit_rows\":%zu,\"domain_rows\":%u,"
         "\"queries\":%u,\"bytes\":%zu,\"diagnostics\":[]}\n",
         count,k->circuit->rows,domain_size(k->circuit),QUERIES,bytes);
}

static int execution(Kernel *k, const Public *s, int verify, const char *path, Proof *proof) {
  Program *p = k->program;
  Circuit *c = k->circuit;
  ProofStatus status;
  int whir = s->format == RECURSIVE_WHIR;
  size_t i;
  if (verify) {
    int rc = load_proof(p,path,s->format,proof);
    if (rc) return rc;
    if (proof->len >= 4+HASH_SIZE && !memcmp(proof->data,whir ? "TPW1" : "TPF1",4) &&
        memcmp(proof->data+4,s->statement.b,HASH_SIZE))
      return problem(p,1,"PROOF_STATEMENT","proof is for a different execution",
                     "check the source, model, inputs and ordered observation names");
  } else {
    Hash secret;
    if (!fresh_secret(&secret))
      return problem(p,2,"PROOF_RANDOM","cannot read fresh prover randomness",
                     "restore operating system entropy and retry");
    status = whir ? prove_whir(c,s->statement,&secret,proof) :
                    prove_execution(c,s->statement,&secret,proof);
    wipe_bytes(&secret,sizeof(secret));
    if (status == PROOF_MEMORY) return memory_error(p);
    if (status != PROOF_OK)
      return problem(p,1,"PROOF_TRACE","execution does not satisfy the constraints",
                     "report the checked computation and compiler version");
  }
  /* Preflight the entire proof before exclusive publication. Do not pass
   * the prover's intermediate values to the mathematical verifier. */
  for (i = 0; i < c->rows; i++) {
    Gate *g = c->gates+i;
    if (g->x.id) g->x.value = 0;
    if (g->y.id) g->y.value = 0;
    g->z = 0;
  }
  status = whir ? verify_whir(c,s->statement,proof->data,proof->len) :
                  verify_execution(c,s->statement,proof->data,proof->len);
  if (status == PROOF_MEMORY) return memory_error(p);
  if (status != PROOF_OK)
    return problem(p,1,"PROOF_INVALID","invalid execution proof",
                   whir ? "supply the complete TPW1 proof for this execution" :
                          "supply the complete unmodified TPF1 proof for this execution");
  return verify ? 0 : publish_checked(path,proof->data,proof->len,&p->error);
}

int proof_command(Kernel *k, Program *p, ProofFormat format, int verify,
                  const char *path, const char *claim,
                  int count, char **names, int *bad_name) {
  const Value *values[TRACE_LIMIT];
  Public s;
  s.format = format;
  Proof proof = {0};
  int rc;
  *bad_name = select_values(k,p,count,names,values);
  if (p->error.code) return 1;
  if (k->circuit->oom) return memory_error(p);
  if (k->circuit->rows > CIRCUIT_LIMIT)
    return problem(p,1,"PROOF_LIMIT","execution exceeds 262144 circuit rows",
                   "prove a smaller closed program or split the stimulus set");
  if (!bind_values(k->circuit,count,values))
    return problem(p,1,"PROOF_OUTPUT","observation has no trace binding",
                   "select a concrete scalar, rank or tensor");
  trace_hash(count,names,values,s.output.b);
  if (claim && (rc = check_claim(p,claim,s.output)) != 0) return rc;
  rc = identify_entry(k,count,names,&s.entry);
  if (rc) return rc;
  statement(k,&s,count);
  rc = execution(k,&s,verify,path,&proof);
  if (!rc) receipt(&s,verify,count,k,proof.len);
  free(proof.data);
  return rc;
}
