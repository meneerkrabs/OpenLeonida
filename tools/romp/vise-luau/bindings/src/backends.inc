static int native_resolve(lua_State *L)
{
    const vise_host_api_v1 *h = binding(L)->host;
    vise_str_view_t name;
    name.data = luaL_checklstring(L, 1, &name.len);
    uint64_t hash = 0;
    if (capable(L, "natives") && h->resolve_native_name &&
        h->resolve_native_name(h->ctx, name, &hash) == VISE_OK)
        push_hex(L, hash);
    else
        lua_pushnil(L);
    return 1;
}

static uint64_t memory_address(lua_State *L)
{
    if (lua_type(L, 1) == LUA_TSTRING)
        return integer_text(L, 1, 0, 0);
    luaL_checktype(L, 1, LUA_TNUMBER);
    double x = lua_tonumber(L, 1);
    if (!(x >= 0 && x < 0x1p64 && (double)(uint64_t)x == x))
        luaL_argerror(L, 1, "address out of range");
    return (uint64_t)x;
}

static int memory_read(lua_State *L)
{
    const vise_lua_memory_ops_t *p = &binding(L)->memory;
    uint64_t address = memory_address(L);
    char bytes[4096];
    luaL_checktype(L, 2, LUA_TNUMBER);
    double size = lua_tonumber(L, 2);
    if (!(size >= 1 && size <= sizeof bytes && (size_t)size == size))
        luaL_argerror(L, 2, "size must be a whole number from 1 to 4096");
    if (!capable(L, "memory") || !p->read)
        return unavailable(L);
    size_t n = (size_t)size;
    if (p->read(p->ud, address, bytes, n))
        memcpy(lua_newbuffer(L, n), bytes, n);
    else
        lua_pushnil(L);
    return 1;
}

static int memory_read_string(lua_State *L)
{
    const vise_lua_memory_ops_t *p = &binding(L)->memory;
    uint64_t address = memory_address(L);
    if (!capable(L, "memory") || !p->read_cstring)
        return unavailable(L);
    char bytes[4096];
    size_t n = 0;
    if (p->read_cstring(p->ud, address, bytes, sizeof bytes, &n) && n <= sizeof bytes)
        lua_pushlstring(L, bytes, n);
    else
        lua_pushnil(L);
    return 1;
}

/* Alleen de capability is beschikbaar. Er is geen gekoppelde bridge. */
static int gameui_stub(lua_State *L) { (void)capable(L, "gameui"); return unavailable(L); }
static int anim_stub(lua_State *L) { (void)capable(L, "anim"); return unavailable(L); }
static int menu_stub(lua_State *L) { (void)capable(L, "menu"); return unavailable(L); }
static int natives_stub(lua_State *L) { (void)capable(L, "natives"); return unavailable(L); }
static int subtitle_stub(lua_State *L) { (void)capable(L, "subtitle"); return unavailable(L); }
static int wait_stub(lua_State *L) { (void)capable(L, "script_tick"); return unavailable(L); }

static int no_entry(lua_State *L, const char *cap)
{
    (void)capable(L, cap);
    lua_pushboolean(L, 0);
    return 1;
}

static int no_count(lua_State *L, const char *cap)
{
    (void)capable(L, cap);
    lua_pushnumber(L, 0);
    return 1;
}

static int empty_list(lua_State *L, const char *cap)
{
    (void)capable(L, cap);
    lua_newtable(L);
    return 1;
}

static int no_value(lua_State *L, const char *cap)
{
    (void)capable(L, cap);
    lua_pushnil(L);
    return 1;
}

static int bridge_failure(lua_State *L, const char *cap, const char *message)
{
    no_entry(L, cap);
    lua_pushstring(L, message);
    return 2;
}

static int gameui_generation(lua_State *L) { return no_count(L, "gameui"); }
static int menu_poll_cmd(lua_State *L) { return no_value(L, "menu"); }
static int item_absent(lua_State *L) { return no_entry(L, "item"); }
static int item_list(lua_State *L) { return empty_list(L, "item"); }
static int shop_absent(lua_State *L) { return no_entry(L, "shop"); }
static int shop_count(lua_State *L) { return no_count(L, "shop"); }
static int shop_collections(lua_State *L) { return empty_list(L, "shop"); }
static int spawn_absent(lua_State *L) { return no_entry(L, "spawn"); }
static int spawn_clear(lua_State *L) { return no_count(L, "spawn"); }
static int spawn_stats(lua_State *L) { return no_value(L, "spawn"); }
static int weapon_absent(lua_State *L) { return no_entry(L, "weapon"); }
static int vehicle_addons_list(lua_State *L) { return empty_list(L, "vehicle_addons"); }

static int item_register(lua_State *L)
{
    return bridge_failure(L, "item", "item catalog unavailable");
}

static int shop_change(lua_State *L)
{
    return bridge_failure(L, "shop", "shop catalog unavailable");
}

static int spawn_change(lua_State *L)
{
    return bridge_failure(L, "spawn", "spawn interception bridge unavailable");
}

static int spawn_on_spawn(lua_State *L)
{
    if (!lua_isnoneornil(L, 2) && lua_type(L, 2) != LUA_TNUMBER) {
        const char *kind = luaL_checkstring(L, 2);
        if (strcmp(kind, "ped") && strcmp(kind, "vehicle") && strcmp(kind, "any") && strcmp(kind, "all"))
            luaL_errorL(L, "vise.spawn.on_spawn: kind must be 'ped', 'vehicle', or 'any'");
    }
    return spawn_change(L);
}

static int spawn_remove(lua_State *L)
{
    (void)luaL_checknumber(L, 1);
    return spawn_absent(L);
}

static void check_lookup_key(lua_State *L)
{
    if (lua_type(L, 1) != LUA_TSTRING && lua_type(L, 1) != LUA_TNUMBER)
        luaL_argerror(L, 1, "string or number expected");
}

static int vehicle_addons_has(lua_State *L)
{
    check_lookup_key(L);
    return no_entry(L, "vehicle_addons");
}

static int weapon_lookup(lua_State *L)
{
    check_lookup_key(L);
    return no_value(L, "weapon");
}

static int catalog(lua_State *L, const char *field)
{
    lua_createtable(L, 0, 4);
    weapon_absent(L);
    lua_setfield(L, -2, "available");
    number_field(L, "count", 0);
    number_field(L, "capacity", 0);
    lua_newtable(L);
    lua_setfield(L, -2, field);
    return 1;
}

static int weapon_catalog(lua_State *L) { return catalog(L, "weapons"); }
static int ammo_catalog(lua_State *L) { return catalog(L, "ammo"); }
