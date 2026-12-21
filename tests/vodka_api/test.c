#include "host.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern BOOL DllMain(HMODULE, DWORD, void *);
static unsigned calls, logs;
static uint64_t scratch;

static void player(NativeCtx *ctx)
{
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
    assert(nativeExists(42) && !nativeExists(999));
    nativeInit(999);
    assert(!nativeCall());
    nativeInit(42);
    for (unsigned i = 0; i < 9; ++i) nativePush64(i);
    assert(!nativeCall()); /* do not silently truncate to the menu limit */
    nativeInit(42);
    for (unsigned i = 0; i < 8; ++i) nativePush64(UINT64_MAX - i);
    uint64_t *ret = nativeCall();
    assert(ret && !ret[0] && ret[3] == 77 && !ret[15]);
    assert(!nativeCall());
    nativeInit(42);
    scriptWait(1);
    assert(!nativeCall()); /* no pending call crosses a yield */
}

static void loaded(void)
{
    nativeInit(42);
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
    const VwNative table[] = {{42, lanes}};
    const VwHost host = {table, 1, &scratch, sizeof scratch, NULL};
    assert(!vw_attach(&host, &scratch, reject, NULL));
    assert(!vw_tick(1));
    assert(vw_attach(&host, &scratch, NULL, loaded));
    assert(!vw_attach(&host, &scratch, NULL, loaded));
    assert(vw_tick(10) && calls == 4);
    assert(!vw_tick(9) && !vw_tick(10));
    assert(vw_tick(11) && !vw_tick(12)); /* already returned */
    vw_detach();
    assert(!nativeExists(42) && !memRead(&scratch, &scratch, 1));
    assert(vw_attach(&host, &scratch, NULL, loaded));
    scriptUnregister(&scratch);
    assert(!vw_tick(20));
    vw_detach();
    vw_detach();
    assert(scratch == 25 && calls == 4);
    puts("OK: lane packing, refused calls, isolation, unregister and restart");
}

int main(void)
{
    const VwNative table[] = {{UINT64_C(0x6471F11FF69D8A77), player}};
    const VwHost host = {table, 1, &scratch, sizeof scratch, log_message};
    assert(vw_attach(&host, &scratch, DllMain, NULL));
    assert(logs == 1 && !calls);
    assert(vw_tick(100) && scratch == 23 && calls == 1);
    assert(vw_tick(100) && scratch == 24 && calls == 2); /* WAIT(0): next tick */
    assert(!vw_tick(124) && calls == 2);
    assert(vw_tick(125) && scratch == 25 && calls == 3);
    vw_detach();
    assert(!vw_tick(200) && calls == 3 && logs == 5);
    puts("OK: fake DLL -> scriptWait -> menu native -> bounded write + log -> detach");
    boundaries();
    return 0;
}
