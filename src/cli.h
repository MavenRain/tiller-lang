#ifndef TILLER_CLI_H
#define TILLER_CLI_H

#define LANGC_VERSION "0.12.0-s12"

/* The command dispatcher has no entry point back into the MCP transport. */
int tiller_cli(int argc, char **argv);
int mcp_serve(char *database);

#endif
