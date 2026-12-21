#include "vise_lua_bindings.h"
#include <lualib.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static vise_status_t query(void *ud, vise_str_view_t name, int32_t *present)
{
    assert(name.len > 0);
    *present = 1;
    return *(vise_status_t *)ud;
}

static void member(lua_State *L, const char *table, const char *field)
{
    lua_settop(L, 1);
    lua_getglobal(L, "vise");
    if (table)
        lua_getfield(L, -1, table);
    lua_getfield(L, -1, field);
    assert(lua_isfunction(L, -1));
}

static void check_stubs(lua_State *L, const char *name, int available)
{
    member(L, name, "available");
    lua_call(L, 0, 1);
    assert(lua_isboolean(L, -1) && lua_toboolean(L, -1) == available);
    member(L, name, "status");
    lua_call(L, 0, 1);
    assert(!strcmp(lua_tostring(L, -1), available ? "available" : "unavailable"));
}

int main(void)
{
    vise_lua_bindings_t state = {0};
    vise_lua_bindings_config_t cfg = {0};
    vise_host_api_v1 host = {0};
    lua_State *L = luaL_newstate();
    assert(L);
    assert(vise_lua_bindings_init(NULL, &cfg) == VISE_ERR_INVALID_ARG);
    assert(vise_lua_bindings_init(&state, NULL) == VISE_ERR_INVALID_ARG);
    assert(vise_lua_bindings_init(&state, &cfg) == VISE_ERR_INVALID_ARG);
    assert(vise_lua_bindings_register(L, NULL) == VISE_ERR_INVALID_ARG);
    assert(vise_lua_bindings_register(L, &state) == VISE_ERR_INVALID_ARG);
    cfg.host = &host;
    assert(vise_lua_bindings_init(&state, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(NULL, &state) == VISE_ERR_INVALID_ARG);
    lua_pushnumber(L, 17);
    assert(vise_lua_bindings_register(L, &state) == VISE_OK);
    assert(lua_gettop(L) == 1 && lua_tonumber(L, 1) == 17);
    member(L, NULL, "log");
    lua_pushstring(L, "ignored");
    lua_call(L, 1, 0);
    member(L, "hot", "keep");
    lua_call(L, 0, 0);
    member(L, "hot", "take");
    lua_call(L, 0, 1);
    assert(lua_isnil(L, -1));
    member(L, "input", "pad_axis");
    lua_pushstring(L, "lx");
    lua_call(L, 1, 1);
    assert(lua_type(L, -1) == LUA_TNUMBER && lua_tonumber(L, -1) == 0);
    member(L, "input", "pad_is_down");
    lua_pushstring(L, "x");
    lua_call(L, 1, 1);
    assert(lua_isboolean(L, -1) && !lua_toboolean(L, -1));
    check_stubs(L, "camera", 0);
    vise_status_t result = VISE_OK;
    host.ctx = &result;
    host.query_capability = query;
    check_stubs(L, "gameui", 1);
    check_stubs(L, "camera", 1);
    member(L, "native", "available");
    lua_call(L, 0, 1);
    assert(lua_isboolean(L, -1) && !lua_toboolean(L, -1));
    member(L, "native", "call");
    lua_pushstring(L, "0x1");
    lua_pushstring(L, "->");
    assert(lua_pcall(L, 2, 0, 0) != 0);
    assert(strstr(lua_tostring(L, -1), "vise.native.call failed: unavailable"));
    result = VISE_ERR_INTERNAL;
    check_stubs(L, "gameui", 0);
    lua_close(L);
    puts("TABLE_STUB_TEST_OK");
    return 0;
}
