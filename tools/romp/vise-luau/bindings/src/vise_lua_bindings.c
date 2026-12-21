#include "vise_lua_bindings.h"
#include <lualib.h>
#include <float.h>
#include <string.h>

static vise_lua_bindings_t *binding(lua_State *L)
{
    return lua_touserdata(L, lua_upvalueindex(1));
}

static int host_capable(const vise_host_api_v1 *h, const char *name)
{
    int32_t present = 0;
    vise_str_view_t key = {name, strlen(name)};
    return h->query_capability && h->query_capability(h->ctx, key, &present) == VISE_OK && present;
}

static int capable(lua_State *L, const char *name)
{
    return host_capable(binding(L)->host, name);
}

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#include "hashes.inc"
#include "runtime.inc"
#include "data.inc"
#include "metrics.inc"

static int ui_stub(lua_State *L) { (void)capable(L, "ui"); return unavailable(L); }
static int audio_stub(lua_State *L) { (void)capable(L, "audio"); return unavailable(L); }

static int ui_available(lua_State *L)
{
    (void)capable(L, "ui");
    lua_pushboolean(L, 0);
    return 1;
}

static int viewport_size(lua_State *L)
{
    (void)capable(L, "ui");
    lua_pushnumber(L, 0);
    lua_pushnumber(L, 0);
    return 2;
}

static int phone_is_open(lua_State *L)
{
    (void)capable(L, "gameui");
    lua_pushboolean(L, 0);
    return 1;
}

static int log_message(lua_State *L)
{
    const vise_host_api_v1 *h = binding(L)->host;
    vise_str_view_t msg;
    msg.data = luaL_checklstring(L, 1, &msg.len);
    if (h->log)
        h->log(h->ctx, VISE_LOG_INFO, msg);
    return 0;
}

static int native_available(lua_State *L)
{
    lua_pushboolean(L, binding(L)->host->invoke_native && capable(L, "natives"));
    return 1;
}

static int handle_valid(lua_State *L)
{
    size_t n = 0;
    const char *s = lua_type(L, 1) == LUA_TSTRING ? lua_tolstring(L, 1, &n) : NULL;
    lua_pushboolean(L, n == 16 && memcmp(s, (char[16]){0}, 16) != 0);
    return 1;
}

static int pad_read(lua_State *L, int axis)
{
    const vise_lua_pad_ops_t *p = &binding(L)->pad;
    size_t n;
    luaL_checktype(L, 1, LUA_TSTRING);
    const char *s = lua_tolstring(L, 1, &n);
    if (axis)
        lua_pushnumber(L, p->axis && capable(L, "gamepad") ? p->axis(p->ud, s, n) : 0);
    else
        lua_pushboolean(L, p->is_down && capable(L, "gamepad") && p->is_down(p->ud, s, n));
    return 1;
}

static int pad_axis(lua_State *L) { return pad_read(L, 1); }
static int pad_is_down(lua_State *L) { return pad_read(L, 0); }

static int hot_keep(lua_State *L)
{
    const vise_lua_hot_ops_t *p = &binding(L)->hot;
    int idx = lua_isnoneornil(L, 1) ? 0 : 1;
    if (idx)
        luaL_checktype(L, idx, LUA_TFUNCTION);
    if (p->keep)
        p->keep(p->ud, L, idx);
    return 0;
}

static int hot_take(lua_State *L)
{
    const vise_lua_hot_ops_t *p = &binding(L)->hot;
    if (p->take)
        return p->take(p->ud, L);
    lua_pushnil(L);
    return 1;
}

static int stub(lua_State *L, const char *name, int status)
{
    int available = capable(L, name);
    if (status)
        lua_pushstring(L, available ? "available" : "unavailable");
    else
        lua_pushboolean(L, available);
    return 1;
}

static int camera_available(lua_State *L) { return stub(L, "camera", 0); }
static int camera_status(lua_State *L) { return stub(L, "camera", 1); }
static int gameui_available(lua_State *L) { return stub(L, "gameui", 0); }
static int gameui_status(lua_State *L) { return stub(L, "gameui", 1); }

typedef enum { I32, U32, BOOL_ARG, F32, I64, U64, HANDLE_ARG, V3, BUF, SBUF, STR } kind;

static kind parse_token(lua_State *L, const char *s, size_t n)
{
    static const struct { const char *name; kind type; } tokens[] = {
        {"i32", I32}, {"u32", U32}, {"bool", BOOL_ARG}, {"b", BOOL_ARG},
        {"f32", F32}, {"i64", I64}, {"u64", U64}, {"handle", HANDLE_ARG},
        {"h", HANDLE_ARG}, {"v3", V3}, {"vec3", V3}, {"buf", BUF},
        {"buffer", BUF}, {"sbuf", SBUF}, {"str", STR}, {"string", STR}
    };
    for (size_t i = 0; i < sizeof(tokens)/sizeof(tokens[0]); ++i)
        if (strlen(tokens[i].name) == n && !memcmp(s, tokens[i].name, n))
            return tokens[i].type;
    luaL_argerror(L, 2, "unknown or empty native signature token");
}

static unsigned width(kind k) { return k == HANDLE_ARG || k == V3 ? 2 : 1; }

typedef struct {
    kind types[VISE_NATIVE_MAX_ARGS];
    unsigned count, slots;
    int values;
} type_list;

static type_list parse_list(lua_State *L, const char *s, const char *end, int results)
{
    type_list list = {0};
    unsigned limit = results ? VISE_NATIVE_MAX_RETURNS : VISE_NATIVE_MAX_ARGS;
    for (;;) {
        while (s < end && (*s == ' ' || *s == '\t'))
            ++s;
        if (s == end && !list.count)
            return list;
        const char *start = s;
        while (s < end && *s != ',')
            ++s;
        const char *stop = s;
        while (stop > start && (stop[-1] == ' ' || stop[-1] == '\t'))
            --stop;
        kind k = parse_token(L, start, (size_t)(stop - start));
        if (results && (k == BUF || k == SBUF || k == STR))
            luaL_argerror(L, 2, "buffer and string returns unsupported");
        list.slots += width(k);
        if (list.slots > limit)
            luaL_argerror(L, 2, "native signature exceeds slot capacity");
        list.types[list.count++] = k;
        list.values += k == V3 ? 3 : 1;
        if (s == end)
            return list;
        ++s;
    }
}

static uint64_t integer_text(lua_State *L, int idx, int signed_arg, int target)
{
    size_t n;
    luaL_checktype(L, idx, LUA_TSTRING);
    const char *s = lua_tolstring(L, idx, &n);
    int negative = signed_arg && n && *s == '-';
    if (negative) {
        ++s;
        --n;
    }
    int hex = n >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    if (target && !hex)
        luaL_argerror(L, idx, "named targets unsupported, expected 0x hash");
    if (hex) {
        s += 2;
        n -= 2;
    }
    if (!n || (hex && n > 16))
        luaL_argerror(L, idx, "invalid integer length");
    unsigned base = hex ? 16 : 10;
    uint64_t value = 0;
    for (size_t i = 0; i < n; ++i) {
        char c = s[i];
        unsigned d = hex_digit(c);
        if (d >= base || value > (UINT64_MAX - d) / base)
            luaL_argerror(L, idx, "invalid integer or hash");
        value = value * base + d;
    }
    if (target && !value)
        luaL_argerror(L, idx, "zero native hash");
    if (signed_arg && (negative || !hex) && value > (uint64_t)INT64_MAX + negative)
        luaL_argerror(L, idx, "i64 out of range");
    return negative ? 0 - value : value;
}

#include "backends.inc"

static uint32_t float_bits(lua_State *L, int idx)
{
    double x = luaL_checknumber(L, idx);
    if (!(x >= -FLT_MAX && x <= FLT_MAX))
        luaL_argerror(L, idx, "f32 out of range");
    float f = (float)x;
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    return bits;
}

static float as_float(uint32_t bits)
{
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

static uint64_t scalar(lua_State *L, int idx, kind k)
{
    if (k == BOOL_ARG)
        return luaL_checkboolean(L, idx) != 0;
    if (k == F32)
        return float_bits(L, idx);
    if ((k == I64 || k == U64) && lua_type(L, idx) == LUA_TSTRING)
        return integer_text(L, idx, k == I64, 0);
    double x = luaL_checknumber(L, idx);
    switch (k) {
    case I32: if (x >= INT32_MIN && x <= INT32_MAX) return (uint32_t)(int32_t)x; break;
    case U32: if (x >= 0 && x <= UINT32_MAX) return (uint32_t)x; break;
    case I64: if (x >= -0x1p63 && x < 0x1p63) return (uint64_t)(int64_t)x; break;
    case U64: if (x >= 0 && x < 0x1p64) return (uint64_t)x; break;
    default: break;
    }
    luaL_argerror(L, idx, "integer out of range");
}

typedef struct {
    void *original;
    void *aligned;
    size_t size;
} buffer_copy;

static void *pack_buffer(lua_State *L, int idx, kind k, buffer_copy *copies, unsigned *count)
{
    size_t n;
    void *bytes = luaL_checkbuffer(L, idx, &n);
    if (!n || n > SIZE_MAX - 15)
        luaL_argerror(L, idx, "invalid buffer length");
    uintptr_t offset = k == SBUF ? 8 : 0;
    for (unsigned i = 0; i < *count; ++i) {
        if (copies[i].original == bytes) {
            if ((uintptr_t)copies[i].aligned % 16 != offset)
                luaL_argerror(L, idx, "one buffer passed as buf and sbuf");
            return copies[i].aligned;
        }
    }
    void *aligned = bytes;
    if ((uintptr_t)bytes % 16 != offset) {
        unsigned char *room = lua_newbuffer(L, n + 15);
        aligned = room + ((offset - (uintptr_t)room) & 15);
        memcpy(aligned, bytes, n);
    }
    copies[(*count)++] = (buffer_copy){bytes, aligned, n};
    return aligned;
}

static void pack(lua_State *L, const type_list *args, vise_native_ctx_v1 *ctx,
                 buffer_copy *copies, unsigned *count)
{
    int idx = 3;
    luaL_checkstack(L, (int)args->count, "native temporaries");
    for (unsigned i = 0; i < args->count; ++i) {
        kind k = args->types[i];
        uint64_t *slot = ctx->args + ctx->arg_count;
        size_t n;
        switch (k) {
        case HANDLE_ARG: {
            luaL_checktype(L, idx, LUA_TSTRING);
            const char *s = lua_tolstring(L, idx, &n);
            if (n != 16)
                luaL_argerror(L, idx, "expected 16-byte handle");
            memcpy(slot, s, 16); /* Both targets are little endian. */
            break;
        }
        case V3:
            slot[0] = float_bits(L, idx);
            slot[0] |= (uint64_t)float_bits(L, idx + 1) << 32;
            slot[1] = float_bits(L, idx + 2);
            idx += 2;
            break;
        case STR: {
            luaL_checktype(L, idx, LUA_TSTRING);
            const char *s = lua_tolstring(L, idx, &n);
            if (n == SIZE_MAX || memchr(s, 0, n))
                luaL_argerror(L, idx, "invalid native string (embedded NUL)");
            char *copy = lua_newbuffer(L, n + 1);
            memcpy(copy, s, n);
            copy[n] = 0;
            *slot = (uintptr_t)copy;
            break;
        }
        case BUF:
        case SBUF:
            *slot = (uintptr_t)pack_buffer(L, idx, k, copies, count);
            break;
        default:
            *slot = scalar(L, idx, k);
        }
        ++idx;
        ctx->arg_count += width(k);
    }
}

static int push_results(lua_State *L, const type_list *rets, const uint64_t *slot)
{
    luaL_checkstack(L, rets->values, "native results");
    for (unsigned i = 0; i < rets->count; ++i) {
        kind k = rets->types[i];
        switch (k) {
        case I32: lua_pushnumber(L, (int32_t)*slot); break;
        case U32: lua_pushnumber(L, (uint32_t)*slot); break;
        case BOOL_ARG: lua_pushboolean(L, *slot != 0); break;
        case F32: lua_pushnumber(L, as_float((uint32_t)*slot)); break;
        case I64: lua_pushnumber(L, (double)(int64_t)*slot); break;
        case U64: push_hex(L, *slot); break;
        case HANDLE_ARG: lua_pushlstring(L, (const char *)slot, 16); break;
        case V3:
            lua_pushnumber(L, as_float((uint32_t)slot[0]));
            lua_pushnumber(L, as_float((uint32_t)(slot[0] >> 32)));
            lua_pushnumber(L, as_float((uint32_t)slot[1]));
            break;
        default: luaL_argerror(L, 2, "unsupported native return");
        }
        slot += width(k);
    }
    return rets->values;
}

static int native_call(lua_State *L)
{
    const vise_host_api_v1 *h = binding(L)->host;
    luaL_checktype(L, 1, LUA_TSTRING);
    size_t len;
    const char *name = lua_tolstring(L, 1, &len);
    uint64_t hash = 0;
    if (len >= 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X'))
        hash = integer_text(L, 1, 0, 1);
    else if (!len || memchr(name, 0, len) || !h->resolve_native_name || !capable(L, "natives") ||
             h->resolve_native_name(h->ctx, (vise_str_view_t){name, len}, &hash) != VISE_OK || !hash)
        luaL_argerror(L, 1, "named targets unavailable, expected 0x hash");
    size_t n;
    const char *sig = luaL_checklstring(L, 2, &n);
    size_t arrow = 0;
    while (arrow + 1 < n && !(sig[arrow] == '-' && sig[arrow+1] == '>'))
        ++arrow;
    if (arrow + 1 >= n)
        luaL_argerror(L, 2, "native signature must contain '->'");
    type_list args = parse_list(L, sig, sig + arrow, 0);
    type_list rets = parse_list(L, sig + arrow + 2, sig + n, 1);
    int top = lua_gettop(L);
    if (top - 2 != args.values)
        luaL_errorL(L, "native signature expects %d arguments, got %d", args.values, top - 2);
    vise_native_ctx_v1 ctx = {.size = sizeof(ctx)};
    buffer_copy copies[VISE_NATIVE_MAX_ARGS];
    unsigned count = 0;
    pack(L, &args, &ctx, copies, &count);
    vise_status_t status = h->invoke_native && capable(L, "natives") ? h->invoke_native(h->ctx, hash, &ctx) : VISE_ERR_UNAVAILABLE;
    for (unsigned i = 0; i < count; ++i)
        if (copies[i].aligned != copies[i].original)
            memcpy(copies[i].original, copies[i].aligned, copies[i].size);
    lua_settop(L, top);
    if (status != VISE_OK)
        luaL_errorL(L, "vise.native.call failed: %s", vise_status_name(status));
    if (ctx.return_count < rets.slots || ctx.return_count > VISE_NATIVE_MAX_RETURNS)
        luaL_errorL(L, "invalid native return count");
    return push_results(L, &rets, ctx.returns);
}

vise_status_t vise_lua_bindings_init(vise_lua_bindings_t *state, const vise_lua_bindings_config_t *cfg)
{
    if (!state || !cfg || !cfg->host)
        return VISE_ERR_INVALID_ARG;
    *state = (vise_lua_bindings_t){
        .host = cfg->host, .pad = cfg->pad ? *cfg->pad : (vise_lua_pad_ops_t){0},
        .hot = cfg->hot ? *cfg->hot : (vise_lua_hot_ops_t){0},
        .input = cfg->input ? *cfg->input : (vise_lua_input_ops_t){0},
        .memory = cfg->memory ? *cfg->memory : (vise_lua_memory_ops_t){0},
        .now_us = cfg->now_us, .clock_ctx = cfg->clock_ctx
    };
    return VISE_OK;
}

static void bind_fn(lua_State *L, vise_lua_bindings_t *state, const char *name, lua_CFunction fn)
{
    lua_pushlightuserdata(L, state);
    lua_pushcclosure(L, fn, name, 1);
    lua_setfield(L, -2, name);
}

static void finish_table(lua_State *L, const char *name)
{
    lua_setreadonly(L, -1, 1);
    lua_setfield(L, -2, name);
}

vise_status_t vise_lua_bindings_register(lua_State *L, vise_lua_bindings_t *state)
{
    if (!L || !state || !state->host)
        return VISE_ERR_INVALID_ARG;
    if (state->storage)
        return VISE_ERR_INVALID_ARG;
    if (!lua_checkstack(L, 5))
        return VISE_ERR_OUT_OF_MEMORY;
    lua_newtable(L);
    state->storage = lua_ref(L, -1);
    lua_pop(L, 1);
    lua_newtable(L);
    bind_fn(L, state, "on_tick", register_tick);
    bind_fn(L, state, "register_tick", register_tick);
    bind_fn(L, state, "on_unload", on_unload);
    bind_fn(L, state, "joaat", joaat);
    bind_fn(L, state, "joaat_lit", joaat_lit);
    bind_fn(L, state, "mm3_64", mm3_64);
    bind_fn(L, state, "log", log_message);
    bind_fn(L, state, "version", version);
    bind_fn(L, state, "platform", platform);
    bind_fn(L, state, "stats", stats);
    bind_fn(L, state, "wait", wait_stub);
    lua_newtable(L);
    bind_fn(L, state, "available", native_available);
    bind_fn(L, state, "handle_valid", handle_valid);
    bind_fn(L, state, "call", native_call);
    bind_fn(L, state, "resolve", native_resolve);
    bind_fn(L, state, "interface_call", natives_stub);
    finish_table(L, "native");
    lua_newtable(L);
    bind_fn(L, state, "pad_axis", pad_axis);
    bind_fn(L, state, "pad_is_down", pad_is_down);
    bind_fn(L, state, "is_key_down", is_key_down);
    bind_fn(L, state, "is_down", is_down);
    bind_fn(L, state, "just_pressed", just_pressed);
    bind_fn(L, state, "pad_connected", pad_connected);
    bind_fn(L, state, "pad_just_pressed", pad_just_pressed);
    bind_fn(L, state, "pad_type", pad_type);
    bind_fn(L, state, "pad_backend", pad_backend);
    bind_fn(L, state, "pad_name", pad_name);
    finish_table(L, "input");
    lua_newtable(L);
    bind_fn(L, state, "keep", hot_keep);
    bind_fn(L, state, "take", hot_take);
    finish_table(L, "hot");
    lua_newtable(L);
    bind_fn(L, state, "available", camera_available);
    bind_fn(L, state, "status", camera_status);
    finish_table(L, "camera");
    lua_newtable(L);
    static const char *const gameui_names[] = {
        "cancel", "game_atlas", "group", "group_close", "group_poll", "hud", "hud_poll",
        "mission_flag", "notice", "page", "page_close", "page_poll", "page_update",
        "phone_contact_add", "phone_contact_poll", "phone_contact_remove", "picture_bind",
        "picture_load", "picture_release", "picture_rgba", "prompt", "prompt_hide",
        "prompt_pressed", "save_get", "save_set", "text_clear", "text_key", "text_key_release",
        "text_override", "text_set", "texture_set", "texture_set_release",
    };
    for (size_t i = 0; i < COUNT(gameui_names); ++i)
        bind_fn(L, state, gameui_names[i], gameui_stub);
    bind_fn(L, state, "available", gameui_available);
    bind_fn(L, state, "status", gameui_status);
    bind_fn(L, state, "generation", gameui_generation);
    lua_newtable(L);
    static const char *const gameui_map_names[] = {
        "row_add", "row_remove", "sprite_add", "sprite_remove", "sprite_swap", "style_add",
        "style_remove",
    };
    for (size_t i = 0; i < COUNT(gameui_map_names); ++i)
        bind_fn(L, state, gameui_map_names[i], gameui_stub);
    finish_table(L, "map");
    lua_newtable(L);
    bind_fn(L, state, "row_add", gameui_stub);
    bind_fn(L, state, "row_remove", gameui_stub);
    finish_table(L, "pause");
    lua_newtable(L);
    static const char *const gameui_phone_names[] = {
        "app_add", "app_lock", "app_poll", "app_remove", "call_end", "call_show", "call_state",
        "call_update", "contact_add", "contact_choose", "contact_clear", "contact_poll",
        "contact_remove", "feed_post", "home_apps", "home_status", "label_rows", "label_show",
        "label_watch", "message_send", "messages", "open_app", "overlay_set", "picture_set",
        "reminder_add", "reminders", "screen_rect", "screen_state", "select_poll", "select_watch",
        "selected_app", "set_screen_rect", "unlocked_apps", "wallpaper_set",
    };
    for (size_t i = 0; i < COUNT(gameui_phone_names); ++i)
        bind_fn(L, state, gameui_phone_names[i], gameui_stub);
    bind_fn(L, state, "is_open", phone_is_open);
    finish_table(L, "phone");
    lua_newtable(L);
    bind_fn(L, state, "station_add", gameui_stub);
    bind_fn(L, state, "station_remove", gameui_stub);
    bind_fn(L, state, "tile_set", gameui_stub);
    finish_table(L, "radio");
    lua_newtable(L);
    static const char *const gameui_settings_names[] = {
        "row_add", "row_remove", "section_add", "section_remove",
    };
    for (size_t i = 0; i < COUNT(gameui_settings_names); ++i)
        bind_fn(L, state, gameui_settings_names[i], gameui_stub);
    finish_table(L, "settings");
    finish_table(L, "gameui");
    lua_newtable(L);
    static const char *const anim_names[] = {
        "dict_exists", "has_dict_loaded", "is_playing", "list_custom", "play", "release_dict",
        "request_dict", "stop",
    };
    for (size_t i = 0; i < COUNT(anim_names); ++i)
        bind_fn(L, state, anim_names[i], anim_stub);
    bind_fn(L, state, "hash", anim_hash);
    lua_newtable(L);
    static const char *const anim_graph_names[] = {
        "get_bool", "get_float", "get_hash", "get_int", "has", "info", "list", "request_transition",
        "send_signal", "set_bool", "set_float", "set_hash", "set_int", "trigger_event",
    };
    for (size_t i = 0; i < COUNT(anim_graph_names); ++i)
        bind_fn(L, state, anim_graph_names[i], anim_stub);
    finish_table(L, "graph");
    lua_newtable(L);
    static const char *const anim_pose_names[] = {
        "clear", "clear_all", "is_available", "set",
    };
    for (size_t i = 0; i < COUNT(anim_pose_names); ++i)
        bind_fn(L, state, anim_pose_names[i], anim_stub);
    finish_table(L, "pose");
    finish_table(L, "anim");
    lua_newtable(L);
    static const char *const story_names[] = {
        "flow_active_count", "flow_active_node", "flow_is_running", "flow_pass_node",
        "flow_refresh", "flow_status", "is_mission_active", "list_missions", "run_flow",
    };
    for (size_t i = 0; i < COUNT(story_names); ++i)
        bind_fn(L, state, story_names[i], natives_stub);
    finish_table(L, "story");
    lua_newtable(L);
    static const char *const wardrobe_names[] = {
        "add", "count", "get", "has",
    };
    for (size_t i = 0; i < COUNT(wardrobe_names); ++i)
        bind_fn(L, state, wardrobe_names[i], natives_stub);
    finish_table(L, "wardrobe");
    lua_newtable(L);
    bind_fn(L, state, "clear", subtitle_stub);
    bind_fn(L, state, "show", subtitle_stub);
    finish_table(L, "subtitle");
    lua_newtable(L);
    bind_fn(L, state, "now_ms", perf_now_ms);
    bind_fn(L, state, "reset", perf_reset);
    bind_fn(L, state, "stats", perf_stats);
    finish_table(L, "perf");
    lua_newtable(L);
    bind_fn(L, state, "provide", exports_provide);
    bind_fn(L, state, "revoke", exports_revoke);
    bind_fn(L, state, "has", exports_has);
    bind_fn(L, state, "list", exports_list);
    bind_fn(L, state, "call", exports_call);
    finish_table(L, "exports");
    lua_newtable(L);
    bind_fn(L, state, "read", memory_read);
    bind_fn(L, state, "read_string", memory_read_string);
    finish_table(L, "memory");
    lua_newtable(L);
    bind_fn(L, state, "sync", menu_stub);
    bind_fn(L, state, "poll_cmd", menu_poll_cmd);
    finish_table(L, "menu");
    lua_newtable(L);
    bind_fn(L, state, "is_available", weapon_absent);
    bind_fn(L, state, "catalog", weapon_catalog);
    bind_fn(L, state, "ammo_catalog", ammo_catalog);
    bind_fn(L, state, "find", weapon_lookup);
    bind_fn(L, state, "default_ammo", weapon_lookup);
    finish_table(L, "weapon");
    lua_newtable(L);
    bind_fn(L, state, "list", vehicle_addons_list);
    bind_fn(L, state, "has", vehicle_addons_has);
    finish_table(L, "vehicle_addons");
    lua_newtable(L);
    bind_fn(L, state, "is_available", item_absent);
    bind_fn(L, state, "is_registered", item_absent);
    bind_fn(L, state, "list_registered", item_list);
    bind_fn(L, state, "register_wheel_item", item_register);
    finish_table(L, "item");
    lua_newtable(L);
    bind_fn(L, state, "is_available", shop_absent);
    bind_fn(L, state, "observed_count", shop_count);
    bind_fn(L, state, "observed_collections", shop_collections);
    bind_fn(L, state, "add_item", shop_change);
    bind_fn(L, state, "remove_item", shop_change);
    bind_fn(L, state, "clear", shop_change);
    finish_table(L, "shop");
    lua_newtable(L);
    bind_fn(L, state, "available", spawn_absent);
    bind_fn(L, state, "is_enabled", spawn_absent);
    bind_fn(L, state, "stats", spawn_stats);
    bind_fn(L, state, "remove", spawn_remove);
    bind_fn(L, state, "clear", spawn_clear);
    bind_fn(L, state, "set_enabled", spawn_change);
    bind_fn(L, state, "add_rule", spawn_change);
    bind_fn(L, state, "on_spawn", spawn_on_spawn);
    bind_fn(L, state, "on_ped", spawn_change);
    bind_fn(L, state, "on_vehicle", spawn_change);
    finish_table(L, "spawn");
    lua_newtable(L);
    bind_fn(L, state, "after", timer_after);
    bind_fn(L, state, "every", timer_every);
    bind_fn(L, state, "cancel", timer_cancel);
    bind_fn(L, state, "clear", timer_clear);
    finish_table(L, "timer");
    lua_newtable(L);
    bind_fn(L, state, "on", events_on);
    bind_fn(L, state, "off", events_off);
    bind_fn(L, state, "emit", events_emit);
    finish_table(L, "events");
    lua_newtable(L);
    bind_fn(L, state, "get", storage_get);
    bind_fn(L, state, "set", storage_set);
    bind_fn(L, state, "remove", storage_remove);
    bind_fn(L, state, "clear", storage_clear);
    bind_fn(L, state, "keys", storage_keys);
    finish_table(L, "storage");
    lua_newtable(L);
    bind_fn(L, state, "clock", time_clock);
    bind_fn(L, state, "now", time_now);
    bind_fn(L, state, "date", time_date);
    bind_fn(L, state, "diff", time_diff);
    finish_table(L, "time");
    static const char *const ui_names[] = {
        "on_menu", "on_hud", "window", "text",
        "button", "checkbox", "slider_float", "slider_int", "separator",
        "same_line", "push_color", "pop_color", "draw_rect", "draw_text",
        "draw_line", "draw_image", "load_font", "push_font", "pop_font",
        "measure_text", "canvas_create", "canvas_update", "canvas_draw", "canvas_destroy",
        "push_clip_rect", "pop_clip_rect", "draw_rect_outline", "draw_game_atlas",
    };
    lua_newtable(L);
    for (size_t i = 0; i < COUNT(ui_names); ++i)
        bind_fn(L, state, ui_names[i], ui_stub);
    bind_fn(L, state, "available", ui_available);
    bind_fn(L, state, "viewport_size", viewport_size);
    finish_table(L, "ui");
    static const char *const audio_names[] = {
        "play", "play_at", "move", "stop", "playing",
        "listener", "bank_register", "bank_loaded", "bank_unregister", "engine_bind",
        "engine_unbind",
    };
    lua_newtable(L);
    for (size_t i = 0; i < COUNT(audio_names); ++i)
        bind_fn(L, state, audio_names[i], audio_stub);
    finish_table(L, "audio");
    lua_setreadonly(L, -1, 1);
    lua_setglobal(L, "vise");
    return VISE_OK;
}
