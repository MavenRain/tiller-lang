/* No path, executable, command fragment, model upload or store in the body. */
#include "http.h"
#include "proof.h"
#include <string.h>

int fields(Json *obj, const char *const *keys, size_t count) {
  size_t i;
  Json *v;
  if (!obj || obj->kind!=J_OBJECT) return 0;
  for (i=0;i<count;i++) if (!member(obj,keys[i])) return 0;
  for (v=obj+1;v<obj->next;v=v->next) if (!count--) return 0;
  return count==0;
}

int equal_text(Json *obj, const char *key, const char *value) {
  const char *s=string_of(member(obj,key));
  return s && !strcmp(s,value);
}

static const char *const bindings[] = {
  "program_root","weights_commitment","base_sha3_256","source_sha3_256",
  "input_sha3_256","output_sha3_256","table_root","statement"
};

static int pins_valid(const Request *req) {
  unsigned i;
  if (!fields(req->pins,bindings,8)) return 0;
  for (i=0;i<8;i++) {
    Json *v=member(req->pins,bindings[i]);
    if (i==2 && !req->base) {
      if (v->kind!=J_NULL) return 0;
    } else if (!string_of(v) || v->length!=64 || strspn(v->text,"0123456789abcdef")!=64)
      return 0;
  }
  return 1;
}

int match_pins(const Request *req, Json *receipt) {
  unsigned i;
  for (i=0;i<8;i++) {
    Json *expected=member(req->pins,bindings[i]), *actual=member(receipt,bindings[i]);
    if (!actual || actual->kind!=expected->kind) return 0;
    if (expected->kind!=J_NULL && strcmp(expected->text,actual->text)) return 0;
  }
  if (req->base && !equal_text(receipt,"base_sha3_256",req->base)) return 0;
  return req->whir ? equal_text(receipt,"format","TPW1") : !member(receipt,"format");
}

static int identifier(const char *s) {
  const char *p;
  if (!s || !*s || (*s>='0' && *s<='9')) return 0;
  for (p=s;*p;p++)
    if (!(*p>='a' && *p<='z') && !(*p>='A' && *p<='Z') &&
        !(*p>='0' && *p<='9') && *p!='_') return 0;
  return 1;
}

int parse_body(Request *req, Json *obj) {
  static const char *const keys[] = {
    "model","preludes","source","format","names","proof","claim","pins"
  };
  Json *list, *v;
  char *b64;
  size_t n=0;
  if (!fields(obj,keys,req->op==CHECK_SOURCE?3:8)) return 400;
  if (equal_text(obj,"model","tiny")) {
    req->model=HTTP_BUILD "/tiny.gguf";
    req->base=MODEL_TINY;
  } else if (equal_text(obj,"model","llama")) {
    req->model=HTTP_BUILD "/llama.gguf";
    req->base=MODEL_LLAMA;
  } else if (equal_text(obj,"model","llama-edit")) {
    req->model=HTTP_BUILD "/llama-edit.gguf";
    req->base=MODEL_LLAMA_EDIT;
  } else if (!equal_text(obj,"model","none")) return 400;
  list=member(obj,"preludes");
  req->source=string_of(member(obj,"source"));
  if (!req->source || list->kind!=J_ARRAY) return 400;
  for (v=list+1;v<list->next;v=v->next) {
    if (!string_of(v) || req->libraries==2) return 400;
    req->prelude[req->libraries++]=v->text;
    n+=v->length;
    if (v->length && v->text[v->length-1]!='\n') n++;
  }
  if (n+strlen(req->source)>SOURCE_CAP) return 413;
  if (req->op==CHECK_SOURCE) return 0;
  req->whir=equal_text(obj,"format","TPW1");
  if (!req->whir && !equal_text(obj,"format","TPF1")) return 400;
  list=member(obj,"names");
  if (list->kind!=J_ARRAY) return 400;
  for (v=list+1;v<list->next;v=v->next) {
    if (req->count>=TRACE_LIMIT || !identifier(string_of(v))) return 400;
    req->names[req->count++]=v->text;
  }
  req->claim=string_of(member(obj,"claim"));
  req->pins=member(obj,"pins");
  b64=string_of(member(obj,"proof"));
  if (!req->count || !req->claim || !pins_valid(req) || !b64) return 400;
  if (strlen(req->claim)>CLAIM_CAP || strlen(b64)>4*((PROOF_CAP+2)/3)) return 413;
  if (!decode64(b64,&req->proof_size)) return 400;
  if (req->proof_size>PROOF_CAP) return 413;
  req->proof=(unsigned char *)b64;
  return 0;
}
