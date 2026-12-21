#ifndef TILLER_MCP_TOOLS_H
#define TILLER_MCP_TOOLS_H

#include "mcp_json.h"

typedef struct Tool Tool;
typedef struct {
  int argc, plain;
  /* Driver, model pair, two prelude pairs, verb, three flags/values,
   * two paths, up to 64 observations and the sentinel. */
  char *argv[80];
} Invocation;

const Tool *mcp_tool(const char *name);
void mcp_list(void);
const char *mcp_arguments(const Tool *tool, Json *args, char *database, Invocation *run);

#endif
