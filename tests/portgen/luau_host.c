/* Real VISE bindings and Luau VM, recording native boundary. No game calls. */
#include "vise_lua_bindings.h"
#include <lualib.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint64_t hash;
    unsigned n;
    uint64_t args[5];
    unsigned m;
    uint64_t result[2];
} Step;

#define PED {0x6471F11FF69D8A77, 0, {0}, 2, {11, 12}}
#define CAR PED, {0xE5D157829F6B52FE, 3, {11, 12, 0}, 2, {21, 22}}
#define CLOCK(h) {0x3D4E6E6637D30DF7, 0, {0}, 1, {h}}, \
                 {0x47DC2440B1E9DDCE, 0, {0}, 1, {37}}, \
                 {0x9D4A0F7F49EFE541, 0, {0}, 1, {42}}
/* Independent expected linear traces. At 23/00 the hour wraps, minutes and
 * seconds do not. For boost, (1,2,3) + (1,0,0)*15 yields (16,2,3). */
static const struct { const char *name; Step steps[6]; } tests[] = {
    {"earlier.luauc", {CLOCK(0), {0x04D21127C5AD3A60, 4, {23, 37, 42, 0}}}},
    {"later.luauc", {CLOCK(23), {0x04D21127C5AD3A60, 4, {0, 37, 42, 0}}}},
    {"clear.luauc", {{0x29CB6E04F1C0B50D, 0}}},
    {"blood.luauc", {PED, {0x5A5BA7E8701DD98A, 2, {11, 12}}}},
    {"wanted.luauc", {PED, {0x6D738559B1B46693, 2, {11, 12}}}},
    {"wash.luauc", {CAR, {0x64F3F1110638A77E, 2, {21, 22}}}},
    {"fix.luauc", {CAR, {0x74B9AB107423A466, 3, {21, 22, 0x3f800000}}}},
    {"kill.luauc", {CAR, {0x74B9AB107423A466, 3, {21, 22, 0}}}},
    {"flip.luauc", {CAR, {0xFE1F80AD8D9CCCDA, 5, {21, 22, 1, 0, 0}, 1, {1}}}},
    {"boost.luauc", {CAR,
        {0x95BE623A0D24F67E, 3, {21, 22, 0}, 2, {0x400000003f800000, 0x40400000}},
        {0xA44F6468DBED263F, 2, {21, 22}, 2, {0x3f800000, 0}},
        {0x91692E90E3664484, 4, {21, 22, 0x4000000041800000, 0x40400000}}}},
};

static const Step *trace;
static unsigned calls, zero_at;
static int enabled;

static vise_status_t query(void *ud, vise_str_view_t name, int32_t *allowed) {
    (void)ud;
    *allowed = enabled && name.len == 7 && !memcmp(name.data, "natives", 7);
    return VISE_OK;
}

static vise_status_t invoke(void *ud, uint64_t hash, vise_native_ctx_v1 *ctx) {
    (void)ud;
    assert(enabled && calls < 5);
    const Step *s = &trace[calls++];
    assert(s->hash == hash && ctx->arg_count == s->n);
    assert(!memcmp(s->args, ctx->args, s->n * sizeof(uint64_t)));
    ctx->return_count = s->m;
    if (calls != zero_at) memcpy(ctx->returns, s->result, s->m * sizeof(uint64_t));
    return VISE_OK;
}

static void run(lua_State *L, int expected, unsigned count) {
    calls = 0;
    lua_pushvalue(L, -1);
    if (lua_pcall(L, 0, 1, 0)) {
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        assert(0);
    }
    assert(lua_isboolean(L, -1) && lua_toboolean(L, -1) == expected && calls == count);
    lua_pop(L, 1);
}

static void check(const char *path) {
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    trace = NULL;
    for (size_t i = 0; i < sizeof tests / sizeof *tests; ++i)
        if (!strcmp(name, tests[i].name)) trace = tests[i].steps;
    assert(trace && "add an independent test for each new recipe");
    char code[8192];
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t n = fread(code, 1, sizeof code, f);
    assert(n && feof(f) && !ferror(f));
    fclose(f);
    vise_host_api_v1 host = {.query_capability=query, .invoke_native=invoke};
    vise_lua_bindings_config_t cfg = {.host=&host};
    vise_lua_bindings_t state;
    lua_State *L = luaL_newstate();
    assert(L);
    luaL_openlibs(L);
    assert(vise_lua_bindings_init(&state, &cfg) == VISE_OK);
    assert(vise_lua_bindings_register(L, &state) == VISE_OK);
    calls = zero_at = 0;
    enabled = 1;
    assert(!luau_load(L, name, code, n, 0) && !lua_pcall(L, 0, 1, 0));
    assert(lua_isfunction(L, -1) && !calls);
    enabled = 0;
    run(L, 0, 0);
    enabled = 1;
    unsigned count = 0;
    while (trace[count].hash) ++count;
    run(L, 1, count);
    if (trace[0].hash == 0x6471F11FF69D8A77) {
        zero_at = 1; run(L, 0, 1);  /* invalid ped */
        if (trace[1].hash == 0xE5D157829F6B52FE) {
            zero_at = 2; run(L, 0, 2);  /* no current vehicle */
        }
    }
    lua_close(L);
    printf("%s: %u exact native calls; guards OK\n", name, count);
}

int main(int argc, char **argv) {
    assert(argc > 1);
    for (int i = 1; i < argc; ++i) check(argv[i]);
    return 0;
}
