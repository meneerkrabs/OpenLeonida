#ifndef PANDAMART_CHECKED_H
#define PANDAMART_CHECKED_H

#include "ps5_vise_backend_openleonida.h"

/* Internal preflight only. No raw hash, handler, or generic call API. */
static inline vise_status_t pm_native_ready(const vise_host_api_v1 *api, size_t inputs, size_t outputs)
{
    if (inputs > PS5_OL_MAX_SLOTS || outputs > PS5_OL_LANES) return VISE_ERR_NOT_SUPPORTED;
    if (!api) return VISE_ERR_INVALID_ARG;
    if (!vise_host_compatible(api)) return VISE_ERR_ABI_MISMATCH;
    if (!api->ctx || !api->query_capability || !api->invoke_native) return VISE_ERR_UNAVAILABLE;
    const vise_str_view_t required[] = {{"script_tick", 11}, {"natives", 7}};
    for (size_t i = 0; i < sizeof required / sizeof required[0]; ++i) {
        int32_t present = 0;
        vise_status_t status = api->query_capability(api->ctx, required[i], &present);
        if (status != VISE_OK) return status;
        if (present != 1) return VISE_ERR_UNAVAILABLE;
    }
    return VISE_OK;
}

#endif
