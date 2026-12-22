#include "vise_lua_bindings.h"
#include <lualib.h>
#include <luacode.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int logs, queries, calls, kept, cleared, taken;
    uint64_t hash;
    unsigned slots;
} capture;
static capture seen;

static void log_msg(void *ud, vise_log_level_t level, vise_str_view_t msg)
{
    assert(ud == &seen && level == VISE_LOG_INFO);
    assert(msg.len == 4 && !memcmp(msg.data, "ok\0!", 4));
    ++seen.logs;
}

static vise_status_t query(void *ud, vise_str_view_t name, int32_t *out)
{
    assert(ud == &seen);
    ++seen.queries;
    *out = name.len == 7 && (!memcmp(name.data, "natives", 7) || !memcmp(name.data, "gamepad", 7));
    assert(*out || (name.len == 6 && (!memcmp(name.data, "camera", 6) || !memcmp(name.data, "gameui", 6))));
    return VISE_OK;
}

static vise_status_t invoke(void *ud, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    assert(ud == &seen && ctx->size == sizeof(*ctx) && !ctx->flags && !ctx->return_count);
    seen.hash = hash;
    seen.slots = ctx->arg_count;
    ++seen.calls;
    const uint64_t *a = ctx->args;
    switch (hash) {
    case UINT64_MAX:
        assert(seen.slots == 4 && a[0] == 0xfffffffe && a[1] == UINT32_MAX);
        assert(a[2] == 1 && a[3] == 0x3fc00000);
        break;
    case 2:
        assert(seen.slots == 4 && !memcmp(a, "abcdefghijklmnop", 16));
        assert(a[2] == UINT64_C(0xc00000003f800000) && a[3] == 0x40400000);
        break;
    case 3:
        assert(seen.slots == 2 && a[0] == (uint64_t)-42 && a[1] == UINT64_MAX);
        break;
    case 4:
        assert(!seen.slots);
        return VISE_ERR_NOT_FOUND;
    case 0x10:
        assert(seen.slots == 16);
        for (unsigned j = 0; j < 14; j += 2) assert(!memcmp(a+j, "abcdefghijklmnop", 16));
        assert(a[14] == UINT64_C(0x8000000000000001) && a[15] == UINT64_MAX - 1);
        ctx->returns[0] = a[15];
        ctx->return_count = 1;
        return VISE_OK;
    case 0xab: {
        assert(seen.slots == 4 && !strcmp((char *)(uintptr_t)a[0], "hello"));
        assert(a[1] == a[2] && a[1] % 16 == 0 && a[3] % 16 == 8);
        char *buf = (char *)(uintptr_t)a[1], *sb = (char *)(uintptr_t)a[3];
        assert(!memcmp(buf, "abc", 3) && !memcmp(sb, "def", 3));
        buf[0] = 'A';
        sb[0] = 'D';
        ctx->returns[0] = 1;
        ctx->return_count = 1;
        return VISE_OK;
    }
    default: assert(0 && "unexpected hash");
    }
    memcpy(ctx->returns, a, seen.slots * sizeof(*a));
    ctx->return_count = seen.slots;
    return VISE_OK;
}

static double axis(void *ud, const char *s, size_t n)
{
    assert(ud == &seen);
    return n == 2 && !memcmp(s, "lx", 2) ? 0.75 : 0;
}

static int down(void *ud, const char *s, size_t n)
{
    assert(ud == &seen);
    return n == 1 && *s == 'x';
}

static int take(void *ud, lua_State *L)
{
    assert(ud == &seen);
    ++seen.taken;
    lua_pushstring(L, "saved");
    return 1;
}

static void keep(void *ud, lua_State *L, int idx)
{
    assert(ud == &seen);
    if (idx) {
        assert(idx == 1 && lua_isfunction(L, idx));
        ++seen.kept;
    } else {
        ++seen.cleared;
    }
}

int main(void)
{
    char source[16384];
    FILE *f = fopen("tests/bindings_test.luau", "rb");
    if (!f) { perror("open script"); return 1; }
    size_t n = fread(source, 1, sizeof(source), f);
    int complete = feof(f) && !ferror(f);
    fclose(f);
    if (!complete) { fprintf(stderr, "script too large or read failed\n"); return 1; }
    vise_host_api_v1 host = {.ctx=&seen, .log=log_msg, .query_capability=query, .invoke_native=invoke};
    vise_lua_pad_ops_t pad = {&seen, axis, down};
    vise_lua_hot_ops_t hot = {&seen, take, keep};
    vise_lua_bindings_config_t cfg = {.host=&host, .pad=&pad, .hot=&hot};
    vise_lua_bindings_t state;
    lua_State *L = luaL_newstate();
    assert(L);
    luaL_openlibs(L);
    assert(vise_lua_bindings_init(&state, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(L, &state) == VISE_OK && !lua_gettop(L));
    size_t size;
    char *code = luau_compile(source, n, NULL, &size);
    assert(code);
    int err = luau_load(L, "@bindings_test.luau", code, size, 0);
    free(code);
    if (!err)
        err = lua_pcall(L, 0, 0, 0);
    if (err) {
        const char *msg = lua_tostring(L, -1);
        fprintf(stderr, "Luau error %d: %s\n", err, msg ? msg : "(non-string)");
    }
    lua_close(L);
    if (err) return 1;
    printf("logs=%d queries=%d calls=%d last=0x%llX slots=%u kept=%d cleared=%d taken=%d\n",
           seen.logs, seen.queries, seen.calls, (unsigned long long)seen.hash, seen.slots,
           seen.kept, seen.cleared, seen.taken);
    return !(seen.logs == 1 && seen.queries == 15 && seen.calls == 6 && seen.hash == 0xab &&
             seen.slots == 4 && seen.kept == 1 && seen.cleared == 2 && seen.taken == 1);
}
