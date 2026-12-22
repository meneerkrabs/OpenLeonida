#include "shop.h"
#include "checked.h"
#include "player.h"
#include <string.h>

/* Pin both columns. The handler is comparison data, never a call target. */
enum operation {
    PLAYER, MONEY, SET_MONEY, INVENTORY, COUNT_ITEM, FIND_GUID, COUNT_GUID, GET_ITEM, CHILD, LOS, RESULT
};
#define INVENTORY_OPS (PM_INVENTORY_ID | PM_COUNT_ITEM | PM_FIND_GUID | PM_COUNT_GUID | PM_GET_ITEM | PM_GET_CHILD)
#define MONEY_OPS (PM_READ_MONEY | PM_WRITE_MONEY)
static const struct binding {
    uint64_t hash, handler;
    unsigned inputs, outputs, users;
} needs[] = {
    [PLAYER] = {PM_PLAYER_HASH, 0x707c1d0, 0, 2, MONEY_OPS | INVENTORY_OPS},
    [MONEY]  = {UINT64_C(0x45784518C096EBA4), 0x7035a50, 2, 1, MONEY_OPS},
    [INVENTORY] = {UINT64_C(0x5C09919CEC2DCB5D), 0x6fe1040, 2, 1, INVENTORY_OPS},
    [COUNT_ITEM] = {UINT64_C(0x0368842118780FA2), 0x6fe8950, 3, 1, PM_COUNT_ITEM},
    [FIND_GUID] = {UINT64_C(0xE7A37576779202C1), 0x6fec3f0, 5, 1, PM_FIND_GUID},
    [COUNT_GUID] = {UINT64_C(0xFDC7DDEE3681F2DC), 0x6fe4470, 3, 1, PM_COUNT_GUID},
    [GET_ITEM] = {UINT64_C(0x3B546F7668FF1710), 0x6fe48d0, 4, 1, PM_GET_ITEM},
    [CHILD] = {UINT64_C(0xD4C7C4BB3265B7A0), 0x6feae50, 4, 1, PM_GET_CHILD},
    [LOS] = {UINT64_C(0x5CE1AA79C886F927), 0x70d06f0, 8, 1, PM_GROUND_LA},
    [RESULT] = {UINT64_C(0xAEF704E212175383), 0x70cf0a0, 6, 1, PM_GROUND_LA},
    [SET_MONEY] = {UINT64_C(0x797B3E4A563769F1), 0x7036a10, 3, 0, PM_WRITE_MONEY},
};

vise_status_t pm_shop_ready(const pm_shop *shop, pm_feature feature)
{
    unsigned bit = (unsigned)feature;
    if (!shop || !bit || (bit & (bit - 1))) return VISE_ERR_INVALID_ARG;
#if !defined(PM_SHOP_HOST_TEST) || !PM_SHOP_HOST_TEST
    /* Raw RPC observations do not qualify this bridge. All requests stay off. */
    return VISE_ERR_NOT_SUPPORTED;
#else
    unsigned request = bit == PM_WRITE_MONEY ? MONEY_OPS : bit;
    if ((shop->enabled & request) != request) return VISE_ERR_NOT_SUPPORTED;
    ps5_ol_table_t table = shop->bindings;
    unsigned found = 0;
    for (size_t i = 0; i < sizeof needs / sizeof needs[0]; ++i) {
        const struct binding *b = &needs[i];
        if (!(b->users & bit)) continue;
        ++found;
        if (!pm_native_fits(b->inputs, b->outputs)) return VISE_ERR_NOT_SUPPORTED;
        uint64_t handler;
        if (!ps5_ol_table_lookup(&table, b->hash, &handler) || handler != b->handler)
            return VISE_ERR_NOT_FOUND;
    }
    if (!found) return VISE_ERR_NOT_SUPPORTED;
    vise_status_t status = pm_native_ready(shop->api, 0, 0);
    /* The test flag alone cannot link a live target. The host test supplies
     * its single VISE spy instance, not a generic opt-in for other hosts. */
    extern const vise_host_api_v1 *pm_shop_test_api;
    if (status == VISE_OK && shop->api != pm_shop_test_api) return VISE_ERR_NOT_SUPPORTED;
    return status;
#endif
}

/* Private fixed operations only. Check actual array length before copying. */
static vise_status_t invoke(const pm_shop *shop, enum operation op, const uint64_t *args,
                            size_t count, uint64_t *value)
{
    const struct binding *b = &needs[op];
    if (count != b->inputs) return VISE_ERR_NOT_SUPPORTED;
    const vise_host_api_v1 *api = shop->api;
    vise_status_t status = pm_native_ready(api, count, b->outputs);
    if (status != VISE_OK) return status;
    vise_native_ctx_v1 call = {.size = sizeof call, .arg_count = (uint32_t)count};
    memcpy(call.args, args, count * sizeof *args);
    status = api->invoke_native(api->ctx, b->hash, &call);
    if (status != VISE_OK) return status;
    if (!pm_native_reply(&call, count, b->outputs)) return VISE_ERR_INTERNAL;
    if (value) *value = call.returns[0];
    return VISE_OK;
}

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static vise_status_t read_money(const pm_shop *shop, pm_ped ped, int32_t *out)
{
    const uint64_t args[] = {ped.low, ped.high};
    uint64_t value;
    vise_status_t status = invoke(shop, MONEY, args, COUNT(args), &value);
    if (status != VISE_OK) return status;
    if (value > INT32_MAX) return VISE_ERR_UNAVAILABLE;
    *out = (int32_t)value;
    return VISE_OK;
}

vise_status_t pm_shop_ped_money(const pm_shop *shop, int32_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    vise_status_t status = pm_shop_ready(shop, PM_READ_MONEY);
    if (status != VISE_OK) return status;
    pm_ped ped;
    status = pm_player_ped_id(shop->api, &ped);
    if (status != VISE_OK) return status;
    return read_money(shop, ped, out);
}

vise_status_t pm_shop_set_ped_money(const pm_shop *shop, int32_t expected, int32_t amount)
{
    if (expected < 0 || amount < 0) return VISE_ERR_INVALID_ARG;
    vise_status_t status = pm_shop_ready(shop, PM_WRITE_MONEY);
    if (status != VISE_OK) return status;
    pm_ped ped, current;
    status = pm_player_ped_id(shop->api, &ped);
    if (status != VISE_OK) return status;
    int32_t balance;
    status = read_money(shop, ped, &balance);
    if (status != VISE_OK) return status;
    if (balance != expected) return VISE_ERR_UNAVAILABLE;
    if (balance == amount) return VISE_OK;

    /* A void reply is not confirmation. Never retry or issue a refund. */
    const uint64_t args[] = {ped.low, ped.high, (uint32_t)amount};
    status = invoke(shop, SET_MONEY, args, COUNT(args), NULL);
    if (status != VISE_OK) return status;
    status = pm_player_ped_id(shop->api, &current);
    if (status != VISE_OK) return status;
    if (current.low != ped.low || current.high != ped.high) return VISE_ERR_UNAVAILABLE;
    status = read_money(shop, current, &balance);
    if (status != VISE_OK) return status;
    return balance == amount ? VISE_OK : VISE_ERR_UNAVAILABLE;
}

/* Inventory is reacquired for every query, never cached across ticks. */
static vise_status_t current_inventory(const pm_shop *shop, pm_feature feature, uint32_t *id)
{
    vise_status_t status = pm_shop_ready(shop, feature);
    if (status != VISE_OK) return status;
    pm_ped ped;
    status = pm_player_ped_id(shop->api, &ped);
    if (status != VISE_OK) return status;
    const uint64_t args[] = {ped.low, ped.high};
    uint64_t value;
    status = invoke(shop, INVENTORY, args, COUNT(args), &value);
    if (status != VISE_OK) return status;
    /* The PS5 relay returned 0xffffffffc0000003. Accept only canonical
     * zero/sign extension of a 32-bit ID, not arbitrary high bits. */
    uint32_t low = (uint32_t)value;
    uint64_t sign_extended = (uint64_t)low | (UINT64_MAX << 32);
    if (!low || low == UINT32_MAX ||
        (value != low && (low <= INT32_MAX || value != sign_extended)))
        return VISE_ERR_UNAVAILABLE;
    *id = low;
    return VISE_OK;
}

vise_status_t pm_shop_inventory_id(const pm_shop *shop, uint32_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    return current_inventory(shop, PM_INVENTORY_ID, out);
}

vise_status_t pm_shop_item_count(const pm_shop *shop, uint32_t item, int64_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    if (!item) return VISE_ERR_INVALID_ARG;
    uint32_t id;
    vise_status_t status = current_inventory(shop, PM_COUNT_ITEM, &id);
    if (status != VISE_OK) return status;
    const uint64_t args[] = {id, item, 0};
    uint64_t value;
    status = invoke(shop, COUNT_ITEM, args, COUNT(args), &value);
    if (status != VISE_OK) return status;
    if (value > INT64_MAX) return VISE_ERR_UNAVAILABLE;
    *out = (int64_t)value;
    return VISE_OK;
}

/* Host hypotheses from v7 shop.rs:219-249, 869-874. Each synchronous
 * pointer sees an aligned, private buffer with four guard words on both sides. */
#define GUARDED(name, n) _Alignas(16) uint32_t name[(n) + 8]
#define DATA(name) ((name) + 4)
#define ADDRESS(name) ((uintptr_t)DATA(name))
#define INIT(name) memset(name, 0xff, sizeof(name))
#define INTACT(name) intact(name, COUNT(name))

static int intact(const uint32_t *buf, size_t size)
{
    for (size_t i = 0; i < 4; ++i)
        if (buf[i] != UINT32_MAX || buf[size - 4 + i] != UINT32_MAX) return 0;
    return 1;
}

static int guid_valid(const uint32_t *words)
{
    return words[0] == 0x80000000 && words[1] != UINT32_MAX &&
           words[2] != UINT32_MAX && words[3] != UINT32_MAX && (words[2] || words[3]);
}

static vise_status_t check_owner(const pm_shop *shop, pm_feature feature, pm_guid guid)
{
    if (!guid.inventory || !guid_valid(guid.words)) return VISE_ERR_INVALID_ARG;
    uint32_t id;
    vise_status_t status = current_inventory(shop, feature, &id);
    if (status != VISE_OK) return status;
    return id == guid.inventory ? VISE_OK : VISE_ERR_UNAVAILABLE;
}

/* The extra words are zero padding, not a second output. */
static void key_init(uint32_t *key, pm_guid guid)
{
    memcpy(key, guid.words, sizeof guid.words);
    memset(key + 4, 0, 12 * sizeof *key);
}

static int key_unchanged(const uint32_t *key, pm_guid guid)
{
    for (unsigned i = 4; i < 16; ++i) if (key[i]) return 0;
    return !memcmp(key, guid.words, sizeof guid.words);
}

vise_status_t pm_shop_guid_count(const pm_shop *shop, pm_guid guid, int64_t *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = 0;
    vise_status_t status = check_owner(shop, PM_COUNT_GUID, guid);
    if (status != VISE_OK) return status;
    GUARDED(key, 16);
    INIT(key);
    key_init(DATA(key), guid);
    const uint64_t args[] = {guid.inventory, ADDRESS(key), 0};
    uint64_t value;
    status = invoke(shop, COUNT_GUID, args, COUNT(args), &value);
    if (!INTACT(key) || !key_unchanged(DATA(key), guid)) return VISE_ERR_INTERNAL;
    if (status != VISE_OK) return status;
    if (value > INT64_MAX) return VISE_ERR_UNAVAILABLE;
    *out = (int64_t)value;
    return VISE_OK;
}

static vise_status_t record_query(const pm_shop *shop, pm_feature feature, pm_guid owner,
                                  uint32_t item_or_index, uint32_t slot, pm_guid *found, pm_item *out)
{
    vise_status_t status = check_owner(shop, feature, owner);
    if (status != VISE_OK) return status;
    GUARDED(key, 16);
    GUARDED(record, 64);
    INIT(key);
    INIT(record);
    key_init(DATA(key), owner);
    uint64_t ok;
    if (feature == PM_FIND_GUID) {
        const uint64_t args[] = {owner.inventory, ADDRESS(key), item_or_index, slot, ADDRESS(record)};
        status = invoke(shop, FIND_GUID, args, COUNT(args), &ok);
    } else if (feature == PM_GET_CHILD) {
        const uint64_t args[] = {owner.inventory, ADDRESS(key), item_or_index, ADDRESS(record)};
        status = invoke(shop, CHILD, args, COUNT(args), &ok);
    } else {
        const uint64_t args[] = {owner.inventory, ADDRESS(key), ADDRESS(record), 0};
        status = invoke(shop, GET_ITEM, args, COUNT(args), &ok);
    }
    if (!INTACT(key) || !INTACT(record) || !key_unchanged(DATA(key), owner)) return VISE_ERR_INTERNAL;
    if (status != VISE_OK) return status;
    if (!(uint8_t)ok) return VISE_ERR_NOT_FOUND;
    const uint32_t *r = DATA(record);
    if ((uint8_t)ok != 1 || !guid_valid(r)) return VISE_ERR_UNAVAILABLE;
    pm_guid guid = {owner.inventory, {r[0], r[1], r[2], r[3]}};
    if (found) {
        *found = guid;
        return VISE_OK;
    }
    if (!r[4] || r[4] == UINT32_MAX || r[9] == UINT32_MAX || r[12] == UINT32_MAX ||
        r[13] > INT32_MAX) return VISE_ERR_UNAVAILABLE;
    pm_guid parent = {0};
    if (r[5] || r[6] || r[7] || r[8]) {
        if (!guid_valid(r + 5)) return VISE_ERR_UNAVAILABLE;
        parent = (pm_guid){owner.inventory, {r[5], r[6], r[7], r[8]}};
    }
    const uint32_t *match = feature == PM_GET_CHILD ? parent.words : guid.words;
    if (memcmp(match, owner.words, sizeof owner.words)) return VISE_ERR_UNAVAILABLE;
    *out = (pm_item){guid, parent, r[4], r[9], (int64_t)r[13] << 32 | r[12]};
    return VISE_OK;
}

vise_status_t pm_shop_guid_from_item(const pm_shop *shop, pm_guid parent, uint32_t item,
                                     uint32_t slot, pm_guid *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = (pm_guid){0};
    if (!item || !slot) return VISE_ERR_INVALID_ARG;
    return record_query(shop, PM_FIND_GUID, parent, item, slot, out, NULL);
}

vise_status_t pm_shop_item(const pm_shop *shop, pm_guid guid, pm_item *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = (pm_item){0};
    return record_query(shop, PM_GET_ITEM, guid, 0, 0, NULL, out);
}

vise_status_t pm_shop_child(const pm_shop *shop, pm_guid parent, uint32_t index, pm_item *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = (pm_item){0};
    if (index >= 1024) return VISE_ERR_INVALID_ARG;
    return record_query(shop, PM_GET_CHILD, parent, index, 0, NULL, out);
}

static int coord(float x)
{
    return x >= -50000.0f && x <= 50000.0f;
}

static uint32_t bits(float x)
{
    uint32_t word;
    memcpy(&word, &x, sizeof word);
    return word;
}

static pm_point point(const uint32_t *words)
{
    float f[3];
    memcpy(f, words, sizeof f);
    return (pm_point){f[0], f[1], f[2]};
}

vise_status_t pm_shop_ground_la(const pm_shop *shop, pm_point top, float bottom_z, pm_ray_hit *out)
{
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = (pm_ray_hit){0};
    if (!coord(top.x) || !coord(top.y) || !coord(top.z) || !coord(bottom_z) || top.z <= bottom_z)
        return VISE_ERR_INVALID_ARG;
    vise_status_t status = pm_shop_ready(shop, PM_GROUND_LA);
    if (status != VISE_OK) return status;

    /* v7 shopair.rs:478-495, no ignored entity. Never place anything. */
    uint64_t xy = bits(top.x) | (uint64_t)bits(top.y) << 32;
    const uint64_t cast[] = {xy, bits(top.z), xy, bits(bottom_z), 1 | 16, 0, 0, 0};
    uint64_t ray;
    status = invoke(shop, LOS, cast, COUNT(cast), &ray);
    if (status != VISE_OK) return status;
    if (!ray || ray >= UINT32_MAX) return VISE_ERR_UNAVAILABLE;

    GUARDED(hit, 8);
    GUARDED(end, 8);
    GUARDED(normal, 8);
    GUARDED(entity, 8);
    INIT(hit);
    INIT(end);
    INIT(normal);
    INIT(entity);
    const uint64_t result[] = {ray, ADDRESS(hit), ADDRESS(end), ADDRESS(normal), ADDRESS(entity), 0};
    uint64_t state;
    status = invoke(shop, RESULT, result, COUNT(result), &state);
    if (!INTACT(hit) || !INTACT(end) || !INTACT(normal) || !INTACT(entity)) return VISE_ERR_INTERNAL;
    if (status != VISE_OK) return status;
    if (state != 2 || *DATA(hit) > 1) return VISE_ERR_UNAVAILABLE;
    if (!*DATA(hit)) return VISE_ERR_NOT_FOUND;
    pm_point p = point(DATA(end)), n = point(DATA(normal));
    float length2 = n.x * n.x + n.y * n.y + n.z * n.z;
    if (!(p.x >= top.x - 0.01f && p.x <= top.x + 0.01f &&
          p.y >= top.y - 0.01f && p.y <= top.y + 0.01f &&
          p.z >= bottom_z && p.z <= top.z && length2 >= 0.98f && length2 <= 1.02f))
        return VISE_ERR_UNAVAILABLE;
    *out = (pm_ray_hit){p, n};
    return VISE_OK;
}
