#ifndef TILLER_MCP_H
#define TILLER_MCP_H

#include "mcp_tools.h"

typedef struct {
  char id[257];
  int string, modern;
} Request;

typedef struct {
  Request request;
  Invocation run;
  /* Keep argv storage in this allocation until the command finishes. */
  char frame[MCP_FRAME];
} Call;

void mcp_cancel(const Request *id);
int mcp_pending(const Request *id);
int mcp_dispatch(Call *call, size_t size, char *db);
void mcp_too_large(void);
void mcp_failure(const Request *r, const char *code, const char *why);
void mcp_complete(const Call *call, int status, char *bytes, size_t size);

#endif
