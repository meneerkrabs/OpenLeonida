#include "ol_vise_glue.h"
#include "natives.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failed;
#define CHECK(expr) do { ++checks; if (!(expr)) { \
    if (++failed <= 10) fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); \
} } while (0)

static uint64_t position_hash, position_address;
static uint64_t parse(const char *s)
{
    char *end;
    errno = 0;
    unsigned long long v = strtoull(s, &end, 16);
    CHECK(errno == 0 && end != s && *end == 0);
    return v;
}

/* Splits ook lege velden, onafhankelijk van de Python-generator. */
static int fields(char *line, char **part)
{
    line[strcspn(line, "\r\n")] = 0;
    for (int i = 0; i < 16; ++i) {
        part[i] = line;
        char *tab = strchr(line, '\t');
        if (!tab) return i + 1;
        *tab = 0;
        line = tab + 1;
    }
    return -1;
}

static void oracle(void)
{
    FILE *f = fopen("data/native_table.tsv", "r");
    CHECK(f != NULL);
    if (!f) return;
    char line[8192] = {0}, *part[16];
    char *header = fgets(line, sizeof line, f);
    CHECK(header != NULL);
    if (!header) { fclose(f); return; }
    int n = fields(line, part), key = -1, addr = -1, name = -1;
    for (int i = 0; i < n; ++i) {
        if (!strcmp(part[i], "joaat-hash")) key = i;
        if (!strcmp(part[i], "ps5_handler")) addr = i;
        if (!strcmp(part[i], "naam")) name = i;
    }
    CHECK(key >= 0 && addr >= 0 && name >= 0);
    if (key < 0 || addr < 0 || name < 0) { fclose(f); return; }
    ps5_ol_table_t table = ol_native_table;
    size_t rows = 0, present = 0;
    while (fgets(line, sizeof line, f)) {
        int width = fields(line, part);
        CHECK(width == n);
        if (width != n) continue;
        ++rows;
        uint64_t hash = parse(part[key]), expected = *part[addr] ? parse(part[addr]) : 0;
        uint64_t got = 0;
        int found = ps5_ol_table_lookup(&table, hash, &got);
        CHECK(expected ? found && got == expected : !found);
        present += expected != 0;
        if (!strcmp(part[name], "ENTITY::SET_ENTITY_COORDS_NO_OFFSET")) {
            position_hash = hash;
            position_address = expected;
        }
    }
    CHECK(!ferror(f));
    CHECK(fclose(f) == 0);
    CHECK(position_hash && position_address && present && table.count == present);
    for (size_t i = 1; i < table.count; ++i)
        CHECK(table.entries[i-1].hash < table.entries[i].hash);
    printf("TSV: %zu rows, %zu entries, %zu skipped\n", rows, present, rows-present);
}

static const uint64_t reply[4] = {UINT64_MAX, 0x9876543210abcdefull, 3, 0x8012345600000000ull};
static const deck_motion_params_t motion = {1.0f, -2.5f, 1, 0, 1, 2};
static struct {
    uint32_t now, sends, samples;
    uint64_t handler, slots[PS5_OL_MAX_SLOTS];
    int result;
    double dt;
} probe;

static uint32_t clock_ms(void *user)
{
    CHECK(user == &probe);
    ++probe.samples;
    return probe.now;
}

static int capture(void *user, uint64_t handler, const uint64_t slots[PS5_OL_MAX_SLOTS],
                   uint32_t n, uint64_t lanes[4])
{
    CHECK(user == &probe && n == 5);
    ++probe.sends;
    probe.handler = handler;
    memcpy(probe.slots, slots, sizeof probe.slots);
    memcpy(lanes, reply, sizeof reply);
    return probe.result;
}

static void observe(void *user, double dt)
{
    (void)user;
    probe.dt = dt;
}

static void menu_handler(NativeCtx *ctx)
{
    CHECK(ctx->arg_count == 8 && !ctx->data_count);
    CHECK(!memcmp(ctx->result, (uint64_t[4]){0}, sizeof reply));
    CHECK(!memcmp(ctx->data, (unsigned char[48]){0}, sizeof ctx->data));
    ++probe.sends;
    memcpy(probe.slots, ctx->args, ctx->arg_count * sizeof *ctx->args);
    memcpy(ctx->result, reply, sizeof reply);
}

static void chain(void)
{
    ol_vise_config_t config = {.clock = clock_ms, .user = &probe, .send = capture,
        .entity = {0xfeed000012345678ull, 0x1234567887654321ull}, .z = 17.25f};
    probe.now = UINT32_MAX-10;
    probe.result = 1;
    CHECK(ol_vise_init(NULL) == VISE_ERR_INVALID_ARG);
    CHECK(ol_vise_init(&config) == VISE_OK);
    CHECK(ol_vise_init(&config) == VISE_OK);
    const vise_host_api_v1 *api = ol_vise_api();
    CHECK(api != NULL);
    if (!api) return;
    int32_t open = 1;
    CHECK(api->is_menu_open(api->ctx, &open) == VISE_OK && !open);
    vise_handle_t observer;
    CHECK(api->register_tick(api->ctx, observe, NULL, &observer) == VISE_OK);
    ol_vise_tick();
    CHECK(deck_plugin_stats().ticks == 1 && !deck_plugin_stats().placements && !probe.sends);
    CHECK(deck_plugin_start_motion(&motion));
    const ps5_ol_stats_t *stats = ol_vise_stats();
    uint64_t lanes[4] = {0};
    for (unsigned i = 1; i <= 3; ++i) {
        probe.now += 25;
        ol_vise_tick();
        CHECK(probe.dt == 0.025 && probe.samples == i + 2);
        CHECK(deck_plugin_stats().ticks == i+1 && deck_plugin_stats().placements == i);
        CHECK(probe.sends == i && probe.handler == position_address);
        CHECK(probe.slots[0] == config.entity[0] && probe.slots[1] == config.entity[1]);
        CHECK(probe.slots[2] == nat_float((float)(1.0 + i * 0.025)));
        CHECK(probe.slots[3] == nat_float(-2.5f) && probe.slots[4] == nat_float(17.25f));
        CHECK(!(probe.slots[5] | probe.slots[6] | probe.slots[7]));
        CHECK(ol_vise_last_placement(lanes) == VISE_OK && !memcmp(lanes, reply, sizeof lanes));
        CHECK(stats->ok == i && stats->calls == i);
    }
    vise_native_ctx_v1 call = {.size = sizeof call};
    CHECK(api->invoke_native(api->ctx, UINT64_MAX, &call) == VISE_ERR_NOT_FOUND);
    CHECK(api->invoke_native(api->ctx, 0x5CE1AA79C886F927ull, &call) == VISE_ERR_NOT_SUPPORTED);
    CHECK(api->invoke_native(api->ctx, 0xAEF704E212175383ull, &call) == VISE_ERR_NOT_SUPPORTED);
    CHECK(probe.sends == 3 && stats->calls == 6 && stats->not_found == 1 && stats->rejected == 2);
    probe.result = -5;
    probe.now += 25;
    ol_vise_tick();
    CHECK(ol_vise_last_placement(NULL) == VISE_ERR_UNAVAILABLE);
    CHECK(probe.sends == 4 && stats->calls == 7 && stats->transport_errors == 1 && stats->ok == 3);
    CHECK(api->unregister_tick(api->ctx, observer) == VISE_OK);
    ol_vise_shutdown();
    ol_vise_shutdown();
    ol_vise_tick();
    CHECK(!ol_vise_api() && !deck_plugin_stats().ticks && probe.sends == 4 && probe.samples == 6);

    /* De echte menufunctie krijgt uitsluitend een lokaal functieadres. */
    ps5_ol_native_entry_t entry = {position_hash, (uintptr_t)menu_handler};
    ps5_ol_table_t local = {&entry, 1};
    config.table = &local;
    config.send = NULL;
    uint64_t lo = config.entity[0], hi = config.entity[1];
    config.entity[0] = config.entity[1] = 0;
    CHECK(ol_vise_init(&config) == VISE_OK);
    CHECK(ol_vise_set_entity(lo, hi, 17.25f) == VISE_OK);
    CHECK(deck_plugin_start_motion(&motion));
    CHECK(ol_vise_set_entity(0, 0, 0) == VISE_ERR_UNAVAILABLE);
    probe.now += 300;
    ol_vise_tick();
    CHECK(probe.sends == 5 && ol_vise_stats()->ok == 1);
    CHECK(probe.slots[0] == lo && probe.slots[1] == hi);
    CHECK(probe.slots[2] == (nat_float(1.05f) | (nat_float(-2.5f) << 32)));
    CHECK(probe.slots[3] == nat_float(17.25f) && probe.slots[4] == 1);
    CHECK(!(probe.slots[5] | probe.slots[6] | probe.slots[7]));
    memset(lanes, 0, sizeof lanes);
    CHECK(ol_vise_last_placement(lanes) == VISE_OK && !memcmp(lanes, reply, sizeof lanes));
    ol_vise_shutdown();
    config.entity[0] = config.entity[1] = 0;
    CHECK(ol_vise_init(&config) == VISE_OK && deck_plugin_start_motion(&motion));
    probe.now += 30;
    ol_vise_tick();
    CHECK(ol_vise_last_placement(NULL) == VISE_ERR_INVALID_ARG && probe.sends == 5);
    ol_vise_shutdown();
}

int main(void)
{
    oracle();
    chain();
    printf("INTEGRATION CHECKS: %u/%u\n", checks-failed, checks);
    return failed != 0;
}
