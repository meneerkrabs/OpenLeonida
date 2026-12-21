// Exercise the freestanding VM configuration without the PS5 SDK.
#include "lua.h"
#include "lmem.h"
#include "lualib.h"
#include "Luau/Common.h"

LUAU_FASTINT(LuauInlineHitsThreshold)

static void* probe(void* context, void*, size_t, size_t)
{
    *static_cast<int*>(context) = luaM_sizeclass_config_ready();
    return nullptr; // stop before any allocations in the deliberately cold VM
}

int main()
{
    if (luaM_sizeclass_config_ready() || FInt::LuauInlineHitsThreshold != 32)
        return 1;

    int ready = 0;
    if (lua_newstate(probe, &ready) || !ready)
        return 2;

    // Repeated explicit initialization, as used by the script manager, is safe.
    luaM_init_sizeclass_config();
    lua_State* L = luaL_newstate();
    if (!L)
        return 3;
    luaL_openlibs(L);
    luaL_sandbox(L);
    luaL_sandboxthread(L);
    lua_close(L);
    return 0;
}
