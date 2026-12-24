/* Real embedded MDSL -> menu manager -> sandboxed Luau -> file service. */
#include "bridge.h"
#include "fs_client.h"
#include "fs_frame.h"
#include "globals.h"
#include "mdsl_runtime.h"
#include "menu_presentation.h"
#include "rpc_box.h"
#include "shop.h"
#include "ps5_vise_host.h"
#include "vise_script_manager.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

volatile int32_t g_viseOn = 1;
int32_t g_scrollRev, g_first;

static vise_script_manager *manager;
static ps5_vise_host_t host;
static char line[256];
/* Only the manager object is compiled with these two redirects. */
static bool pressure, inject_oom;
void pm_test_tick(lua_State *L, vise_lua_bindings_t *bindings, double dt) {
    vise_lua_bindings_tick(L, bindings, dt);
    /* Force a real allocation failure after the script has changed selection. */
    if (inject_oom) lua_newbuffer(L, 32 * 1024);
}
static size_t requests;
void *pm_test_realloc(void *ptr, size_t n) {
    ++requests;
    if (pressure) return NULL;
    return realloc(ptr, n);
}
enum { PLUGINS = MDSL_BASE + 34, OPEN = 5, STATUS = 6 };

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

static int32_t capability(void *ctx, const char *key, size_t n) {
    return n == 11 && !memcmp(key, "script_tick", n);
}
static int files(void *ctx, const char *dir, size_t i, vise_script_file *out) { return 0; }
static void message(void *ctx, vise_log_level_t level, const char *msg, size_t len) {
    assert(len < sizeof line);
    memcpy(line, msg, len);
    line[len] = 0;
    if (inject_oom && level == VISE_LOG_ERROR && strstr(line, "memory limit")) return;
    if (level != VISE_LOG_INFO) fprintf(stderr, "%s\n", line);
    assert(level == VISE_LOG_INFO);
}
static void start(void) {
    static ps5_vise_backend_t backend = {.log = message, .has_capability = capability};
    ps5_vise_host_init(&host, &backend);
    vise_script_config cfg = vise_script_manager_defaults();
    cfg.host = ps5_vise_host_api(&host);
    cfg.file = files;
    cfg.memory_limit = 512 * 1024;
    assert(vise_script_manager_init(&manager, &cfg));
    MenuItem item;
    g_open = 1; g_page = PLUGINS; g_sel = OPEN;
    assert(mdsl_item(PLUGINS, OPEN, &item) && !item.action && item.type == 5);
    assert(!mdsl_run(PLUGINS, OPEN)); /* no handler */
    assert(vise_script_manager_load_pandamart(manager));
    assert(mdsl_item(PLUGINS, OPEN, &item) && item.action == MD_RUN_SCRIPT);
    mdsl_display(PLUGINS, OPEN, &item);
    assert(!item.type && item.action == MD_RUN_SCRIPT);
    assert(!mdsl_run(PLUGINS, STATUS) && !mdsl_run(PLUGINS, 2));
    line[0] = 0;
    ps5_vise_host_run_ticks(&host, 0.1);
    assert(!line[0] && !pm_focused()); /* loading the script is not activation */
    assert(mdsl_run(PLUGINS, OPEN) && !mdsl_run(PLUGINS, OPEN));
}
static void stop(void) {
    vise_script_status st;
    assert(vise_script_manager_status(manager, PM_SCRIPT, &st) && st.enabled && !st.errors);
    assert(vise_script_manager_shutdown(&manager));
    assert(!pm_focused() && !mdsl_run(PLUGINS, OPEN));
}
static void tick(uint32_t buttons) {
    if (ol_fs_busy()) assert(!ol_bridge_step(&loader));
    ol_fs_tick();
    pm_pad_filter(buttons);
    ps5_vise_host_run_ticks(&host, 0.1);
    MenuItem item;
    assert(mdsl_item(PLUGINS, STATUS, &item) && item.type == 5 && !item.action && item.text);
    if (line[0]) {
        char expected[sizeof line];
        const char *title = pm_heading();
        snprintf(expected, sizeof expected, "PandaMart | %s%s%s", title ? title : "", title ? " | " : "", item.text);
        assert(!strcmp(line, expected));
    }
    const char *status = item.text;
    mdsl_display(PLUGINS, STATUS, &item);
    assert(item.text == status && item.type == 5);
    assert(strlen(status) <= ol_row_columns(&item).value_chars);
    if (strlen(status) > 22) assert(!*item.label); /* whole line for quotes */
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

static void focus_loss(void) {
    ready();
    int rev = g_scrollRev;
    assert(pm_pad_filter(0x41) == 0x40); /* short tap between script ticks */
    tick(0); tick(0x40);
    assert(strstr(line, "buy dog") && g_scrollRev == rev + 1);
    tick(0);
    /* Losing focus for even one pad sample cancels. No synthetic Cross
     * on return, even if it is still down at the next VM tick. */
    g_ui_active = 1;
    assert(!pm_pad_filter(0x4000) && !pm_focused());
    g_ui_active = 0;
    tick(0x4000);
    assert(!pm_focused() && !ol_fs_busy() && strstr(line, "focus lost"));
    g_open = 0;
    assert(!mdsl_run(PLUGINS, OPEN));
    g_open = 1; g_sel = STATUS;
    assert(!mdsl_run(PLUGINS, OPEN));
    g_sel = OPEN;
    assert(mdsl_run(PLUGINS, OPEN));
    for (int i = 0; i < 10; ++i) tick(0x4000);
    assert(!ol_fs_busy() && strstr(line, "buy cat $23 | $3000"));
    tick(0); tick(0x2000);
    assert(!pm_focused() && pm_pad_filter(0x2000) == 0x2000); /* no menu Back */
    assert(!pm_pad_filter(0) && !pm_pad_filter(0x2000));
    assert(mdsl_run(PLUGINS, OPEN));
    tick(0);
    g_page--;
    tick(0x4000);
    assert(!pm_focused() && !ol_fs_busy());
    stop();
    ready();
    assert(pm_pad_filter(0x4000) == 0x4000);
    g_ui_active = 1;
    assert(pm_pad_filter(0x4000) == 0x4000); /* never leak held checkout on focus loss */
    tick(0x4000);
    g_ui_active = 0;
    assert(!pm_focused() && !ol_fs_busy() && pm_pad_filter(0x4000) == 0x4000);
    assert(!pm_pad_filter(0) && !pm_pad_filter(0x4000));
    stop();
    ready();
    ol_rpc_box.state = OL_RPC_WRITING;
    tick(0x4000); /* queued but not posted */
    assert(strstr(line, "saving"));
    ol_rpc_box.state = OL_RPC_EMPTY;
    g_open = 0;
    tick(0);
    assert(!pm_focused() && !ol_fs_busy() && strstr(line, "focus lost"));
    stop();
}

static void narrow_window(void) {
    g_maxVisible = 6;
    g_first = 0;
    ready();
    assert(g_first == 1); /* status stays in the drawn window at the minimum cap */
    g_viseOn = 0;
    assert(!pm_pad_filter(0x4000) && !pm_focused());
    MenuItem item;
    assert(mdsl_item(PLUGINS, OPEN, &item) && item.type == 5 && !item.action);
    assert(!mdsl_run(PLUGINS, OPEN));
    g_viseOn = 1;
    tick(0x4000);
    assert(!pm_focused() && !ol_fs_busy());
    stop();
    g_maxVisible = 18;
    g_first = 0;
}

static void isolation(void) {
    ready();
    unsigned char bytes[2048];
    FILE *f = fopen("foreign.luauc", "rb");
    assert(f);
    size_t n = fread(bytes, 1, sizeof bytes, f);
    assert(n && feof(f) && !ferror(f) && !fclose(f));
    assert(!vise_script_manager_load_bytecode(manager, PM_SCRIPT, bytes, n));
    assert(!vise_script_manager_load_pandamart(manager));
    assert(vise_script_manager_load_bytecode(manager, "shop.luauc", bytes, n));
    assert(strstr(line, "forged") && !strstr(pm_status(), "forged"));
    tick(0x4000); tick(0);
    assert(strstr(line, "$2977 | owned"));
    tick(0x20); tick(0x4000); tick(0);
    assert(strstr(line, "$3000"));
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
    reply("{\"ok\":true,\"len\":6,\"total\":6}", "cat=no", 6);
    tick(0);
    assert(!pm_focused() && strstr(line, "error: invalid INI"));
    stop();
    start();
    tick(0); tick(0); tick(0);
    reply("{\"ok\":false,\"error\":\"open\"}", NULL, 0);
    tick(0);
    assert(!pm_focused() && strstr(line, "error: file service") && !strstr(line, "reset"));
    stop();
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
}

static void full_ready(void) {
    start();
    for (int i = 0; i < 15; ++i) tick(0);
    assert(!strcmp(pm_status(), "buy cat $1500 | $3000"));
}

static const char *heading(void) {
    MenuItem item;
    assert(mdsl_item(PLUGINS, OPEN, &item) && !strcmp(item.label, "PandaMart (test)"));
    mdsl_display(PLUGINS, OPEN, &item);
    assert(!item.type && item.action == MD_RUN_SCRIPT);
    assert(strlen(item.label) <= ol_row_columns(&item).label_chars);
    return item.label;
}
static void tap(uint32_t button) {
    tick(button);
    tick(0);
}
static void catalog_override(void) {
    FILE *f = fopen("data/leonida/pandamart/pandamart.ini", "wb");
    assert(f && fputs("cat=23\ncruise_ship=$1,234\ncruise_crew=0\n", f) >= 0 && !fclose(f));
    ready();
    assert(pm_pad_filter(0xc00) == 0xc00);
    tick(0); tick(0); /* both shoulders: previous category wins */
    assert(strstr(heading(), "dealer 1/171"));
    tick(0x800); tick(0x800); tick(0); /* holding R1 is one step */
    assert(strstr(heading(), "test 1/4"));
    for (int i = 0; i < 5; ++i) tap(0x800);
    assert(!strcmp(heading(), "cruise_ship 1/7 | quote"));
    assert(!strcmp(pm_status(), "cruise_ship $1234"));
    tick(0); /* a quote only; checkout is covered by cruise_purchase */
    for (int i = 0; i < 3; ++i) tap(0x40);
    assert(!strcmp(pm_status(), "cruise_crew $0"));
    tick(0x4000);
    assert(!ol_fs_busy() && !strcmp(pm_status(), "cruise_crew $0"));
    stop();
}

static void catalog(void) {
    full_ready();
    for (int i = 0; i < 5; ++i) tap(0x800); /* R1: vehicles, homes, garages, yachts, cruise_ship */
    assert(!strcmp(heading(), "cruise_ship 1/7 | quote"));
    assert(!strcmp(pm_status(), "cruise_ship $15000000"));
    tick(0); /* no checkout without a new Cross edge */
    tap(0x10);
    assert(!strcmp(heading(), "cruise_ship 7/7 | quote"));
    assert(!strcmp(pm_status(), "cruise_stash $250000"));
    tap(0x40);
    assert(!strcmp(pm_status(), "cruise_ship $15000000"));
    for (int i = 0; i < 3; ++i) tap(0x800);
    assert(strstr(heading(), "furniture 1/662"));
    tap(0x80); /* last partial page */
    assert(strstr(heading(), "furniture 661/662"));
    assert(!strcmp(pm_status(), "furniture_bath_toiletries $25"));
    tap(0x20);
    assert(strstr(heading(), "furniture 1/662"));
    tap(0x20);
    assert(strstr(heading(), "furniture 13/662"));
    for (int i = 0; i < 8; ++i) tap(0x400);
    assert(strstr(heading(), "test 1/4") && !strcmp(pm_status(), "buy cat $1500 | $3000"));
    tap(0x400);
    assert(strstr(heading(), "dealer 1/171") && !strcmp(pm_status(), "dealer_a0f6d6a7 $450"));
    tap(0x4800); /* R1 + Cross cannot buy an unseen test item */
    assert(!ol_fs_busy() && !strcmp(pm_status(), "buy cat $1500 | $3000"));
    stop();
}

static void catalog_pressure(void) {
    static const struct { const char *name; int rows; } sections[] = {
        {"vehicles", 148}, {"homes", 21}, {"garages", 24}, {"yachts", 8}, {"cruise_ship", 7},
        {"fixtures", 39}, {"staff", 6}, {"furniture", 662}, {"pets", 53}, {"businesses", 15},
        {"business_upgrades", 42}, {"operations", 7}, {"operation_upgrades", 21},
        {"bribes", 5}, {"bodyguards", 3}, {"insurance", 1}, {"dealer", 171}
    };
    int rev = g_scrollRev;
    size_t baseline = requests;
    /* Still under allocation denial, with the cat paid for in PM01. */
    assert(pressure && strstr(heading(), "L1/R1"));
    for (int pass = 0; pass < 4; ++pass) {
        for (size_t i = 0; i < sizeof sections / sizeof sections[0]; ++i) {
            for (int row = 1; row <= sections[i].rows; ++row) {
                tap(row == 1 ? 0x800 : 0x40);
                char prefix[48];
                snprintf(prefix, sizeof prefix, "%s %d/%d | ", sections[i].name, row, sections[i].rows);
                assert(!strncmp(heading(), prefix, strlen(prefix)) && strstr(pm_status(), " $"));
                assert(!strstr(heading(), "owned"));
                assert(!ol_fs_busy());
            }
        }
        tap(0x800);
        assert(!strcmp(pm_status(), "buy cat $1500 | $1500 | owned"));
    }
    assert(g_scrollRev - rev == 4 * (1233 + 1) && requests == baseline);
    printf("Catalog: %d changes, allocation requests %zu\n", g_scrollRev - rev, requests - baseline);
}

static void cruise_purchase(void) {
    const char *path = "data/leonida/pandamart/cruise-deed.bin";
    (void)unlink(path);
    full_ready();
    for (int i = 0; i < 5; ++i) tap(0x800);
    assert(!strcmp(heading(), "cruise_ship 1/7 | quote"));
    assert(!strcmp(pm_status(), "cruise_ship $15000000"));
    tick(0x4000);
    for (int i = 0; i < 30 && strcmp(heading(), "cruise_ship 1/7 | owned"); ++i) tick(0);
    assert(!strcmp(heading(), "cruise_ship 1/7 | owned"));
    assert(!strcmp(pm_status(), "cruise_ship $15000000") && !ol_fs_busy());
    unsigned char d[24];
    FILE *f = fopen(path, "rb");
    assert(f && fread(d, 1, sizeof d, f) == sizeof d && fclose(f) == 0);
    assert(!memcmp(d, "PMD1", 4));
    uint32_t spent, flags, x, y, rot;
    memcpy(&spent, d + 4, 4); memcpy(&flags, d + 8, 4);
    memcpy(&x, d + 12, 4); memcpy(&y, d + 16, 4); memcpy(&rot, d + 20, 4);
    assert(spent == 15000001u && flags == 0 && x == 0x44bb8000u && y == 0xc5228000u && rot == 0);
    tick(0x4000);
    assert(!strcmp(heading(), "cruise_ship 1/7 | aboard"));
    assert(!strcmp(pm_status(), "GoAboard cruise_ship") && !ol_fs_busy());
    stop();
    full_ready();
    for (int i = 0; i < 5; ++i) tap(0x800);
    assert(!strcmp(heading(), "cruise_ship 1/7 | owned"));
    assert(!strcmp(pm_status(), "cruise_ship $15000000") && !ol_fs_busy());
    tick(0x4000);
    assert(!strcmp(heading(), "cruise_ship 1/7 | aboard"));
    assert(!strcmp(pm_status(), "GoAboard cruise_ship") && !ol_fs_busy());
    stop();
    assert(!unlink(path));
}

static void owned_quotes(void) {
    full_ready();
    tick(0x40); tick(0x10);
    tick(0x4000);
    assert(strstr(line, "saving") && ol_fs_busy());
    vise_script_status before, after;
    assert(vise_script_manager_status(manager, PM_SCRIPT, &before));
    size_t baseline = requests;
    /* Refuse even a single new VM page, starting with the first owned quote. */
    pressure = true;
    tick(0);
    assert(!strcmp(pm_status(), "buy cat $1500 | $1500 | owned"));
    int rev = g_scrollRev;
    tick(0x80); /* re-quote buy without changing the selection */
    assert(g_scrollRev == rev);
    for (int i = 0; i < 1000; ++i) {
        tick(0x20);
        assert(!strcmp(pm_status(), "sell cat $1500 | $1500 | owned"));
        tick(0x40);
        assert(!strcmp(pm_status(), "sell dog $3000 | $1500"));
        tick(0x80);
        assert(!strcmp(pm_status(), "buy dog $3000 | $1500"));
        tick(0x10);
        assert(!strcmp(pm_status(), "buy cat $1500 | $1500 | owned"));
    }
    assert(g_scrollRev == rev + 4000 && !ol_fs_busy());
    catalog_pressure();
    pressure = false;
    assert(vise_script_manager_status(manager, PM_SCRIPT, &after));
    printf("Owned quotes: memory %zu -> %zu, peak %zu -> %zu, allocation requests %zu\n",
           before.memory, after.memory, before.peak, after.peak, requests - baseline);
    assert(requests == baseline && after.memory <= before.memory && after.peak == before.peak);
    tick(0x20); tick(0x4000); tick(0);
    assert(!strcmp(pm_status(), "sell cat $1500 | $3000"));
    stop();
}

static void failed_tick(void) {
    full_ready();
    int rev = g_scrollRev;
    size_t baseline = requests;
    pressure = inject_oom = true;
    pm_pad_filter(0x40); /* down from cat to dog */
    ps5_vise_host_run_ticks(&host, 0.1);
    pressure = inject_oom = false;
    vise_script_status st;
    assert(requests > baseline && vise_script_manager_status(manager, PM_SCRIPT, &st));
    assert(st.errors == 1 && !strcmp(st.last_error, "memory limit"));
    assert(!st.enabled && !pm_focused() && !pm_available() && g_scrollRev > rev);
    MenuItem item;
    for (int i = OPEN; i <= STATUS; ++i) {
        assert(mdsl_item(PLUGINS, i, &item) && item.type == 5 && !item.action);
        assert(!strcmp(item.text, "Unavailable") && !mdsl_run(PLUGINS, i));
        mdsl_display(PLUGINS, i, &item);
        assert(item.type == 5 && !item.action && !strcmp(item.text, "Unavailable"));
        assert(!strcmp(item.label, i == OPEN ? "PandaMart (test)" : "PandaMart status"));
    }
    pm_pad_filter(0x4000);
    ps5_vise_host_run_ticks(&host, 0.1);
    assert(!ol_fs_busy() && !pm_focused()); /* no blind Cross after the error */
    assert(vise_script_manager_shutdown(&manager));
}

static void crash_recovery(void) {
    /* Simulate process death at every prefix of a truncating PM01 write,
     * then a bad version and a valid-size record with an impossible price. */
    const char paid[20] = "PM01\xdd\x05";
    for (unsigned n = 0; n <= 22; ++n) {
        const char *path = "data/leonida/pandamart/test-state.bin";
        FILE *f = fopen(path, "wb");
        const char *bytes = n < 20 ? paid : n == 20 ? "bad-version-contents" : "PM01\x05\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0";
        unsigned len = n < 20 ? n : n == 22 ? 21 : 20;
        assert(f && fwrite(bytes, 1, len, f) == len && !fclose(f));
        start();
        for (int i = 0; i < 15; ++i) tick(0x4000);
        assert(pm_focused() && !ol_fs_busy() && strstr(line, "inventory reset") && strstr(line, "$3000"));
        f = fopen(path, "rb");
        assert(f && !fseek(f, 0, SEEK_END) && ftell(f) == len && !fclose(f));
        stop();
    }
    start();
    for (int i = 0; i < 15; ++i) tick(0);
    tick(0x4000); tick(0);
    assert(strstr(line, "$1500 | owned") && !strstr(line, "reset"));
    stop();
    start();
    for (int i = 0; i < 15; ++i) tick(0);
    assert(strstr(line, "$1500 | owned") && !strstr(line, "reset"));
    stop();
}

int main(void) {
    assert(!mdsl_tick(NULL, true) && ol_fs_busy());
    assert(!ol_bridge_step(&loader));
    ol_fs_tick();
    assert(!mdsl_tick(NULL, true) && mdsl_count(PLUGINS) == 7);
    checkout();
    cancel_and_unload();
    focus_loss();
    narrow_window();
    isolation();
    busy_mailbox();
    read_failures();
    catalog_override();
    load_and_restore();
    catalog();
    cruise_purchase();
    owned_quotes();
    failed_tick();
    crash_recovery();
    puts("PASS PandaMart host menu");
}
