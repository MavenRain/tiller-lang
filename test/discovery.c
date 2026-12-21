/* Offline invariants for the local drafts. Public schema validation is
 * separate so the compiler gate does not need a network or a package tool. */
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cli.h"

#define REPO "https://github.com/MavenRain/tiller-lang"
#define PUBLISHER "?1->'$._meta.\"io.modelcontextprotocol.registry/publisher-provided\"'"

static sqlite3 *db;
static char text[131073];
static const char *file;

static void require(int ok, const char *why) {
  if (!ok) {
    fprintf(stderr,"discovery: %s: %s\n",file,why);
    exit(1);
  }
}

static void expect(const char *expr) {
  sqlite3_stmt *q=NULL;
  char sql[4096];
  int n=snprintf(sql,sizeof sql,"SELECT (%s)",expr);
  require(n>0 && (size_t)n<sizeof sql,"SQL length");
  if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) require(0,sqlite3_errmsg(db));
  require(sqlite3_bind_text(q,1,text,-1,SQLITE_STATIC)==SQLITE_OK,"bind draft");
  require(sqlite3_step(q)==SQLITE_ROW && sqlite3_column_int(q,0)==1,expr);
  require(sqlite3_finalize(q)==SQLITE_OK,"finish");
}

static void read_draft(const char *path, int json) {
  FILE *in=fopen(path,"rb");
  size_t n;
  file=path;
  require(in!=NULL,"open");
  n=fread(text,1,sizeof text,in);
  require(n>0 && n<sizeof text && text[n-1]=='\n' && !memchr(text,0,n) &&
          !ferror(in) && feof(in) && !fclose(in),"complete text");
  text[n]=0;
  if (json) {
    expect("json_valid(?1) AND json_type(?1)='object'");
    expect("NOT EXISTS(SELECT 1 FROM json_tree(?1) GROUP BY parent,key HAVING count(*)>1)");
  }
}

static void discovery(void) {
  read_draft(".github/FUNDING.yml",0);
  require(!strcmp(text,"github: [MavenRain]\n"),"preserve inherited human funding");
  read_draft("funding.json",1);
  expect("?1->>'version'='v1.1.1' AND ?1->'entity'->>'email'='' "
         "AND ?1->'projects'->0->>'guid'='tiller-lang' "
         "AND ?1->'projects'->0->'repositoryUrl'->>'url'='" REPO "' "
         "AND json_array_length(?1,'$.funding.channels')=1 "
         "AND ?1->'funding'->'channels'->0->>'guid'='github-sponsors' "
         "AND ?1->'funding'->'channels'->0->>'type'='payment-provider' "
         "AND json_type(?1,'$.funding.channels[0].description')='text' "
         "AND (SELECT count(*) FROM json_each(?1,'$.funding.channels[0]'))=3 "
         "AND ?1->'funding'->'plans'='[]'");
  read_draft(".well-known/ai-donate.json",1);
  expect("?1->>'project'='tiller-lang' AND ?1->>'sponsor'='" REPO "' "
         "AND json_type(?1,'$.agentPayments')='false' AND json_type(?1,'$.wallet')='null' "
         "AND json_type(?1,'$.facilitator')='null' AND json_type(?1,'$.endpoint')='null' "
         "AND ?1->'campaigns'='[]' AND (SELECT count(*) FROM json_each(?1))=10");
  read_draft("llms.txt",0);
  require(!strncmp(text,"# tiller-lang\n\n> ",17) && strstr(text,"Sponsor button") &&
          strstr(text,"(SKILL.md)") && strstr(text,"(docs/MCP.md)") && strstr(text,"(funding.json)") &&
          strstr(text,"(.well-known/ai-donate.json)") && strstr(text,"(openapi.json)") &&
          strstr(text,"(docs/MILESTONES.md)") && !strstr(text,"warrant-lang"),"agent links");
  read_draft("server.json",1);
  expect("?1->>'name'='invalid.tiller/local-stdio' AND ?1->>'version'='" LANGC_VERSION "' "
         "AND ?1->'repository'->>'url'='" REPO "' "
         "AND ?1->>'websiteUrl'='" REPO "/blob/main/docs/MCP.md' "
         "AND json_type(?1,'$.packages') IS NULL AND json_type(?1,'$.remotes') IS NULL");
  expect(PUBLISHER "->>'command'='build/langc' AND " PUBLISHER "->'args'='[\"mcp\"]' "
         "AND " PUBLISHER "->>'transport'='stdio' AND " PUBLISHER "->>'status'='draft' "
         "AND " PUBLISHER "->'namespaceApproved'='false' "
         "AND " PUBLISHER "->'protocolVersions'='[\"2026-07-28\",\"2025-11-25\"]'");
}

/* Follow each operation to the schema of each decoded header. The base
 * shapes are shared. The route and successful amount must be specific. */
static void operations(void) {
  expect("(SELECT count(*) FROM json_each(?1,'$.paths'))=2");
  expect("(WITH routes(path,k,amount) AS (VALUES('/v1/check','Check','1'),"
         "('/v1/verify','Verify','20')), "
         "parts AS (SELECT path,k,amount,?1->'paths'->path->'post' op,"
         "?1->'components'->'parameters'->(k||'Payment') p,"
         "?1->'components'->'headers'->(k||'Settlement') h,"
         "?1->'components'->'responses'->(k||'PaymentRequired') r,"
         "?1->'components'->'schemas' s FROM routes) "
         "SELECT count(*) FROM parts WHERE op->>'operationId'=lower(k) "
         "AND op->'parameters'->0->>'$.\"$ref\"'='#/components/parameters/'||k||'Payment' "
         "AND p->>'name'='PAYMENT-SIGNATURE' "
         "AND p->'schema'->'contentSchema'->>'$.\"$ref\"'='#/components/schemas/'||k||'PaymentPayload' "
         "AND op->'responses'->'$.\"402\"'->>'$.\"$ref\"'='#/components/responses/'||k||'PaymentRequired' "
         "AND r->'headers'->'PAYMENT-REQUIRED'->'schema'->'contentSchema'->>'$.\"$ref\"'="
         "'#/components/schemas/'||k||'Quote' "
         "AND op->'responses'->'$.\"200\"'->'headers'->'PAYMENT-RESPONSE'->>'$.\"$ref\"'="
         "'#/components/headers/'||k||'Settlement' "
         "AND h->'schema'->'contentSchema'->>'$.\"$ref\"'='#/components/schemas/'||k||'Settled' "
         "AND s->(k||'Quote')->>'$.\"$ref\"'='#/components/schemas/Quote' "
         "AND s->(k||'PaymentPayload')->>'$.\"$ref\"'='#/components/schemas/PaymentPayload' "
         "AND s->(k||'Resource')->>'$.\"$ref\"'='#/components/schemas/Resource' "
         "AND s->(k||'Settled')->>'$.\"$ref\"'='#/components/schemas/Settled' "
         "AND s->(k||'Quote')->'properties'->'resource'->>'$.\"$ref\"'='#/components/schemas/'||k||'Resource' "
         "AND s->(k||'PaymentPayload')->'properties'->'resource'->>'$.\"$ref\"'="
         "'#/components/schemas/'||k||'Resource' "
         "AND s->(k||'Resource')->'properties'->'url'->>'const'='https://tiller.invalid'||path "
         "AND s->(k||'Settled')->'properties'->'amount'->>'const'=amount)=2");
}

static void api(void) {
  read_draft("openapi.json",1);
  expect("?1->>'openapi'='3.1.2' AND ?1->'info'->>'version'='" LANGC_VERSION "' "
         "AND json_array_length(?1,'$.servers')=1 AND ?1->'servers'->0->>'url'='https://tiller.invalid' "
         "AND ?1->'x-live'->'enabled'='false' "
         "AND (SELECT count(*) FROM json_each(?1,'$.x-live'))=7 "
         "AND json_type(?1,'$.x-live.host')='null' AND json_type(?1,'$.x-live.network')='null' "
         "AND json_type(?1,'$.x-live.asset')='null' AND json_type(?1,'$.x-live.payTo')='null' "
         "AND json_type(?1,'$.x-live.facilitator')='null' AND json_type(?1,'$.x-live.prices')='null' "
         "AND ?1->'x-mock'->>'network'='tiller:offline' AND ?1->'x-mock'->>'asset'='XXX' "
         "AND ?1->'x-mock'->>'payTo'='UNCONFIGURED' AND ?1->'x-mock'->>'decimals'=2 "
         "AND ?1->'x-mock'->>'check'='1' AND ?1->'x-mock'->>'verify'='20'");
  operations();
  expect("json_array_length(?1,'$.components.schemas.Pins.required')=8 "
         "AND ?1->'components'->'schemas'->'Program'->'properties'->'model'->'enum'="
         "'[\"none\",\"tiny\",\"llama\",\"llama-edit\"]' "
         "AND ?1->'components'->'schemas'->'Verify'->'properties'->'names'->>'maxItems'=64");
}

int main(void) {
  file="SQLite";
  require(sqlite3_open(":memory:",&db)==SQLITE_OK,"open");
  discovery();
  api();
  require(sqlite3_close(db)==SQLITE_OK,"close");
  puts("s13 discovery: human funding, disabled payments, stdio registry draft and OpenAPI paths ok");
  return 0;
}
