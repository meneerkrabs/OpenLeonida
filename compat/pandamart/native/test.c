/* Host only: never put a platform address in the lookup table. */
#include "player.h"
#include "checked.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define PED_HASH UINT64_C(0x6471F11FF69D8A77)
#define FIRST UINT64_C(0xfedcba9876543210)
#define SECOND UINT64_C(0x0123456789abcdef)

static unsigned calls;
static int32_t capability(void *ud, const char *name, size_t len)
{
    (void)ud;
    return (len == 7 && !memcmp(name, "natives", len)) ||
           (len == 11 && !memcmp(name, "script_tick", len));
}

static int send_spy(void *ud, uint64_t handler, const uint64_t *slots,
                    uint32_t count, uint64_t *lanes)
{
    (void)ud;
    assert(handler == 42 && count == 0);
    for (unsigned i = 0; i < PS5_OL_MAX_SLOTS; ++i) assert(!slots[i]);
    ++calls;
    lanes[0] = FIRST;
    lanes[1] = SECOND;
    lanes[2] = lanes[3] = UINT64_MAX;
    return 1;
}

static void VISE_CALL on_tick(void *user, double dt)
{
    (void)dt;
    pm_ped ped = {0};
    assert(pm_player_ped_id(user, &ped) == VISE_OK);
    assert(ped.low == FIRST && ped.high == SECOND);
}

static void refused(const vise_host_api_v1 *api, vise_status_t expected)
{
    pm_ped ped = {FIRST, SECOND};
    assert(pm_player_ped_id(api, &ped) == expected);
    assert(!ped.low && !ped.high);
}

/* script_tick is present; only the second query can fail. */
static vise_status_t VISE_CALL tick_only(void *ctx, vise_str_view_t name, int32_t *present)
{
    assert(ctx && present);
    *present = name.len == 11 && !memcmp(name.data, "script_tick", name.len);
    return VISE_OK;
}

static vise_status_t VISE_CALL unavailable(void *ctx, vise_str_view_t name, int32_t *present)
{
    (void)ctx;
    (void)name;
    *present = 1;
    return VISE_ERR_INTERNAL;
}

static uint32_t reply_count;
static pm_ped reply;
static vise_status_t reply_status;

static vise_status_t VISE_CALL invoke_spy(void *ctx, uint64_t hash, vise_native_ctx_v1 *call)
{
    assert(ctx && hash == PED_HASH && call->size == sizeof *call);
    assert(!call->arg_count && !call->return_count && !call->flags);
    for (unsigned i = 0; i < VISE_NATIVE_MAX_ARGS; ++i) assert(!call->args[i]);
    for (unsigned i = 0; i < VISE_NATIVE_MAX_RETURNS; ++i) assert(!call->returns[i]);
    call->return_count = reply_count;
    call->returns[0] = reply.low;
    call->returns[1] = reply.high;
    return reply_status;
}

static void test_replies(vise_host_api_v1 api)
{
    api.invoke_native = invoke_spy;
    reply = (pm_ped){FIRST, SECOND};
    reply_count = 1;
    refused(&api, VISE_ERR_INTERNAL);
    reply_count = VISE_NATIVE_MAX_RETURNS + 1;
    refused(&api, VISE_ERR_INTERNAL);
    reply_count = 2;
    reply_status = VISE_ERR_NOT_SUPPORTED;
    refused(&api, VISE_ERR_NOT_SUPPORTED);
    reply_status = VISE_OK;
    reply = (pm_ped){0};
    refused(&api, VISE_ERR_UNAVAILABLE);
    reply.high = UINT64_MAX;
    refused(&api, VISE_ERR_UNAVAILABLE);
    reply.low = UINT32_MAX;
    reply.high = SECOND;
    refused(&api, VISE_ERR_UNAVAILABLE);
    reply.low = 0;
    pm_ped ped;
    assert(pm_player_ped_id(&api, &ped) == VISE_OK && !ped.low && ped.high == SECOND);
    puts("OK: exact call shape, short/overlong responses, error and zero pair");
}

int main(void)
{
    const ps5_ol_native_entry_t entry = {PED_HASH, 42};
    ps5_ol_table_t table = {&entry, 1};
    ps5_ol_backend_config_t cfg = {.ud = &table, .lookup = ps5_ol_table_lookup,
                                   .send = send_spy, .has_capability = capability};
    ps5_ol_backend_t backend;
    ps5_vise_host_t host;
    ps5_ol_backend_init(&backend, &cfg);
    ps5_vise_host_init(&host, ps5_ol_backend_base(&backend));
    vise_handle_t tick;
    assert(host.api.register_tick(host.api.ctx, on_tick, &host.api, &tick) == VISE_OK);
    assert(calls == 0);
    ps5_vise_host_run_ticks(&host, 0.016);
    assert(calls == 1 && backend.stats.ok == 1);
    assert(host.api.unregister_tick(host.api.ctx, tick) == VISE_OK);
    ps5_vise_host_run_ticks(&host, 0.016);
    assert(calls == 1);
    puts("OK: player only, no CORE dependency or calls after unregister");
    table.count = 0;
    refused(&host.api, VISE_ERR_NOT_FOUND);
    table.count = 1;
    assert(calls == 1 && backend.stats.not_found == 1);
    backend.cfg.has_capability = NULL; /* default backend has natives but no script_tick */
    refused(&host.api, VISE_ERR_UNAVAILABLE);
    backend.cfg.has_capability = capability;
    vise_host_api_v1 copy = host.api;
    copy.abi_major++;
    refused(&copy, VISE_ERR_ABI_MISMATCH);
    copy = host.api;
    copy.size = offsetof(vise_host_api_v1, invoke_native);
    refused(&copy, VISE_ERR_ABI_MISMATCH);
    copy = host.api;
    copy.invoke_native = NULL;
    refused(&copy, VISE_ERR_UNAVAILABLE);
    copy = host.api;
    copy.query_capability = NULL;
    refused(&copy, VISE_ERR_UNAVAILABLE);
    copy.query_capability = tick_only;
    refused(&copy, VISE_ERR_UNAVAILABLE);
    copy.query_capability = unavailable;
    refused(&copy, VISE_ERR_INTERNAL);
    copy = host.api;
    copy.ctx = NULL;
    refused(&copy, VISE_ERR_UNAVAILABLE);
    refused(NULL, VISE_ERR_INVALID_ARG);
    assert(pm_player_ped_id(&host.api, NULL) == VISE_ERR_INVALID_ARG);
    assert(calls == 1 && backend.stats.calls == 2);
    puts("OK: ABI, capability, missing hash and stale handle checks");
    test_replies(host.api);
    assert(pm_native_ready(&host.api, 8, 4) == VISE_OK);
    const size_t oversized[] = {9, 10, 12, 13, 14}; /* v7 move, grant, drive, driver, vehicle */
    for (size_t i = 0; i < sizeof oversized / sizeof oversized[0]; ++i)
        assert(pm_native_ready(&host.api, oversized[i], 1) == VISE_ERR_NOT_SUPPORTED);
    assert(pm_native_ready(&host.api, SIZE_MAX, 1) == VISE_ERR_NOT_SUPPORTED);
    assert(pm_native_ready(&host.api, 0, 5) == VISE_ERR_NOT_SUPPORTED);
    /* Also verify the actual backend refuses a too-wide call to a known hash. */
    vise_native_ctx_v1 wide = {.size = sizeof wide, .arg_count = 9};
    assert(host.api.invoke_native(host.api.ctx, PED_HASH, &wide) == VISE_ERR_NOT_SUPPORTED);
    assert(calls == 1 && backend.stats.rejected == 1);
    puts("OK: oversized calls rejected without transport");
    return 0;
}
