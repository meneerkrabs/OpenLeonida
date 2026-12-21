#include "vise_script_manager.h"
#include <lualib.h>
#include "luau_embed.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct script script;
struct vise_script_manager {
    vise_script_config cfg;
    vise_handle_t handle;
    size_t count;
    script *slots[];
};

/* A preorder stream, terminated by LUA_TNONE for each table. */
typedef struct {
    int type;
    size_t length;
    double number;
} node;
typedef struct {
    node nodes[512];
    char bytes[8192];
    size_t count, used;
} snapshot;
struct script {
    vise_script_config *cfg;
    vise_script_status status;
    char name[128];
    lua_State *vm;
    vise_lua_bindings_t bindings;
    int keep, chunk;
    const char *reason;
    snapshot *hot;
    char *code;
    size_t size;
    double dt;
    uint64_t start;
    bool expired, denied, loading;
};

static void *allocate(void *ud, void *ptr, size_t old, size_t size) {
    script *s = ud;
    vise_script_status *st = &s->status;
    if (ptr && old > st->memory) {
        s->denied = true;
        return NULL;
    }
    size_t base = st->memory - (ptr ? old : 0);
    if (!size) {
        free(ptr);
        st->memory = base;
        return NULL;
    }
    if (size > s->cfg->memory_limit - base) {
        s->denied = true;
        return NULL;
    }
    void *p = realloc(ptr, size);
    if (p) {
        st->memory = base + size;
        if (st->peak < st->memory)
            st->peak = st->memory;
    } else
        s->denied = true;
    return p;
}
static script *owner(lua_State *L) { return lua_callbacks(L)->userdata; }
static bool late(script *s) {
    vise_script_config *c = s->cfg;
    if (!c->now_us || !c->time_us)
        return false;
    uint64_t now = c->now_us(c->clock_ctx);
    return now >= s->start && now - s->start >= c->time_us;
}
static void interrupt(lua_State *L, int gc) {
    if (gc >= 0)
        return;
    script *s = owner(L);
    if (++s->status.interrupts >= s->cfg->interrupt_limit || late(s)) {
        s->expired = true;
        luaL_errorL(L, "budget exceeded");
    }
}
static void failure(script *s, const char *msg) {
    vise_script_status *st = &s->status;
    st->errors++;
    st->consecutive++;
    if (st->consecutive >= s->cfg->watchdog)
        st->enabled = false;
    snprintf(st->last_error, sizeof st->last_error, "%s", msg ? msg : "Luau error");
    const vise_host_api_v1 *h = s->cfg->host;
    if (h->log) {
        char buf[352];
        snprintf(buf, sizeof buf, "%s%s: %s", s->name, st->enabled ? "" : " disabled", st->last_error);
        h->log(h->ctx, VISE_LOG_ERROR, (vise_str_view_t){buf, strlen(buf)});
    }
}
static bool run(script *s, lua_CFunction fn, script *report) {
    lua_State *L = s->vm;
    s->expired = s->denied = false;
    s->status.interrupts = 0;
    s->start = s->cfg->now_us ? s->cfg->now_us(s->cfg->clock_ctx) : 0;
    lua_callbacks(L)->interrupt = interrupt;
    int rc = lua_cpcall(L, fn, s);
    lua_callbacks(L)->interrupt = NULL;
    bool timeout = s->expired || late(s);
    if (rc || timeout || s->denied) {
        const char *msg = timeout                          ? "budget exceeded"
                          : s->denied || rc == LUA_ERRMEM  ? "memory limit"
                          : lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1)
                                                           : "Luau error";
        failure(report, msg);
        lua_settop(L, 0);
        return false;
    }
    return true;
}
static node *append(lua_State *L, snapshot *p, int type) {
    if (p->count >= sizeof p->nodes / sizeof(node))
        luaL_errorL(L, "hot snapshot too large");
    node *n = &p->nodes[p->count++];
    n->type = type;
    return n;
}
static void save(lua_State *L, snapshot *p, int idx, unsigned depth) {
    if (depth > 12)
        luaL_errorL(L, "hot snapshot too deep");
    idx = lua_absindex(L, idx);
    node *n = append(L, p, lua_type(L, idx));
    switch (n->type) {
    case LUA_TNIL:
        break;
    case LUA_TBOOLEAN:
        n->number = lua_toboolean(L, idx);
        break;
    case LUA_TNUMBER:
        n->number = lua_tonumber(L, idx);
        break;
    case LUA_TSTRING: {
        const char *str = lua_tolstring(L, idx, &n->length);
        if (n->length > sizeof p->bytes - p->used)
            luaL_errorL(L, "hot string overflow");
        memcpy(p->bytes + p->used, str, n->length);
        p->used += n->length;
        break;
    }
    case LUA_TTABLE:
        lua_pushnil(L);
        while (lua_next(L, idx)) {
            save(L, p, -2, depth + 1);
            save(L, p, -1, depth + 1);
            lua_pop(L, 1);
        }
        append(L, p, LUA_TNONE);
        break;
    default:
        luaL_errorL(L, "unsupported hot value");
    }
}
static void restore(lua_State *L, const snapshot *p, size_t *i, size_t *offset) {
    const node *n = &p->nodes[(*i)++];
    switch (n->type) {
    case LUA_TBOOLEAN:
        lua_pushboolean(L, n->number != 0);
        break;
    case LUA_TNUMBER:
        lua_pushnumber(L, n->number);
        break;
    case LUA_TSTRING:
        lua_pushlstring(L, p->bytes + *offset, n->length);
        *offset += n->length;
        break;
    case LUA_TTABLE:
        lua_newtable(L);
        while (p->nodes[*i].type != LUA_TNONE) {
            restore(L, p, i, offset);
            restore(L, p, i, offset);
            lua_rawset(L, -3);
        }
        (*i)++;
        break;
    default:
        lua_pushnil(L);
    }
}
static int capture(lua_State *L) {
    script *s = owner(L);
    luaL_checkstack(L, 40, "hot");
    lua_getref(L, s->keep);
    lua_call(L, 0, 1);
    save(L, s->hot, -1, 0);
    return 0;
}
static void keep(void *ud, lua_State *L, int idx) {
    script *s = ud;
    int ref = idx ? lua_ref(L, idx) : LUA_NOREF;
    lua_unref(L, s->keep);
    s->keep = ref;
}
static int take(void *ud, lua_State *L) {
    script *s = ud;
    if (!s->hot || !s->loading)
        lua_pushnil(L);
    else {
        size_t i = 0, offset = 0;
        luaL_checkstack(L, 40, "hot");
        restore(L, s->hot, &i, &offset);
        s->hot = NULL;
    }
    return 1;
}

/* Veilige controle vóór luau_load: de Luau-loader leest buiten de buffer bij afgekapte bytecode.
   Versie >= 12 draagt per proto een protoSize; daarmee is de volledige stroom begrensd te lopen. */
typedef struct {
    const unsigned char *data;
    size_t size, at;
} ol_bc_reader;

static bool ol_bc_u8(ol_bc_reader *r, unsigned char *out)
{
    if (r->at >= r->size)
        return false;
    *out = r->data[r->at++];
    return true;
}

static bool ol_bc_varint(ol_bc_reader *r, uint32_t *out)
{
    uint32_t value = 0;
    for (unsigned shift = 0; shift < 35; shift += 7) {
        unsigned char byte = 0;
        if (!ol_bc_u8(r, &byte))
            return false;
        value |= (uint32_t)(byte & 127) << shift;
        if (!(byte & 128)) {
            *out = value;
            return true;
        }
    }
    return false;
}

static bool ol_bc_complete(const unsigned char *data, size_t size)
{
    ol_bc_reader r = {data, size, 0};
    unsigned char version = 0, types = 0;
    if (!ol_bc_u8(&r, &version))
        return false;
    if (version < 4)
        return true;
    if (!ol_bc_u8(&r, &types))
        return false;
    uint32_t strings = 0;
    if (!ol_bc_varint(&r, &strings) || strings > ((size_t)1 << 24))
        return false;
    for (uint32_t i = 0; i < strings; ++i) {
        uint32_t length = 0;
        if (!ol_bc_varint(&r, &length) || (size_t)length > r.size - r.at)
            return false;
        r.at += length;
    }
    if (types == 3) {
        unsigned char index = 0;
        if (!ol_bc_u8(&r, &index))
            return false;
        while (index != 0) {
            uint32_t id = 0;
            if (!ol_bc_varint(&r, &id) || id == 0 || id > strings)
                return false;
            if (!ol_bc_u8(&r, &index))
                return false;
        }
    }
    uint32_t protos = 0;
    if (!ol_bc_varint(&r, &protos) || protos == 0 || protos > ((size_t)1 << 20))
        return false;
    if (version < 12)
        return true;
    for (uint32_t i = 0; i < protos; ++i) {
        uint32_t psize = 0;
        if (!ol_bc_varint(&r, &psize) || (size_t)psize > r.size - r.at)
            return false;
        r.at += psize;
    }
    uint32_t mainid = 0;
    if (!ol_bc_varint(&r, &mainid) || mainid >= protos)
        return false;
    return true;
}

static int prepare(lua_State *L) {
    script *s = owner(L);
    luaL_openlibs(L);
    if (vise_lua_bindings_register(L, &s->bindings) != VISE_OK)
        luaL_errorL(L, "bindings failed");
    luaL_sandbox(L);
    luaL_sandboxthread(L);
    char err[128];
    if (s->size && (unsigned char)s->code[0] == 14 && !ol_bc_complete((const unsigned char *)s->code, s->size))
        luaL_errorL(L, "truncated or incomplete bytecode");
    if (le_load_bytecode_state(L, s->name, s->code, s->size, err, sizeof err) != 0)
        luaL_errorL(L, "%s", err);
    s->chunk = lua_ref(L, -1);
    return 0;
}
static int boot(lua_State *L) {
    script *s = owner(L);
    lua_getref(L, s->chunk);
    lua_unref(L, s->chunk);
    lua_call(L, 0, 0);
    if (!s->bindings.tick_count) {
        lua_getglobal(L, "on_tick");
        if (lua_isfunction(L, -1)) {
            s->bindings.ticks[0] = lua_ref(L, -1);
            s->bindings.tick_count = 1;
        }
    }
    return 0;
}
static int step(lua_State *L) {
    script *s = owner(L);
    vise_lua_bindings_tick(L, &s->bindings, s->dt);
    return 0;
}
static void VISE_CALL dispatch(void *ud, double dt) {
    vise_script_manager *m = ud;
    for (size_t i = 0; i < m->count; i++) {
        script *s = m->slots[i];
        if (!s->status.enabled)
            continue;
        s->dt = dt;
        s->status.ticks++;
        if (run(s, step, s))
            s->status.consecutive = 0;
    }
}
static int unload(lua_State *L) {
    script *s = owner(L);
    vise_lua_bindings_unload(L, &s->bindings, s->reason);
    return 0;
}
static void destroy(script *s, const char *reason) {
    if (s->vm) {
        s->reason = reason;
        if (reason && s->bindings.unload_count)
            run(s, unload, s);
        lua_close(s->vm);
    }
    free(s);
}
static size_t find(const vise_script_manager *m, const char *name) {
    for (size_t i = 0; i < m->count; i++)
        if (!strcmp(m->slots[i]->name, name))
            return i;
    return m->count;
}
static bool install(vise_script_manager *m, size_t i, const vise_script_file *f) {
    script *old = i < m->count ? m->slots[i] : NULL;
    script *s = calloc(1, sizeof *s);
    if (!s)
        return false;
    s->cfg = &m->cfg;
    strcpy(s->name, f->name);
    s->keep = LUA_NOREF;
    snapshot *p = NULL;
    vise_lua_hot_ops_t ops = {s, take, keep};
    vise_lua_bindings_config_t cfg = {.host = m->cfg.host, .pad = &m->cfg.pad, .hot = &ops,
                                      .input = &m->cfg.input, .now_us = m->cfg.now_us,
                                      .clock_ctx = m->cfg.clock_ctx};
    vise_lua_bindings_init(&s->bindings, &cfg);
    if (!f->data || !f->size)
        failure(s, "empty bytecode");
    else if (f->size > m->cfg.bytecode_limit)
        failure(s, "bytecode limit");
    else if (!(s->code = malloc(f->size)))
        failure(s, "bytecode allocation failed");
    else if (!(memcpy(s->code, f->data, f->size), s->size = f->size, s->vm = lua_newstate(allocate, s)))
        failure(s, "memory limit");
    else {
        lua_callbacks(s->vm)->userdata = s;
        bool ready = run(s, prepare, s);
        if (ready && old && old->keep != LUA_NOREF) {
            p = calloc(1, sizeof *p);
            if (!p) {
                failure(s, "snapshot allocation failed");
                ready = false;
            } else {
                old->hot = p;
                ready = run(old, capture, s);
                old->hot = NULL;
            }
        }
        if (ready) {
            s->hot = p;
            s->loading = true;
            s->status.enabled = run(s, boot, s);
            s->loading = false;
        }
    }
    free(p);
    s->hot = NULL;
    free(s->code);
    s->code = NULL;
    if (!s->status.enabled) {
        if (old) {
            destroy(s, NULL);
            return false;
        }
        if (s->vm)
            lua_close(s->vm);
        s->vm = NULL;
        s->keep = LUA_NOREF;
    }
    m->slots[i] = s;
    if (old)
        destroy(old, "reload");
    else
        m->count++;
    return s->status.enabled;
}
vise_script_config vise_script_manager_defaults(void) {
    return (vise_script_config){.directory = "/data/leonida/scripts/",
                                .max_scripts = 16,
                                .bytecode_limit = 64 * 1024,
                                .memory_limit = 4 * 1024 * 1024,
                                .interrupt_limit = 100000,
                                .watchdog = 3,
                                .time_us = 2000};
}
bool vise_script_manager_init(vise_script_manager **out, const vise_script_config *c) {
    if (!out || *out || !c || !c->host || !c->host->register_tick || !c->host->unregister_tick ||
        !c->directory || !c->file || !c->max_scripts || !c->watchdog || !c->interrupt_limit ||
        !c->bytecode_limit || c->bytecode_limit == SIZE_MAX ||
        c->max_scripts > (SIZE_MAX - sizeof(vise_script_manager)) / sizeof(script *))
        return false;
    int32_t present = 0;
    if (!c->host->query_capability ||
        c->host->query_capability(c->host->ctx, (vise_str_view_t){"script_tick", 11}, &present) != VISE_OK ||
        !present)
        return false;
    vise_script_manager *m = calloc(1, sizeof *m + c->max_scripts * sizeof(script *));
    if (!m)
        return false;
    m->cfg = *c;
    if (c->host->register_tick(c->host->ctx, dispatch, m, &m->handle) != VISE_OK) {
        free(m);
        return false;
    }
    *out = m;
    return true;
}
bool vise_script_manager_shutdown(vise_script_manager **pm) {
    if (!pm || !*pm)
        return true;
    vise_script_manager *m = *pm;
    if (m->cfg.host->unregister_tick(m->cfg.host->ctx, m->handle) != VISE_OK)
        return false;
    for (size_t i = 0; i < m->count; i++)
        destroy(m->slots[i], "shutdown");
    free(m);
    *pm = NULL;
    return true;
}
static bool scan(vise_script_manager *m, const char *target) {
    if (!m)
        return false;
    bool ok = true;
    for (size_t k = 0; k <= m->cfg.max_scripts; k++) {
        vise_script_file f = {0};
        int rc = m->cfg.file(m->cfg.file_ctx, m->cfg.directory, k, &f);
        if (rc == 0)
            return !target && ok;
        if (rc != 1 || k == m->cfg.max_scripts)
            return false;
        if (!f.name || !*f.name || strlen(f.name) >= sizeof(((script *)0)->name) || !f.data || !f.size) {
            ok = false;
            continue;
        }
        if (target && strcmp(f.name, target))
            continue;
        size_t i = find(m, f.name);
        if (target)
            return i < m->count && install(m, i, &f);
        if (i < m->count || !install(m, i, &f))
            ok = false;
    }
    return false;
}
bool vise_script_manager_load_all(vise_script_manager *m) { return m && !m->count && scan(m, NULL); }
bool vise_script_manager_load_bytecode(vise_script_manager *m, const char *name, const uint8_t *data, size_t size) {
    if (!m || !name || !*name || strlen(name) >= sizeof(((script *)0)->name) || !data || !size)
        return false;
    size_t i = find(m, name);
    if (i == m->count && m->count >= m->cfg.max_scripts)
        return false;
    vise_script_file f = {name, data, size};
    return install(m, i, &f);
}
bool vise_script_manager_reload(vise_script_manager *m, const char *name) { return name && scan(m, name); }
bool vise_script_manager_status(const vise_script_manager *m, const char *name, vise_script_status *out) {
    if (!m || !out)
        return false;
    if (!name) {
        vise_script_status st = {0};
        for (size_t i = 0; i < m->count; i++) {
            const vise_script_status *s = &m->slots[i]->status;
            st.enabled = st.enabled || s->enabled;
            st.errors += s->errors;
            if (s->consecutive > st.consecutive)
                st.consecutive = s->consecutive;
            st.memory += s->memory;
            st.peak += s->peak;
            st.ticks += s->ticks;
            st.interrupts += s->interrupts;
            if (s->last_error[0])
                snprintf(st.last_error, sizeof st.last_error, "%s", s->last_error);
        }
        *out = st;
        return true;
    }
    size_t i = find(m, name);
    if (i == m->count)
        return false;
    *out = m->slots[i]->status;
    return true;
}
