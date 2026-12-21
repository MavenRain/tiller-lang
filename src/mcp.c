/* JSON-RPC envelope and tool results. Modern requests carry their own
 * version. Only a legacy initialize handshake changes process state. */
#include "cli.h"
#include "mcp.h"
#include <sqlite3.h>
#include <string.h>

#define CURRENT "2026-07-28"
#define LEGACY "2025-11-25"
#define PREFIX "io.modelcontextprotocol/"
#define INFO "{\"name\":\"tiller\",\"version\":\"" LANGC_VERSION "\"}"
#define CAPABILITIES "\"capabilities\":{\"tools\":{}}"
#define VERSIONS "[\"" CURRENT "\",\"" LEGACY "\"]"
#define CACHE "\"ttlMs\":0,\"cacheScope\":\"private\","

static enum { INITIAL, INITIALIZING, READY } legacy;

static int identity(Request *r, Json *id) {
  if (!id || (id->kind != J_STRING && id->kind != J_INTEGER) ||
      id->length >= sizeof r->id) return 0;
  r->string = id->kind == J_STRING;
  memcpy(r->id, id->text, id->length);
  r->id[id->length] = 0;
  if (!r->string && !strcmp(r->id, "-0")) strcpy(r->id, "0");
  return 1;
}

static void envelope(const Request *r) {
  fputs("{\"jsonrpc\":\"2.0\",\"id\":", stdout);
  if (!r) fputs("null", stdout);
  else if (r->string) quoted(r->id);
  else fputs(r->id, stdout);
}

static void problem(const Request *r, int code, const char *message) {
  envelope(r);
  printf(",\"error\":{\"code\":%d,\"message\":", code);
  quoted(message);
  puts("}}");
}

void mcp_too_large(void) {
  problem(NULL, -32600, "Request exceeds 65536 bytes.");
}

static void begin(const Request *r) {
  envelope(r);
  fputs(",\"result\":{", stdout);
  if (r->modern)
    fputs("\"resultType\":\"complete\",\"_meta\":{\"" PREFIX "serverInfo\":" INFO "},", stdout);
}

static void content(const Request *r, int failed, const char *text) {
  begin(r);
  printf("\"isError\":%s,\"content\":[{\"type\":\"text\",\"text\":", failed ? "true" : "false");
  quoted(text);
  fputs("}],\"structuredContent\":", stdout);
}

void mcp_failure(const Request *r, const char *code, const char *why) {
  content(r, 1, why);
  printf("{\"ok\":false,\"diagnostics\":[{\"code\":\"%s\",\"message\":", code);
  quoted(why);
  puts("}]}}}");
}

/* Receipts can have far more values than the request parser permits.
 * Check the whole object with the vendored JSON reader before emitting
 * even the start of a response. No project database is opened here. */
static int receipt(const char *bytes, size_t size) {
  sqlite3 *db = NULL;
  sqlite3_stmt *stmt = NULL;
  int valid = sqlite3_open(":memory:", &db) == SQLITE_OK &&
              sqlite3_prepare_v2(db, "SELECT json_valid(?1)", -1, &stmt, NULL) == SQLITE_OK &&
              sqlite3_bind_text(stmt, 1, bytes, (int)size, SQLITE_STATIC) == SQLITE_OK &&
              sqlite3_step(stmt) == SQLITE_ROW && sqlite3_column_int(stmt, 0);
  sqlite3_finalize(stmt);
  sqlite3_close(db);
  return valid;
}

void mcp_complete(const Call *call, int status, char *bytes, size_t size) {
  const Request *r = &call->request;
  if (memchr(bytes, 0, size) || !mcp_utf8(bytes, size)) {
    mcp_failure(r, "MCP_ENCODING", "The CLI result is not UTF-8 text.");
    return;
  }
  bytes[size] = 0;
  if (call->run.plain) {
    content(r, status, bytes);
    printf("{\"ok\":%s,\"status\":%d,\"text\":", status ? "false" : "true", status);
    quoted(bytes);
    putchar('}');
  } else {
    /* Only the compiler's JSON writers supply this field. Require exactly
     * one complete object line before forwarding the trusted receipt. */
    if (size < 3 || bytes[0] != '{' || bytes[size-2] != '}' || bytes[size-1] != '\n' ||
        memchr(bytes, '\n', size-1) || memchr(bytes, '\r', size) || !receipt(bytes, size-1)) {
      mcp_failure(r, "MCP_OUTPUT", "Expected one complete compiler receipt.");
      return;
    }
    content(r, status, bytes);
    fwrite(bytes, 1, size-1, stdout);
  }
  puts("}}");
}

static int object(Json *v) { return v && v->kind == J_OBJECT; }

static int implementation(Json *v) {
  return object(v) && string_of(member(v, "name")) && string_of(member(v, "version"));
}

static void initialize(Request *r, Json *params) {
  if (legacy != INITIAL) {
    problem(r, -32600, "Already initialized.");
    return;
  }
  if (!string_of(member(params, "protocolVersion")) ||
      !object(member(params, "capabilities")) || !implementation(member(params, "clientInfo"))) {
    problem(r, -32602, "Expected protocolVersion, capabilities and clientInfo.");
    return;
  }
  legacy = INITIALIZING;
  begin(r);
  puts("\"protocolVersion\":\"" LEGACY "\",\"serverInfo\":" INFO "," CAPABILITIES "}}");
}

/* An incomplete modern envelope never falls back to legacy negotiation. */
static int version(Request *r, Json *meta) {
  Json *v = member(meta, PREFIX "protocolVersion");
  Json *caps = member(meta, PREFIX "clientCapabilities");
  Json *client = member(meta, PREFIX "clientInfo");
  if (!string_of(v) || !object(caps) || (client && !implementation(client))) {
    problem(r, -32602, "Supply protocolVersion and clientCapabilities in params._meta.");
    return 0;
  }
  if (strcmp(v->text, CURRENT)) {
    envelope(r);
    fputs(",\"error\":{\"code\":-32022,\"message\":\"Unsupported protocol version\","
          "\"data\":{\"supported\":" VERSIONS ",\"requested\":", stdout);
    quoted(v->text);
    puts("}}}");
    return 0;
  }
  r->modern = 1;
  return 1;
}

static void notification(const char *method, Json *params) {
  Request id = {0};
  if (params && !object(params)) return;
  if (!strcmp(method, "notifications/initialized") && legacy == INITIALIZING)
    legacy = READY;
  if (!strcmp(method, "notifications/cancelled") &&
      identity(&id, member(params, "requestId")) &&
      (!member(params, "reason") || string_of(member(params, "reason"))))
    mcp_cancel(&id);
}

/* Return true only for a validated operation to enqueue. All other messages
 * are answered here, or consumed without a reply for notifications. */
int mcp_dispatch(Call *call, size_t size, char *db) {
  Json values[MCP_VALUES];
  Request *r = &call->request;
  Json *id, *params, *meta;
  char *rpc, *method;
  int modern_fields;
  int error = mcp_parse(call->frame, size, values);
  if (error) {
    problem(NULL, error, error == -32700 ? "Parse error" : "Invalid or over-limit request");
    return 0;
  }
  *r = (Request){0};
  id = member(values, "id");
  rpc = string_of(member(values, "jsonrpc"));
  method = string_of(member(values, "method"));
  params = member(values, "params");
  meta = member(params, "_meta");
  if (!rpc || strcmp(rpc, "2.0") || !method || member(values, "result") || member(values, "error")) {
    problem(identity(r, id) ? r : NULL, -32600, "Invalid JSON-RPC request.");
    return 0;
  }
  if (!id) {
    notification(method, params);
    return 0;
  }
  if (!identity(r, id)) {
    problem(NULL, -32600, "Expected a string or integer id of at most 256 bytes.");
    return 0;
  }
  if (mcp_pending(r)) {
    problem(r, -32600, "That id is already in use.");
    return 0;
  }
  if ((params && !object(params)) || (meta && !object(meta))) {
    problem(r, -32602, "params and _meta must be objects.");
    return 0;
  }
  modern_fields = member(meta, PREFIX "protocolVersion") ||
                  member(meta, PREFIX "clientCapabilities") || member(meta, PREFIX "clientInfo") ||
                  member(meta, PREFIX "logLevel");
  if (!modern_fields && !strcmp(method, "initialize")) {
    initialize(r, params);
    return 0;
  }
  if (!modern_fields && !strcmp(method, "ping")) {
    begin(r);
    puts("}}");
    return 0;
  }
  if ((modern_fields || legacy != READY) && !version(r, meta)) return 0;
  if (!strcmp(method, "server/discover") && r->modern) {
    begin(r);
    puts(CACHE "\"supportedVersions\":" VERSIONS "," CAPABILITIES "}}");
  } else if (!strcmp(method, "tools/list")) {
    if (member(params, "cursor")) {
      problem(r, -32602, "The complete list has no cursor.");
      return 0;
    }
    begin(r);
    if (r->modern) fputs(CACHE, stdout);
    mcp_list();
    puts("}}");
  } else if (!strcmp(method, "tools/call")) {
    const char *name = string_of(member(params, "name"));
    Json *args = member(params, "arguments");
    const Tool *tool = name ? mcp_tool(name) : NULL;
    const char *why;
    if (!tool || (args && !object(args))) {
      problem(r, -32602, tool ? "Expected arguments object." : "Missing or unknown tool name.");
      return 0;
    }
    why = mcp_arguments(tool, args, db, &call->run);
    if (!why) return 1;
    mcp_failure(r, "MCP_ARGUMENT", why);
  } else problem(r, -32601, "Method not found");
  return 0;
}
