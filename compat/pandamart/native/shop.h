#ifndef PANDAMART_SHOP_NATIVE_H
#define PANDAMART_SHOP_NATIVE_H

#include "ps5_vise_backend_openleonida.h"

/* The script-tick owner supplies an immutable, sorted binding snapshot and
 * requests individual features. No request enables a production binding. */
typedef struct pm_shop {
    const vise_host_api_v1 *api;
    ps5_ol_table_t bindings;
    uint32_t enabled;
} pm_shop;

typedef enum pm_feature {
    PM_READ_MONEY = 1u << 0,
    PM_WRITE_MONEY = 1u << 1,
    PM_INVENTORY_ID = 1u << 2,
    PM_COUNT_ITEM = 1u << 3,
    PM_FIND_GUID = 1u << 4,
    PM_COUNT_GUID = 1u << 5,
    PM_GET_ITEM = 1u << 6,
    PM_GET_CHILD = 1u << 7,
    PM_GROUND_LA = 1u << 8
} pm_feature;

/* Checks one feature without invoking any native. Only VISE_OK makes a read
 * valid. All failure paths clear the output, not a balance of zero. */
vise_status_t pm_shop_ready(const pm_shop *shop, pm_feature feature);
vise_status_t pm_shop_ped_money(const pm_shop *shop, int32_t *out);

/* Host-spy experiment only, not a transaction. Never retry a failed write. */
vise_status_t pm_shop_set_ped_money(const pm_shop *shop, int32_t expected, int32_t amount);

vise_status_t pm_shop_inventory_id(const pm_shop *shop, uint32_t *out);
vise_status_t pm_shop_item_count(const pm_shop *shop, uint32_t item, int64_t *out);

/* Tick-local, inventory-scoped values. Never expose a title pointer. */
typedef struct pm_guid {
    uint32_t inventory, words[4];
} pm_guid;

typedef struct pm_item {
    pm_guid guid, parent;
    uint32_t id, slot;
    int64_t count;
} pm_item;

vise_status_t pm_shop_guid_from_item(const pm_shop *shop, pm_guid parent, uint32_t item,
                                     uint32_t slot, pm_guid *out);
vise_status_t pm_shop_guid_count(const pm_shop *shop, pm_guid guid, int64_t *out);
vise_status_t pm_shop_item(const pm_shop *shop, pm_guid guid, pm_item *out);
vise_status_t pm_shop_child(const pm_shop *shop, pm_guid parent, uint32_t index, pm_item *out);

/* Separate line-of-sight experiment, NOT ground or placement clearance. */
typedef struct pm_point { float x, y, z; } pm_point;
typedef struct pm_ray_hit { pm_point point, normal; } pm_ray_hit;
vise_status_t pm_shop_ground_la(const pm_shop *shop, pm_point top, float bottom_z, pm_ray_hit *out);

#endif
