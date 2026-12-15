/* Host harness for the relay timeout and the box normalisation of the loader bridge (LeonidaLoader/source/bridge.c).
 * Unlike bridge_worker.c this one owns a fake clock, so a test can move time forward without waiting. One command per line,
 * one answer line per command:
 *   step                 -> ol_bridge_step result
 *   reset                -> ol_bridge_reset result
 *   abort <text>         -> ol_bridge_abort result
 *   clock <ms>           -> sets the fake clock (absolute, ms), answers "ok"
 *   advance <ms>         -> moves the fake clock forward, answers "ok"
 *   box                  -> "<state> <kind> <waiting>"
 *   set <state> <kind>   -> forces state and kind in the box, answers "ok"
 *   menu <state> <kind>  -> same as set (the menu's side of the box)
 *   reply <text>         -> the menu answers: writes text to output, length, kind MCP, state DONE; answers "ok"
 *   fail <n>             -> the menu answers with length n (no text): rejected request
 *   why <text>|-         -> sets/clears the watchdog verdict the relay appends to its errors
 *   badmagic | goodmagic -> corrupts / restores the mailbox magic (a menu without mailbox)
 *   gone | back          -> the game memory becomes unreachable / reachable again
 *   notes                -> the diagnostics the relay emitted since the last call, joined by " | "
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_lifecycle.h"
#include "rpc_box.h"
#include "fs_frame.h"
#include "bridge.h"
struct ol_rpc_box ol_rpc_box = {.magic = OL_RPC_MAGIC};
static uint64_t g_now = 1000;
static int g_gone;
static char g_notes[4096], g_why[160];
static bool rd(void *c, uint64_t off, void *b, uint32_t n) { (void)c; if (g_gone || off + n > sizeof ol_rpc_box) return false; memcpy(b, (char *)&ol_rpc_box + off, n); return true; }
static bool wr(void *c, uint64_t off, const void *b, uint32_t n) { (void)c; if (g_gone || off + n > sizeof ol_rpc_box) return false; memcpy((char *)&ol_rpc_box + off, b, n); return true; }
static uint64_t now_ms(void) { return g_now; }
static void note(const char *m) { size_t n = strlen(g_notes); if (n) strncat(g_notes, " | ", sizeof g_notes - n - 1); strncat(g_notes, m, sizeof g_notes - strlen(g_notes) - 1); }
static const char *why(void) { return g_why; }
int main(int argc, char **argv)
{
	if (argc < 2) return 9;
	struct ol_bridge br = {.rd = rd, .wr = wr, .dir = argv[1], .note = note, .now_ms = now_ms, .why = why};
	if (argc > 2) br.timeout_ms = (uint32_t)atoi(argv[2]);
	char in[8192];
	while (fgets(in, sizeof in, stdin)) {
		size_t l = strlen(in);
		if (l && in[l - 1] == '\n') in[--l] = 0;
		if (!strcmp(in, "step")) printf("%d\n", ol_bridge_step(&br));
		else if (!strcmp(in, "reset")) printf("%d\n", ol_bridge_reset(&br));
		else if (!strncmp(in, "abort ", 6)) printf("%d\n", ol_bridge_abort(&br, in + 6));
		else if (!strncmp(in, "clock ", 6)) { g_now = strtoull(in + 6, 0, 10); puts("ok"); }
		else if (!strncmp(in, "advance ", 8)) { g_now += strtoull(in + 8, 0, 10); puts("ok"); }
		else if (!strcmp(in, "box")) printf("%u %u %d\n", ol_rpc_box.state, ol_rpc_box.kind, br.waiting);
		else if (!strncmp(in, "set ", 4) || !strncmp(in, "menu ", 5)) {
			unsigned s = 0, k = 0;
			sscanf(in + (in[0] == 's' ? 4 : 5), "%u %u", &s, &k);
			ol_rpc_box.state = s; ol_rpc_box.kind = k; puts("ok");
		} else if (!strncmp(in, "reply ", 6)) {
			size_t n = strlen(in + 6);
			memcpy(ol_rpc_box.output, in + 6, n + 1);
			ol_rpc_box.length = (int32_t)n; ol_rpc_box.kind = OL_RPC_MCP; ol_rpc_box.state = OL_RPC_DONE; puts("ok");
		} else if (!strncmp(in, "fail ", 5)) {
			ol_rpc_box.length = atoi(in + 5); ol_rpc_box.kind = OL_RPC_MCP; ol_rpc_box.state = OL_RPC_DONE; puts("ok");
		} else if (!strncmp(in, "why ", 4)) {
			snprintf(g_why, sizeof g_why, "%s", strcmp(in + 4, "-") ? in + 4 : ""); puts("ok");
		} else if (!strcmp(in, "badmagic")) { ol_rpc_box.magic = 1; puts("ok");
		} else if (!strcmp(in, "goodmagic")) { ol_rpc_box.magic = OL_RPC_MAGIC; puts("ok");
		} else if (!strcmp(in, "gone")) { g_gone = 1; puts("ok");
		} else if (!strcmp(in, "back")) { g_gone = 0; puts("ok");
		} else if (!strcmp(in, "notes")) { puts(g_notes); g_notes[0] = 0; }
		else puts("?");
		fflush(stdout);
	}
	return 0;
}
