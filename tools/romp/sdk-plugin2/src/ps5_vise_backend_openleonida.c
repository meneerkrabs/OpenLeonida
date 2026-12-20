#include "ps5_vise_backend_openleonida.h"
#include <string.h>

int ps5_ol_table_lookup(void *table_ud, uint64_t hash, uint64_t *handler)
{
    const ps5_ol_table_t *table = table_ud;
    if (!table || !table->entries || !handler) return 0;
    size_t lo = 0, hi = table->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const ps5_ol_native_entry_t *entry = &table->entries[mid];
        if (hash < entry->hash) hi = mid;
        else if (hash > entry->hash) lo = mid + 1;
        else {
            if (!entry->handler) return 0;
            *handler = entry->handler;
            return 1;
        }
    }
    return 0;
}

static void backend_log(void *ud, vise_log_level_t level, const char *msg, size_t len)
{
    const ps5_ol_backend_t *be = ud;
    if (be && be->cfg.log) be->cfg.log(be->cfg.ud, level, msg, len);
}

static void log_failure(const ps5_ol_backend_t *be, vise_log_level_t level,
                        const char *reason, uint64_t hash)
{
    if (!be->cfg.log) return;
    char msg[96];
    size_t n = 0;
    while (*reason && n < sizeof msg - 19) msg[n++] = *reason++;
    msg[n++] = ' ';
    msg[n++] = '0';
    msg[n++] = 'x';
    for (int shift = 60; shift >= 0; shift -= 4)
        msg[n++] = "0123456789ABCDEF"[(hash >> shift) & 15];
    be->cfg.log(be->cfg.ud, level, msg, n);
}

static vise_status_t reject_call(ps5_ol_backend_t *be, vise_status_t status)
{
    ++be->stats.rejected;
    return status;
}

static vise_status_t invoke_native(void *ud, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    ps5_ol_backend_t *be = ud;
    if (!be) return VISE_ERR_INVALID_ARG;
    ++be->stats.calls;
    if (!ctx || ctx->size < sizeof *ctx || ctx->flags || ctx->arg_count > VISE_NATIVE_MAX_ARGS)
        return reject_call(be, VISE_ERR_INVALID_ARG);

    const ps5_ol_backend_config_t *cfg = &be->cfg;
    if (!cfg->lookup || !cfg->send) return reject_call(be, VISE_ERR_UNAVAILABLE);
    if (cfg->deny && cfg->deny(cfg->ud, hash)) return reject_call(be, VISE_ERR_NOT_SUPPORTED);

    uint64_t handler = 0;
    if (!cfg->lookup(cfg->ud, hash, &handler) || !handler) {
        ++be->stats.not_found;
        log_failure(be, VISE_LOG_WARN, "Onbekende native", hash);
        return VISE_ERR_NOT_FOUND;
    }
    if (ctx->arg_count > PS5_OL_MAX_SLOTS) return reject_call(be, VISE_ERR_NOT_SUPPORTED);

    /* Houd het antwoord apart tot het transport succes meldt. */
    uint64_t slots[PS5_OL_MAX_SLOTS] = {0};
    uint64_t lanes[PS5_OL_LANES] = {0};
    memcpy(slots, ctx->args, ctx->arg_count * sizeof slots[0]);
    int result = cfg->send(cfg->ud, handler, slots, ctx->arg_count, lanes);
    if (result < 0) {
        ++be->stats.transport_errors;
        log_failure(be, VISE_LOG_ERROR, "Transportfout bij native", hash);
        return VISE_ERR_UNAVAILABLE;
    }
    if (!result) {
        log_failure(be, VISE_LOG_WARN, "Menu weigerde native", hash);
        return reject_call(be, VISE_ERR_INVALID_ARG);
    }
    memcpy(ctx->returns, lanes, sizeof lanes);
    ctx->return_count = PS5_OL_LANES;
    ++be->stats.ok;
    return VISE_OK;
}

static int32_t has_capability(void *ud, const char *name, size_t len)
{
    const ps5_ol_backend_t *be = ud;
    if (!be) return 0;
    if (be->cfg.has_capability)
        return be->cfg.has_capability(be->cfg.ud, name, len) != 0;
    return name && len == 7 && memcmp(name, "natives", 7) == 0 && be->cfg.lookup && be->cfg.send;
}

void ps5_ol_backend_init(ps5_ol_backend_t *be, const ps5_ol_backend_config_t *cfg)
{
    if (!be) return;
    *be = (ps5_ol_backend_t){
        .base = {.ud = be, .log = backend_log, .invoke_native = invoke_native,
                 .has_capability = has_capability},
        .cfg = cfg ? *cfg : (ps5_ol_backend_config_t){0}
    };
}

const ps5_vise_backend_t *ps5_ol_backend_base(const ps5_ol_backend_t *be)
{
    return be ? &be->base : NULL;
}

const ps5_ol_stats_t *ps5_ol_backend_stats(const ps5_ol_backend_t *be)
{
    return be ? &be->stats : NULL;
}

int32_t ps5_ol_backend_is_menu_open(const ps5_ol_backend_t *be)
{
    return be && be->cfg.is_menu_open && be->cfg.is_menu_open(be->cfg.ud);
}

static vise_status_t VISE_CALL host_menu_open(void *ctx, int32_t *out_open)
{
    const ps5_vise_host_t *h = ctx;
    if (!out_open) return VISE_ERR_INVALID_ARG;
    *out_open = 0;
    if (h && h->be && h->be->invoke_native == invoke_native)
        *out_open = ps5_ol_backend_is_menu_open(h->be->ud);
    return VISE_OK;
}

void ps5_ol_backend_install_host_hooks(ps5_vise_host_t *h)
{
    if (h) h->api.is_menu_open = host_menu_open;
}
