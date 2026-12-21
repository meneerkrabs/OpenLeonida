#include "vise_lua_bindings.h"
#include <lualib.h>
#include <assert.h>
#include <stdio.h>

/* Inventariseer ook de closures die via een lus zijn geregistreerd. */
static void list(lua_State *L, const char *prefix)
{
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        char name[256];
        int n = snprintf(name, sizeof name, "%s.%s", prefix, lua_tostring(L, -2));
        assert(n > 0 && (size_t)n < sizeof name);
        if (lua_istable(L, -1))
            list(L, name);
        else {
            assert(lua_isfunction(L, -1));
            puts(name);
        }
        lua_pop(L, 1);
    }
}

int main(void)
{
    vise_host_api_v1 host = {0};
    vise_lua_bindings_config_t cfg = {.host=&host};
    vise_lua_bindings_t s;
    lua_State *L = luaL_newstate();
    assert(L);
    assert(vise_lua_bindings_init(&s, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(L, &s) == VISE_OK);
    lua_getglobal(L, "vise");
    list(L, "vise");
    lua_close(L);
    return 0;
}
