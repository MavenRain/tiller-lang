#ifndef TILLER_MCP_JSON_H
#define TILLER_MCP_JSON_H

#include <stddef.h>
#include <stdio.h>

/* A single request, indexed in preorder. The next pointer skips a complete
 * value. Strings are unescaped in the caller's frame and live as long as it. */
#define MCP_FRAME 65536
#define MCP_VALUES 1024
typedef enum { J_OBJECT, J_ARRAY, J_STRING, J_INTEGER, J_NUMBER, J_TRUE, J_FALSE, J_NULL } JKind;
typedef struct Json Json;
struct Json {
  JKind kind;
  const char *key;
  char *text;
  size_t length;
  Json *next;
};

int mcp_parse(char *bytes, size_t length, Json values[MCP_VALUES]);
int mcp_utf8(const char *s, size_t length);
Json *member(Json *object, const char *key);
char *string_of(Json *value);
void quoted(const char *s);

#endif
