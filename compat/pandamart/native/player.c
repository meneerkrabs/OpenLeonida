#include "player.h"
#include "checked.h"

vise_status_t pm_player_ped_id(const vise_host_api_v1 *api, pm_ped *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = (pm_ped){0};
    vise_native_ctx_v1 call = {.size = sizeof call};
    vise_status_t status = pm_native_ready(api, call.arg_count, 2);
    if (status != VISE_OK) return status;
    status = api->invoke_native(api->ctx, UINT64_C(0x6471F11FF69D8A77), &call);
    if (status != VISE_OK) return status;
    if (call.return_count < 2 || call.return_count > VISE_NATIVE_MAX_RETURNS) return VISE_ERR_INTERNAL;
    if (!call.returns[0] && !call.returns[1]) return VISE_ERR_UNAVAILABLE;
    *out = (pm_ped){call.returns[0], call.returns[1]};
    return VISE_OK;
}
