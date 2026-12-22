#include "host.h"
#include "ps5_vise_host.h"
#include "storage.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

extern BOOL DllMain(HMODULE, DWORD, void *);
/* Exercise the adapter's lane limit with a mapped key, NOT its game signature. */
#define LANES_ID UINT64_C(0x6C660BB25792A0F9)
static pthread_t driver;
static unsigned calls, logs;
static uint64_t scratch;

static void player(NativeCtx *ctx)
{
    assert(pthread_equal(driver, pthread_self())); /* never execute on a worker */
    assert(!vw_tick(1000)); /* no nested frame */
    assert(ctx->arg_count == 0 && ctx->data_count == 0);
    NativeResult *result = ctx->result;
    result->slot[0] = 11;
    result->slot[1] = 22;
    ++calls;
}

static void log_message(const char *msg)
{
    const char *want[] = {"attached", "updated", "updated", "updated", "detached"};
    assert(logs < sizeof want / sizeof *want && strcmp(msg, want[logs]) == 0);
    ++logs;
}

static void lanes(NativeCtx *ctx)
{
    assert(ctx->arg_count == 8 || ctx->arg_count == 16);
    for (int i = 0; i < ctx->arg_count; ++i) assert(ctx->args[i] == UINT64_MAX - i);
    ((NativeResult *)ctx->result)->slot[2] = ctx->arg_count;
    ((NativeResult *)ctx->result)->slot[3] = 77;
    ++calls;
}

static void checked_script(void)
{
    uint64_t out = 0;
    assert(memRead(&scratch, &out, sizeof out) && out == 25);
    assert(!memRead(&scratch, NULL, 1));
    assert(!memRead(&scratch, &out, SIZE_MAX));
    assert(!memWrite(&scratch, NULL, 1));
    assert(!memWrite(&scratch + 1, &out, 1));
    assert(!memWrite((char *)&scratch + 1, &out, sizeof out));
    assert(!memWrite(&out, &out, sizeof out));
    assert(getNativeCount() == 2 && nativeExists(UINT64_C(0x6471F11FF69D8A77)));
    assert(nativeExists(LANES_ID) && !nativeExists(999));
    nativeInit(999);
    assert(!nativeCall());
    nativeInit(LANES_ID);
    for (unsigned i = 0; i < 17; ++i) nativePush64(i);
    assert(!nativeCall()); /* do not silently truncate to the menu limit */
    for (unsigned n = 8; n <= 16; n *= 2) {
        nativeInit(LANES_ID);
        for (unsigned i = 0; i < n; ++i) nativePush64(UINT64_MAX - i);
        uint64_t *ret = nativeCall();
        assert(ret && !ret[0] && ret[2] == n && ret[3] == 77 && !ret[15]);
        assert(!nativeCall());
    }
    nativeInit(LANES_ID);
    scriptWait(1);
    assert(!nativeCall()); /* no pending call crosses a yield */
}

static void loaded(void)
{
    nativeInit(LANES_ID);
    assert(!nativeCall()); /* no native calls in ViceHookOnLoad */
    scriptRegister(&scratch, checked_script);
}

static BOOL reject(HMODULE module, DWORD reason, void *reserved)
{
    assert(reason == DLL_PROCESS_ATTACH && !reserved);
    scriptRegister(module, checked_script);
    return FALSE;
}

static void boundaries(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}, {LANES_ID, lanes}};
    const VwHost host = {table, 2, &scratch, sizeof scratch, NULL, NULL};
    const VwNative invalid[] = {
        {0, lanes}, {UINT64_MAX, lanes},
        {UINT64_C(0x9CE61954D5D63565), lanes}, /* known but no handler */
        {LANES_ID, NULL}, {LANES_ID, lanes}, {LANES_ID, lanes}
    };
    for (unsigned i = 0; i < 4; ++i) {
        VwHost bad = host;
        bad.table = invalid + i;
        bad.count = 1;
        assert(!vw_attach(&bad, &scratch, NULL, loaded));
    }
    VwHost duplicate = host;
    duplicate.table = invalid + 4;
    assert(!vw_attach(&duplicate, &scratch, NULL, loaded));
    const VwNative reversed[] = {table[1], table[0]};
    duplicate.table = reversed;
    assert(!vw_attach(&duplicate, &scratch, NULL, loaded));
    assert(!vw_attach(&host, &scratch, reject, NULL));
    assert(!vw_tick(1));
    assert(vw_attach(&host, &scratch, NULL, loaded));
    assert(!vw_attach(&host, &scratch, NULL, loaded));
    assert(vw_tick(10) && calls == 5);
    assert(!vw_tick(9) && !vw_tick(10));
    assert(vw_tick(11) && !vw_tick(12)); /* already returned */
    vw_detach();
    assert(!nativeExists(LANES_ID) && !memRead(&scratch, &scratch, 1));
    assert(vw_attach(&host, &scratch, NULL, loaded));
    scriptUnregister(&scratch);
    assert(!vw_tick(20));
    vw_detach();
    vw_detach();
    assert(scratch == 25 && calls == 5);
    puts("OK: lane packing, refused calls, isolation, unregister and restart");
}

extern BOOL pair_entry(HMODULE, DWORD, void *);

static void *wrong_driver(void *arg)
{
    assert(!vw_tick(900));
    scriptUnregister(arg);
    assert(!memWrite(arg, arg, 1));
    vw_detach();
    return NULL;
}

static void scheduling(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    unsigned words[2] = {0};
    const VwHost host = {table, 1, words, sizeof words, NULL, NULL};
    assert(vw_attach(&host, words, pair_entry, NULL));
    pthread_t other;
    assert(!pthread_create(&other, NULL, wrong_driver, words));
    assert(!pthread_join(other, NULL));
    assert(vw_script_tick(0, 100));
    assert(words[0] == 1 && words[1] == 1);
    assert(!vw_script_tick(0, 101)); /* same frame */
    assert(!vw_script_tick(1, 99)); /* clock reversal */
    assert(vw_script_tick(1, 104));
    assert(!vw_script_tick(0, 105));
    assert(words[0] == 1 && words[1] == 2);
    assert(vw_script_tick(2, 105));
    assert(words[0] == 2 && words[1] == 2); /* primary cancelled both */
    assert(!vw_script_tick(3, 106));
    vw_detach();
    puts("OK: owner-only native dispatch, frame gating and cooperative siblings");
}

static unsigned turns;

static void yielding(void)
{
    for (unsigned i = 0; i < 32; ++i) {
        nativeInit(UINT64_C(0x6471F11FF69D8A77));
        uint64_t *cells = nativeCall();
        assert(cells && cells[0] == 11 && cells[1] == 22);
        ++turns;
        WAIT(0);
    }
}

static void many(void)
{
    for (unsigned i = 0; i <= VW_SCRIPT_LIMIT; ++i) scriptRegister(&scratch, yielding);
}

static void handoffs(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    VwHost host = {.table = table, .count = 1};
    assert(vw_attach(&host, &scratch, NULL, many));
    for (unsigned i = 1; i <= 32; ++i) {
        assert(vw_tick(i));
        assert(turns == i * VW_SCRIPT_LIMIT);
    }
    assert(vw_tick(33) && !vw_tick(34));
    vw_detach();
    puts("OK: full script pool, repeated handoffs and simultaneous retirement");
}

extern BOOL storage_entry(HMODULE, DWORD, void *);

static void storage(const char *dir, const char *other)
{
    VwHost host = {.storage_dir = dir};
    assert(vw_attach(&host, &scratch, storage_entry, NULL));
    assert(vw_tick(1));
    vw_detach();
    char out[32];
    assert(!vw_ini_get("phonemod.ini", "LARP_SHOP", out, sizeof out));
    host.storage_dir = other;
    assert(vw_attach(&host, &scratch, NULL, loaded));
    assert(!vw_ini_get("phonemod.ini", "LARP_SHOP", out, sizeof out));
    assert(!vw_ini_set("existing.ini", "value", "changed")); /* interrupted write */
    assert(vw_ini_get("existing.ini", "value", out, sizeof out) && !strcmp(out, "original"));
    vw_detach();
    host.storage_dir = dir;
    assert(vw_attach(&host, &scratch, NULL, loaded));
    assert(vw_ini_get("phonemod.ini", "LARP_SHOP", out, sizeof out));
    assert(!strcmp(out, "1"));
    vw_detach();
    puts("OK: bounded files, INI round trips, link rejection and per-root isolation");
}

extern BOOL hook_entry(HMODULE, DWORD, void *);

static void memory(void)
{
    unsigned char data[8] = {0};
    VwHost host = {.arena = data, .bytes = SIZE_MAX};
    assert(!vw_attach(&host, data, hook_entry, NULL));
    host.bytes = sizeof data;
    for (unsigned i = 0; i < 2; ++i) {
        assert(vw_attach(&host, data, hook_entry, NULL));
        assert(!vw_hook_token(&host));
        assert(vw_hook_token(data + 1) == data + 1);
        assert(vw_tick(0) && vw_hook_token(data + 1) == data + 6);
        assert(vw_tick(1) && vw_hook_token(data + 1) == data + 1);
        assert(vw_tick(2) && vw_hook_token(data + 1) == data);
        vw_detach();
        size_t bytes = 8;
        assert(!getGameImage(&bytes) && !bytes && !getGameBase());
        assert(!vw_hook_token(data + 1));
    }
    puts("OK: arena-only memory and reversible data-token hooks");
}

extern BOOL phone_entry(HMODULE, DWORD, void *);

static void phone(void)
{
    VwHost host = {0};
    VhPad pad = {.buttons = 3};
    assert(vw_attach(&host, &scratch, phone_entry, NULL));
    assert(!phoneAppAdd(1, 1) && !getPadKind()); /* not a script */
    assert(vw_tick(1));
    assert(!vw_set_input(true, 1, &pad, -1));
    assert(vw_set_input(true, 1, &pad, VH_PAD_PLAYSTATION));
    pad.buttons = 0;
    uint64_t icon;
    assert(vw_tile_icon(1, &icon) && icon == 8);
    assert(vw_tick(2));
    assert(!vw_tile_icon(15, &icon));
    assert(vw_set_input(true, 15, NULL, 0) && vw_tick(3));
    assert(vw_set_input(false, 0, NULL, 0));
    assert(vw_set_input(true, 15, NULL, 0) && vw_tick(4));
    vw_detach();
    assert(phoneAppShown(15) == -1 && !phoneFocusedApp());
    assert(!vw_set_input(true, 15, NULL, 0));
    puts("OK: offline tile registration, reopen, focus and pad snapshots");
}

extern BOOL reload_entry(HMODULE, DWORD, void *);
static unsigned loads;
static void count_load(void) { ++loads; }

static void reload(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {.table = table, .count = 1};
    loads = 0;
    unsigned steps = 0;
    assert(vw_attach(&host, &steps, reload_entry, count_load) && loads == 1);
    assert(vw_script_tick(10, 10));
    assert(steps == 6 && loads == 2);
    assert(!vw_script_tick(10, 11) && !vw_tick(11));
    vw_detach(); /* no pre-reload handlers on normal detach */
    assert(steps == 7);
    puts("OK: end-of-tick reload, ordered no-wait cleanup and fresh attachment");
}

extern BOOL events_entry(HMODULE, DWORD, void *);
static void count_event(const char *name, const char *json, void *ctx)
{
    assert(!strcmp(name, "test") && !strcmp(json, "null"));
    ++*(unsigned *)ctx;
}

static void *producer(void *ctx)
{
    (void)ctx;
    for (unsigned i = 0; i < 1024; ++i) assert(eventEmit("test", NULL));
    assert(!eventEmit("test", NULL));
    return NULL;
}

static void events(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {.table = table, .count = 1};
    unsigned n = 0;
    assert(vw_attach(&host, &n, events_entry, NULL));
    assert(!eventEmit(NULL, NULL) && !eventEmit("", NULL) && !eventEmit("*", NULL));
    assert(!eventEmit("bad", "\xc0\x80") && !eventEmit("bad", "\xed\xa0\x80"));
    assert(vw_script_tick(1, 5) && n == 4);
    assert(!vw_script_tick(1, 6) && n == 4);
    assert(vw_script_tick(2, 6) && n == 6);
    assert(!vw_tick(6));
    assert(eventEmit("stale", ""));
    vw_detach();
    assert(!eventEmit("test", NULL));
    n = 0;
    assert(vw_attach(&host, &n, NULL, count_load));
    assert(eventSubscribe(&n, "*", count_event, &n) > 0);
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, producer, NULL));
    assert(!pthread_join(thread, NULL));
    assert(!n && vw_tick(1) && n == 1024);
    char payload[32770];
    memset(payload, 'x', sizeof payload);
    payload[32769] = 0;
    assert(!eventEmit("test", payload) && !eventEmit(payload, NULL));
    payload[32768] = 0;
    assert(eventEmit("test", payload));
    requestPluginReload();
    vw_detach(); /* discard queued event and reload request */
    puts("OK: copied FIFO events, wildcard, mutations, next-tick nesting and queue limits");
}

extern BOOL keys_entry(HMODULE, DWORD, void *);
static void keys(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {.table = table, .count = 1};
    unsigned n = 0;
    assert(vw_attach(&host, &n, keys_entry, NULL));
    assert(vw_owner_block() == VH_BLOCK_KEYBOARD);
    VhPad pad = {.buttons = 0x1000, .leftTrigger = 31, .rightTrigger = 30};
    assert(vw_set_input(false, 0, &pad, VH_PAD_PLAYSTATION));
    assert(!vw_key(256, 1, 0, 0, 0, 0, 0));
    assert(vw_key(65, 3, 30, 1, 1, 1, 0) && !n);
    assert(vw_tick(1) && n == 3);
    assert(!vw_tick(2)); /* held */
    assert(vw_set_input(false, 0, NULL, 0) && vw_tick(3) && n == 5);
    assert(vw_set_input(false, 0, &pad, VH_PAD_XBOX) && !vw_tick(4));
    assert(n == 5);
    int stale = inputOwnerTop(NULL, 0);
    requestPluginReload();
    assert(vw_tick(5) && !inputOwnerPop(stale));
    assert(inputOwnerPop(inputOwnerTop(NULL, 0)) && !vw_owner_block());
    vw_detach();
    assert(!vw_key(65, 1, 0, 0, 0, 0, 0));
    puts("OK: key fields, sampled pad edges, self-unregister and modal ownership");
}

extern BOOL rows_entry(HMODULE, DWORD, void *);
static void rows(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {.table = table, .count = 1};
    int data[4] = {0};
    assert(vw_attach(&host, data, rows_entry, NULL));
    VhPauseRowInfo info;
    assert(!vw_pick_row(data[0]) && !vw_pick_row(data[2]));
    assert(vw_open_rows(0));
    assert(vw_pick_row(data[0]) && data[3] == 1);
    assert(pauseRowInfo(data[0], &info) && info.ready && info.inList && info.focused);
    assert(info.opened == 1 && !info.pageOpen); /* pass applies to same pick */
    assert(vw_pick_row(data[0]) && pauseRowInfo(data[0], &info));
    assert(info.opened == 2 && info.pageOpen);
    int late = pauseRowAdd("too late", NULL, NULL, NULL);
    assert(late && vw_open_rows(0) && !vw_pick_row(late));
    assert(vw_open_rows(data[1]) && !vw_pick_row(data[0]));
    assert(vw_pick_row(data[2]) && data[3] == 3 && !vw_pick_row(data[2]));
    for (unsigned i = 0; i < 16; ++i) {
        late = settingsRowAdd(data[1], "later", NULL, NULL);
        assert(late && !vw_pick_row(late));
    }
    assert(!settingsRowAdd(data[1], "full", NULL, NULL));
    assert(vw_open_rows(data[1]) && vw_pick_row(late));
    assert(settingsSectionRemove(data[1]) && !settingsRowRemove(late));
    assert(!vw_open_rows(data[1]) && !vw_pick_row(late));
    int stale = data[0];
    pluginsReload();
    assert(vw_tick(1) && !pauseRowInfo(stale, &info) && !vw_pick_row(stale));
    vw_detach();
    assert(!vw_open_rows(0));
    puts("OK: pause layout, same-pick pass, settings snapshot and cascading removal");
}

extern BOOL menu_entry(HMODULE, DWORD, void *);
static void menu(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {.table = table, .count = 1};
    unsigned n = 0;
    assert(vw_attach(&host, &n, menu_entry, NULL));
    int page;
    assert(menuPageList(&page, 1) == 1 && !menuItemUse(page, 0, 1));
    assert(vw_tick(1) && n == 1 && !vw_tick(2));
    pluginsReload();
    assert(vw_tick(3) && !menuPageOpen(page) && menuPageInfo(page, NULL, 0) == -1);
    vw_detach();
    assert(!menuPageList(NULL, 0));
    puts("OK: plugin pages, copied strings, value clamping and nested menu callback");
}

static BOOL once(HMODULE module, DWORD reason, void *reserved)
{
    assert(!reserved);
    if (reason == DLL_PROCESS_ATTACH) {
        unsigned *loads_seen = module;
        if (++*loads_seen > 1) return FALSE;
    }
    return TRUE;
}

static vise_status_t VISE_CALL missing_handle(void *ctx, vise_tick_fn fn, void *user,
                                               vise_handle_t *out)
{
    (void)ctx; (void)fn; (void)user;
    *out = (vise_handle_t){0};
    return VISE_OK;
}

static void vise(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {.table = table, .count = 1};
    ps5_vise_host_t runtime;
    ps5_vise_host_init(&runtime, NULL);
    const vise_host_api_v1 *api = ps5_vise_host_api(&runtime);
    VwClock clock = {1, 100};
    unsigned n = 0;
    assert(!vw_bind_vise(api, &clock));
    assert(vw_attach(&host, &n, events_entry, NULL));
    vise_host_api_v1 bad = *api;
    --bad.size;
    assert(!vw_bind_vise(&bad, &clock));
    bad = *api;
    bad.unregister_tick = NULL;
    assert(!vw_bind_vise(&bad, &clock) && !vw_bind_vise(api, NULL));
    bad = *api;
    bad.register_tick = missing_handle;
    assert(!vw_bind_vise(&bad, &clock));
    for (unsigned i = 0; i < PS5_VISE_MAX_TICKS; ++i) runtime.ticks[i].used = 1;
    assert(!vw_bind_vise(api, &clock));
    ps5_vise_host_init(&runtime, NULL);
    assert(vw_bind_vise(api, &clock) && !vw_bind_vise(api, &clock));
    assert(!vw_tick(100) && !vw_script_tick(1, 100)); /* no second source */
    ps5_vise_host_run_ticks(&runtime, 0.1);
    assert(n == 4);
    ps5_vise_host_run_ticks(&runtime, 0.1);
    assert(n == 4);
    ++clock.frame;
    ps5_vise_host_run_ticks(&runtime, 0.1);
    assert(n == 6);
    vw_detach();
    assert(!runtime.ticks[0].used);
    n = 0;
    assert(vw_attach(&host, &n, once, NULL) && vw_bind_vise(api, &clock));
    requestPluginReload();
    ps5_vise_host_run_ticks(&runtime, 0.1);
    assert(n == 2 && !runtime.ticks[0].used && !vw_tick(101));
    puts("OK: real VISE tick -> event -> mock native, exclusive clock and rejected reload");
}

static void discriminator(void)
{
    const char *names[] = {"scriptWait", "nativeCall", "scriptRegister", "nativeInit",
                           "vise_compat_vicehook_init"};
    assert(vw_classify_vicehook(names, 4) == VW_STANDALONE);
    assert(vw_classify_vicehook(names, 5) == VW_VISE_BRIDGE);
    assert(vw_classify_vicehook(names + 4, 1) == VW_VISE_BRIDGE);
    names[3] = "scriptWait";
    assert(vw_classify_vicehook(names, 4) == VW_INCOMPLETE);
    names[3] = "NativeInit";
    assert(vw_classify_vicehook(names, 4) == VW_INCOMPLETE);
    assert(vw_classify_vicehook(NULL, 4) == VW_INCOMPLETE);
    puts("OK: exact per-copy bridge exclusion before four-name standalone decision");
}

extern void shop_tests(const char *dir);
extern void batch_tests(const char *dir);

int main(int argc, char **argv)
{
    driver = pthread_self();
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {table, 1, &scratch, sizeof scratch, log_message, NULL};
    assert(vw_attach(&host, &scratch, DllMain, NULL));
    assert(logs == 1 && !calls);
    assert(!vw_file_write("disabled.ini", "x", 1));
    assert(vw_tick(100) && scratch == 23 && calls == 1);
    assert(vw_tick(100) && scratch == 24 && calls == 2); /* WAIT(0): next tick */
    assert(!vw_tick(124) && calls == 2);
    assert(vw_tick(125) && scratch == 25 && calls == 3);
    vw_detach();
    assert(!vw_tick(200) && calls == 3 && logs == 5);
    puts("OK: fake DLL -> scriptWait -> menu native -> bounded write + log -> detach");
    boundaries();
    scheduling();
    handoffs();
    memory();
    phone();
    assert(argc == 4);
    VwHost linked = {.storage_dir = argv[3]};
    assert(!vw_attach(&linked, &scratch, storage_entry, NULL));
    storage(argv[1], argv[2]);
    discriminator();
    vise();
    menu();
    rows();
    keys();
    events();
    reload();
    shop_tests(argv[1]);
    batch_tests(argv[1]);
    return 0;
}
