#include "host.h"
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
    assert(ctx->arg_count == 8);
    for (unsigned i = 0; i < 8; ++i) assert(ctx->args[i] == UINT64_MAX - i);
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
    for (unsigned i = 0; i < 9; ++i) nativePush64(i);
    assert(!nativeCall()); /* do not silently truncate to the menu limit */
    nativeInit(LANES_ID);
    for (unsigned i = 0; i < 8; ++i) nativePush64(UINT64_MAX - i);
    uint64_t *ret = nativeCall();
    assert(ret && !ret[0] && ret[3] == 77 && !ret[15]);
    assert(!nativeCall());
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
    assert(vw_tick(10) && calls == 4);
    assert(!vw_tick(9) && !vw_tick(10));
    assert(vw_tick(11) && !vw_tick(12)); /* already returned */
    vw_detach();
    assert(!nativeExists(LANES_ID) && !memRead(&scratch, &scratch, 1));
    assert(vw_attach(&host, &scratch, NULL, loaded));
    scriptUnregister(&scratch);
    assert(!vw_tick(20));
    vw_detach();
    vw_detach();
    assert(scratch == 25 && calls == 4);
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
    return 0;
}
