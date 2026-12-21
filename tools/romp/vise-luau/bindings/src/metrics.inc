static void number_field(lua_State *L, const char *key, double value)
{
    lua_pushnumber(L, value);
    lua_setfield(L, -2, key);
}

static int version(lua_State *L)
{
    lua_createtable(L, 0, 4);
    lua_pushstring(L, "0.2.0");
    lua_setfield(L, -2, "version");
    number_field(L, "abi_major", VISE_ABI_MAJOR);
    number_field(L, "abi_minor", VISE_ABI_MINOR);
    lua_pushstring(L, "luau");
    lua_setfield(L, -2, "engine");
    return 1;
}

static int platform(lua_State *L)
{
#if defined(_WIN32)
    lua_pushstring(L, "windows");
#elif defined(__linux__)
    lua_pushstring(L, "linux");
#else
    lua_pushstring(L, "unknown");
#endif
    return 1;
}

static int stats(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    uint64_t now = s->started && s->now_us ? s->now_us(s->clock_ctx) : 0;
    lua_createtable(L, 0, 8);
    number_field(L, "uptime_ms", now > s->first_tick_us ? (double)(now - s->first_tick_us) / 1000 : 0);
    number_field(L, "ticks", (double)s->total_ticks);
    number_field(L, "scripts_loaded", 1);
    number_field(L, "active_listeners", s->listener_count);
    number_field(L, "active_timers", s->timer_count);
    number_field(L, "storage_keys", s->keys);
    number_field(L, "last_tick_us", s->last_tick_us);
    number_field(L, "max_tick_us", s->max_tick_us);
    return 1;
}

static int perf_stats(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    lua_createtable(L, 0, 5);
    number_field(L, "ticks", (double)s->perf.ticks);
    number_field(L, "total_last_ms", s->perf.last_ms);
    number_field(L, "total_avg_ms", s->perf.avg_ms);
    number_field(L, "total_max_ms", s->perf.max_ms);
    lua_newtable(L);
    lua_setfield(L, -2, "scripts");
    return 1;
}

static int perf_reset(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    memset(&s->perf, 0, sizeof s->perf);
    return 0;
}

static int perf_now_ms(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    lua_pushnumber(L, s->now_us ? (double)s->now_us(s->clock_ctx) / 1000 : 0);
    return 1;
}

static double checked_time(lua_State *L, int idx)
{
    double x = luaL_checknumber(L, idx);
    if (!(x >= -1e15 && x <= 1e15))
        luaL_argerror(L, idx, "time out of range");
    return x;
}

static int time_diff(lua_State *L)
{
    double a = checked_time(L, 1);
    lua_pushnumber(L, a - (lua_isnoneornil(L, 2) ? 0 : checked_time(L, 2)));
    return 1;
}

static int call_os(lua_State *L, const char *field, const char *failure)
{
    int args = lua_gettop(L);
    luaL_checkstack(L, args + 2, "time arguments");
    lua_getglobal(L, "os");
    if (!lua_istable(L, -1))
        return unavailable(L);
    lua_rawgetfield(L, -1, field);
    if (!lua_isfunction(L, -1))
        return unavailable(L);
    for (int i = 1; i <= args; ++i)
        lua_pushvalue(L, i);
    lua_call(L, args, LUA_MULTRET);
    int results = lua_gettop(L) - args - 1;
    if (results && lua_isnil(L, -1))
        luaL_errorL(L, "%s", failure);
    return results;
}

static int time_now(lua_State *L)
{
    if (lua_istable(L, 1)) {
        static const char *const fields[] = {"year", "month", "day", "hour", "min", "sec"};
        for (size_t i = 0; i < COUNT(fields); ++i) {
            lua_rawgetfield(L, 1, fields[i]);
            int numeric;
            double x = lua_tonumberx(L, -1, &numeric);
            if (numeric && !(x >= -1e6 && x <= 1e6))
                luaL_errorL(L, "field '%s' is out of range in date table", fields[i]);
            lua_pop(L, 1);
        }
    }
    return call_os(L, "time", "vise.time.now: dates before 1970 cannot be turned into a time");
}

static int time_date(lua_State *L)
{
    if (!lua_isnoneornil(L, 2))
        (void)checked_time(L, 2);
    return call_os(L, "date", "vise.time.date: this time cannot be shown as a date on this system");
}
