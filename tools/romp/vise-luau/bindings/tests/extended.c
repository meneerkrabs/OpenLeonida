#include "vise_lua_bindings.h"
#include <lualib.h>
#include <luacode.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int enabled, pressed = 1, queries, calls;
static vise_status_t query(void *ud, vise_str_view_t name, int32_t *present)
{
    (void)ud;
    assert(name.len && name.data);
    ++queries;
    *present = enabled;
    return VISE_OK;
}

static vise_status_t resolve(void *ud, vise_str_view_t name, uint64_t *out)
{
    (void)ud;
    assert(name.len == 4 && !memcmp(name.data, "TEST", 4));
    *out = 42;
    return VISE_OK;
}

static vise_status_t invoke(void *ud, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    (void)ud;
    assert(hash == 42 && ctx->arg_count == 0);
    calls++;
    ctx->returns[0] = 123;
    ctx->return_count = 1;
    return VISE_OK;
}

static int resolve_key(void *ud, const char *name, size_t n)
{
    (void)ud;
    return n == 2 && !memcmp(name, "F8", 2) ? 119 : -1;
}

static int key_down(void *ud, unsigned vk)
{
    (void)ud;
    return vk == 119 && pressed;
}

static int button(void *ud, const char *name, size_t n)
{
    (void)ud;
    return n == 2 && !memcmp(name, "LB", 2) && pressed;
}

static int connected(void *ud) { return ud != NULL; }
static const char *info(void *ud, const char *field) { (void)ud; return field; }
static uint64_t clock_us(void *ud) { return *(uint64_t *)ud; }

static void run(lua_State *L, const char *source)
{
    size_t n;
    char *code = luau_compile(source, strlen(source), NULL, &n);
    assert(code);
    int rc = luau_load(L, "@extended", code, n, 0);
    free(code);
    if (!rc)
        rc = lua_pcall(L, 0, 0, 0);
    if (rc) {
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        exit(1);
    }
    assert(lua_gettop(L) == 0);
}

static int step(lua_State *L)
{
    vise_lua_bindings_tick(L, lua_touserdata(L, 1), 0.25);
    return 0;
}

static int unload(lua_State *L)
{
    vise_lua_bindings_unload(L, lua_touserdata(L, 1), "reload");
    return 0;
}

int main(void)
{
    uint64_t now = 1250000;
    vise_host_api_v1 host = {.query_capability=query, .resolve_native_name=resolve, .invoke_native=invoke};
    vise_lua_input_ops_t input = {&now, resolve_key, key_down, connected, info};
    vise_lua_pad_ops_t pad = {.is_down=button};
    vise_lua_bindings_config_t cfg = {.host=&host, .input=&input, .pad=&pad};
    vise_lua_bindings_t s;
    lua_State *L = luaL_newstate();
    assert(L);
    luaL_openlibs(L);
    assert(vise_lua_bindings_init(&s, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(L, &s) == VISE_OK);
    assert(vise_lua_bindings_register(L, &s) == VISE_ERR_INVALID_ARG);
    run(L, "local v=vise local function f() end "
           "for _,r in {{v.on_tick(f)},{v.register_tick(f)},{v.timer.after(1,f)},"
           "{v.timer.every(1,f)},{v.time.clock()},{v.ui.on_hud(f)},{v.audio.play('x')}} do "
           "assert(r[1]==nil and r[2]=='unavailable') end "
           "assert(not v.input.is_down('F8') and not v.input.is_key_down(119)) "
           "assert(not v.input.pad_connected() and v.input.pad_type()==nil and not v.input.pad_is_down('LB')) "
           "assert(not pcall(v.native.call,'0x2A','->') and not pcall(v.native.call,'TEST','->'))");
    assert(!calls && !s.tick_count && !s.timer_count);
    lua_close(L);

    enabled = 1;
    cfg.now_us = clock_us;
    cfg.clock_ctx = &now;
    L = luaL_newstate();
    assert(L);
    luaL_openlibs(L);
    assert(vise_lua_bindings_init(&s, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(L, &s) == VISE_OK);
    char source[16384];
    FILE *f = fopen("tests/extended.luau", "rb");
    assert(f);
    size_t n = fread(source, 1, sizeof source - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    source[n] = 0;
    run(L, source);
    for (unsigned i = 1; i <= 4; ++i) {
        pressed = i != 3;
        now += 250000;
        if (lua_cpcall(L, step, &s)) {
            fprintf(stderr, "tick %u: %s\n", i, lua_tostring(L, -1));
            return 1;
        }
    }
    assert(lua_cpcall(L, unload, &s) == LUA_OK);
    run(L, "assert(sequence=='ABXABABAB21' and checks>80) print('EXTENDED_OK', checks)");
    assert(calls == 1 && queries && !s.timer_count);
    lua_close(L);
    return 0;
}
