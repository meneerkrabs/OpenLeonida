#include "vise_lua_bindings.h"
#include <lualib.h>
#include <luacode.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static vise_status_t query(void *ud, vise_str_view_t name, int32_t *present)
{
    static const char *const names[] = {
        "script_tick", "memory", "natives", "gameui", "menu", "anim", "subtitle",
        "weapon", "item", "shop", "spawn", "vehicle_addons"
    };
    unsigned *seen = ud;
    size_t i = 0;
    while (i < sizeof names / sizeof names[0] &&
           (name.len != strlen(names[i]) || memcmp(name.data, names[i], name.len)))
        ++i;
    assert(i < sizeof names / sizeof names[0]);
    *seen |= 1u << i;
    *present = 1;
    return VISE_OK;
}

static vise_status_t resolve(void *ud, vise_str_view_t name, uint64_t *hash)
{
    (void)ud;
    if (name.len != 4 || memcmp(name.data, "TEST", 4))
        return VISE_ERR_INVALID_ARG;
    *hash = 42;
    return VISE_OK;
}

static int read_bytes(void *ud, uint64_t addr, void *buf, size_t len)
{
    const char *data = (const char *)ud;
    if (addr != 0x1000 || len > 5)
        return 0;
    memcpy(buf, data, len);
    return 1;
}

static int read_cstring(void *ud, uint64_t addr, char *buf, size_t cap, size_t *out_len)
{
    const char *data = (const char *)ud;
    if (addr == 0x1002) {
        *out_len = cap + 1;
        return 1;
    }
    if (addr != 0x1000 || cap < 6)
        return 0;
    memcpy(buf, data, 5);
    *out_len = 5;
    return 1;
}

static uint64_t now_us(void *ud) { return *(uint64_t *)ud; }

static void run(lua_State *L, const char *source)
{
    size_t size;
    char *code = luau_compile(source, strlen(source), NULL, &size);
    assert(code);
    int status = luau_load(L, "@api_test", code, size, 0);
    free(code);
    if (!status)
        status = lua_pcall(L, 0, 0, 0);
    if (status) {
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        exit(1);
    }
}

static int tick(lua_State *L)
{
    vise_lua_bindings_t *s = lua_touserdata(L, 1);
    vise_lua_bindings_tick(L, s, s->started ? 0.125 : 0.25);
    return 0;
}

static int unload(lua_State *L)
{
    vise_lua_bindings_unload(L, lua_touserdata(L, 1), "shutdown");
    return 0;
}

int main(void)
{
    uint64_t clock = 1000000;
    const char bytes[] = "hello";
    unsigned seen = 0;
    vise_host_api_v1 host = {.ctx=&seen, .query_capability=query, .resolve_native_name=resolve};
    vise_lua_memory_ops_t memory = {.ud=(void *)bytes, .read=read_bytes, .read_cstring=read_cstring};
    vise_lua_bindings_config_t cfg = {.host=&host, .memory=&memory, .now_us=now_us, .clock_ctx=&clock};
    vise_lua_bindings_t state;
    lua_State *L = luaL_newstate();
    assert(L);
    luaL_openlibs(L);
    assert(vise_lua_bindings_init(&state, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(L, &state) == VISE_OK);
    luaL_sandbox(L);
    luaL_sandboxthread(L);
    char source[32768];
    FILE *f = fopen("tests/api_test.luau", "rb");
    assert(f);
    size_t size = fread(source, 1, sizeof source - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    source[size] = 0;
    run(L, source);
    clock = 1250000;
    assert(lua_cpcall(L, tick, &state) == LUA_OK);
    clock = 1375000;
    assert(lua_cpcall(L, tick, &state) == LUA_OK);
    assert(seen == (1u << 12) - 1);
    host.query_capability = NULL;
    run(L, "local a,b=vise.memory.read(4096,1) assert(a==nil and b=='unavailable') "
           "a,b=vise.memory.read_string(4096) assert(a==nil and b=='unavailable') "
           "assert(vise.native.resolve('TEST')==nil)");
    assert(state.export_count == 64);
    assert(lua_cpcall(L, unload, &state) == LUA_OK);
    assert(!state.export_count && !state.export_depth);
    run(L, "assert(#vise.exports.list()==0) print('API_TEST_OK', api_checks)");
    lua_close(L);
    cfg.memory = NULL;
    cfg.now_us = NULL;
    host.query_capability = query;
    host.resolve_native_name = NULL;
    L = luaL_newstate();
    assert(L);
    luaL_openlibs(L);
    assert(vise_lua_bindings_init(&state, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(L, &state) == VISE_OK);
    run(L, "local a,b=vise.memory.read(4096,1) assert(a==nil and b=='unavailable') "
           "a,b=vise.memory.read_string(4096) assert(a==nil and b=='unavailable') "
           "assert(vise.native.resolve('TEST')==nil and vise.perf.now_ms()==0) "
           "os=nil a,b=vise.time.now() assert(a==nil and b=='unavailable') "
           "a,b=vise.time.date() assert(a==nil and b=='unavailable')");
    lua_close(L);
    return 0;
}
