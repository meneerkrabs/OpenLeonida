#pragma once
#include "vise_lua_bindings.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct vise_script_manager vise_script_manager;
/* One precompiled script: a name and Luau bytecode (.luauc, first byte 14). */
typedef struct {
    const char *name;
    const uint8_t *data;
    size_t size;
} vise_script_file;
/* Return 1 for a file, 0 for EOF, -1 for failure. Name and bytes valid until next call. */
typedef int (*vise_script_provider)(void *, const char *, size_t, vise_script_file *);
typedef struct {
    const vise_host_api_v1 *host;
    const char *directory;
    vise_script_provider file;
    void *file_ctx;
    vise_lua_pad_ops_t pad;
    size_t memory_limit, max_scripts, bytecode_limit;
    unsigned interrupt_limit, watchdog;
    uint64_t time_us, (*now_us)(void *);
    void *clock_ctx;
    vise_lua_input_ops_t input;
} vise_script_config;
typedef struct {
    bool enabled;
    unsigned errors, consecutive;
    size_t memory, peak;
    uint64_t ticks, interrupts;
    char last_error[192];
} vise_script_status;

vise_script_config vise_script_manager_defaults(void);
/* Start with a NULL pointer. All calls are synchronous and non-reentrant. */
bool vise_script_manager_init(vise_script_manager **out, const vise_script_config *config);
bool vise_script_manager_shutdown(vise_script_manager **manager);
bool vise_script_manager_load_all(vise_script_manager *manager);
#ifdef OL_PANDAMART
bool vise_script_manager_load_pandamart(vise_script_manager *manager);
#endif
/* Install or replace one script from bytecode outside the provider scan (asynchronous console source). */
bool vise_script_manager_load_bytecode(vise_script_manager *manager, const char *name,
                                       const uint8_t *data, size_t size);
bool vise_script_manager_reload(vise_script_manager *manager, const char *name);
/* A NULL name aggregates every loaded script. */
bool vise_script_manager_status(const vise_script_manager *manager, const char *name,
                                vise_script_status *out);
