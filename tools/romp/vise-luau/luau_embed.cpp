#include "luau_embed.h"
#include "lua.h"
#include "lualib.h"

#include <cstdlib>
#include <cstring>
#include <algorithm>

struct le_vm
{
    lua_State* state;
    int chunk = LUA_NOREF;
};

namespace
{
int fail(char* out, size_t cap, const char* msg)
{
    if (out && cap)
    {
        if (!msg || !*msg)
            msg = "Luau error";
        size_t len = strlen(msg);
        if (len >= cap)
            len = cap - 1;
        memcpy(out, msg, len);
        out[len] = 0;
    }
    return 1;
}

const char* stack_error(lua_State* L)
{
    return lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "non-string Luau error";
}

// Protect even library initialization and global access. Copy diagnostics
// before lua_cpcall discards the temporary call frame.
template<class F>
int protect(le_vm* vm, F action, char* err = nullptr, size_t cap = 0)
{
    if (err && cap)
        *err = 0;
    if (!vm)
        return fail(err, cap, "null VM");
    struct Context
    {
        F& actionRef;
        char* buffer;
        size_t size;
        int status;
    } ctx{action, err, cap, 0};
    lua_State* L = vm->state;
    int top = lua_gettop(L);
    {
        int status = lua_cpcall(L, [](lua_State* state) {
            auto& c = *static_cast<Context*>(lua_touserdata(state, 1));
            if (const char* msg = c.actionRef(state))
                c.status = fail(c.buffer, c.size, msg);
            return 0;
        }, &ctx);
        if (status)
            ctx.status = fail(err, cap, stack_error(L));
    }
    lua_settop(L, top);
    return ctx.status;
}

template<class F>
int set(le_vm* vm, const char* name, F push)
{
    if (!name)
        return 1;
    return protect(vm, [&](lua_State* L) -> const char* {
        push(L);
        lua_rawsetfield(L, LUA_GLOBALSINDEX, name);
        return nullptr;
    });
}

template<class F>
int get(le_vm* vm, const char* name, int type, F read)
{
    if (!name)
        return 1;
    return protect(vm, [&](lua_State* L) -> const char* {
        lua_rawgetfield(L, LUA_GLOBALSINDEX, name);
        return lua_type(L, -1) == type && read(L) ? nullptr : "invalid global";
    });
}

int callback(lua_State* L)
{
    auto fn = *static_cast<le_binary_fn*>(lua_touserdata(L, lua_upvalueindex(1)));
    double a = luaL_checknumber(L, 1);
    double b = luaL_checknumber(L, 2);
    lua_pushnumber(L, fn(a, b));
    return 1;
}

const char* invoke(lua_State* L, int nargs, double* out)
{
    if (lua_pcall(L, nargs, out ? 1 : 0, 0))
        return stack_error(L);
    if (out)
    {
        if (lua_type(L, -1) != LUA_TNUMBER)
            return "expected numeric result";
        *out = lua_tonumber(L, -1);
    }
    return nullptr;
}
}

static void* tracked(void* ctx, void* ptr, size_t old, size_t size)
{
    auto& m = *static_cast<le_memory*>(ctx);
    if (!ptr)
        old = 0;
    void* next = nullptr;
    if (size) {
        next = realloc(ptr, size);
        if (!next)
            return nullptr;
    } else
        free(ptr);
    m.current = m.current - old + size;
    m.peak = std::max(m.peak, m.current);
    return next;
}

le_vm* le_create() { return le_create_tracked(nullptr); }

le_vm* le_create_tracked(le_memory* memory)
{
    if (memory) *memory = {};
    le_vm* vm = static_cast<le_vm*>(malloc(sizeof *vm));
    if (!vm)
        return nullptr;
    vm->state = nullptr;
    vm->chunk = LUA_NOREF;
    {
        vm->state = memory ? lua_newstate(tracked, memory) : luaL_newstate();
        if (vm->state && !protect(vm, [](lua_State* L) { luaL_openlibs(L); return nullptr; }))
            return vm;
    }

    le_destroy(vm);
    return nullptr;
}

void le_destroy(le_vm* vm)
{
    if (vm && vm->state)
        lua_close(vm->state);
    free(vm);
}

int le_register(le_vm* vm, const char* name, le_binary_fn fn)
{
    if (!fn)
        return 1;
    return set(vm, name, [&](lua_State* L) {
        new (lua_newuserdata(L, sizeof(fn))) le_binary_fn(fn);
        lua_pushcclosure(L, callback, "binary callback", 1);
    });
}

int le_set_number(le_vm* v, const char* n, double x)
{
    return set(v, n, [=](lua_State* L) { lua_pushnumber(L, x); });
}
int le_set_bool(le_vm* v, const char* n, int x)
{
    return set(v, n, [=](lua_State* L) { lua_pushboolean(L, x != 0); });
}
int le_set_string(le_vm* v, const char* n, const char* x)
{
    return x ? set(v, n, [=](lua_State* L) { lua_pushstring(L, x); }) : 1;
}
int le_get_number(le_vm* v, const char* n, double* x)
{
    return get(v, n, LUA_TNUMBER, [=](lua_State* L) {
        if (x) *x = lua_tonumber(L, -1);
        return x != nullptr;
    });
}
int le_get_bool(le_vm* v, const char* n, int* x)
{
    return get(v, n, LUA_TBOOLEAN, [=](lua_State* L) {
        if (x) *x = lua_toboolean(L, -1);
        return x != nullptr;
    });
}
int le_get_string(le_vm* v, const char* n, char* out, size_t cap)
{
    return get(v, n, LUA_TSTRING, [=](lua_State* L) {
        size_t len;
        const char* s = lua_tolstring(L, -1, &len);
        if (!out || len >= cap || memchr(s, 0, len))
            return false;
        memcpy(out, s, len + 1);
        return true;
    });
}

int le_load_bytecode_state(lua_State* L, const char* name, const char* src, size_t len, char* err, size_t cap)
{
    if (!L)
        return fail(err, cap, "null state");
    if (!src || !len || (unsigned char)src[0] != 14)
        return fail(err, cap, "bytecode version mismatch");
    if (luau_load(L, name && *name ? name : "=embed", src, len, 0))
        return fail(err, cap, stack_error(L));
    return 0;
}

int le_load_bytecode(le_vm* vm, const char* src, size_t len, char* err, size_t cap)
{
    return protect(vm, [&](lua_State* L) -> const char* {
        lua_unref(L, vm->chunk);
        vm->chunk = LUA_NOREF;
        if (!src || !len || (unsigned char)src[0] != 14)
            return "bytecode version mismatch";
        if (luau_load(L, "=embed", src, len, 0))
            return stack_error(L);
        vm->chunk = lua_ref(L, -1);
        return nullptr;
    }, err, cap);
}

int le_run(le_vm* vm, double* out, char* err, size_t cap)
{
    return protect(vm, [&](lua_State* L) -> const char* {
        if (vm->chunk == LUA_NOREF)
            return "no pending chunk";
        lua_getref(L, vm->chunk);
        lua_unref(L, vm->chunk);
        vm->chunk = LUA_NOREF;
        return invoke(L, 0, out);
    }, err, cap);
}

int le_tick(le_vm* vm, double dt, double* out, char* err, size_t cap)
{
    return protect(vm, [&](lua_State* L) -> const char* {
        lua_rawgetfield(L, LUA_GLOBALSINDEX, "tick");
        if (!lua_isfunction(L, -1))
            return "missing tick function";
        lua_pushnumber(L, dt);
        return invoke(L, 1, out);
    }, err, cap);
}
