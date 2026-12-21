/* The compiler is selected at build time. Anonymous, rewound files are the
 * only bridge from JSON values to compiler file arguments. */
#define _POSIX_C_SOURCE 200809L
#include "http.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
  FILE *file[6]; /* model, two preludes, stimulus, claim, proof */
  char path[6][32];
  unsigned used;
} Inputs;

static char *snapshot(Inputs *inputs, const void *data, size_t n) {
  unsigned i=inputs->used;
  FILE *f;
  if (i>=6 || !(f=tmpfile())) return NULL;
  inputs->file[inputs->used++]=f;
  if (fwrite(data,1,n,f)!=n || fflush(f) || fseek(f,0,SEEK_SET) ||
      fcntl(fileno(f),F_SETFD,0)<0) return NULL;
  snprintf(inputs->path[i],sizeof inputs->path[i],"/dev/fd/%d",fileno(f));
  return inputs->path[i];
}

static char *model_copy(const Request *req, Inputs *inputs) {
  FILE *f=fopen(req->model,"rb");
  char pin[DIGEST_SIZE], *result=NULL;
  unsigned char *bytes;
  size_t n;
  if (!f) return NULL;
  bytes=malloc(MODEL_LIMIT+1);
  if (bytes) {
    n=fread(bytes,1,MODEL_LIMIT+1,f);
    if (n<=MODEL_LIMIT && !ferror(f) && feof(f)) {
      sha3_256(bytes,n,pin);
      if (!strcmp(req->base,pin)) result=snapshot(inputs,bytes,n);
    }
    free(bytes);
  }
  if (fclose(f)) return NULL;
  return result;
}

static int invoke(const Request *r, Inputs *in, FILE *out) {
  char *argv[TRACE_LIMIT+16];
  int i, n=0, status;
  pid_t child, waited;
  argv[n++]=HTTP_BUILD "/langc";
  if (r->model) {
    argv[n++]="--gguf";
    argv[n++]=model_copy(r,in);
  }
  for (i=0;i<r->libraries;i++) {
    argv[n++]="--prelude";
    argv[n++]=snapshot(in,r->prelude[i],strlen(r->prelude[i]));
  }
  if (r->op==CHECK_SOURCE) {
    argv[n++]="check";
    argv[n++]="--json";
  } else {
    argv[n++]="verify";
    if (r->whir) argv[n++]="--whir";
    argv[n++]="--claim";
    argv[n++]=snapshot(in,r->claim,strlen(r->claim));
  }
  argv[n++]=snapshot(in,r->source,strlen(r->source));
  if (r->op==VERIFY_PROOF) {
    argv[n++]=snapshot(in,r->proof,r->proof_size);
    for (i=0;i<r->count;i++) argv[n++]=r->names[i];
  }
  for (i=0;i<n;i++) if (!argv[i]) return -1;
  argv[n]=NULL;
  child=fork();
  if (child<0) return -1;
  if (!child) {
    struct rlimit limit;
    int fd=open("/dev/null",O_RDWR);
    if (fd<0 || dup2(fd,0)<0 || dup2(fd,2)<0 || dup2(fileno(out),1)<0 ||
        getrlimit(RLIMIT_FSIZE,&limit)) _exit(125);
    if (limit.rlim_max==RLIM_INFINITY || limit.rlim_max>RESPONSE_CAP)
      limit.rlim_max=RESPONSE_CAP;
    if (limit.rlim_cur==RLIM_INFINITY || limit.rlim_cur>limit.rlim_max)
      limit.rlim_cur=limit.rlim_max;
    if (setrlimit(RLIMIT_FSIZE,&limit)) _exit(125);
    close(fd);
    signal(SIGALRM,SIG_DFL);
    alarm(60);
    execv(argv[0],argv);
    _exit(126);
  }
  do waited=waitpid(child,&status,0); while (waited<0 && errno==EINTR);
  if (waited!=child || !WIFEXITED(status)) return -1;
  return WEXITSTATUS(status);
}

static int inspect_reply(const Request *r, Reply *reply, FILE *out, int rc) {
  const char *schema=r->op==CHECK_SOURCE ? "tiller-check-v1" :
                     r->whir ? "tiller-verify-v2" : "tiller-verify-v1";
  static char line[RESPONSE_CAP+1], copy[RESPONSE_CAP+1];
  Json values[MCP_VALUES], *ok, *diagnostics;
  size_t n;
  if (rc<0 || rc>2 || fseek(out,0,SEEK_SET)) return 500;
  n=fread(line,1,sizeof line,out);
  if (n<2 || n>RESPONSE_CAP || !feof(out) || ferror(out) ||
      line[n-1]!='\n' || memchr(line,'\n',n-1)) return 500;
  line[n]=0;
  memcpy(copy,line,n+1);
  if (mcp_parse(copy,n,values) || !equal_text(values,"schema",schema)) return 500;
  ok=member(values,"ok");
  diagnostics=member(values,"diagnostics");
  if (!ok || ok->kind!=(rc?J_FALSE:J_TRUE) || !diagnostics ||
      diagnostics->kind!=J_ARRAY || (diagnostics+1==diagnostics->next)!=(rc==0))
    return 500;
  if (!rc && r->op==VERIFY_PROOF && !match_pins(r,values)) {
    reply->code="PIN_MISMATCH";
    return 422;
  }
  reply->receipt=line;
  return rc==0 ? 200 : rc==1 ? 422 : 500;
}

int compile_request(const Request *req, Reply *reply) {
  Inputs in={0};
  FILE *out=tmpfile();
  int status, rc, fault=0;
  reply->code="COMPILER_FAULT";
  if (!out) return 500;
  rc=invoke(req,&in,out);
  while (in.used) if (fclose(in.file[--in.used])) fault=1;
  status=fault ? 500 : inspect_reply(req,reply,out,rc);
  if (fclose(out) || fault) {
    reply->code="COMPILER_FAULT";
    reply->receipt=NULL;
    return 500;
  }
  return status;
}
