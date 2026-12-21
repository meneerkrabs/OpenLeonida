static const char *checked_name(lua_State *L)
{
    size_t n;
    const char *name = luaL_checklstring(L, 1, &n);
    if (!n || n > 128 || memchr(name, 0, n))
        luaL_argerror(L, 1, "expected 1..128 bytes without NUL");
    return name;
}

/* Alleen data, zonder metatables of gedeelde referenties. */
static void copy_data(lua_State *L, int idx, unsigned depth, unsigned *nodes)
{
    if (depth > 8 || ++*nodes > 1024)
        luaL_errorL(L, "data depth or node limit exceeded");
    idx = lua_absindex(L, idx);
    switch (lua_type(L, idx)) {
    case LUA_TNIL:
    case LUA_TBOOLEAN:
        break;
    case LUA_TNUMBER: {
        double x = lua_tonumber(L, idx);
        if (!(x >= -DBL_MAX && x <= DBL_MAX))
            luaL_errorL(L, "numbers must be finite");
        break;
    }
    case LUA_TSTRING: {
        size_t n;
        const char *str = lua_tolstring(L, idx, &n);
        if (n > 16384 || memchr(str, 0, n))
            luaL_errorL(L, "invalid data string");
        break;
    }
    case LUA_TTABLE: {
        luaL_checkstack(L, 6, "data");
        lua_newtable(L);
        int target = lua_gettop(L);
        unsigned count = 0, largest = 0;
        int strings = 0;
        lua_pushnil(L);
        while (lua_next(L, idx)) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                size_t n;
                const char *key_name = lua_tolstring(L, -2, &n);
                if (n > 128 || memchr(key_name, 0, n))
                    luaL_errorL(L, "invalid data key");
                strings = 1;
            } else if (lua_type(L, -2) == LUA_TNUMBER) {
                double k = lua_tonumber(L, -2);
                if (!(k >= 1 && k <= 1024 && (unsigned)k == k))
                    luaL_errorL(L, "invalid array index");
                if (k > largest)
                    largest = (unsigned)k;
                ++count;
            } else
                luaL_errorL(L, "invalid data key type");
            lua_pushvalue(L, -2);
            copy_data(L, -2, depth + 1, nodes);
            lua_rawset(L, target);
            lua_pop(L, 1);
        }
        if (largest != count || (strings && count))
            luaL_errorL(L, "expected contiguous array or string keys");
        return;
    }
    default:
        luaL_errorL(L, "unsupported data type");
    }
    lua_pushvalue(L, idx);
}

static int storage_get(lua_State *L)
{
    const char *name = checked_name(L);
    lua_getref(L, binding(L)->storage);
    lua_rawgetfield(L, -1, name);
    unsigned nodes = 0;
    copy_data(L, -1, 0, &nodes);
    return 1;
}

static int store(lua_State *L, int remove_only)
{
    vise_lua_bindings_t *s = binding(L);
    const char *name = checked_name(L);
    int deleting = remove_only || lua_isnoneornil(L, 2);
    lua_getref(L, s->storage);
    lua_rawgetfield(L, -1, name);
    int exists = !lua_isnil(L, -1);
    lua_pop(L, 1);
    if (!exists && (deleting || s->keys == 256)) {
        lua_pushboolean(L, deleting && !remove_only);
        return 1;
    }
    if (deleting)
        lua_pushnil(L);
    else {
        unsigned nodes = 0;
        copy_data(L, 2, 0, &nodes);
    }
    lua_rawsetfield(L, -2, name);
    if (deleting)
        --s->keys;
    else if (!exists)
        ++s->keys;
    lua_pushboolean(L, 1);
    return 1;
}

static int storage_set(lua_State *L) { return store(L, 0); }
static int storage_remove(lua_State *L) { return store(L, 1); }

static int storage_clear(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    lua_newtable(L);
    int ref = lua_ref(L, -1);
    lua_unref(L, s->storage);
    s->storage = ref;
    s->keys = 0;
    lua_pushboolean(L, 1);
    return 1;
}

static int storage_keys(lua_State *L)
{
    const char *names[256];
    unsigned n = 0;
    lua_getref(L, binding(L)->storage);
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        const char *name = lua_tostring(L, -2);
        unsigned i = n++;
        while (i && strcmp(names[i-1], name) > 0) {
            names[i] = names[i-1];
            --i;
        }
        names[i] = name;
        lua_pop(L, 1);
    }
    lua_createtable(L, (int)n, 0);
    for (unsigned i = 0; i < n; ++i) {
        lua_pushstring(L, names[i]);
        lua_rawseti(L, -2, (int)i + 1);
    }
    return 1;
}

static int events_on(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    const char *name = checked_name(L);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (s->listener_count == COUNT(s->listeners))
        luaL_errorL(L, "event subscription limit exceeded");
    int ref = lua_ref(L, 2);
    vise_lua_listener_t *e = &s->listeners[s->listener_count++];
    e->id = ++s->next_listener;
    e->ref = ref;
    strcpy(e->name, name);
    lua_pushnumber(L, (double)e->id);
    return 1;
}

static int events_off(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    double id = luaL_checknumber(L, 1);
    for (unsigned i = 0; i < s->listener_count; ++i) {
        vise_lua_listener_t *e = &s->listeners[i];
        if ((double)e->id == id) {
            lua_unref(L, e->ref);
            --s->listener_count;
            memmove(e, e + 1, (s->listener_count - i) * sizeof *e);
            lua_pushboolean(L, 1);
            return 1;
        }
    }
    lua_pushboolean(L, 0);
    return 1;
}

static int events_emit(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    const char *name = checked_name(L);
    lua_settop(L, 2);
    uint64_t last = 0, limit = s->next_listener;
    unsigned delivered = 0;
    /* Opnieuw zoeken na elke callback: die mag ook zichzelf afmelden. */
    for (;;) {
        unsigned i = 0;
        while (i < s->listener_count && (s->listeners[i].id <= last ||
               strcmp(name, s->listeners[i].name)))
            ++i;
        if (i == s->listener_count || s->listeners[i].id > limit)
            break;
        last = s->listeners[i].id;
        lua_getref(L, s->listeners[i].ref);
        unsigned nodes = 0;
        copy_data(L, 2, 0, &nodes);
        lua_call(L, 1, 0);
        ++delivered;
    }
    lua_pushnumber(L, delivered);
    return 1;
}
