#pragma once
#include <lua.h>
#include <vise.h>

typedef struct vise_lua_pad_ops {
    void *ud;
    double (*axis)(void *ud, const char *name, size_t len);
    int (*is_down)(void *ud, const char *name, size_t len);
} vise_lua_pad_ops_t;

typedef struct vise_lua_input_ops {
    void *ud;
    int (*resolve_key)(void *ud, const char *name, size_t len); /* 0..255, anders onbekend */
    int (*key_down)(void *ud, unsigned vk);
    int (*pad_connected)(void *ud);
    const char *(*pad_info)(void *ud, const char *field); /* type, name, backend of NULL */
} vise_lua_input_ops_t;

typedef struct vise_lua_hot_ops {
    void *ud;
    int (*take)(void *ud, lua_State *L);
    void (*keep)(void *ud, lua_State *L, int idx); /* idx 0 wist de functie */
} vise_lua_hot_ops_t;

typedef struct {
    uint64_t id;
    double remaining, interval;
    int ref;
} vise_lua_timer_t;

typedef struct {
    uint64_t id;
    int ref;
    char name[129];
} vise_lua_listener_t;

/* Niet-nul bij succes. read vult len bytes, out_len telt zonder afsluitende NUL. */
typedef struct vise_lua_memory_ops {
    void *ud;
    int (*read)(void *ud, uint64_t addr, void *buf, size_t len);
    int (*read_cstring)(void *ud, uint64_t addr, char *buf, size_t cap, size_t *out_len);
} vise_lua_memory_ops_t;

typedef struct {
    char name[129];
    int ref;
} vise_lua_export_t;

typedef struct vise_lua_bindings {
    const vise_host_api_v1 *host;
    vise_lua_pad_ops_t pad;
    vise_lua_hot_ops_t hot;
    vise_lua_input_ops_t input;
    uint64_t (*now_us)(void *);
    void *clock_ctx;
    int ticks[8], unload[8], storage;
    unsigned tick_count, unload_count, started, unloading, keys;
    unsigned char key_state[256];
    struct { char name[32]; size_t len; unsigned char state; } buttons[32];
    unsigned button_count;
    vise_lua_timer_t timers[64];
    unsigned timer_count;
    uint64_t next_timer;
    vise_lua_listener_t listeners[32];
    unsigned listener_count;
    uint64_t next_listener;
    vise_lua_memory_ops_t memory;
    vise_lua_export_t exports[64];
    unsigned export_count, export_depth;
    uint64_t first_tick_us, total_ticks;
    double last_tick_us, max_tick_us;
    struct {
        uint64_t ticks;
        double last_ms, avg_ms, max_ms;
    } perf;
} vise_lua_bindings_t;

typedef struct vise_lua_bindings_config {
    const vise_host_api_v1 *host;
    const vise_lua_pad_ops_t *pad;
    const vise_lua_hot_ops_t *hot;
    const vise_lua_input_ops_t *input;
    uint64_t (*now_us)(void *);
    void *clock_ctx;
    const vise_lua_memory_ops_t *memory;
} vise_lua_bindings_config_t;

vise_status_t vise_lua_bindings_init(vise_lua_bindings_t *state, const vise_lua_bindings_config_t *cfg);
vise_status_t vise_lua_bindings_register(lua_State *L, vise_lua_bindings_t *state);
/* Eén state per VM. Roep deze functies aan in een beschermde Luau-aanroep. */
void vise_lua_bindings_tick(lua_State *L, vise_lua_bindings_t *state, double dt);
void vise_lua_bindings_unload(lua_State *L, vise_lua_bindings_t *state, const char *reason);
