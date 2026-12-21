/* Independent HTTP client. Exercise the installed binaries over actual
 * file descriptors, with SQLite as the JSON reader and a separate codec. */
#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <sqlite3.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>
#include "cli.h"
#include "sha3.h"
#ifdef __APPLE__
extern char *mkdtemp(char *);
#endif

#define MOCK TEST_BUILD "/http-mock"
#define MB (1024*1024)
#define BUILD_JSON(dst,...) query(dst,sizeof(dst),__VA_ARGS__)
#define KEY "payment-identifier"
#define ID "test_order_00000001"
#define TICKET "test_ticket_0000001"

static sqlite3 *db;
static char directory[]=TEST_BUILD "/http-XXXXXX", ledger[sizeof directory+32];
static char request[18*MB], body[17*MB], copy[17*MB], response[65536];
static char terms[8192], signature[16384], payment[8192], receipt[4096], stats[4096];
static char *line;
static const char *phase="setup", *samples, *route="check";

static void check(int ok, const char *why) {
  if (!ok) {
    fprintf(stderr,"http %s: %s (%s)\n",phase,why,directory);
    exit(1);
  }
}

static void query(char *dest, size_t cap, const char *sql, ...) {
  va_list args;
  sqlite3_stmt *s=NULL;
  int i, n;
  const unsigned char *result;
  check(sqlite3_prepare_v2(db,sql,-1,&s,NULL)==SQLITE_OK,sql);
  va_start(args,sql);
  for (i=1;i<=sqlite3_bind_parameter_count(s);i++) {
    const char *arg=va_arg(args,const char *);
    check(sqlite3_bind_text(s,i,arg,-1,SQLITE_TRANSIENT)==SQLITE_OK,"bind");
  }
  va_end(args);
  check(sqlite3_step(s)==SQLITE_ROW,sql);
  result=sqlite3_column_text(s,0);
  n=sqlite3_column_bytes(s,0);
  check(result && n>=0 && (size_t)n<cap,sql);
  memcpy(dest,result,(size_t)n+1);
  check(sqlite3_step(s)==SQLITE_DONE && sqlite3_finalize(s)==SQLITE_OK,"single row");
}

static void expect(const char *data, const char *expr) {
  char sql[2048], answer[32];
  check(snprintf(sql,sizeof sql,"SELECT (%s)",expr)<(int)sizeof sql,"predicate length");
  BUILD_JSON(answer,sql,data);
  check(!strcmp(answer,"1"),expr);
}

static size_t read_file(const char *path, char *into, size_t cap) {
  FILE *f=fopen(path,"rb");
  size_t n;
  check(f!=NULL,path);
  n=fread(into,1,cap,f);
  check(n<cap && feof(f) && !ferror(f) && !fclose(f),path);
  into[n]=0;
  return n;
}

static void sample(const char *name, const char *data) {
  char path[4096];
  FILE *out;
  int fd, n;
  if (!samples) return;
  n=snprintf(path,sizeof path,"%s/%s",samples,name);
  check(n>0 && (size_t)n<sizeof path,"sample path");
  fd=open(path,O_CREAT|O_EXCL|O_WRONLY,0600);
  check(fd>=0,name);
  out=fdopen(fd,"wb");
  check(out && fwrite(data,1,strlen(data),out)==strlen(data) && !fclose(out),name);
}

static const char chars[]=
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void encode(char *out, size_t cap, const char *in, size_t bytes) {
  unsigned acc=0, bits=0;
  size_t i, n=0;
  check(cap>4*((bytes+2)/3),"base64 buffer");
  for (i=0;i<bytes;i++) {
    acc=(acc<<8)|(unsigned char)in[i];
    bits+=8;
    while (bits>=6) {
      bits-=6;
      out[n++]=chars[(acc>>bits)&63];
    }
  }
  if (bits) out[n++]=chars[(acc<<(6-bits))&63];
  while (n%4) out[n++]='=';
  out[n]=0;
}

static void decode(const char *header, char *out, size_t cap) {
  char encoded[16384];
  const char *at=strstr(response,header), *end;
  size_t n=0;
  unsigned acc=0, bits=0;
  check(at!=NULL,header);
  at+=strlen(header);
  end=strstr(at,"\r\n");
  check(end && end<line && !strstr(end,header),"single header");
  for (const char *p=at;p<end && *p!='=';p++) {
    const char *digit=strchr(chars,*p);
    check(digit!=NULL,"base64 digit");
    acc=(acc<<6)|(unsigned)(digit-chars);
    bits+=6;
    if (bits>=8) {
      bits-=8;
      check(n+1<cap,"header bytes");
      out[n++]=(char)(acc>>bits);
    }
  }
  out[n]=0;
  encode(encoded,sizeof encoded,out,n);
  check(n && strlen(out)==n && strlen(encoded)==(size_t)(end-at) &&
        !memcmp(encoded,at,strlen(encoded)),"canonical base64");
  expect(out,"json_valid(?1)");
}

typedef struct { pid_t pid; FILE *stream; } Job;

static Job start(const char *mode, int broken) {
  FILE *input=tmpfile(), *out=broken?fopen("/dev/null","rb"):tmpfile();
  pid_t pid;
  check(input && out && fputs(request,input)>=0 && !fflush(input) &&
        !fseek(input,0,SEEK_SET),"temporary descriptors");
  pid=fork();
  check(pid>=0,"fork");
  if (!pid) {
    if (dup2(fileno(input),0)<0 || dup2(fileno(out),1)<0) _exit(123);
    execl(MOCK,MOCK,mode,ledger,(char *)NULL);
    _exit(124);
  }
  check(!fclose(input),"close input");
  return (Job){pid,out};
}

static void finish(Job job, int code) {
  int status;
  size_t n;
  check(waitpid(job.pid,&status,0)==job.pid && WIFEXITED(status) &&
        WEXITSTATUS(status)==code,"adapter exit");
  if (!code) {
    check(!fseek(job.stream,0,SEEK_SET),"rewind");
    n=fread(response,1,sizeof response,job.stream);
    check(n && n<sizeof response && feof(job.stream) && !ferror(job.stream),"complete output");
    response[n]=0;
    check(strlen(response)==n,"no embedded NUL");
  }
  check(!fclose(job.stream),"close output");
}

/* Reconstruct the order from the actual request and decoded offer. */
static void binding(void) {
  char digest[DIGEST_SIZE], fields[512], quoted[DIGEST_SIZE];
  const char *bytes=strstr(request,"\r\n\r\n");
  check(bytes!=NULL,"request separator");
  bytes+=4;
  sha3_256(bytes,strlen(bytes),digest);
  BUILD_JSON(fields,
    "SELECT concat_ws(char(10),?1,'POST '||(?2->'resource'->>'url'),"
    "t->>'scheme',t->>'network',t->>'asset',t->>'payTo',t->>'amount',?3) "
    "FROM (SELECT ?2->'accepts'->0 t)",LANGC_VERSION,terms,digest);
  sha3_256(fields,strlen(fields),digest);
  BUILD_JSON(quoted,"SELECT ?1->'accepts'->0->'extra'->>'requestSha3'",terms);
  check(!strcmp(digest,quoted),"version, method, resource, terms and exact body digest");
}

static void inspect(int status, const char *error) {
  const char *length, *allow, *p;
  char *head_end, *end=NULL;
  unsigned long declared;
  int got=0, cl_count=0;
  line=strstr(response,"\r\n\r\n");
  length=strstr(response,"\r\nContent-Length: ");
  if (sscanf(response,"HTTP/1.1 %d",&got)!=1 || got!=status) {
    fprintf(stderr,"expected %d, got %.160s\n",status,response);
    check(0,"HTTP status");
  }
  check(line && length && length<line && strstr(response,"\r\nConnection: close\r\n") &&
        strstr(response,"\r\nContent-Type: application/json\r\n") &&
        strstr(response,"\r\nCache-Control: no-store\r\n"),"headers");
  head_end=line;
  allow=strstr(response,"\r\nAllow: ");
  check(status==405 ? (allow && allow<head_end && !strncmp(allow,"\r\nAllow: POST\r\n",15))
                    : (!allow || allow>=head_end),"allow header");
  for (p=strstr(response,"\r\n"); p && p<head_end; p=strstr(p+2,"\r\n"))
    if (!strncasecmp(p+2,"Content-Length:",15)) cl_count++;
  check(cl_count==1 && length[18]>='0' && length[18]<='9',"content length header");
  declared=strtoul(length+18,&end,10);
  line+=4;
  check(end && end<=head_end && end[0]=='\r' && end[1]=='\n' &&
        (length[18]!='0' || end==length+19) &&
        strlen(line)==declared && *line && line[strlen(line)-1]=='\n',"content length and LF");
  expect(line,"json_valid(?1)");
  check((strstr(response,"\r\nPAYMENT-REQUIRED: ")!=NULL)==(status==402),"challenge header");
  if (status==402) {
    decode("\r\nPAYMENT-REQUIRED: ",terms,sizeof terms);
    expect(terms,"?1->>'x402Version'=2 AND json_array_length(?1,'$.accepts')=1 "
      "AND ?1->'accepts'->0->>'scheme'='exact' AND ?1->'accepts'->0->>'network'='tiller:offline' "
      "AND ?1->'accepts'->0->>'asset'='XXX' AND ?1->'accepts'->0->>'payTo'='UNCONFIGURED' "
      "AND ?1->'accepts'->0->>'maxTimeoutSeconds'=60 AND json_type(?1,'$.accepts[0].extra.mock')='true' "
      "AND ?1->'accepts'->0->'extra'->>'decimals'=2 "
      "AND length(?1->'accepts'->0->'extra'->>'requestSha3')=64 "
      "AND json_type(?1->'extensions'->'" KEY "'->'info','$.required')='true'");
    expect(terms,!strcmp(route,"check") ?
      "?1->'resource'->>'url'='https://tiller.invalid/v1/check' AND ?1->'accepts'->0->>'amount'='1'" :
      "?1->'resource'->>'url'='https://tiller.invalid/v1/verify' AND ?1->'accepts'->0->>'amount'='20'");
    binding();
  }
  if (status==200 || (error && !strcmp(error,"SETTLEMENT_FAILED"))) {
    decode("\r\nPAYMENT-RESPONSE: ",receipt,sizeof receipt);
    expect(receipt,"?1->>'network'='tiller:offline' AND json_type(?1,'$.payer') IS NULL");
    if (status==200) {
      char id[129], digest[DIGEST_SIZE], tx[DIGEST_SIZE+5], got_tx[DIGEST_SIZE+5];
      expect(receipt,"json_type(?1,'$.success')='true' AND json_type(?1,'$.transaction')='text'");
      BUILD_JSON(id,"SELECT ?1->'extensions'->'" KEY "'->'info'->>'id'",payment);
      sha3_256(id,strlen(id),digest);
      snprintf(tx,sizeof tx,"mock:%s",digest);
      BUILD_JSON(got_tx,"SELECT ?1->>'transaction'",receipt);
      check(!strcmp(tx,got_tx),"hashed mock transaction");
      expect(receipt,!strcmp(route,"check")?"?1->>'amount'='1'":"?1->>'amount'='20'");
    } else expect(receipt,"json_type(?1,'$.success')='false' AND ?1->>'transaction'='' "
                          "AND ?1->>'errorReason'='unexpected_settle_error'");
  } else check(!strstr(response,"\r\nPAYMENT-RESPONSE: "),"unexpected settlement");
  check((status==200)==(error==NULL),"error expectation");
  if (error) {
    char code[128];
    if (status!=422 || !strcmp(error,"PIN_MISMATCH")) {
      expect(line,"json_type(?1)='object' AND (SELECT count(*) FROM json_each(?1))=3 "
                  "AND ?1->>'schema'='tiller-http-v1' AND json_type(?1,'$.ok')='false'");
      BUILD_JSON(code,"SELECT ?1->>'code'",line);
    } else {
      expect(line,"json_type(?1)='object' AND json_type(?1,'$.ok')='false' "
                  "AND json_array_length(?1,'$.diagnostics')>=1");
      if (!strcmp(route,"check")) {
        expect(line,"?1->>'schema'='tiller-check-v1' AND json_type(?1,'$.counts')='object'");
      } else {
        char fmt[16];
        BUILD_JSON(fmt,"SELECT ?1->>'format'",body);
        expect(line,!strcmp(fmt,"TPW1") ?
          "?1->>'schema'='tiller-verify-v2' AND json_type(?1,'$.counts') IS NULL" :
          "?1->>'schema'='tiller-verify-v1' AND json_type(?1,'$.counts') IS NULL");
      }
      BUILD_JSON(code,"SELECT ?1->'diagnostics'->0->>'code'",line);
    }
    check(!strcmp(code,error),error);
  }
}

static void invoke(const char *mode, int status, const char *error) {
  finish(start(mode,0),0);
  inspect(status,error);
}

static void message(const char *extra, size_t len) {
  int n=snprintf(request,sizeof request,
    "POST /v1/%s HTTP/1.1\r\nHost: tiller.invalid\r\nContent-Type: application/json\r\n"
    "Content-Length: %zu\r\n%s\r\n%s",route,len,extra,body);
  check(n>0 && n<(int)sizeof request,"request length");
}

static void offer(void) {
  message("",strlen(body));
  invoke("--mock",402,"PAYMENT_REQUIRED");
}

static void authorize(const char *id, const char *ticket) {
  BUILD_JSON(payment,
    "SELECT json_object('x402Version',2,'resource',?1->'resource','accepted',?1->'accepts'->0,"
    "'payload',json_object('ticket',?3),'extensions',json_set(?1->'extensions',"
    "'$." KEY ".info.id',?2))",terms,id,ticket);
}

static void paid_request(void) {
  char encoded[12000];
  encode(encoded,sizeof encoded,payment,strlen(payment));
  snprintf(signature,sizeof signature,"PAYMENT-SIGNATURE: %s\r\n",encoded);
  message(signature,strlen(body));
}

static void pay(const char *id, const char *ticket) {
  authorize(id,ticket);
  paid_request();
}

static void usage(void) {
  request[0]=0;
  finish(start("--stats",0),0);
  check(strlen(response)<sizeof stats,"stats length");
  strcpy(stats,response);
  expect(stats,"?1->>'mode'='test' AND json_type(?1,'$.actual.enabled')='false' "
               "AND ?1->'actual'->>'payments'=0 AND ?1->'actual'->>'settled'=0");
}

static void source_body(const char *file) {
  read_file(file,copy,sizeof copy);
  BUILD_JSON(body,"SELECT json_object('model','none','preludes',json_array(),'source',?1)",copy);
}

static void control(const char *sql) {
  sqlite3 *state=NULL;
  check(sqlite3_open_v2(ledger,&state,SQLITE_OPEN_READWRITE,NULL)==SQLITE_OK &&
        sqlite3_exec(state,sql,NULL,NULL,NULL)==SQLITE_OK && !sqlite3_close(state),sql);
}

static void retries(void) {
  char expected[2048], saved[8192];
  Job a,b;
  phase="settlement and response loss";
  source_body("examples/retry.tl");
  read_file("examples/retry.expected",expected,sizeof expected);
  offer();
  sample("check-402.http",response);
  sample("check-error.json",line);
  sample("check-terms.json",terms);
  pay(ID,TICKET);
  sample("check-payload.json",payment);
  invoke("--mock-decline",402,"MOCK_DECLINED");
  invoke("--mock-fail",402,"SETTLEMENT_FAILED");
  sample("failed-402.http",response);
  sample("check-failed.json",line);
  sample("failed-settlement.json",receipt);
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'settlements'=0");
  paid_request();
  finish(start("--mock",1),2);
  invoke("--mock",200,NULL);
  check(!strcmp(line,expected),"check CLI parity");
  sample("check-200.http",response);
  sample("check.json",line);
  sample("check-settled.json",receipt);
  check(strlen(response)<sizeof saved,"check response size");
  strcpy(saved,response);
  invoke("--mock",200,NULL);
  check(!strcmp(response,saved),"exact replay after output loss");
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'attempts'=6 AND "
    "?1->'synthetic'->'check'->>'retries'=4 AND ?1->'synthetic'->'check'->>'replays'=2 "
    "AND ?1->'synthetic'->'check'->>'quotes'=1 AND ?1->'synthetic'->'check'->>'failures'=2 "
    "AND ?1->'synthetic'->'check'->>'payment_failures'=2 "
    "AND ?1->'synthetic'->'check'->>'completions'=1 AND ?1->'synthetic'->'check'->>'units'=1 "
    "AND ?1->'synthetic'->'check'->>'settlements'=1 AND ?1->'synthetic'->'check'->>'unfinished'=0");
  sample("lost-reply-usage.json",stats);

  phase="identifier and ticket must differ";
  pay(ID "_equal",ID "_equal");
  invoke("--mock",402,"INVALID_PAYMENT");
  pay(ID "_equal",TICKET "_distinct");
  invoke("--mock-decline",402,"MOCK_DECLINED");

  phase="reject changed terms before cached success";
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.accepted.amount','20')",payment);
  sample("check-wrong-price.json",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.accepted.payTo','INVALID')",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");

  phase="identity conflict and concurrent replay";
  pay(ID,TICKET "_other");
  invoke("--mock",409,"ORDER_CONFLICT");
  pay(ID "_other",TICKET);
  invoke("--mock",409,"ORDER_CONFLICT");
  pay(ID "_race",TICKET "_race");
  a=start("--mock",0);
  b=start("--mock",0);
  finish(a,0);
  inspect(200,NULL);
  check(strlen(response)<sizeof saved && !strcmp(line,expected),"race first");
  strcpy(saved,response);
  finish(b,0);
  inspect(200,NULL);
  check(!strcmp(saved,response),"race result");
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'conflicts'=2 AND "
    "?1->'synthetic'->'check'->>'settlements'=2 AND ?1->'synthetic'->'check'->>'replays'=3");

  phase="rollback at commit and retry";
  control("CREATE TRIGGER stop BEFORE UPDATE OF receipt ON orders "
          "BEGIN SELECT RAISE(ABORT,'stop'); END");
  pay(ID "_abort",TICKET "_abort");
  invoke("--mock",503,"MOCK_LEDGER");
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'settlements'=2 AND "
               "?1->'synthetic'->'check'->>'unfinished'=1");
  control("DROP TRIGGER stop");
  phase="rollback between receipt and settlement counters";
  control("CREATE TRIGGER stop BEFORE UPDATE OF settlements ON traffic "
          "WHEN (SELECT count(receipt) FROM orders)=3 BEGIN SELECT RAISE(ABORT,'stop'); END");
  paid_request();
  invoke("--mock",503,"MOCK_LEDGER");
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'settlements'=2 AND "
               "?1->'synthetic'->'check'->>'units'=2 AND "
               "?1->'synthetic'->'check'->>'unfinished'=2");
  control("CREATE TEMP TABLE audit(n INTEGER CHECK(n=2));"
          "INSERT INTO audit SELECT count(receipt) FROM orders; DROP TRIGGER stop");
  paid_request();
  invoke("--mock",200,NULL);
  check(!strcmp(line,expected),"after rollback");
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'settlements'=3 AND "
               "?1->'synthetic'->'check'->>'units'=3 AND "
               "?1->'synthetic'->'check'->>'replays'=3");

  phase="request and authorization binding";
  source_body("test/s0/empty.tl");
  paid_request();
  invoke("--mock",409,"PAYMENT_BINDING");
  offer();
  pay(ID,TICKET);
  invoke("--mock",409,"ORDER_CONFLICT");
  pay(ID "_body",TICKET "_body");
  BUILD_JSON(payment,"SELECT json_set(?1,'$.accepted.amount','0')",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.resource.url','https://other.invalid/')",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.payload.payer','sender')",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.accepted',NULL)",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.accepted',json('{}'))",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.accepted.extra',NULL)",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_set(?1,'$.accepted.extra.requestSha3',123)",payment);
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
  authorize(ID,TICKET);
  BUILD_JSON(payment,"SELECT json_remove(?1,'$.extensions')",payment);
  paid_request();
  invoke("--mock",400,"PAYMENT_IDENTIFIER");
  pay("short",TICKET);
  invoke("--mock",400,"PAYMENT_IDENTIFIER");
  pay("invalid identifier",TICKET);
  invoke("--mock",400,"PAYMENT_IDENTIFIER");
  message("PAYMENT-SIGNATURE: YR==\r\n",strlen(body));
  invoke("--mock",402,"INVALID_PAYMENT");
  message("PAYMENT-SIGNATURE: W10=\r\n",strlen(body));
  invoke("--mock",402,"INVALID_PAYMENT");
  message("PAYMENT-SIGNATURE: MTIz\r\n",strlen(body));
  invoke("--mock",402,"INVALID_PAYMENT");
  message("PAYMENT-SIGNATURE: bnVsbA==\r\n",strlen(body));
  invoke("--mock",402,"INVALID_PAYMENT");
  strcpy(payment,"{\"x402Version\":1,\"scheme\":\"exact\",\"network\":\"tiller:offline\",\"payload\":{}}");
  paid_request();
  invoke("--mock",402,"INVALID_PAYMENT");
}

static int remove_lf(char *s, size_t n) {
  if (!n || s[n-1]!='\n') return 0;
  s[n-1]=0;
  return 1;
}

static void protocol(void) {
  const char *bad[]={
    "Transfer-Encoding: chunked\r\n", "Content-Length: 0\r\n", "host: tiller.invalid\r\n",
    "Authorization: invalid\r\n", "X-Forwarded-Host: other.invalid\r\n",
    "PAYMENT-SIGNATURE: YQ==\r\npayment-signature: YQ==\r\n", " payment: x\r\n",
    "Connection: keep-alive\r\n","Content-Type: application/json\r\n","X:\na\r\n"
  };
  const char *bad_lines[]={
    "\r\n\r\n", "POST\r\n\r\n", "POST /v1/check\r\n\r\n",
    "POST /v1/check HTTP/1.0\r\nHost: tiller.invalid\r\nContent-Type: application/json\r\nContent-Length: 42\r\n\r\n{\"model\":\"none\",\"preludes\":[],\"source\":\"\"}",
    "\nPOST /v1/check HTTP/1.1\r\nHost: tiller.invalid\r\nContent-Type: application/json\r\nContent-Length: 42\r\n\r\n{\"model\":\"none\",\"preludes\":[],\"source\":\"\"}",
    "POST /v1/check\nHTTP/1.1\r\nHost: tiller.invalid\r\nContent-Type: application/json\r\nContent-Length: 42\r\n\r\n{\"model\":\"none\",\"preludes\":[],\"source\":\"\"}",
    "POST /v1/check HTTP/1.1\r\nHost: tiller.invalid\r\nContent-Type: application/json\r\nContent-Length: 16777217abc\r\n\r\n",
    "POST /v1/check HTTP/1.1\r\nHost: tiller.invalid\r\nContent-Type: text/plain\r\nContent-Length: abc\r\n\r\n"
  };
  unsigned i;
  char expected[2048];
  size_t n;
  phase="strict HTTP framing";
  source_body("test/s0/empty.tl");
  for (i=0;i<sizeof bad/sizeof bad[0];i++) {
    message(bad[i],strlen(body));
    invoke("--mock",400,"INVALID_REQUEST");
  }
  for (i=0;i<sizeof bad_lines/sizeof bad_lines[0];i++) {
    strcpy(request,bad_lines[i]);
    invoke("--mock",400,"INVALID_REQUEST");
  }
  message("",strlen(body)+1);
  invoke("--mock",400,"INCOMPLETE_OR_EXTRA");
  message("",strlen(body)-1);
  invoke("--mock",400,"INCOMPLETE_OR_EXTRA");
  message("",16*MB+1);
  invoke("--mock",413,"INVALID_REQUEST");
  message("",strlen(body));
  memcpy(request,"HEAD",4);
  invoke("--mock",405,"INVALID_REQUEST");
  message("",strlen(body));
  memcpy(request+9,"other",5);
  invoke("--mock",404,"INVALID_REQUEST");
  message("",strlen(body));
  memcpy(strstr(request,"application/json"),"text/plain      ",16);
  invoke("--mock",415,"INVALID_REQUEST");
  memset(request,'x',16384);
  request[16384]=0;
  invoke("--mock",413,"INVALID_REQUEST");

  phase="closed payload and compiler errors";
  strcpy(body,"{\"model\":\"none\",\"preludes\":[],\"sour\\u0063e\":\"\",\"source\":\"\"}");
  message("",strlen(body));
  invoke("--mock",400,"INVALID_JSON");
  source_body("test/s0/empty.tl");
  BUILD_JSON(body,"SELECT json_set(?1,'$.file','../secret','$.db','store','$.argv','run')",body);
  message("",strlen(body));
  invoke("--mock",400,"INVALID_REQUEST");
  source_body("test/s0/empty.tl");
  BUILD_JSON(body,"SELECT json_set(?1,'$.model','../../model.gguf')",body);
  message("",strlen(body));
  invoke("--mock",400,"INVALID_REQUEST");
  BUILD_JSON(body,"SELECT json_object('model','none','preludes',json_array('','',''),'source','')");
  message("",strlen(body));
  invoke("--mock",400,"INVALID_REQUEST");
  source_body("test/s1/laws.tl");
  offer();
  pay(ID "_bad",TICKET "_bad");
  invoke("--mock",422,"NAME_UNKNOWN");
  read_file("test/s1/laws.expected",expected,sizeof expected);
  check(!strcmp(line,expected),"exact compiler refusal");
  sample("check-422.http",response);
  sample("check-refusal.json",line);

  phase="two preludes, final LF and shared cap";
  read_file("prelude/llama.tl",copy,sizeof copy);
  strcpy(request,"x");
  check(!remove_lf(request,0) && !remove_lf(request,1) && !strcmp(request,"x"),"absent LF");
  n=read_file("prelude/control.tl",request,sizeof request);
  check(remove_lf(request,n),"expected final LF");
  read_file("examples/skill/g4.tl",response,sizeof response);
  BUILD_JSON(body,"SELECT json_object('model','llama','preludes',json_array(?1,?2),'source',?3)",
             copy,request,response);
  offer();
  pay(ID "_g4",TICKET "_g4");
  invoke("--mock",200,NULL);
  read_file("examples/skill/g4.expected",expected,sizeof expected);
  check(!strcmp(line,expected),"g4 with separator");
  memset(copy,' ',MB);
  copy[MB]=0;
  BUILD_JSON(body,"SELECT json_object('model','none','preludes',json_array(),'source',?1)",copy);
  offer();
  BUILD_JSON(body,"SELECT json_object('model','none','preludes',json_array(?1),'source','')",copy);
  message("",strlen(body));
  invoke("--mock",413,"INVALID_REQUEST");
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'settlements'=4 AND "
               "?1->'synthetic'->'check'->>'units'=4");
}

static void ledger_bounds(void) {
  sqlite3 *marker=NULL;
  size_t before;
  phase="capacity with replay";
  source_body("examples/retry.tl");
  offer();
  /* Fill the disposable state without a thousand compiler invocations. */
  control("WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<1024)"
          " INSERT INTO orders SELECT 'i'||i,'t'||i,'fixture',NULL FROM n"
          " LIMIT (SELECT 1024-count(*) FROM orders)");
  pay(ID "_overflow",TICKET "_overflow");
  invoke("--mock",503,"MOCK_CAPACITY");
  pay(ID,TICKET);
  invoke("--mock",200,NULL);
  usage();
  expect(stats,"?1->'synthetic'->'check'->>'settlements'=4 AND "
               "?1->'synthetic'->'check'->>'replays'=4 AND "
               "?1->'synthetic'->'check'->>'unfinished'=2");
  sample("check-usage.json",stats);

  phase="reject foreign state without writing";
  {
    char usage_path[sizeof ledger], sublink[sizeof directory+16];
    FILE *f;
    size_t n;
    strcpy(usage_path,ledger);
    paid_request();
    snprintf(ledger,sizeof ledger,"%s/other.db",directory);
    check(!sqlite3_open(ledger,&marker) && !sqlite3_close(marker),"fresh marker");
    control("PRAGMA user_version=2");
    before=read_file(ledger,copy,sizeof copy);
    invoke("--mock",503,"MOCK_LEDGER");
    finish(start("--stats",0),2);
    check(read_file(ledger,body,sizeof body)==before && !memcmp(copy,body,before),
          "unclaimed versioned file unchanged");
    check(!unlink(ledger),"remove versioned marker");

    check(!sqlite3_open(ledger,&marker) && !sqlite3_close(marker),"fresh app marker");
    control("PRAGMA application_id=1414287924");
    before=read_file(ledger,copy,sizeof copy);
    invoke("--mock",503,"MOCK_LEDGER");
    finish(start("--stats",0),2);
    check(read_file(ledger,body,sizeof body)==before && !memcmp(copy,body,before),
          "compiler store marker unchanged");
    check(!unlink(ledger),"remove app marker");

    check(!sqlite3_open(ledger,&marker) && !sqlite3_close(marker),"fresh schema marker");
    control("CREATE TABLE foreign_data(x INTEGER)");
    before=read_file(ledger,copy,sizeof copy);
    invoke("--mock",503,"MOCK_LEDGER");
    finish(start("--stats",0),2);
    check(read_file(ledger,body,sizeof body)==before && !memcmp(copy,body,before),
          "nonempty foreign schema unchanged");
    check(!unlink(ledger),"remove schema marker");

    n=read_file(usage_path,copy,sizeof copy);
    f=fopen(ledger,"wb");
    check(f && fwrite(copy,1,n,f)==n && !fclose(f),"copy ledger");
    control("PRAGMA application_id=1414287924");
    before=read_file(ledger,copy,sizeof copy);
    invoke("--mock",503,"MOCK_LEDGER");
    finish(start("--stats",0),2);
    check(read_file(ledger,body,sizeof body)==before && !memcmp(copy,body,before),
          "foreign app id with tables unchanged");
    control("PRAGMA application_id=1414345011; PRAGMA user_version=2");
    before=read_file(ledger,copy,sizeof copy);
    invoke("--mock",503,"MOCK_LEDGER");
    finish(start("--stats",0),2);
    check(read_file(ledger,body,sizeof body)==before && !memcmp(copy,body,before),
          "wrong ledger version with tables unchanged");
    check(!unlink(ledger),"remove copied marker");

    check(!symlink("usage.db",ledger),"symlink ledger");
    before=read_file(usage_path,copy,sizeof copy);
    invoke("--mock",503,"MOCK_LEDGER");
    finish(start("--stats",0),2);
    check(read_file(usage_path,body,sizeof body)==before && !memcmp(copy,body,before),
          "symlinked ledger rejected without writing");
    check(!unlink(ledger),"remove ledger symlink");

    snprintf(sublink,sizeof sublink,"%s/sublink",directory);
    check(!symlink(".",sublink),"symlink parent dir");
    snprintf(ledger,sizeof ledger,"%s/sublink/usage.db",directory);
    usage();
    check(!unlink(sublink),"remove parent symlink");
    strcpy(ledger,usage_path);
  }
}

static void refused(const char *why) {
  static int serial;
  char key[64], ticket[64];
  serial++;
  snprintf(key,sizeof key,"proof_refusal_id_%d",serial);
  snprintf(ticket,sizeof ticket,"proof_refusal_ticket_%d",serial);
  offer();
  pay(key,ticket);
  invoke("--mock",422,why);
}

static void verify_cases(const char *which, const char *format, const char *path) {
  static const char *const pins[]={"statement","program_root","weights_commitment",
    "base_sha3_256","source_sha3_256","input_sha3_256","output_sha3_256","table_root"};
  char expected[4096], source[65536], claim[2048], names[4096], key[128];
  static char proof[6*MB], original[MB];
  int model=!strcmp(which,"model"), whir=!strcmp(format,"TPW1");
  size_t bytes;
  unsigned i;
  route="verify";
  phase="verify payload";
  check((model || !strcmp(which,"layout")) && (whir || !strcmp(format,"TPF1")),"selection");
  read_file(model?"test/s9/model.tl":"examples/layout.tl",source,sizeof source);
  read_file(model?"test/s9/model.run.json":"examples/layout.run.json",claim,sizeof claim);
  read_file(model?(whir?"test/s10/model.verify.json":"test/s9/model.verify.json"):
            (whir?"test/s11/layout.tpw.verify.json":"test/s11/layout.tpf.verify.json"),
            expected,sizeof expected);
  strcpy(names,model?"[\"product\",\"score\",\"vote\"]":"[\"moved\",\"recovered\",\"score\"]");
  bytes=read_file(path,copy,sizeof copy);
  check(bytes==(whir?189876:406644) && !memcmp(copy,format,4),"proof bytes");
  encode(proof,sizeof proof,copy,bytes);
  BUILD_JSON(original,
    "SELECT json_object('model','tiny','source',?1,'preludes',json_array(),"
    "'format',?2,'names',json(?3),'proof',?4,'claim',?5,"
    "'pins',json_remove(?6,'$.schema','$.ok','$.format','$.recursion_slots',"
    "'$.whir_queries','$.outputs','$.circuit_rows','$.domain_rows','$.queries','$.bytes',"
    "'$.diagnostics'))",source,format,names,proof,claim,expected);
  strcpy(body,original);
  phase="verify and replay";
  offer();
  sample("verify-402.http",response);
  sample("verify-terms.json",terms);
  pay(ID,TICKET);
  sample("verify-payload.json",payment);
  invoke("--mock",200,NULL);
  check(!strcmp(line,expected),"exact verifier receipt");
  sample("verify-200.http",response);
  sample("verify.json",line);
  sample("verify-settled.json",receipt);
  invoke("--mock",200,NULL);
  check(!strcmp(line,expected),"cached verify receipt");

  phase="separate check and verify authorization";
  route="check";
  source_body("test/s0/empty.tl");
  paid_request();
  invoke("--mock",409,"PAYMENT_BINDING");
  offer();
  pay(ID,TICKET);
  invoke("--mock",409,"ORDER_CONFLICT");
  route="verify";
  strcpy(body,original);
  paid_request();
  invoke("--mock",409,"PAYMENT_BINDING");

  phase="public statement";
  for (i=0;i<(model && !whir?8u:1u);i++) {
    snprintf(key,sizeof key,"$.pins.%s",pins[i]);
    BUILD_JSON(body,"SELECT json_set(?1,?2,lower(hex(zeroblob(32))))",original,key);
    refused("PIN_MISMATCH");
  }
  BUILD_JSON(body,"SELECT json_remove(?1,'$.pins.weights_commitment')",original);
  message("",strlen(body));
  invoke("--mock",400,"INVALID_REQUEST");
  BUILD_JSON(body,"SELECT json_set(?1,'$.source',(?1->>'source')||char(10))",original);
  refused("PROOF_STATEMENT");
  BUILD_JSON(body,"SELECT json_set(?1,'$.claim',substr(?1->>'claim',1,length(?1->>'claim')-1))",
             original);
  refused("PROOF_CLAIM");
  sample("no-lf.json",line);
  BUILD_JSON(body,"SELECT json_set(?1,'$.names',json_array(?1->'names'->>1,"
             "?1->'names'->>0,?1->'names'->>2))",original);
  refused("PROOF_CLAIM");
  BUILD_JSON(body,"SELECT json_set(?1,'$.format',?2)",original,whir?"TPF1":"TPW1");
  refused("PROOF_INVALID");
  BUILD_JSON(body,"SELECT json_set(?1,'$.proof','AA==')",original);
  refused("PROOF_INVALID");
  BUILD_JSON(body,"SELECT json_set(?1,'$.proof','AA=A')",original);
  message("",strlen(body));
  invoke("--mock",400,"INVALID_REQUEST");
  BUILD_JSON(body,"SELECT json_set(?1,'$.names[0]','--gguf')",original);
  message("",strlen(body));
  invoke("--mock",400,"INVALID_REQUEST");

  phase="model, source and proof bounds";
  if (!model) {
    BUILD_JSON(body,"SELECT json_set(?1,'$.model','llama')",original);
    refused("PROOF_STATEMENT");
    BUILD_JSON(body,"SELECT json_set(?1,'$.model','llama-edit')",original);
    refused("PROOF_STATEMENT");
  } else {
    read_file("test/s10/above.tl",source,sizeof source);
    read_file("test/s10/above.run.json",claim,sizeof claim);
    BUILD_JSON(body,"SELECT json_set(?1,'$.source',?2,'$.names',json_array('answer'),"
               "'$.claim',?3)",original,source,claim);
    refused("PROOF_LIMIT");
    sample("proof-limit.json",line);
    BUILD_JSON(body,"WITH RECURSIVE n(x) AS (SELECT 1 UNION ALL SELECT x+1 FROM n WHERE x<64)"
               " SELECT json_set(?1,'$.names',json_group_array('vote')) FROM n",original);
    offer();
    BUILD_JSON(body,"SELECT json_insert(?1,'$.names[#]','vote')",body);
    message("",strlen(body));
    invoke("--mock",400,"INVALID_REQUEST");
    memset(copy,0,4*MB+1);
    encode(proof,sizeof proof,copy,4*MB);
    BUILD_JSON(body,"SELECT json_set(?1,'$.proof',?2)",original,proof);
    offer();
    encode(proof,sizeof proof,copy,4*MB+1);
    BUILD_JSON(body,"SELECT json_set(?1,'$.proof',?2)",original,proof);
    message("",strlen(body));
    invoke("--mock",413,"INVALID_REQUEST");
  }
  usage();
  expect(stats,"?1->'synthetic'->'verify'->>'completions'=1 AND "
    "?1->'synthetic'->'verify'->>'replays'=1 AND ?1->'synthetic'->'verify'->>'retries'=1 "
    "AND ?1->'synthetic'->'verify'->>'settlements'=1 AND ?1->'synthetic'->'verify'->>'units'=20 "
    "AND ?1->'synthetic'->'verify'->>'unfinished'=0");
  sample("verify-usage.json",stats);
  printf("s13 HTTP: %s %s, exact pins, model, ordered claim and single mock debit ok\n",which,format);
}

static void private_state(const char *which) {
  const char *secrets[10];
  size_t count=0, i, j, n=read_file(ledger,copy,sizeof copy);
  phase="ledger minimization";
  secrets[count++]=ID;
  secrets[count++]=TICKET;
  secrets[count++]="PAYMENT-SIGNATURE";
  secrets[count++]="source\"";
  if (!which) {
    secrets[count++]="def Prior";
    secrets[count++]="sender";
  } else {
    secrets[count++]=!strcmp(which,"model") ? "def Stored" : "def Rows";
    secrets[count++]="tiller-run-v1";
    secrets[count++]="\"trace\":[";
    secrets[count++]="proof_refusal_id_1";
    secrets[count++]="proof_refusal_ticket_1";
  }
  for (i=0;i<count;i++) {
    size_t size=strlen(secrets[i]);
    for (j=0;j+size<=n;j++)
      check(memcmp(copy+j,secrets[i],size)!=0,"private data in ledger");
    check(strstr(stats,secrets[i])==NULL,"private data in counters");
  }
}

int main(int argc, char **argv) {
  if (argc==3 && !strcmp(argv[1],"--samples")) samples=argv[2];
  else if (argc!=1 && argc!=4 && argc!=5) return 2;
  check(mkdtemp(directory)!=NULL,"private workspace");
  snprintf(ledger,sizeof ledger,"%s/usage.db",directory);
  check(!sqlite3_open(":memory:",&db),"JSON oracle");
  if (argc<4) {
    retries();
    protocol();
    ledger_bounds();
    puts("s13 HTTP: check, bounds, CLI parity, mock settlement, interruptions and concurrent retry ok");
  } else {
    if (argc==5) samples=argv[4];
    verify_cases(argv[1],argv[2],argv[3]);
  }
  private_state(argc<4 ? NULL : argv[1]);
  check(!sqlite3_close(db) && !unlink(ledger) && !rmdir(directory),"clean workspace");
  return 0;
}
