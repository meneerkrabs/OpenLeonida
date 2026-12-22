#include "ps5_vise_backend_openleonida.h"
#include <stdio.h>
#include <string.h>

static int checks, failures;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { printf("FAIL: %s:%d: %s\n", __func__, __LINE__, #expr); ++failures; } \
} while (0)
#define RUN(test) do { \
    int before = failures; \
    test(); \
    if (before == failures) printf("ok  %s\n", #test); \
} while (0)

/* Echte hash-adresparen uit native_handlers.tsv, oplopend op hash. */
#define SET_WEATHER_TYPE UINT64_C(0x01F6A4A5A6E8B0E5)
#define PLAYER_ID UINT64_C(0x26A8372BB81C7A4F)
#define RAYCAST_A UINT64_C(0x5CE1AA79C886F927)
#define PLAYER_PED_ID UINT64_C(0x6471F11FF69D8A77)
#define GET_ENTITY_COORDS UINT64_C(0x6C660BB25792A0F9)
#define RAYCAST_B UINT64_C(0xAEF704E212175383)
#define CLEAR_WEATHER_TYPE_PERSIST UINT64_C(0xECE1B51627A201A3)
#define UNKNOWN UINT64_C(0x00ABCDEF01234567)
#define PED0 UINT64_C(0x3fed6d54ba05b900) /* Aangeleverd consolegegeven. */
#define PED1 UINT64_C(0xfedcba9876543210) /* Synthetisch tweede qword. */

static const ps5_ol_native_entry_t entries[] = {
    {SET_WEATHER_TYPE, 0x6fc52e0},
    {PLAYER_ID, 0x707c550},
    {RAYCAST_A, 0x70d06f0},
    {PLAYER_PED_ID, 0x707c1d0},
    {GET_ENTITY_COORDS, 0x6f5d2e0},
    {RAYCAST_B, 0x70cf0a0},
    {CLEAR_WEATHER_TYPE_PERSIST, 0x6fcc050}
};

typedef struct fixture {
    ps5_ol_backend_t be;
    ps5_ol_table_t table;
    int lookups, sends, logs, denials, result;
    int32_t open, capability;
    uint64_t handler, slots[PS5_OL_MAX_SLOTS], lanes[4];
    uint32_t count;
    vise_log_level_t level;
    char message[128];
    size_t length;
} fixture_t;

static int lookup(void *ud, uint64_t hash, uint64_t *handler)
{
    fixture_t *f = ud;
    ++f->lookups;
    return ps5_ol_table_lookup(&f->table, hash, handler);
}

static int send_native(void *ud, uint64_t handler, const uint64_t slots[PS5_OL_MAX_SLOTS],
                       uint32_t count, uint64_t lanes[4])
{
    fixture_t *f = ud;
    ++f->sends;
    f->handler = handler;
    f->count = count;
    memcpy(f->slots, slots, sizeof f->slots);
    /* Schrijf ook bij fouten, zodat voortijdig publiceren opvalt. */
    memcpy(lanes, f->lanes, sizeof f->lanes);
    return f->result;
}

static void record_log(void *ud, vise_log_level_t level, const char *msg, size_t len)
{
    fixture_t *f = ud;
    ++f->logs;
    f->level = level;
    f->length = len;
    CHECK(len < sizeof f->message);
    if (len >= sizeof f->message) return;
    memcpy(f->message, msg, len);
    f->message[len] = '\0';
}

static void setup(fixture_t *f)
{
    *f = (fixture_t){.table = {entries, sizeof entries / sizeof entries[0]}, .result = 1};
    ps5_ol_backend_config_t cfg = {
        .ud = f, .lookup = lookup, .send = send_native, .log = record_log
    };
    ps5_ol_backend_init(&f->be, &cfg);
}

static vise_native_ctx_v1 context(uint32_t count)
{
    return (vise_native_ctx_v1){
        .size = sizeof(vise_native_ctx_v1), .arg_count = count,
        .return_count = 2, .returns = {11, 22, 33, 44}
    };
}

static vise_status_t invoke(fixture_t *f, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    return f->be.base.invoke_native(f->be.base.ud, hash, ctx);
}

static void check_failure(fixture_t *f, uint64_t hash, vise_native_ctx_v1 *ctx, vise_status_t status)
{
    vise_native_ctx_v1 before = *ctx;
    CHECK(invoke(f, hash, ctx) == status);
    CHECK(ctx->return_count == before.return_count);
    CHECK(memcmp(ctx->returns, before.returns, sizeof ctx->returns) == 0);
}

static void known_hash(void)
{
    fixture_t f;
    setup(&f);
    vise_native_ctx_v1 ctx = context(3);
    ctx.args[0] = PED0;
    ctx.args[1] = PED1;
    ctx.args[2] = 1;
    CHECK(ps5_ol_backend_base(&f.be) == &f.be.base && f.be.base.ud == &f.be);
    CHECK(invoke(&f, GET_ENTITY_COORDS, &ctx) == VISE_OK);
    CHECK(f.handler == 0x6f5d2e0 && f.count == 3);
    CHECK(memcmp(f.slots, ctx.args, sizeof f.slots) == 0);
    CHECK(f.lookups == 1 && f.sends == 1 && f.logs == 0);
    CHECK(f.be.stats.calls == 1 && f.be.stats.ok == 1);
}

static void unknown_hash(void)
{
    fixture_t f;
    setup(&f);
    vise_native_ctx_v1 ctx = context(0);
    check_failure(&f, UNKNOWN, &ctx, VISE_ERR_NOT_FOUND);
    CHECK(f.sends == 0 && f.lookups == 1);
    CHECK(f.logs == 1 && f.level == VISE_LOG_WARN);
    CHECK(strstr(f.message, "0x00ABCDEF01234567") != NULL);
    CHECK(f.be.stats.not_found == 1 && f.be.stats.rejected == 0);
}

static void slot_counts(void)
{
    fixture_t f;
    setup(&f);
    for (uint32_t n = 0; n <= 16; ++n) {
        vise_native_ctx_v1 ctx = context(n);
        for (uint32_t i = 0; i < VISE_NATIVE_MAX_ARGS; ++i)
            ctx.args[i] = i < n ? UINT64_MAX - i : UINT64_C(0xDEADBEEFDEADBEEF);
        CHECK(invoke(&f, PLAYER_ID, &ctx) == VISE_OK);
        CHECK(f.count == n && f.sends == (int)n + 1);
        for (uint32_t i = 0; i < PS5_OL_MAX_SLOTS; ++i)
            CHECK(f.slots[i] == (i < n ? UINT64_MAX - i : 0));
    }
    CHECK(f.logs == 0);
}

static void excess_slots(void)
{
    fixture_t f;
    setup(&f);
    vise_native_ctx_v1 ctx = context(17);
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_NOT_SUPPORTED);
    check_failure(&f, UNKNOWN, &ctx, VISE_ERR_NOT_FOUND);
    ctx.arg_count = 32;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_NOT_SUPPORTED);
    ctx.arg_count = 33;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_INVALID_ARG);
    CHECK(f.lookups == 3 && f.sends == 0);
    CHECK(f.be.stats.calls == 4 && f.be.stats.rejected == 3 && f.be.stats.not_found == 1);
}

static void return_lanes(void)
{
    fixture_t f;
    setup(&f);
    f.result = 2;
    f.lanes[0] = PED0;
    f.lanes[1] = PED1;
    f.lanes[2] = UINT64_MAX;
    f.lanes[3] = UINT64_C(0x8000000000000000);
    vise_native_ctx_v1 ctx = context(0);
    memset(ctx.args, 0xa5, sizeof ctx.args);
    vise_native_ctx_v1 before = ctx;
    CHECK(invoke(&f, PLAYER_PED_ID, &ctx) == VISE_OK);
    CHECK(ctx.return_count == 4);
    CHECK(memcmp(ctx.returns, f.lanes, sizeof ctx.returns) == 0);
    CHECK(memcmp(ctx.args, before.args, sizeof ctx.args) == 0);
    CHECK(ctx.arg_count == 0 && ctx.size == before.size && ctx.flags == 0);
}

static void raw_slots(void)
{
    fixture_t f;
    setup(&f);
    vise_native_ctx_v1 ctx = context(3);
    ctx.args[0] = PED0;
    ctx.args[1] = PED1;
    float value = 1.5f;
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    ctx.args[2] = bits;
    vise_native_ctx_v1 before = ctx;
    CHECK(invoke(&f, GET_ENTITY_COORDS, &ctx) == VISE_OK);
    CHECK(f.slots[0] == PED0 && f.slots[1] == PED1);
    CHECK(f.slots[2] == UINT64_C(0x000000003fc00000));
    CHECK(memcmp(ctx.args, before.args, sizeof ctx.args) == 0);
}

static void transport_errors(void)
{
    fixture_t f;
    setup(&f);
    vise_native_ctx_v1 ctx = context(0);
    f.result = -7;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_UNAVAILABLE);
    CHECK(f.logs == 1 && f.level == VISE_LOG_ERROR && f.length > 0);
    f.result = 0;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_INVALID_ARG);
    CHECK(f.logs == 2 && f.level == VISE_LOG_WARN && strstr(f.message, "weigerde"));
    const ps5_ol_stats_t *stats = ps5_ol_backend_stats(&f.be);
    CHECK(stats == &f.be.stats && stats->calls == 2 && f.sends == 2);
    CHECK(stats->transport_errors == 1 && stats->rejected == 1);
    CHECK(stats->ok == 0 && stats->not_found == 0);
}

static int deny_raycast(void *ud, uint64_t hash)
{
    fixture_t *f = ud;
    ++f->denials;
    return hash == RAYCAST_A || hash == RAYCAST_B;
}

static void logging(void)
{
    fixture_t f;
    setup(&f);
    const char message[] = {'a', '\0', 'b', 'X'};
    f.be.base.log(f.be.base.ud, VISE_LOG_DEBUG, message, 3);
    CHECK(f.logs == 1 && f.level == VISE_LOG_DEBUG);
    CHECK(f.length == 3 && memcmp(f.message, message, 3) == 0);
    f.be.cfg.log = NULL;
    f.be.base.log(f.be.base.ud, VISE_LOG_WARN, message, 4);
    vise_native_ctx_v1 ctx = context(0);
    CHECK(invoke(&f, PLAYER_ID, NULL) == VISE_ERR_INVALID_ARG);
    check_failure(&f, UNKNOWN, &ctx, VISE_ERR_NOT_FOUND);
    f.result = -1;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_UNAVAILABLE);
    f.result = 0;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_INVALID_ARG);
    ctx.arg_count = 17;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_NOT_SUPPORTED);
    f.be.cfg.deny = deny_raycast;
    check_failure(&f, RAYCAST_A, &ctx, VISE_ERR_NOT_SUPPORTED);
    f.be.cfg.lookup = NULL;
    check_failure(&f, RAYCAST_A, &ctx, VISE_ERR_UNAVAILABLE);
    CHECK(f.logs == 1 && f.sends == 2);
}

static int32_t menu_state(void *ud)
{
    return ((fixture_t *)ud)->open;
}

static void menu_open(void)
{
    fixture_t f;
    setup(&f);
    ps5_vise_host_t h;
    ps5_vise_host_init(&h, &f.be.base);
    f.be.cfg.is_menu_open = menu_state;
    f.open = -1;
    int32_t open = -1;
    CHECK(h.api.is_menu_open(h.api.ctx, &open) == VISE_OK && open == 0);
    ps5_ol_backend_install_host_hooks(&h);
    const int32_t values[] = {-1, 0, 2};
    for (size_t i = 0; i < 3; ++i) {
        f.open = values[i];
        CHECK(ps5_ol_backend_is_menu_open(&f.be) == (values[i] != 0));
        CHECK(h.api.is_menu_open(h.api.ctx, &open) == VISE_OK && open == (values[i] != 0));
    }
    CHECK(h.api.is_menu_open(h.api.ctx, NULL) == VISE_ERR_INVALID_ARG);
    f.be.cfg.is_menu_open = NULL;
    CHECK(ps5_ol_backend_is_menu_open(&f.be) == 0 && ps5_ol_backend_is_menu_open(NULL) == 0);
    CHECK(h.api.is_menu_open(h.api.ctx, &open) == VISE_OK && open == 0);
    f.be.cfg.is_menu_open = menu_state;
    ps5_vise_backend_t foreign = {.ud = &f.be};
    ps5_vise_host_set_backend(&h, &foreign);
    CHECK(h.api.is_menu_open(h.api.ctx, &open) == VISE_OK && open == 0);
    ps5_vise_host_set_backend(&h, NULL);
    CHECK(h.api.is_menu_open(h.api.ctx, &open) == VISE_OK && open == 0);
    ps5_vise_host_set_backend(&h, &f.be.base);
    CHECK(h.api.is_menu_open(h.api.ctx, &open) == VISE_OK && open == 1);
}

static void independent_backends(void)
{
    fixture_t a, b;
    setup(&a);
    setup(&b);
    /* Zelfde hash, synthetisch ander adres in de tweede tabel. */
    const ps5_ol_native_entry_t other[] = {{PLAYER_ID, 0x12345678}};
    b.table = (ps5_ol_table_t){other, 1};
    a.lanes[0] = 11;
    b.lanes[0] = 22;
    ps5_vise_host_t ha, hb;
    ps5_vise_host_init(&ha, ps5_ol_backend_base(&a.be));
    ps5_vise_host_init(&hb, ps5_ol_backend_base(&b.be));
    vise_native_ctx_v1 ctx = context(0);
    CHECK(invoke(&a, PLAYER_ID, &ctx) == VISE_OK && ctx.returns[0] == 11);
    CHECK(invoke(&b, PLAYER_ID, &ctx) == VISE_OK && ctx.returns[0] == 22);
    CHECK(ha.api.invoke_native(ha.api.ctx, PLAYER_ID, &ctx) == VISE_OK && ctx.returns[0] == 11);
    CHECK(hb.api.invoke_native(hb.api.ctx, PLAYER_PED_ID, &ctx) == VISE_ERR_NOT_FOUND);
    CHECK(ha.api.invoke_native(ha.api.ctx, PLAYER_PED_ID, &ctx) == VISE_OK);
    CHECK(hb.api.invoke_native(hb.api.ctx, PLAYER_ID, &ctx) == VISE_OK && ctx.returns[0] == 22);
    CHECK(a.handler == 0x707c1d0 && a.sends == 3 && a.logs == 0);
    CHECK(b.handler == 0x12345678 && b.sends == 2 && b.logs == 1);
    CHECK(a.be.stats.calls == 3 && a.be.stats.ok == 3 && a.be.stats.not_found == 0);
    CHECK(b.be.stats.calls == 3 && b.be.stats.ok == 2 && b.be.stats.not_found == 1);
}

static int zero_handler(void *ud, uint64_t hash, uint64_t *handler)
{
    (void)ud;
    (void)hash;
    *handler = 0;
    return 1;
}

static void invalid_inputs(void)
{
    fixture_t f;
    setup(&f);
    vise_native_ctx_v1 ctx = context(0);
    CHECK(f.be.base.invoke_native(NULL, PLAYER_ID, &ctx) == VISE_ERR_INVALID_ARG);
    CHECK(invoke(&f, PLAYER_ID, NULL) == VISE_ERR_INVALID_ARG);
    --ctx.size;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_INVALID_ARG);
    ctx.size += 2;
    ctx.flags = 1;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_INVALID_ARG);
    CHECK(f.lookups == 0);
    ctx.flags = 0;
    f.be.cfg.send = NULL;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_UNAVAILABLE);
    f.be.cfg.send = send_native;
    f.be.cfg.lookup = NULL;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_UNAVAILABLE);
    f.be.cfg.lookup = zero_handler;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_NOT_FOUND);
    CHECK(f.level == VISE_LOG_WARN && f.logs == 1 && f.sends == 0);
    ps5_ol_backend_init(&f.be, NULL);
    CHECK(f.be.stats.calls == 0 && !f.be.cfg.ud && !f.be.cfg.lookup && !f.be.cfg.send);
    CHECK(!f.be.cfg.log && !f.be.cfg.has_capability && !f.be.cfg.is_menu_open && !f.be.cfg.deny);
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_UNAVAILABLE);
    ctx.flags = 1;
    check_failure(&f, PLAYER_ID, &ctx, VISE_ERR_INVALID_ARG);
    CHECK(!ps5_ol_backend_base(NULL) && !ps5_ol_backend_stats(NULL));
    ps5_ol_backend_init(NULL, NULL);
    ps5_ol_backend_install_host_hooks(NULL);
}

static void deny_hook(void)
{
    fixture_t f;
    setup(&f);
    f.be.cfg.deny = deny_raycast;
    vise_native_ctx_v1 ctx = context(0);
    check_failure(&f, RAYCAST_A, &ctx, VISE_ERR_NOT_SUPPORTED);
    check_failure(&f, RAYCAST_B, &ctx, VISE_ERR_NOT_SUPPORTED);
    CHECK(f.denials == 2 && f.lookups == 0 && f.sends == 0);
    CHECK(f.be.stats.rejected == 2);
    CHECK(invoke(&f, PLAYER_ID, &ctx) == VISE_OK);
    CHECK(f.denials == 3 && f.lookups == 1 && f.sends == 1);
    f.be.cfg.send = NULL;
    check_failure(&f, RAYCAST_A, &ctx, VISE_ERR_UNAVAILABLE);
    CHECK(f.denials == 3);
}

static int32_t capability(void *ud, const char *name, size_t len)
{
    fixture_t *f = ud;
    return name && len == 5 && memcmp(name, "hooks", 5) == 0 ? f->capability : 0;
}

static void capabilities(void)
{
    fixture_t f;
    setup(&f);
    const ps5_vise_backend_t *base = &f.be.base;
    const char name[] = {'n', 'a', 't', 'i', 'v', 'e', 's', 'X', 'X', 'X', 'X'};
    CHECK(base->has_capability(base->ud, name, 7) == 1);
    CHECK(base->has_capability(base->ud, name, 6) == 0);
    CHECK(base->has_capability(base->ud, name, 11) == 0);
    CHECK(base->has_capability(base->ud, NULL, 0) == 0);
    CHECK(base->has_capability(base->ud, NULL, 7) == 0);
    CHECK(base->has_capability(base->ud, "fibers", 6) == 0);
    f.be.cfg.lookup = NULL;
    CHECK(base->has_capability(base->ud, name, 7) == 0);
    f.be.cfg.lookup = lookup;
    f.be.cfg.send = NULL;
    CHECK(base->has_capability(base->ud, name, 7) == 0);
    f.be.cfg.send = send_native;
    f.be.cfg.has_capability = capability;
    f.capability = -3;
    CHECK(base->has_capability(base->ud, "hooksX", 5) == 1);
    CHECK(base->has_capability(base->ud, name, 7) == 0);
    CHECK(base->has_capability(base->ud, NULL, 0) == 0);
    f.capability = 42;
    CHECK(base->has_capability(base->ud, "hooks", 5) == 1);
    f.capability = 0;
    CHECK(base->has_capability(base->ud, "hooks", 5) == 0);
}

static void table_lookup(void)
{
    ps5_ol_table_t table = {entries, sizeof entries / sizeof entries[0]};
    uint64_t handler = 0;
    CHECK(ps5_ol_table_lookup(&table, SET_WEATHER_TYPE, &handler) && handler == 0x6fc52e0);
    CHECK(ps5_ol_table_lookup(&table, PLAYER_PED_ID, &handler) && handler == 0x707c1d0);
    CHECK(ps5_ol_table_lookup(&table, CLEAR_WEATHER_TYPE_PERSIST, &handler) && handler == 0x6fcc050);
    CHECK(!ps5_ol_table_lookup(&table, UNKNOWN, &handler));
    CHECK(!ps5_ol_table_lookup(&table, PLAYER_ID + 1, &handler));
    CHECK(!ps5_ol_table_lookup(&table, UINT64_MAX, &handler));
    CHECK(!ps5_ol_table_lookup(&table, PLAYER_ID, NULL));
    CHECK(!ps5_ol_table_lookup(NULL, PLAYER_ID, &handler));
    table = (ps5_ol_table_t){0};
    CHECK(!ps5_ol_table_lookup(&table, PLAYER_ID, &handler));
    const ps5_ol_native_entry_t blank = {PLAYER_ID, 0};
    table = (ps5_ol_table_t){&blank, 1};
    CHECK(!ps5_ol_table_lookup(&table, PLAYER_ID, &handler));
}

static void runtime_integration(void)
{
    fixture_t f;
    setup(&f);
    ps5_vise_host_t h;
    ps5_vise_host_init(&h, ps5_ol_backend_base(&f.be));
    ps5_ol_backend_install_host_hooks(&h);
    CHECK(vise_host_compatible(&h.api));
    int32_t present = 0;
    vise_str_view_t cap = {"nativesXXXX", 7};
    CHECK(h.api.query_capability(h.api.ctx, cap, &present) == VISE_OK && present == 1);
    h.api.log(h.api.ctx, VISE_LOG_INFO, (vise_str_view_t){"test!", 4});
    CHECK(f.logs == 1 && f.level == VISE_LOG_INFO && f.length == 4 && !strcmp(f.message, "test"));

    /* Consolegegevens: lane 0 van PLAYER_ID is nul. PLAYER_PED_ID levert twee qwords.
       Alle overige lanes, coördinaten en de gekozen weerhash zijn synthetisch. */
    vise_native_ctx_v1 ctx = context(0);
    CHECK(h.api.invoke_native(h.api.ctx, PLAYER_ID, &ctx) == VISE_OK);
    CHECK(f.handler == 0x707c550 && f.count == 0 && ctx.returns[0] == 0);
    f.lanes[0] = PED0;
    f.lanes[1] = PED1;
    CHECK(h.api.invoke_native(h.api.ctx, PLAYER_PED_ID, &ctx) == VISE_OK);
    CHECK(f.handler == 0x707c1d0 && f.count == 0 && ctx.return_count == 4);
    ctx.arg_count = 3;
    ctx.args[0] = ctx.returns[0];
    ctx.args[1] = ctx.returns[1];
    ctx.args[2] = 1;
    f.lanes[0] = UINT64_C(0x400000003f800000);
    f.lanes[1] = 0x40400000;
    CHECK(h.api.invoke_native(h.api.ctx, GET_ENTITY_COORDS, &ctx) == VISE_OK);
    CHECK(f.handler == 0x6f5d2e0 && f.count == 3);
    CHECK(f.slots[0] == PED0 && f.slots[1] == PED1 && f.slots[2] == 1);
    CHECK(ctx.returns[0] == f.lanes[0] && ctx.returns[1] == f.lanes[1]);

    const uint64_t weather[] = {0x12345678, 1, 1, 0, 0, 0, 1};
    memset(f.lanes, 0, sizeof f.lanes);
    ctx.arg_count = 7;
    memcpy(ctx.args, weather, sizeof weather);
    CHECK(h.api.invoke_native(h.api.ctx, SET_WEATHER_TYPE, &ctx) == VISE_OK);
    CHECK(f.handler == 0x6fc52e0 && f.count == 7 && ctx.return_count == 4);
    CHECK(memcmp(f.slots, weather, sizeof weather) == 0 && f.slots[7] == 0);
    ctx.arg_count = 0;
    CHECK(h.api.invoke_native(h.api.ctx, CLEAR_WEATHER_TYPE_PERSIST, &ctx) == VISE_OK);
    CHECK(f.handler == 0x6fcc050 && f.count == 0 && f.slots[0] == 0);
    CHECK(f.be.stats.calls == 5 && f.be.stats.ok == 5 && f.sends == 5 && f.logs == 1);
}

int main(void)
{
    RUN(known_hash);
    RUN(unknown_hash);
    RUN(slot_counts);
    RUN(excess_slots);
    RUN(return_lanes);
    RUN(raw_slots);
    RUN(transport_errors);
    RUN(logging);
    RUN(menu_open);
    RUN(independent_backends);
    RUN(invalid_inputs);
    RUN(deny_hook);
    RUN(capabilities);
    RUN(table_lookup);
    RUN(runtime_integration);
    if (failures) return 1;
    printf("OPENLEONIDA BACKEND TESTS OK (%d checks)\n", checks);
    return 0;
}
