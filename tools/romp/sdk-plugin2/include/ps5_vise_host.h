#ifndef PS5_VISE_HOST_H
#define PS5_VISE_HOST_H

#include <stddef.h>
#include <stdint.h>
#include "vise.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PS5_VISE_MAX_TICKS 16

typedef struct ps5_vise_backend {
    void *ud;
    void (*log)(void *ud, vise_log_level_t level, const char *msg, size_t len);
    vise_status_t (*invoke_native)(void *ud, uint64_t hash, vise_native_ctx_v1 *call_ctx);
    int32_t (*has_capability)(void *ud, const char *name, size_t len);
} ps5_vise_backend_t;

typedef struct ps5_vise_tick {
    vise_tick_fn fn;
    void *user;
    uint32_t id;
    uint32_t generation;
    int used;
} ps5_vise_tick_t;

typedef struct ps5_vise_host {
    vise_host_api_v1 api;
    const ps5_vise_backend_t *be;
    ps5_vise_tick_t ticks[PS5_VISE_MAX_TICKS];
    uint32_t next_id;
    uint32_t next_generation;
} ps5_vise_host_t;

void ps5_vise_host_init(ps5_vise_host_t *h, const ps5_vise_backend_t *be);
void ps5_vise_host_set_backend(ps5_vise_host_t *h, const ps5_vise_backend_t *be);
void ps5_vise_host_run_ticks(ps5_vise_host_t *h, double dt_seconds);
const vise_host_api_v1 *ps5_vise_host_api(const ps5_vise_host_t *h);

#ifdef __cplusplus
}
#endif
#endif
