/* Only this host fixture opts in. Table metadata is never executed. */
#include "shop.h"
#include "ol_vise_glue.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

#define PED UINT64_C(0x6471F11FF69D8A77)
#define GET_MONEY UINT64_C(0x45784518C096EBA4)
#define SET_MONEY UINT64_C(0x797B3E4A563769F1)
#define INVENTORY UINT64_C(0x5C09919CEC2DCB5D)
#define COUNT_ITEM UINT64_C(0x0368842118780FA2)
#define FIND UINT64_C(0xE7A37576779202C1)
#define GET_ITEM UINT64_C(0x3B546F7668FF1710)
#define CHILD UINT64_C(0xD4C7C4BB3265B7A0)
#define COUNT_GUID UINT64_C(0xFDC7DDEE3681F2DC)
#define LOS UINT64_C(0x5CE1AA79C886F927)
#define RESULT UINT64_C(0xAEF704E212175383)
#define ID UINT32_C(0xc0000003)
#define ITEM UINT32_C(0xe0012345)
#define LOW UINT64_C(0x1234567887654321)
#define HIGH UINT64_C(0xfedcba9876543210)

static const pm_guid parent = {ID, {0x80000000, 0, 3, 5}};
static const pm_guid child = {ID, {0x80000000, 0, 3, 6}};
static enum { GOOD, MISS, EMPTY, WRONG, DAMAGED, DIRTY_KEY, PARTIAL, BAD_NORMAL, ZERO_NORMAL } fault;

static uint32_t *buffer(uint64_t slot)
{
    assert(slot && !(slot & 15));
    return (uint32_t *)(uintptr_t)slot;
}

static void inventory_spy(uint64_t hash, vise_native_ctx_v1 *c)
{
    const uint64_t *a = c->args;
    assert(a[0] == ID);
    uint32_t *key = buffer(a[1]);
    const pm_guid *wanted = (hash == FIND || hash == CHILD) ? &parent : &child;
    assert(!memcmp(key, wanted->words, sizeof wanted->words));
    for (unsigned i = 4; i < 16; ++i) assert(!key[i]);
    if (fault == DIRTY_KEY) ++key[3];
    if (hash == COUNT_GUID) {
        assert(c->arg_count == 3 && !a[2]);
        c->returns[0] = 9;
        return;
    }
    if (hash == FIND) assert(c->arg_count == 5 && a[2] == ITEM && a[3] == 42);
    if (hash == GET_ITEM) assert(c->arg_count == 4 && !a[3]);
    if (hash == CHILD) assert(c->arg_count == 4 && a[2] == 1023);
    uint32_t *record = buffer(a[hash == FIND ? 4 : hash == CHILD ? 3 : 2]);
    assert(key != record);
    c->returns[0] = fault != MISS;
    if (fault == EMPTY) return;
    memcpy(record, child.words, sizeof child.words);
    if (fault == DAMAGED) record[64] = 0; /* inside the trailing guard */
    if (hash == FIND || fault == PARTIAL) return;
    record[4] = ITEM;
    memcpy(record + 5, parent.words, sizeof parent.words);
    record[9] = 42;
    record[12] = 7;
    record[13] = 1;
    if (fault == WRONG) ++record[hash == CHILD ? 8 : 3];
}

static const pm_point top = {1, -2, 8};
static uint64_t ray = 15, ray_status = 2;

static void ray_spy(uint64_t hash, vise_native_ctx_v1 *c)
{
    const uint64_t *a = c->args;
    if (hash == LOS) {
        assert(c->arg_count == 8);
        assert(a[0] == UINT64_C(0xc00000003f800000) && a[2] == a[0]);
        assert(a[1] == 0x41000000 && a[3] == 0xc0800000);
        assert(a[4] == 17 && !a[5] && !a[6] && !a[7]);
        c->returns[0] = ray;
        return;
    }
    assert(c->arg_count == 6 && a[0] == ray && !a[5]);
    for (unsigned i = 1; i < 5; ++i) {
        assert(buffer(a[i]));
        for (unsigned j = 1; j < i; ++j) assert(a[i] != a[j]);
    }
    c->returns[0] = ray_status;
    if (fault == EMPTY) return;
    *buffer(a[1]) = fault != MISS;
    float pos[3] = {1, -2, 3}, normal[3] = {0, 0.6f, 0.8f};
    if (fault == WRONG) pos[2] = 9;
    if (fault == BAD_NORMAL) normal[1] = NAN;
    if (fault == ZERO_NORMAL) normal[1] = normal[2] = 0;
    memcpy(buffer(a[2]), pos, sizeof pos);
    if (fault != PARTIAL) memcpy(buffer(a[3]), normal, sizeof normal);
    if (fault == DAMAGED) buffer(a[4])[8] = 0;
}

static uint64_t inventory = ID;
static uint64_t quantity = UINT64_C(0x100000007);
static unsigned calls, writes;
static uint64_t balance = 87;
static unsigned width = 4;
static int corrupt_shape;
static int deny_write, ignore_write, lose_cap;
static unsigned ped_reads;
static int change_ped;
static unsigned fail_at;

static int32_t capability(void *ud, const char *name, size_t len)
{
    (void)ud;
    if (lose_cap && calls >= (unsigned)lose_cap) return 0;
    return (len == 7 && !memcmp(name, "natives", 7)) ||
           (len == 11 && !memcmp(name, "script_tick", 11));
}

static vise_status_t spy(void *ud, uint64_t hash, vise_native_ctx_v1 *c)
{
    (void)ud;
    ++calls;
    assert(c->size == sizeof *c && !c->flags && !c->return_count && c->arg_count <= 8);
    for (unsigned i = c->arg_count; i < VISE_NATIVE_MAX_ARGS; ++i) assert(!c->args[i]);
    for (unsigned i = 0; i < VISE_NATIVE_MAX_RETURNS; ++i) assert(!c->returns[i]);
    if (calls == fail_at) return VISE_ERR_UNAVAILABLE;
    c->return_count = hash == PED ? 4 : width;
    if (hash == LOS || hash == RESULT) {
        ray_spy(hash, c);
    } else if (hash == PED) {
        assert(!c->arg_count);
        ++ped_reads;
        c->returns[0] = (change_ped && ped_reads > 1) ? 1 : LOW;
        c->returns[1] = HIGH;
    } else if (hash == GET_MONEY) {
        assert(c->arg_count == 2 && c->args[0] == LOW && c->args[1] == HIGH);
        c->returns[0] = balance;
        if (corrupt_shape) ++c->arg_count;
    } else if (hash == INVENTORY) {
        assert(c->arg_count == 2 && c->args[0] == LOW && c->args[1] == HIGH);
        c->returns[0] = inventory;
    } else if (hash == FIND || hash == CHILD || hash == GET_ITEM || hash == COUNT_GUID) {
        inventory_spy(hash, c);
    } else if (hash == COUNT_ITEM) {
        assert(c->arg_count == 3 && c->args[0] == ID && c->args[1] == ITEM && !c->args[2]);
        c->returns[0] = quantity;
    } else {
        assert(hash == SET_MONEY && c->arg_count == 3);
        assert(c->args[0] == LOW && c->args[1] == HIGH && c->args[2] == 63);
        ++writes;
        if (deny_write) return VISE_ERR_INTERNAL;
        if (!ignore_write) balance = c->args[2];
        c->return_count = 0;
    }
    return VISE_OK;
}

#if PM_SHOP_HOST_TEST
static void test_gates(pm_shop shop)
{
    calls = 0;
    int32_t money = 11;
    assert(pm_shop_ped_money(NULL, &money) == VISE_ERR_INVALID_ARG && !money);
    assert(pm_shop_ped_money(&shop, NULL) == VISE_ERR_INVALID_ARG);
    assert(pm_shop_ready(&shop, 0) == VISE_ERR_INVALID_ARG);
    assert(pm_shop_ready(&shop, PM_READ_MONEY | PM_WRITE_MONEY) == VISE_ERR_INVALID_ARG);
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_NOT_SUPPORTED);
    shop.enabled = PM_WRITE_MONEY;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_NOT_SUPPORTED);
    shop.enabled = UINT32_MAX;
    assert(pm_shop_ready(&shop, 1u << 24) == VISE_ERR_NOT_SUPPORTED);
    vise_host_api_v1 api = *shop.api;
    const vise_host_api_v1 *original = shop.api;
    shop.api = &api;
    api.abi_minor--;
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_ABI_MISMATCH);
    api.abi_minor++;
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_NOT_SUPPORTED && !calls);
    api.ctx = NULL;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_UNAVAILABLE);
    shop.api = original;
    ps5_ol_native_entry_t pair[] = {{GET_MONEY, 0x7035a50}, {PED, 0x707c1d0}};
    shop.bindings = (ps5_ol_table_t){pair, 2};
    assert(pm_shop_ready(&shop, PM_READ_MONEY) == VISE_OK);
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_NOT_FOUND);
    pair[0].handler = 0;
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_NOT_FOUND);
    pair[0].handler = 0x7036a10;
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_NOT_FOUND);
    assert(!calls);
    puts("OK: independent requests, exact metadata, bad ABI and missing capability");
}

static void test_money(pm_shop shop)
{
    shop.enabled |= PM_WRITE_MONEY;
    int32_t money = 99;
    balance = UINT64_MAX;
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_UNAVAILABLE && !money);
    balance = 0;
    assert(pm_shop_ped_money(&shop, &money) == VISE_OK && !money);
    balance = 87;
    width = 5;
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_INTERNAL && !money);
    width = 0;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_INTERNAL && !writes);
    width = 4;
    corrupt_shape = 1;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_INTERNAL && !writes);
    corrupt_shape = 0;
    calls = 0;
    assert(pm_shop_set_ped_money(&shop, 87, -1) == VISE_ERR_INVALID_ARG && !calls);
    assert(pm_shop_set_ped_money(&shop, 86, 63) == VISE_ERR_UNAVAILABLE && !writes);
    assert(pm_shop_set_ped_money(&shop, 87, 87) == VISE_OK && !writes);
    calls = 0;
    lose_cap = 2;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_UNAVAILABLE && !writes && calls == 2);
    lose_cap = 0;
    deny_write = 1;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_INTERNAL && writes == 1);
    deny_write = 0;
    ignore_write = 1;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_UNAVAILABLE && writes == 2);
    ignore_write = 0;
    ped_reads = 0;
    change_ped = 1;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_UNAVAILABLE && writes == 3);
    change_ped = 0;
    balance = 87;
    calls = 0;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_OK && balance == 63 && writes == 4 && calls == 5);
    puts("OK: spy-only setter, compare, lost capability, no retries, ped and amount readback");
}

static void test_inventory(pm_shop shop)
{
    calls = 0;
    uint32_t id = 42;
    int64_t count = 42;
    assert(pm_shop_inventory_id(&shop, &id) == VISE_ERR_NOT_SUPPORTED && !id && !calls);
    shop.enabled = PM_INVENTORY_ID;
    assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_ERR_NOT_SUPPORTED && !count && !calls);
    assert(pm_shop_inventory_id(&shop, &id) == VISE_OK && id == ID && calls == 2);
    /* The menu returned a sign-extended ID. The next operation takes a u32. */
    inventory = UINT64_C(0xffffffffc0000003);
    assert(pm_shop_inventory_id(&shop, &id) == VISE_OK && id == ID);
    shop.enabled = PM_COUNT_ITEM;
    calls = 0;
    assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_OK && calls == 3);
    const uint64_t invalid[] = {
        UINT64_MAX, UINT64_C(0xffffffff00000000), UINT64_C(0xffffffff7fffffff),
        UINT64_C(0x00000001c0000003), UINT64_C(0xfffffffe80000000)
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        inventory = invalid[i];
        calls = 0;
        count = 42;
        assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_ERR_UNAVAILABLE && !count && calls == 2);
    }
    inventory = ID;
    calls = 0;
    assert(pm_shop_item_count(&shop, 0, &count) == VISE_ERR_INVALID_ARG && !calls);
    assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_OK && count == INT64_C(0x100000007) && calls == 3);
    quantity = UINT64_MAX;
    assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_ERR_UNAVAILABLE && !count);
    quantity = 0;
    assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_OK && !count);
    calls = 0;
    inventory = UINT32_MAX;
    assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_ERR_UNAVAILABLE && !count && calls == 2);
    inventory = 0;
    shop.enabled = PM_INVENTORY_ID;
    assert(pm_shop_inventory_id(&shop, &id) == VISE_ERR_UNAVAILABLE && !id);
    inventory = ID;
    puts("OK: independent inventory ID and full-width item count, invalid ID stops traversal");
}

static void test_records(pm_shop shop)
{
    shop.enabled = PM_FIND_GUID | PM_GET_ITEM | PM_GET_CHILD | PM_COUNT_GUID;
    pm_item item;
    int64_t count;
    pm_guid guid;
    calls = 0;
    assert(pm_shop_child(&shop, parent, 1024, &item) == VISE_ERR_INVALID_ARG && !calls);
    assert(pm_shop_item(&shop, (pm_guid){0}, &item) == VISE_ERR_INVALID_ARG && !calls);
    inventory = ID - 1;
    assert(pm_shop_item(&shop, child, &item) == VISE_ERR_UNAVAILABLE && calls == 2);
    inventory = ID;
    assert(pm_shop_guid_from_item(&shop, parent, ITEM, 42, &guid) == VISE_OK);
    assert(guid.inventory == ID && !memcmp(guid.words, child.words, sizeof guid.words));
    assert(pm_shop_guid_count(&shop, guid, &count) == VISE_OK && count == 9);
    assert(pm_shop_item(&shop, guid, &item) == VISE_OK && item.id == ITEM && item.slot == 42);
    assert(item.count == INT64_C(0x100000007) && item.guid.inventory == ID);
    assert(pm_shop_child(&shop, parent, 1023, &item) == VISE_OK && item.parent.words[3] == 5);
    fault = MISS;
    assert(pm_shop_guid_from_item(&shop, parent, ITEM, 42, &guid) == VISE_ERR_NOT_FOUND && !guid.inventory);
    fault = WRONG;
    assert(pm_shop_child(&shop, parent, 1023, &item) == VISE_ERR_UNAVAILABLE && !item.id);
    assert(pm_shop_item(&shop, child, &item) == VISE_ERR_UNAVAILABLE && !item.guid.inventory);
    fault = EMPTY;
    assert(pm_shop_guid_from_item(&shop, parent, ITEM, 42, &guid) == VISE_ERR_UNAVAILABLE);
    fault = PARTIAL;
    assert(pm_shop_item(&shop, child, &item) == VISE_ERR_UNAVAILABLE);
    fault = DIRTY_KEY;
    assert(pm_shop_guid_count(&shop, child, &count) == VISE_ERR_INTERNAL && !count);
    fault = DAMAGED;
    assert(pm_shop_item(&shop, child, &item) == VISE_ERR_INTERNAL && !item.id);
    fault = GOOD;
    puts("OK: bounded GUID, item and child reads; mismatch, partial output and canaries");
}

static void test_ground(pm_shop shop)
{
    pm_ray_hit hit;
    calls = 0;
    uint64_t unused;
    assert(!ps5_ol_table_lookup(&shop.bindings, UINT64_C(0x9CE61954D5D63565), &unused));
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_NOT_SUPPORTED && !calls);
    shop.enabled = PM_GROUND_LA;
    assert(pm_shop_ground_la(&shop, top, 8, &hit) == VISE_ERR_INVALID_ARG);
    assert(pm_shop_ground_la(&shop, top, NAN, &hit) == VISE_ERR_INVALID_ARG);
    assert(pm_shop_ground_la(&shop, (pm_point){INFINITY, 0, 1}, -4, &hit) == VISE_ERR_INVALID_ARG);
    ps5_ol_native_entry_t only = {LOS, 0x70d06f0};
    shop.bindings = (ps5_ol_table_t){&only, 1};
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_NOT_FOUND && !calls);
    shop.bindings = ol_native_table;
    ray = UINT32_MAX;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE && calls == 1);
    ray = 15;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_OK && calls == 3);
    assert(hit.point.z == 3 && hit.normal.y == 0.6f && hit.normal.z == 0.8f);
    ray_status = 1;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE && !hit.point.z);
    ray_status = 2;
    fault = MISS;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_NOT_FOUND && !hit.normal.z);
    fault = DAMAGED;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_INTERNAL);
    fault = WRONG;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE);
    fault = EMPTY;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE);
    fault = PARTIAL;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE);
    fault = ZERO_NORMAL;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE);
    fault = BAD_NORMAL;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE);
    fault = GOOD;
    fail_at = calls + 2;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_UNAVAILABLE && calls == fail_at);
    puts("OK: independent downward LOS, 8+6 slots, completion, hit, bounds and normal");
}
#endif

static void VISE_CALL on_tick(void *user, double dt)
{
    (void)dt;
    pm_shop shop = {.api = user, .bindings = ol_native_table};
    int32_t money = 11;
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_NOT_SUPPORTED && !money && !calls);
    shop.enabled = PM_READ_MONEY;
#if PM_SHOP_HOST_TEST
    assert(pm_shop_ready(&shop, PM_READ_MONEY) == VISE_OK && !calls);
    assert(pm_shop_ped_money(&shop, &money) == VISE_OK && money == 87 && calls == 2);
    puts("OK: mapped ped-money probe, exact pair and zero padding");
    test_gates(shop);
    test_money(shop);
    test_inventory(shop);
    test_records(shop);
    test_ground(shop);
#else
    assert(pm_shop_ped_money(&shop, &money) == VISE_ERR_NOT_SUPPORTED && !money && !calls);
    shop.enabled = UINT32_MAX;
    assert(pm_shop_set_ped_money(&shop, 87, 63) == VISE_ERR_NOT_SUPPORTED && !calls);
    uint32_t id = 1;
    int64_t count = 1;
    assert(pm_shop_inventory_id(&shop, &id) == VISE_ERR_NOT_SUPPORTED && !id && !calls);
    assert(pm_shop_item_count(&shop, ITEM, &count) == VISE_ERR_NOT_SUPPORTED && !count && !calls);
    pm_item item;
    pm_guid guid;
    assert(pm_shop_guid_from_item(&shop, parent, ITEM, 42, &guid) == VISE_ERR_NOT_SUPPORTED);
    assert(pm_shop_item(&shop, child, &item) == VISE_ERR_NOT_SUPPORTED);
    assert(pm_shop_child(&shop, parent, 1023, &item) == VISE_ERR_NOT_SUPPORTED);
    assert(pm_shop_guid_count(&shop, child, &count) == VISE_ERR_NOT_SUPPORTED && !calls);
    pm_ray_hit hit;
    assert(pm_shop_ground_la(&shop, top, -4, &hit) == VISE_ERR_NOT_SUPPORTED && !calls);
    puts("OK: no production gate open");
#endif
}

#if PM_SHOP_HOST_TEST
/* Link-time fixture identity, not a way to turn on a game backend. */
const vise_host_api_v1 *pm_shop_test_api;
#endif

int main(void)
{
    ps5_vise_backend_t backend = {.invoke_native = spy, .has_capability = capability};
    ps5_vise_host_t host;
    ps5_vise_host_init(&host, &backend);
#if PM_SHOP_HOST_TEST
    pm_shop_test_api = &host.api;
#endif
    vise_handle_t tick;
    assert(host.api.register_tick(host.api.ctx, on_tick, &host.api, &tick) == VISE_OK);
    ps5_vise_host_run_ticks(&host, 0.016);
    assert(host.api.unregister_tick(host.api.ctx, tick) == VISE_OK);
    unsigned before = calls;
    ps5_vise_host_run_ticks(&host, 0.016);
    assert(calls == before);
    return 0;
}
