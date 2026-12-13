#ifndef LEONIDA_MCP_MAP_H
#define LEONIDA_MCP_MAP_H
#include "mcp_json.h"
/* Appends the MCP result (with leading comma), not the outer JSON-RPC envelope.
 * Returns 1 when handled, 0 for an unknown tool or insufficient reply space. */
int ol_mcp_map(Slice name, Slice args, char **out, char *end);
#endif
