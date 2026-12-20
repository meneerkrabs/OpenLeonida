#include "ps5_vise_host.h"
#include <string.h>

static void host_log(void *ctx, vise_log_level_t level, vise_str_view_t message)
{
    ps5_vise_host_t *h = (ps5_vise_host_t *)ctx;
    if (h && h->be && h->be->log)
        h->be->log(h->be->ud, level, message.data ? message.data : "", message.len);
}

static vise_status_t host_register_tick(void *ctx, vise_tick_fn fn, void *user, vise_handle_t *out_handle)
{
    ps5_vise_host_t *h = (ps5_vise_host_t *)ctx;
    if (!h || !fn || !out_handle) return VISE_ERR_INVALID_ARG;
    for (size_t i = 0; i < PS5_VISE_MAX_TICKS; ++i) {
        if (!h->ticks[i].used) {
            if (h->next_id == 0) h->next_id = 1;
            if (h->next_generation == 0) h->next_generation = 1;
            h->ticks[i].fn = fn;
            h->ticks[i].user = user;
            h->ticks[i].id = h->next_id++;
            h->ticks[i].generation = h->next_generation;
            h->ticks[i].used = 1;
            out_handle->id = h->ticks[i].id;
            out_handle->generation = h->ticks[i].generation;
            return VISE_OK;
        }
    }
    return VISE_ERR_OUT_OF_MEMORY;
}

static vise_status_t host_unregister_tick(void *ctx, vise_handle_t handle)
{
    ps5_vise_host_t *h = (ps5_vise_host_t *)ctx;
    if (!h) return VISE_ERR_INVALID_ARG;
    if (!vise_handle_valid(handle)) return VISE_ERR_INVALID_ARG;
    for (size_t i = 0; i < PS5_VISE_MAX_TICKS; ++i) {
        if (h->ticks[i].used && h->ticks[i].id == handle.id && h->ticks[i].generation == handle.generation) {
            memset(&h->ticks[i], 0, sizeof(h->ticks[i]));
            return VISE_OK;
        }
    }
    return VISE_ERR_NOT_FOUND;
}

static vise_status_t host_query_capability(void *ctx, vise_str_view_t name, int32_t *out_present)
{
    ps5_vise_host_t *h = (ps5_vise_host_t *)ctx;
    if (!h || !out_present) return VISE_ERR_INVALID_ARG;
    *out_present = 0;
    if (h->be && h->be->has_capability)
        *out_present = h->be->has_capability(h->be->ud, name.data ? name.data : "", name.len) ? 1 : 0;
    return VISE_OK;
}

static vise_status_t host_invoke_native(void *ctx, uint64_t native_hash, vise_native_ctx_v1 *call_ctx)
{
    ps5_vise_host_t *h = (ps5_vise_host_t *)ctx;
    if (!h || !call_ctx) return VISE_ERR_INVALID_ARG;
    if (!h->be || !h->be->invoke_native) return VISE_ERR_UNAVAILABLE;
    return h->be->invoke_native(h->be->ud, native_hash, call_ctx);
}

static vise_status_t host_is_menu_open(void *ctx, int32_t *out_open)
{
    (void)ctx;
    if (!out_open) return VISE_ERR_INVALID_ARG;
    *out_open = 0;
    return VISE_OK;
}

void ps5_vise_host_init(ps5_vise_host_t *h, const ps5_vise_backend_t *be)
{
    if (!h) return;
    memset(h, 0, sizeof(*h));
    h->next_id = 1;
    h->next_generation = 1;
    h->be = be;
    h->api.size = (uint32_t)sizeof(vise_host_api_v1);
    h->api.abi_major = VISE_ABI_MAJOR;
    h->api.abi_minor = VISE_ABI_MINOR;
    h->api.ctx = h;
    h->api.log = &host_log;
    h->api.register_tick = &host_register_tick;
    h->api.unregister_tick = &host_unregister_tick;
    h->api.query_capability = &host_query_capability;
    h->api.invoke_native = &host_invoke_native;
    h->api.is_menu_open = &host_is_menu_open;
}

void ps5_vise_host_set_backend(ps5_vise_host_t *h, const ps5_vise_backend_t *be)
{
    if (h) h->be = be;
}

void ps5_vise_host_run_ticks(ps5_vise_host_t *h, double dt_seconds)
{
    if (!h) return;
    /* Maak een kopie van de tabel zodat een tick die zichzelf of een andere tick afmeldt
       of registreert de iteratie niet ongeldig maakt. Nieuwe ticks starten de volgende frame. */
    ps5_vise_tick_t snapshot[PS5_VISE_MAX_TICKS];
    memcpy(snapshot, h->ticks, sizeof(snapshot));
    for (size_t i = 0; i < PS5_VISE_MAX_TICKS; ++i) {
        if (!snapshot[i].used) continue;
        const int nog_actief = h->ticks[i].used && h->ticks[i].id == snapshot[i].id &&
                               h->ticks[i].generation == snapshot[i].generation;
        if (nog_actief && snapshot[i].fn) snapshot[i].fn(snapshot[i].user, dt_seconds);
    }
}

const vise_host_api_v1 *ps5_vise_host_api(const ps5_vise_host_t *h)
{
    return h ? &h->api : NULL;
}
