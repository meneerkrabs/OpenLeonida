/* Host harness: a menu-side file request placed in the mailbox, then one loader bridge step.
 * Every command is answered with exactly one line on stdout (flushed), so a test can drive it with pipes:
 *   read <path> <offset> <max>        -> "<ol_bridge_step result>"
 *   write <path> <offset> <trunc> <data>  (data: rest of the line, may be empty)  -> "<ol_bridge_step result>"
 *   writehex <path> <offset> <trunc> <hex>  (binary payload)                     -> "<ol_bridge_step result>"
 *   list <path>                        (no offset/max)                            -> "<ol_bridge_step result>"
 *   mcp                                -> "<ol_bridge_step result>" (a text frame for the menu's own handler)
 *   show                               -> "<state> <kind> <length> <header> [<payload hex>]" of the response frame;
 *                                        exactly the payload bytes the frame carries, nothing for a write reply */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_lifecycle.h"
#include "rpc_box.h"
#include "fs_frame.h"
#include "bridge.h"
struct ol_rpc_box ol_rpc_box = {.magic = OL_RPC_MAGIC};
static bool rd(void *c, uint64_t off, void *b, uint32_t n)
{
	(void)c;
	/* A short frame must be refused before the bridge even requests its bytes. */
	if (off == offsetof(struct ol_rpc_box, fs_req) && n < 4) return false;
	if (off + n > sizeof ol_rpc_box) return false;
	memcpy(b, (char *)&ol_rpc_box + off, n);
	return true;
}
static bool wr(void *c, uint64_t off, const void *b, uint32_t n) { (void)c; if (off + n > sizeof ol_rpc_box) return false; memcpy((char *)&ol_rpc_box + off, b, n); return true; }
static void dump(void)
{
	const char *resp = ol_rpc_box.fs_resp;
	unsigned hl = ol_ff_hdr_len((const unsigned char *)resp);
	/* the frame is 4 | header | payload: the payload is whatever the length field leaves after the header */
	long plen = (long)ol_rpc_box.length - 4 - (long)hl;
	if (plen < 0) plen = 0;
	printf("%u %u %d ", ol_rpc_box.state, ol_rpc_box.kind, ol_rpc_box.length);
	fwrite(resp + 4, 1, hl, stdout);
	for (long i = 0; i < plen; ++i) printf(" %02x", (unsigned char)resp[4 + hl + i]);
	putchar('\n');
	fflush(stdout);
}
static int nyb(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}
static unsigned unhex(const char *s, unsigned char *out, unsigned cap)
{
	unsigned n = 0;
	while (s[0] && s[1] && n < cap) {
		int hi = nyb(s[0]), lo = nyb(s[1]);
		if (hi < 0 || lo < 0) break;
		out[n++] = (unsigned char)(hi << 4 | lo); s += 2;
	}
	return n;
}
int main(int argc, char **argv)
{
	if (argc < 2) return 9;
	/* argv[1]: relay dir (unused here beyond br.dir); argv[2]: file-service root, default the same dir.  The loader passes "/". */
	struct ol_bridge br = {.rd = rd, .wr = wr, .dir = argv[1], .root = argc > 2 ? argv[2] : argv[1]};
	OlFfBuf b = {(unsigned char *)ol_rpc_box.fs_req, sizeof ol_rpc_box.fs_req, 0, 0};
	char line[600], path[300], data[256]; long offset = 0, max = 0, trunc = 0;
	while (fgets(line, sizeof line, stdin)) {
		unsigned n = 0;
		if (!strncmp(line, "raw ", 4)) {
			b.n = unhex(line + 4, b.buf, b.cap);
		} else if (!strncmp(line, "read ", 5)) {
			if (sscanf(line + 5, "%299s %ld %ld", path, &offset, &max) != 3) { puts("bad-command"); fflush(stdout); continue; }
			ol_ff_begin(&b); ol_ff_lit(&b, "{\"op\":\"read\",\"path\":"); ol_ff_json_str(&b, path);
			ol_ff_lit(&b, ",\"offset\":"); ol_ff_uint(&b, (unsigned long)offset); ol_ff_lit(&b, ",\"max\":"); ol_ff_uint(&b, (unsigned long)max); ol_ff_lit(&b, "}");
			if (!ol_ff_end(&b, NULL, 0)) { puts("build-failed"); fflush(stdout); continue; }
		} else if (!strncmp(line, "write ", 6) || !strncmp(line, "writehex ", 9)) {
			int hex = line[5] == 'h';
			const char *args = line + (hex ? 9 : 6);
			data[0] = 0;
			if (sscanf(args, "%299s %ld %ld %255[^\n]", path, &offset, &trunc, data) < 3) { puts("bad-command"); fflush(stdout); continue; }
			const void *bytes = data; unsigned char bin[128];
			if (hex) { n = unhex(data, bin, sizeof bin); bytes = bin; } else n = (unsigned)strlen(data);
			ol_ff_begin(&b); ol_ff_lit(&b, "{\"op\":\"write\",\"path\":"); ol_ff_json_str(&b, path);
			ol_ff_lit(&b, ",\"offset\":"); ol_ff_uint(&b, (unsigned long)offset); ol_ff_lit(&b, ",\"len\":"); ol_ff_uint(&b, n);
			ol_ff_lit(&b, ",\"truncate\":"); ol_ff_lit(&b, trunc ? "true" : "false"); ol_ff_lit(&b, "}");
			if (!ol_ff_end(&b, bytes, n)) { puts("build-failed"); fflush(stdout); continue; }
		} else if (!strncmp(line, "list ", 5)) {
			if (sscanf(line + 5, "%299s", path) != 1) { puts("bad-command"); fflush(stdout); continue; }
			ol_ff_begin(&b); ol_ff_lit(&b, "{\"op\":\"list\",\"path\":"); ol_ff_json_str(&b, path); ol_ff_lit(&b, "}");
			if (!ol_ff_end(&b, NULL, 0)) { puts("build-failed"); fflush(stdout); continue; }
		} else if (!strcmp(line, "mcp\n")) {
			const char *q = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}";
			memcpy(ol_rpc_box.input, q, strlen(q) + 1); ol_rpc_box.kind = OL_RPC_MCP; ol_rpc_box.length = (int32_t)strlen(q) + 1;
			ol_rpc_box.state = OL_RPC_PENDING;
			printf("%d\n", ol_bridge_step(&br)); fflush(stdout); continue;
		} else if (!strcmp(line, "step\n")) {
			/* one more loader step on whatever the box holds now */
			printf("%d\n", ol_bridge_step(&br)); fflush(stdout); continue;
		} else if (!strcmp(line, "show\n")) {
			dump(); continue;
		} else { puts("bad-command"); fflush(stdout); continue; }
		ol_rpc_box.kind = OL_RPC_FS_REQ;
		ol_rpc_box.fs_len = b.n; ol_rpc_box.state = OL_RPC_PENDING;
		printf("%d\n", ol_bridge_step(&br));
		fflush(stdout);
	}
	return 0;
}
