#ifndef PANDAMART_PLAYER_H
#define PANDAMART_PLAYER_H

#include "vise.h"

/* Opaque, not a pointer or a persistent identifier. */
typedef struct pm_ped {
    uint64_t low, high;
} pm_ped;

/* Caller must own the current script tick. Clears *out on failure. */
vise_status_t pm_player_ped_id(const vise_host_api_v1 *api, pm_ped *out);

#endif
