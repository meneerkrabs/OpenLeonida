static int unavailable(lua_State *L)
{
    lua_pushnil(L);
    lua_pushstring(L, "unavailable");
    return 2;
}

static int time_clock(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    if (!s->now_us)
        return unavailable(L);
    lua_pushnumber(L, (double)s->now_us(s->clock_ctx) / 1000000.0);
    return 1;
}

/* Bit 2: gevolgd, bit 1: vorige tick, bit 0: huidige tick. */
static unsigned char sample(unsigned char old, int down)
{
    return (unsigned char)(4 | ((old & 1) << 1) | !!down);
}

static int key(lua_State *L, int numeric, int edge)
{
    vise_lua_bindings_t *s = binding(L);
    vise_lua_input_ops_t *p = &s->input;
    int vk = -1;
    if (numeric || lua_type(L, 1) == LUA_TNUMBER) {
        double n = luaL_checknumber(L, 1);
        if (n >= 0 && n <= 255 && (numeric || (int)n == n))
            vk = (int)n;
    } else {
        size_t n;
        luaL_checktype(L, 1, LUA_TSTRING);
        const char *name = lua_tolstring(L, 1, &n);
        if (p->resolve_key && capable(L, "keyboard"))
            vk = p->resolve_key(p->ud, name, n);
    }
    int result = 0;
    if (vk >= 0 && vk <= 255 && p->key_down && capable(L, "keyboard")) {
        if (!edge)
            result = p->key_down(p->ud, (unsigned)vk);
        else if (s->started) {
            if (!s->key_state[vk])
                s->key_state[vk] = sample(0, p->key_down(p->ud, (unsigned)vk));
            result = s->key_state[vk] == 5;
        }
    }
    lua_pushboolean(L, result);
    return 1;
}

static int is_key_down(lua_State *L) { return key(L, 1, 0); }
static int is_down(lua_State *L) { return key(L, 0, 0); }
static int just_pressed(lua_State *L) { return key(L, 0, 1); }

static int pad_just_pressed(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    size_t n;
    luaL_checktype(L, 1, LUA_TSTRING);
    const char *name = lua_tolstring(L, 1, &n);
    int result = 0;
    if (s->started && s->pad.is_down && n && n <= sizeof s->buttons[0].name && capable(L, "gamepad")) {
        unsigned i = 0;
        while (i < s->button_count &&
               (s->buttons[i].len != n || memcmp(name, s->buttons[i].name, n)))
            ++i;
        if (i == s->button_count && i < COUNT(s->buttons)) {
            s->buttons[i].len = n;
            memcpy(s->buttons[i].name, name, n);
            s->buttons[i].state = sample(0, s->pad.is_down(s->pad.ud, name, n));
            ++s->button_count;
        }
        result = i < s->button_count && s->buttons[i].state == 5;
    }
    lua_pushboolean(L, result);
    return 1;
}

static int pad_connected(lua_State *L)
{
    vise_lua_input_ops_t *p = &binding(L)->input;
    lua_pushboolean(L, p->pad_connected && capable(L, "gamepad") && p->pad_connected(p->ud));
    return 1;
}

static int pad_info(lua_State *L, const char *field)
{
    vise_lua_input_ops_t *p = &binding(L)->input;
    const char *value = p->pad_info && capable(L, "gamepad") ? p->pad_info(p->ud, field) : NULL;
    if (!value || !*value)
        return unavailable(L);
    lua_pushstring(L, value);
    return 1;
}

static int pad_type(lua_State *L) { return pad_info(L, "type"); }
static int pad_name(lua_State *L) { return pad_info(L, "name"); }
static int pad_backend(lua_State *L) { return pad_info(L, "backend"); }

static int register_tick(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    luaL_checktype(L, 1, LUA_TFUNCTION);
    if (!capable(L, "script_tick"))
        return unavailable(L);
    if (s->started || s->unloading)
        luaL_errorL(L, "register tick handlers during initialization");
    if (s->tick_count == COUNT(s->ticks))
        luaL_errorL(L, "Luau tick handler limit exceeded");
    int ref = lua_ref(L, 1);
    s->ticks[s->tick_count++] = ref;
    return 0;
}

static int on_unload(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    luaL_checktype(L, 1, LUA_TFUNCTION);
    if (s->unloading || s->unload_count == COUNT(s->unload))
        luaL_errorL(L, "cannot register unload handler");
    int ref = lua_ref(L, 1);
    s->unload[s->unload_count++] = ref;
    return 0;
}

/* Een callbackfout mag de overige timers of opruimfuncties niet overslaan.
   De manager controleert daarnaast zijn budgetvlaggen na de volledige stap. */
static void report_callback_error(lua_State *L, const vise_host_api_v1 *h)
{
    if (h->log) {
        vise_str_view_t msg = {"Luau callback failed", sizeof("Luau callback failed") - 1};
        if (lua_type(L, -1) == LUA_TSTRING)
            msg.data = lua_tolstring(L, -1, &msg.len);
        h->log(h->ctx, VISE_LOG_ERROR, msg);
    }
    lua_pop(L, 1);
}

void vise_lua_bindings_unload(lua_State *L, vise_lua_bindings_t *s, const char *reason)
{
    s->unloading = 1;
    while (s->unload_count) {
        int ref = s->unload[--s->unload_count];
        lua_getref(L, ref);
        lua_unref(L, ref);
        lua_pushstring(L, reason);
        if (lua_pcall(L, 1, 0, 0) != LUA_OK)
            report_callback_error(L, s->host);
    }
    while (s->export_count)
        lua_unref(L, s->exports[--s->export_count].ref);
}

static int schedule(lua_State *L, int repeat)
{
    vise_lua_bindings_t *s = binding(L);
    double ms = luaL_checknumber(L, 1);
    if (!(ms >= 0 && ms <= 86400000))
        luaL_argerror(L, 1, "expected 0..86400000 milliseconds");
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (!capable(L, "script_tick") || s->unloading)
        return unavailable(L);
    if (s->timer_count == COUNT(s->timers))
        luaL_errorL(L, "Luau timer limit exceeded");
    if (repeat && ms < 1)
        ms = 1;
    int ref = lua_ref(L, 2);
    s->timers[s->timer_count++] = (vise_lua_timer_t){++s->next_timer, ms, repeat ? ms : 0, ref};
    lua_pushnumber(L, (double)s->next_timer);
    return 1;
}

static int timer_after(lua_State *L) { return schedule(L, 0); }
static int timer_every(lua_State *L) { return schedule(L, 1); }

static int cancel(lua_State *L, vise_lua_bindings_t *s, double id)
{
    for (unsigned i = 0; i < s->timer_count; ++i) {
        vise_lua_timer_t *t = &s->timers[i];
        if ((double)t->id == id) {
            lua_unref(L, t->ref);
            --s->timer_count;
            memmove(t, t + 1, (s->timer_count - i) * sizeof *t);
            return 1;
        }
    }
    return 0;
}

static int timer_cancel(lua_State *L)
{
    lua_pushboolean(L, cancel(L, binding(L), luaL_checknumber(L, 1)));
    return 1;
}

static int timer_clear(lua_State *L)
{
    vise_lua_bindings_t *s = binding(L);
    lua_pushnumber(L, s->timer_count);
    while (s->timer_count)
        lua_unref(L, s->timers[--s->timer_count].ref);
    return 1;
}

void vise_lua_bindings_tick(lua_State *L, vise_lua_bindings_t *s, double dt)
{
    if (!(dt > 0 && dt <= DBL_MAX))
        dt = 0;
    if (!s->started && s->now_us)
        s->first_tick_us = s->now_us(s->clock_ctx);
    s->started = 1;
    ++s->total_ticks;
    s->last_tick_us = dt > DBL_MAX / 1e6 ? DBL_MAX : dt * 1e6;
    if (s->last_tick_us > s->max_tick_us)
        s->max_tick_us = s->last_tick_us;
    ++s->perf.ticks;
    s->perf.last_ms = s->last_tick_us / 1000;
    s->perf.avg_ms += (s->perf.last_ms - s->perf.avg_ms) / (double)s->perf.ticks;
    if (s->perf.last_ms > s->perf.max_ms)
        s->perf.max_ms = s->perf.last_ms;

    int keyboard = s->input.key_down && host_capable(s->host, "keyboard");
    for (unsigned i = 0; i < COUNT(s->key_state); ++i)
        if (s->key_state[i])
            s->key_state[i] = sample(s->key_state[i], keyboard && s->input.key_down(s->input.ud, i));
    int pad = s->button_count && host_capable(s->host, "gamepad");
    for (unsigned i = 0; i < s->button_count; ++i)
        s->buttons[i].state = sample(s->buttons[i].state,
            pad && s->pad.is_down(s->pad.ud, s->buttons[i].name, s->buttons[i].len));

    /* IDs blijven geldig bij cancel/clear. Nieuwe timers wachten tot de volgende tick. */
    uint64_t due[COUNT(s->timers)];
    unsigned count = 0;
    for (unsigned i = 0; i < s->timer_count; ++i) {
        s->timers[i].remaining -= dt * 1000;
        if (s->timers[i].remaining <= 0)
            due[count++] = s->timers[i].id;
    }
    for (unsigned j = 0; j < count; ++j) {
        for (unsigned i = 0; i < s->timer_count; ++i) {
            vise_lua_timer_t *t = &s->timers[i];
            if (t->id != due[j])
                continue;
            lua_getref(L, t->ref);
            if (!t->interval)
                cancel(L, s, (double)due[j]);
            else if ((t->remaining += t->interval) <= 0)
                t->remaining = t->interval;
            if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
                cancel(L, s, (double)due[j]);
                report_callback_error(L, s->host);
            }
            break;
        }
    }
    for (unsigned i = 0; i < s->tick_count; ++i) {
        lua_getref(L, s->ticks[i]);
        lua_pushnumber(L, dt);
        lua_call(L, 1, 0);
    }
}
