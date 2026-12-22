/* Host only. Commands clock one side of the real mailbox, never fabricate a reply. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bridge.h"
#include "menu_lifecycle.h"
#include "osk.h"
#include "pad.h"
#include "rpc_box.h"

void script_go(void);
void script_tick(void);
void script_poll(void);
void script_status(void);
void script_stop(void);

/* Recording sinks provided by LeonidaMenu/tests/mcp_host_stub.c. */
extern float ol_host_tp[3];
extern int ol_host_tp_calls;
extern int ol_host_native_calls, ol_host_native_slots;
extern uint64_t ol_host_native_handler, ol_host_native_args[8];

static bool read_box(void *ctx, uint64_t off, void *dst, uint32_t len)
{
    if (off > sizeof ol_rpc_box || len > sizeof ol_rpc_box - off) return false;
    memcpy(dst, (char *)ctx + off, len);
    return true;
}

static bool write_box(void *ctx, uint64_t off, const void *src, uint32_t len)
{
    if (off > sizeof ol_rpc_box || len > sizeof ol_rpc_box - off) return false;
    memcpy((char *)ctx + off, src, len);
    return true;
}

/* menu_state does not need the gamepad. Don't silently fake a submenu press. */
int pad_enter(const MenuItem *item, int source, int row)
{
    (void)item; (void)source; (void)row;
    abort();
}

/* save_location takes its name from the request, never from a console keyboard. */
int ol_osk_open(const char *title, const char *def) { (void)title; (void)def; abort(); }
int ol_osk_poll(char *out, unsigned cap) { (void)out; (void)cap; abort(); }
int32_t ol_osk_state_value(void) { abort(); }

static void mailbox(void)
{
    unsigned state = ol_rpc_box.state, kind = ol_rpc_box.kind;
    if (kind == OL_RPC_MCP && state == OL_RPC_EMPTY) puts("idle");
    else if (kind == OL_RPC_MCP && state == OL_RPC_PENDING) puts("rpc pending");
    else if (kind == OL_RPC_MCP && state == OL_RPC_DONE) puts("rpc done");
    else if (kind == OL_RPC_FS_REQ && state == OL_RPC_PENDING) puts("fs pending");
    else if (kind == OL_RPC_FS_RESP && state == OL_RPC_DONE) puts("fs done");
    else printf("unexpected kind=%u state=%u\n", kind, state);
}

int main(void)
{
    struct ol_bridge bridge = {.rd = read_box, .wr = write_box, .ctx = &ol_rpc_box,
                               .dir = ".", .root = "."};
    char line[64];
    setbuf(stdout, NULL);
    while (fgets(line, sizeof line, stdin)) {
        if (!strcmp(line, "bridge\n")) {
            script_poll();
            if (ol_bridge_step(&bridge) < 0) return 1;
            mailbox();
        } else if (!strcmp(line, "tick\n")) {
            ol_menu_tick_completed();
            script_tick();
            mailbox();
        } else if (!strcmp(line, "go\n")) {
            script_go();
            mailbox();
        } else if (!strcmp(line, "script\n")) {
            script_status();
        } else if (!strcmp(line, "ready\n")) {
            printf("%d\n", ol_menu_ready());
        } else if (!strcmp(line, "native\n")) {
            printf("calls=%d handler=%" PRIx64 " slots=%d", ol_host_native_calls,
                   ol_host_native_handler, ol_host_native_slots);
            for (int i = 0; i < ol_host_native_slots; ++i)
                printf(" %" PRIx64, ol_host_native_args[i]);
            puts("");
        } else if (!strcmp(line, "teleport\n")) {
            printf("calls=%d xyz=%g,%g,%g\n", ol_host_tp_calls,
                   ol_host_tp[0], ol_host_tp[1], ol_host_tp[2]);
        } else return 2;
    }
    script_stop();
    return ferror(stdin) ? 1 : 0;
}
