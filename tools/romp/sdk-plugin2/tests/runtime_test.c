#include "ps5_vise_host.h"
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); ++failures; } } while (0)

static int ticks_run = 0;
static char last_log[128];
static int native_calls = 0;

static void tick_cb(void *user, double dt)
{
    (void)dt;
    ticks_run += (int)(intptr_t)user;
}
static void log_cb(void *ud, vise_log_level_t level, const char *msg, size_t len)
{
    (void)ud; (void)level;
    size_t n = len < sizeof(last_log) - 1 ? len : sizeof(last_log) - 1;
    memcpy(last_log, msg, n); last_log[n] = 0;
}
static vise_status_t native_cb(void *ud, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    (void)ud; (void)hash; (void)ctx;
    ++native_calls;
    return VISE_OK;
}
static int32_t cap_cb(void *ud, const char *name, size_t len)
{
    (void)ud;
    if (len == 11 && strncmp(name, "script_tick", 11) == 0) return 1;
    if (len == 7 && strncmp(name, "natives", 7) == 0) return 1;
    return 0;
}

int main(void)
{
    ps5_vise_host_t h;
    ps5_vise_backend_t be = {0};
    be.log = log_cb; be.invoke_native = native_cb; be.has_capability = cap_cb;
    ps5_vise_host_init(&h, &be);
    CHECK(vise_host_compatible(&h.api), "api is compatible");

    vise_handle_t h1 = {0}, h2 = {0};
    CHECK(h.api.register_tick(h.api.ctx, tick_cb, (void *)1, &h1) == VISE_OK, "register tick 1");
    CHECK(h.api.register_tick(h.api.ctx, tick_cb, (void *)2, &h2) == VISE_OK, "register tick 2");
    CHECK(h1.id != 0 && h2.id != h1.id, "unieke handle-ids");
    ps5_vise_host_run_ticks(&h, 0.016);
    CHECK(ticks_run == 3, "beide ticks een keer, elk eigen userdata");
    CHECK(h.api.unregister_tick(h.api.ctx, h1) == VISE_OK, "unregister tick 1");
    ticks_run = 0;
    ps5_vise_host_run_ticks(&h, 0.016);
    CHECK(ticks_run == 2, "alleen tick 2 draait nog");

    int32_t present = 0;
    vise_str_view_t cap = {"script_tick", 11};
    CHECK(h.api.query_capability(h.api.ctx, cap, &present) == VISE_OK && present == 1, "script_tick capability");
    vise_str_view_t unknown = {"bestaat_niet", 12};
    CHECK(h.api.query_capability(h.api.ctx, unknown, &present) == VISE_OK && present == 0, "onbekende capability = 0");

    vise_str_view_t msg = {"hello", 5};
    h.api.log(h.api.ctx, VISE_LOG_INFO, msg);
    CHECK(strcmp(last_log, "hello") == 0, "log doorgegeven");

    vise_native_ctx_v1 nc;
    memset(&nc, 0, sizeof nc);
    nc.size = sizeof nc;
    CHECK(h.api.invoke_native(h.api.ctx, 0x1234, &nc) == VISE_OK && native_calls == 1, "native delegatie");
    CHECK(h.api.unregister_tick(h.api.ctx, h1) != VISE_OK, "dubbele unregister faalt netjes");

    h.be = NULL;
    CHECK(h.api.invoke_native(h.api.ctx, 0x1234, &nc) == VISE_ERR_UNAVAILABLE, "geen backend = unavailable");

    printf(failures == 0 ? "RUNTIME TESTS OK\n" : "%d RUNTIME TEST(S) MISLUKT\n", failures);
    return failures == 0 ? 0 : 1;
}
