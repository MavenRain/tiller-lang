/* One bounded HTTP/1.1 message on stdin, terminated by EOF. No sockets. */
#include "http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char alphabet[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void encode64(const char *text) {
  const unsigned char *p = (const unsigned char *)text;
  size_t left = strlen(text);
  while (left && !ferror(stdout)) {
    unsigned x = (unsigned)p[0] << 16;
    if (left > 1) x |= (unsigned)p[1] << 8;
    if (left > 2) x |= p[2];
    putchar(alphabet[x >> 18]);
    putchar(alphabet[(x >> 12) & 63]);
    putchar(left > 1 ? alphabet[(x >> 6) & 63] : '=');
    putchar(left > 2 ? alphabet[x & 63] : '=');
    if (left <= 3) break;
    left -= 3;
    p += 3;
  }
}

/* In-place standard base64. Reject misplaced padding and nonzero pad bits. */
int decode64(char *s, size_t *size) {
  size_t i, j, n = strlen(s), used = 0;
  if (!n || n%4) return 0;
  for (i=0;i<n;i+=4) {
    unsigned x = 0, pad = 0;
    for (j=0;j<4;j++) {
      const char *p;
      x <<= 6;
      if (s[i+j] == '=') {
        if (j < 2 || i+4 != n) return 0;
        pad++;
      } else {
        p = strchr(alphabet,s[i+j]);
        if (pad || !p) return 0;
        x |= (unsigned)(p-alphabet);
      }
    }
    if ((pad == 2 && (x & 65535)) || (pad == 1 && (x & 255))) return 0;
    s[used++] = (char)(x >> 16);
    if (pad < 2) s[used++] = (char)(x >> 8);
    if (!pad) s[used++] = (char)x;
  }
  s[used]=0;
  *size=used;
  return 1;
}

static char head[HEAD_CAP+1], body[BODY_CAP+1];
static Json input[MCP_VALUES];

static int headers(Request *req, size_t *length) {
  const char *const keys[] = {"Host","Content-Type","Content-Length",
                              "Connection","Accept","Payment-Signature"};
  char *value[6] = {0}, *line = head, *next, *field, *end;
  size_t n=0, i;
  int c;
  while (n<HEAD_CAP) {
    c=getchar();
    if (c==EOF || (c!='\r' && c!='\n' && (c<32 || c>126))) return 400;
    head[n++]=(char)c;
    if (n>=4 && !memcmp(head+n-4,"\r\n\r\n",4)) break;
  }
  if (n<4 || memcmp(head+n-4,"\r\n\r\n",4)) return 413;
  head[n]=0;
  next=strstr(line,"\r\n");
  *next=0;
  if (strpbrk(line,"\r\n")) return 400;
  field=strchr(line,' ');
  if (!field || field==line) return 400;
  *field++=0;
  end=strchr(field,' ');
  if (!end || end==field || *field!='/' || strpbrk(line,"\"(),/:;<=>?@[\\]{}"))
    return 400;
  *end++=0;
  if (strcmp(end,"HTTP/1.1")) return 400;
  if (strcmp(line,"POST")) return 405;
  if (!strcmp(field,"/v1/check")) req->op=CHECK_SOURCE;
  else if (!strcmp(field,"/v1/verify")) req->op=VERIFY_PROOF;
  else return 404;
  line=next+2;
  while (*line!='\r') {
    next=strstr(line,"\r\n");
    if (!next) return 400;
    *next=0;
    if (strpbrk(line,"\r\n") || !(field=strchr(line,':'))) return 400;
    *field++=0;
    for (i=0;i<6 && strcasecmp(line,keys[i]);i++) {}
    if (i==6 || value[i]) return 400;
    while (*field==' ') field++;
    end=next;
    while (end>field && end[-1]==' ') *--end=0;
    if (end==field) return 400;
    value[i]=field;
    line=next+2;
  }
  if (line!=head+n-2 || !value[0] || strcasecmp(value[0],"tiller.invalid") || !value[2] ||
      (value[3] && strcasecmp(value[3],"close")) ||
      (value[4] && strcasecmp(value[4],"application/json") && strcmp(value[4],"*/*")))
    return 400;
  if (value[2][0]=='0' && value[2][1]) return 400;
  for (field=value[2];*field;field++)
    if (*field<'0' || *field>'9') return 400;
  if (!value[1] || strcasecmp(value[1],"application/json")) return 415;
  req->payment=value[5];
  *length=0;
  for (field=value[2];*field;field++) {
    *length=10 * *length + (size_t)(*field-'0');
    if (*length>BODY_CAP) return 413;
  }
  return 0;
}

int read_http(Request *req, Reply *reply) {
  size_t n;
  int status=headers(req,&n);
  if (status) return status;
  if (fread(body,1,n,stdin)!=n || getchar()!=EOF || ferror(stdin)) {
    reply->code="INCOMPLETE_OR_EXTRA";
    return 400;
  }
  fingerprint(req,body,n);
  if (mcp_parse(body,n,input)) {
    reply->code="INVALID_JSON";
    return 400;
  }
  return parse_body(req,input);
}

static const char *reason(int status) {
  switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 402: return "Payment Required";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 413: return "Content Too Large";
    case 415: return "Unsupported Media Type";
    case 422: return "Unprocessable Content";
    case 503: return "Service Unavailable";
    default: return "Internal Server Error";
  }
}

int write_http(const Reply *reply) {
  char error[256];
  const char *line=reply->receipt;
  if (!line) {
    snprintf(error,sizeof error,
             "{\"schema\":\"tiller-http-v1\",\"ok\":false,\"code\":\"%s\"}\n",reply->code);
    line=error;
  }
  printf("HTTP/1.1 %d %s\r\nContent-Type: application/json\r\n"
         "Connection: close\r\nCache-Control: no-store\r\n",reply->status,reason(reply->status));
  if (reply->status==405) fputs("Allow: POST\r\n",stdout);
  if (reply->status==402) {
    fputs("PAYMENT-REQUIRED: ",stdout);
    encode64(reply->required);
    fputs("\r\n",stdout);
  }
  if (reply->settlement[0]) {
    fputs("PAYMENT-RESPONSE: ",stdout);
    encode64(reply->settlement);
    fputs("\r\n",stdout);
  }
  printf("Content-Length: %zu\r\n\r\n%s",strlen(line),line);
  return !fflush(stdout) && !ferror(stdout);
}
