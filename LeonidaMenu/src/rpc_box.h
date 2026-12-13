/* Shared layout of the menu's RPC mailbox. The resident loader finds it by symbol offset and checks magic first.
 * kind says which buffer pair a frame lives in: a short text frame for the menu's own MCP handler (input/output),
 * or a binary file-service frame for the loader (fs_req/fs_resp). One frame at a time either way. */
#ifndef OL_RPC_BOX_H
#define OL_RPC_BOX_H
#include <stdint.h>
#define OL_RPC_MAGIC 0x3158424350524c4full /* "OLRPCBX1" */
#define OL_RPC_CAP 4096
#define OL_FS_CAP 16384
enum { OL_RPC_EMPTY, OL_RPC_WRITING, OL_RPC_PENDING, OL_RPC_HANDLING, OL_RPC_DONE, OL_RPC_READING };
enum { OL_RPC_MCP = 0, OL_RPC_FS_REQ = 1, OL_RPC_FS_RESP = 2 };
struct ol_rpc_box {
	uint64_t magic;
	uint32_t state;
	int32_t length;
	uint32_t kind;
	uint32_t fs_len;
	char input[OL_RPC_CAP];
	char output[OL_RPC_CAP];
	char fs_req[OL_FS_CAP];
	char fs_resp[OL_FS_CAP];
};
extern struct ol_rpc_box ol_rpc_box;
#endif
