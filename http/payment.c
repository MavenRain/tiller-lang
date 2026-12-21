/* x402 v2 HTTP envelope and payment-identifier extension, fixture only.
 * XXX has no currency value. This process has no signing or payment API. */
#include "http.h"
#include "cli.h"
#include <string.h>

#define NETWORK "tiller:offline"
#define HOST "https://tiller.invalid"
#define RULE "{\"$schema\":\"https://json-schema.org/draft/2020-12/schema\"," \
             "\"type\":\"object\",\"properties\":{\"required\":{\"type\":\"boolean\"}," \
             "\"id\":{\"type\":\"string\",\"minLength\":16,\"maxLength\":128," \
             "\"pattern\":\"^[A-Za-z0-9_-]+$\"}},\"required\":[\"required\"]," \
             "\"additionalProperties\":false}"

static const char *route(Endpoint op) {
  return op==CHECK_SOURCE ? "/v1/check" : "/v1/verify";
}

int price(Endpoint op) {
  return op==CHECK_SOURCE ? 1 : 20;
}

void fingerprint(Request *req, const char *body, size_t bytes) {
  char raw[DIGEST_SIZE], order[384];
  sha3_256(body,bytes,raw);
  snprintf(order,sizeof order,
           LANGC_VERSION "\nPOST " HOST "%s\nexact\n" NETWORK "\nXXX\nUNCONFIGURED\n%d\n%s",
           route(req->op),price(req->op),raw);
  sha3_256(order,strlen(order),req->request);
}

static void quote(const Request *req, Reply *reply) {
  snprintf(reply->required,sizeof reply->required,
    "{\"x402Version\":2,\"resource\":{\"url\":\"" HOST "%s\","
    "\"description\":\"Offline Tiller fixture only. No funds move.\","
    "\"mimeType\":\"application/json\"},"
    "\"accepts\":[{\"scheme\":\"exact\",\"network\":\"" NETWORK "\","
    "\"amount\":\"%d\",\"asset\":\"XXX\",\"payTo\":\"UNCONFIGURED\","
    "\"maxTimeoutSeconds\":60,\"extra\":{\"mock\":true,\"decimals\":2,"
    "\"requestSha3\":\"%s\"}}],"
    "\"extensions\":{\"payment-identifier\":{\"info\":{\"required\":true},"
    "\"schema\":" RULE "}}}",route(req->op),price(req->op),req->request);
}

/* Compare the advertised objects structurally. Key order and JSON escapes
 * do not matter. Keep integers exact and reject any unadvertised field. */
static int same_json(Json *expected, Json *given) {
  Json *a, *b;
  if (!expected || !given || expected->kind!=given->kind) return 0;
  if (expected->kind==J_OBJECT || expected->kind==J_ARRAY) {
    a=expected+1;
    b=given+1;
    while (a<expected->next && b<given->next) {
      if (!same_json(a,a->key ? member(given,a->key) : b)) return 0;
      a=a->next;
      b=b->next;
    }
    return a==expected->next && b==given->next;
  }
  return expected->length==given->length &&
         (!expected->length || !memcmp(expected->text,given->text,expected->length));
}

static int identifier(Json *v, char hash[DIGEST_SIZE]) {
  const char *valid="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-";
  if (!string_of(v) || v->length<16 || v->length>128 ||
      strspn(v->text,valid)!=v->length) return 0;
  sha3_256(v->text,v->length,hash);
  return 1;
}

static int digest(Json *v) {
  return string_of(v) && v->length==64 && strspn(v->text,"0123456789abcdef")==64;
}

int payment(Request *req, Reply *reply) {
  static const char *const payload[]={"x402Version","resource","accepted","payload","extensions"};
  static const char *const extension[]={"payment-identifier"};
  static const char *const wrapper[]={"info","schema"};
  static const char *const info_keys[]={"required","id"};
  static const char *const mock[]={"ticket"};
  static const char *const res_keys[]={"url","description","mimeType"};
  static const char *const terms_keys[]={"scheme","network","amount","asset","payTo",
                                         "maxTimeoutSeconds","extra"};
  static const char *const extra_keys[]={"mock","decimals","requestSha3"};
  Json offer[MCP_VALUES], client[MCP_VALUES], *ext, *id, *info, *proof, *expected;
  Json *res, *offer_res, *terms, *extra, *offer_terms, *offer_extra, *sha;
  char copy[TERMS_CAP];
  size_t n;
  quote(req,reply);
  if (!req->payment) {
    reply->code="PAYMENT_REQUIRED";
    return 402;
  }
  reply->code="INVALID_PAYMENT";
  if (!decode64(req->payment,&n) || mcp_parse(req->payment,n,client)) return 402;
  strcpy(copy,reply->required);
  if (mcp_parse(copy,strlen(copy),offer)) {
    reply->code="QUOTE_FAULT";
    return 500;
  }
  if (client->kind!=J_OBJECT ||
      !same_json(member(offer,"x402Version"),member(client,"x402Version"))) return 402;
  ext=member(client,"extensions");
  id=member(ext,"payment-identifier");
  info=member(id,"info");
  expected=member(member(offer,"extensions"),"payment-identifier");
  if (!fields(ext,extension,1) || !fields(id,wrapper,2) || !fields(info,info_keys,2) ||
      member(info,"required")->kind!=J_TRUE || !identifier(member(info,"id"),req->id) ||
      !same_json(member(expected,"schema"),member(id,"schema"))) {
    reply->code="PAYMENT_IDENTIFIER";
    return 400;
  }
  proof=member(client,"payload");
  if (!fields(client,payload,5) || !fields(proof,mock,1) ||
      !identifier(member(proof,"ticket"),req->ticket) || !strcmp(req->id,req->ticket)) return 402;
  res=member(client,"resource");
  offer_res=member(offer,"resource");
  terms=member(client,"accepted");
  extra=member(terms,"extra");
  offer_terms=member(offer,"accepts")+1;
  offer_extra=member(offer_terms,"extra");
  sha=member(extra,"requestSha3");
  if (!fields(res,res_keys,3) ||
      !(equal_text(res,"url",HOST "/v1/check") || equal_text(res,"url",HOST "/v1/verify")) ||
      !same_json(member(offer_res,"description"),member(res,"description")) ||
      !same_json(member(offer_res,"mimeType"),member(res,"mimeType")) ||
      !fields(terms,terms_keys,7) || !fields(extra,extra_keys,3) ||
      !same_json(member(offer_terms,"scheme"),member(terms,"scheme")) ||
      !same_json(member(offer_terms,"network"),member(terms,"network")) ||
      !(equal_text(terms,"amount","1") || equal_text(terms,"amount","20")) ||
      !same_json(member(offer_terms,"asset"),member(terms,"asset")) ||
      !same_json(member(offer_terms,"payTo"),member(terms,"payTo")) ||
      !same_json(member(offer_terms,"maxTimeoutSeconds"),member(terms,"maxTimeoutSeconds")) ||
      !same_json(member(offer_extra,"mock"),member(extra,"mock")) ||
      !same_json(member(offer_extra,"decimals"),member(extra,"decimals")) ||
      !digest(sha)) return 402;
  if (strcmp(sha->text,req->request)) {
    reply->code="PAYMENT_BINDING";
    return 409;
  }
  if (!same_json(offer_res,res) || !same_json(offer_terms,terms)) return 402;
  return 0;
}

void settled(const Request *req, Reply *reply, int success) {
  if (success) {
    snprintf(reply->settlement,sizeof reply->settlement,
      "{\"success\":true,\"transaction\":\"mock:%s\",\"network\":\"" NETWORK
      "\",\"amount\":\"%d\"}",req->id,price(req->op));
  } else {
    strcpy(reply->settlement,
      "{\"success\":false,\"transaction\":\"\",\"network\":\"" NETWORK
      "\",\"errorReason\":\"unexpected_settle_error\"}");
  }
}
