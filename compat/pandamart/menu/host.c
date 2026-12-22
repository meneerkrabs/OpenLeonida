/* One local mailbox. Only g_padButtons and transport to the loader are supplied by the test. */
#include "bridge.h"
#include "fs_client.h"
#include "fs_frame.h"
#include "pad.h"
#include "rpc_box.h"
#include "shop.h"
#include "vise_lua_bindings.h"
#include <assert.h>
#include <lualib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t g_padButtons;
static lua_State *vm;
static vise_lua_bindings_t bindings;
static char line[256];

int ol_mcp_dispatch(const char *in, char *out, unsigned cap) { abort(); }

static bool rd(void *ctx, uint64_t off, void *p, uint32_t n) {
    assert(off + n <= sizeof ol_rpc_box);
    memcpy(p, (char *)&ol_rpc_box + off, n);
    return true;
}
static bool wr(void *ctx, uint64_t off, const void *p, uint32_t n) {
    assert(off + n <= sizeof ol_rpc_box);
    memcpy((char *)&ol_rpc_box + off, p, n);
    return true;
}
static struct ol_bridge loader = {.rd = rd, .wr = wr, .root = ".", .dir = "."};

static vise_status_t capability(void *ctx, vise_str_view_t key, int32_t *present) {
    *present = (key.len == 11 && !memcmp(key.data, "script_tick", 11)) ||
               (key.len == 7 && !memcmp(key.data, "gamepad", 7));
    return VISE_OK;
}
static void message(void *ctx, vise_log_level_t level, vise_str_view_t msg) {
    assert(msg.len < sizeof line);
    memcpy(line, msg.data, msg.len);
    line[msg.len] = 0;
    puts(line);
    assert(level == VISE_LOG_INFO);
}
static void start(void) {
    static const vise_host_api_v1 host = {.query_capability = capability, .log = message};
    const vise_lua_pad_ops_t pad = {.is_down = pm_button};
    const vise_lua_bindings_config_t cfg = {.host = &host, .pad = &pad};
    vm = luaL_newstate();
    assert(vm);
    luaL_openlibs(vm);
    assert(vise_lua_bindings_init(&bindings, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(vm, &bindings) == VISE_OK);
    pm_register(vm);
    char code[8192];
    FILE *f = fopen("shop.luauc", "rb");
    assert(f);
    size_t n = fread(code, 1, sizeof code, f);
    assert(n && feof(f) && !ferror(f));
    fclose(f);
    line[0] = 0;
    assert(!luau_load(vm, "@shop", code, n, 0));
    assert(!lua_pcall(vm, 0, 0, 0));
}
static int step(lua_State *L) { vise_lua_bindings_tick(L, &bindings, 0.1); return 0; }
static int unload(lua_State *L) { vise_lua_bindings_unload(L, &bindings, "shutdown"); return 0; }
static void stop(void) {
    assert(!lua_cpcall(vm, unload, NULL));
    lua_close(vm);
    assert(!pm_focused());
}
static void tick(uint32_t buttons) {
    if (ol_fs_busy()) assert(!ol_bridge_step(&loader));
    ol_fs_tick();
    g_padButtons = buttons;
    if (lua_cpcall(vm, step, NULL)) {
        fprintf(stderr, "%s\n", lua_tostring(vm, -1));
        abort();
    }
}
/* Inject loader replies the filesystem cannot reliably produce on demand. */
static void reply(const char *header, const char *data, unsigned len) {
    OlFfBuf b = {(unsigned char *)ol_rpc_box.fs_resp, OL_FS_CAP, 0, 0};
    assert(ol_fs_busy() && ol_rpc_box.kind == OL_RPC_FS_REQ);
    ol_ff_begin(&b);
    ol_ff_lit(&b, header);
    assert(ol_ff_end(&b, data, len));
    ol_rpc_box.length = b.n;
    ol_rpc_box.kind = OL_RPC_FS_RESP;
    ol_rpc_box.state = OL_RPC_DONE;
    ol_fs_tick();
}
static void ready(void) {
    start();
    for (int i = 0; i < 20; ++i) {
        tick(0);
        if (strstr(line, "buy cat")) break;
    }
    assert(pm_focused() && strstr(line, "buy cat $23 | $3000"));
}

static void checkout(void) {
    FILE *f = fopen("data/leonida/pandamart/pandamart.ini", "wb");
    assert(f && fputs("cat=23\ndog=4000\n", f) >= 0 && !fclose(f));
    ready();
    tick(0x4000);
    tick(0x4000);
    assert(strstr(line, "buy cat $23 | $2977 | owned"));
    stop();
    start();
    for (int i = 0; i < 10; ++i) tick(0);
    assert(strstr(line, "buy cat $23 | $2977 | owned"));
    tick(0x40); /* down */
    assert(strstr(line, "buy dog $4000 | $2977"));
    tick(0x4000);
    assert(strstr(line, "insufficient funds") && !ol_fs_busy());
    tick(0x10); /* up */
    assert(strstr(line, "$2977 | owned"));
    tick(0x20); /* right: sell */
    assert(strstr(line, "sell cat $23"));
    tick(0x4000);
    tick(0);
    assert(strstr(line, "sell cat $23 | $3000") && !strstr(line, "owned"));
    tick(0x80); /* left: buy */
    assert(strstr(line, "buy cat $23"));
    stop();
}

static void cancel_and_unload(void) {
    ready();
    tick(0x6000); /* circle beats cross */
    assert(!pm_focused() && !ol_fs_busy() && strstr(line, "cancelled"));
    tick(0);
    tick(0x4000);
    assert(!pm_focused() && !ol_fs_busy());
    stop();
    start();
    tick(0);
    assert(pm_focused() && ol_fs_busy());
    stop(); /* reload while the old VM still has an outstanding read */
    ready();
    stop();
}

static void busy_mailbox(void) {
    start();
    ol_rpc_box.state = OL_RPC_WRITING; /* refused posts must retry without touching the other frame */
    tick(0);
    assert(!ol_fs_busy() && pm_focused() && ol_rpc_box.state == OL_RPC_WRITING);
    ol_rpc_box.state = OL_RPC_EMPTY;
    tick(0);
    reply("{\"ok\":false,\"error\":\"busy\"}", NULL, 0);
    tick(0);
    assert(ol_fs_busy() && pm_focused());
    reply("{\"ok\":true,\"len\":4,\"total\":16}", "cat=", 4);
    for (int i = 0; i < 5; ++i) tick(0);
    assert(strstr(line, "buy cat $23 | $3000"));
    ol_rpc_box.state = OL_RPC_WRITING;
    tick(0x4000);
    assert(!ol_fs_busy() && strstr(line, "saving"));
    ol_rpc_box.state = OL_RPC_EMPTY;
    tick(0);
    assert(ol_fs_busy());
    reply("{\"ok\":true,\"len\":19,\"total\":19}", NULL, 0);
    tick(0);
    assert(!pm_focused() && strstr(line, "error"));
    stop();
    ready(); /* a failed write was not a purchase */
    stop();
}

static void read_failures(void) {
    start();
    tick(0);
    reply("{\"ok\":true,\"len\":0,\"total\":16}", NULL, 0);
    tick(0);
    assert(!pm_focused() && strstr(line, "error"));
    stop();
    start();
    tick(0);
    reply("{\"ok\":true,\"len\":1,\"total\":17}", "c", 1);
    tick(0);
    tick(0); /* real file has a different total */
    assert(!pm_focused() && strstr(line, "error"));
    stop();
}

static void load_and_restore(void) {
    start();
    tick(0); tick(0); tick(0);
    tick(0x4000); /* no checkouts before a price has been shown */
    assert(!ol_fs_busy() && strstr(line, "buy cat $23 | $3000"));
    stop();
    assert(!rename("full.ini", "data/leonida/pandamart/pandamart.ini"));
    start();
    for (int i = 0; i < 15; ++i) tick(0x4000); /* held through multi-frame load */
    assert(strstr(line, "buy cat $1500 | $3000") && !ol_fs_busy());
    tick(0x10);
    assert(strstr(line, "dealer_743d4f54 $45"));
    stop();
    FILE *f = fopen("data/leonida/pandamart/test-state.bin", "wb");
    assert(f && fwrite("bad-version-contents", 1, 20, f) == 20 && !fclose(f));
    start();
    for (int i = 0; i < 15; ++i) tick(0);
    assert(!pm_focused() && strstr(line, "error"));
    stop();
}

int main(void) {
    checkout();
    cancel_and_unload();
    busy_mailbox();
    read_failures();
    load_and_restore();
    puts("PASS PandaMart host menu");
}
