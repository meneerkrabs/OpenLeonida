/* Host harness for the menu-side file client. One side of the process-local mailbox is the real client
 * (fs_client.c + tick_rpc.c, driven through ol_menu_tick_completed), the other the real loader file service
 * (LeonidaLoader/source/bridge.c with .root = argv[1]). Commands on stdin, one line of answer each. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_lifecycle.h"
#include "rpc_box.h"
#include "fs_client.h"
#include "fs_frame.h"
#include "bridge.h"
#include "community_presets_menu.h"
#include "globals.h"
int ol_rpc_enqueue(const char *,unsigned);int ol_rpc_take(char *,unsigned,int *);

/* ol_rpc_box is defined by tick_rpc.c; the loader side below reaches it through offsets in that same struct */
static bool rd(void *c, uint64_t off, void *b, uint32_t n) { (void)c; if (off + n > sizeof ol_rpc_box) return false; memcpy(b, (char *)&ol_rpc_box + off, n); return true; }
static bool wr(void *c, uint64_t off, const void *b, uint32_t n) { (void)c; if (off + n > sizeof ol_rpc_box) return false; memcpy((char *)&ol_rpc_box + off, b, n); return true; }

static struct ol_bridge br;
int32_t g_sel, g_first;
void go(int32_t page, int32_t selection) { g_page = page; g_sel = g_first = selection; }

static void garage_row(int index)
{
	MenuItem item;
	char label[191];
	if (!community_presets_menu_item(g_page, index, &item, label)) puts("no row");
	else if (item.text) printf("%s=%s\n", item.label, item.text);
	else puts(item.label);
}

static void garage_service(void)
{
	for (int i = 0; i < 8; ++i) {
		community_presets_menu_tick();
		ol_bridge_step(&br);
		ol_menu_tick_completed();
	}
}
static int calls, fired, got_tag, sent_tag;
static OlFsResult last;         /* data is only valid during the callback: the bytes are copied out */
static unsigned char bytes[OL_FS_CAP];

static void done(const OlFsResult *r, void *user)
{
	++calls; fired = 1; got_tag = (int)(intptr_t)user;
	last = *r; last.data = 0;
	if (r->ok && r->data && r->len <= sizeof bytes) { memcpy(bytes, r->data, r->len); last.data = bytes; }
}
static int post(const char *line, int is_write)
{
	char path[1024] = "", data[4096] = ""; unsigned offset = 0, amount = 0, trunc = 0;
	int k = is_write ? sscanf(line, "%*s %*s %1023s %u %u %4095[^\n]", path, &offset, &trunc, data)
	                 : sscanf(line, "%*s %*s %1023s %u %u", path, &offset, &amount);
	if (k < (is_write ? 3 : 3)) return -1;
	++sent_tag;
	if (is_write) { amount = (unsigned)strlen(data); return ol_fs_write(path, (const unsigned char *)data, amount, offset, trunc != 0, done, (void *)(intptr_t)sent_tag); }
	return ol_fs_read(path, offset, amount, done, (void *)(intptr_t)sent_tag);
}
int main(int argc, char **argv)
{
	if (argc < 2) return 9;
	br.rd = rd; br.wr = wr; br.dir = argv[1]; br.root = argv[1];
	char line[8192], out[OL_RPC_CAP];
	while (fgets(line, sizeof line, stdin)) {
		size_t n = strlen(line); while (n && line[n - 1] == '\n') line[--n] = 0;
		if (!strcmp(line, "garage open")) {
			go(COMMUNITY_GARAGE_MENU_PAGE, 0);
			garage_service();
			garage_row(1);
		} else if (!strncmp(line, "garage row ", 11)) {
			garage_row(atoi(line + 11));
		} else if (!strncmp(line, "garage select ", 14)) {
			MenuItem item;
			char label[191];
			if (community_presets_menu_item(g_page, atoi(line + 14), &item, label) && item.action) {
				community_presets_menu_action(item.action, item.arg);
				garage_service();
				garage_row(1);
			} else puts("not selectable");
		} else if (!strncmp(line, "post list ", 10)) {               /* post list <path>: the entry names of a directory */
			char path[1024] = "";
			if (sscanf(line, "%*s %*s %1023s", path) != 1) { puts("bad-command"); fflush(stdout); continue; }
			++sent_tag;
			printf("posted %d\n", ol_fs_list(path, done, (void *)(intptr_t)sent_tag));
		} else if (!strncmp(line, "post read ", 10) || !strncmp(line, "post write ", 11)) {
			int r = post(line, !strncmp(line, "post write", 10));
			if (r < 0) { puts("bad-command"); fflush(stdout); continue; }
			printf("posted %d\n", r);
		} else if (!strcmp(line, "post bigwrite")) {          /* payload larger than fs_req: refused, nothing sent */
			static unsigned char big[OL_FS_CAP + 16]; memset(big, 'x', sizeof big); ++sent_tag;
			printf("posted %d\n", ol_fs_write("/big.bin", big, sizeof big, 0, true, done, (void *)(intptr_t)sent_tag));
		} else if (!strcmp(line, "tick")) {
			fired = 0; ol_menu_tick_completed();
			printf("tick delivered %d busy %d\n", fired, ol_fs_busy());
		} else if (!strcmp(line, "step")) {
			printf("step %d\n", ol_bridge_step(&br));
		} else if (!strcmp(line, "busy")) {
			printf("busy %d\n", ol_fs_busy());
		} else if (!strcmp(line, "calls")) {
			printf("calls %d\n", calls);
		} else if (!strcmp(line, "result")) {
			printf("result ok %d len %u total %u error %s tag %d data ", last.ok, last.len, last.total, last.error ? last.error : "-", got_tag);
			if (!last.ok || !last.data || !last.len) putchar('-');
			else for (unsigned i = 0; i < last.len; ++i) printf("%02x", last.data[i]);
			putchar('\n');
		} else if (!strncmp(line, "mcp ", 4)) {              /* text frame: enqueue, one menu tick, take the reply */
			int q = ol_rpc_enqueue(line + 4, (unsigned)strlen(line + 4)), t = 0, len = -1;
			if (q) { ol_menu_tick_completed(); t = ol_rpc_take(out, sizeof out, &len); }
			printf("mcp %d %s\n", q, (t && len > 0) ? out : "-");
		} else if (!strcmp(line, "header")) {
			unsigned len = ol_ff_hdr_len((const unsigned char *)ol_rpc_box.fs_req);
			printf("%.*s\n", (int)len, ol_rpc_box.fs_req + 4);
		} else if (!strcmp(line, "box")) {                   /* mailbox state and kind, for diagnosing a stuck box */
			printf("box %u %u\n", (unsigned)ol_rpc_box.state, (unsigned)ol_rpc_box.kind);
		} else if (!strncmp(line, "raw ", 4)) {             /* raw <kind> <state>: mimic the loader mid-write of a reply */
			unsigned k = 0, s = 0; sscanf(line + 4, "%u %u", &k, &s);
			ol_rpc_box.kind = k; ol_rpc_box.state = s; printf("raw %u %u\n", k, s);
		} else puts("bad-command");
		fflush(stdout);
	}
	return 0;
}
