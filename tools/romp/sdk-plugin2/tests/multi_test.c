#include "ol_vise_glue.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; fprintf(stderr, "MULTI FAIL %d: %s\n", __LINE__, #x); } } while (0)
#define DECK (1u << OL_PLUGIN_DECK)
#define HALF (1u << OL_PLUGIN_HALFHP)
#define PED_LO UINT64_C(0x1111)
#define PED_HI UINT64_C(0x2222)
#define COORD UINT64_C(0x53E25C7ADC65CCAE)
#define GET_PED UINT64_C(0x2DFE46C8D8A0DAA1)
#define EXISTS UINT64_C(0xD1F0E9882BD42914)
#define DEAD UINT64_C(0x18AFB44582A4E077)
#define HEALTH UINT64_C(0x158C3F087DC97878)
#define MAX_HEALTH UINT64_C(0x92E8F3C3EA28A89F)
#define SET_HEALTH UINT64_C(0x742054EA53D89812)

static const ps5_ol_native_entry_t entries[] = {
    {HEALTH, 0x101}, {DEAD, 0x102}, {GET_PED, 0x103},
    {COORD, 0x104}, {SET_HEALTH, 0x105}, {MAX_HEALTH, 0x106}, {EXISTS, 0x107}
};
static const ps5_ol_table_t table = {entries, sizeof entries / sizeof *entries};
typedef struct { uint32_t tick; uint64_t hash; } native_event_t;
static struct {
    uint32_t now, tick;
    uint64_t placed[5];
    int missing, dead;
    int health, max, ped_calls, writes, placements;
    native_event_t log[1024];
    unsigned nlog;
    ol_plugin_id_t stopped[8];
    unsigned nstopped;
    int fill_slots;
    vise_handle_t blockers[PS5_VISE_MAX_TICKS];
    unsigned nblockers;
} p;

static uint32_t fake_clock(void *user) { CHECK(user == NULL || user == &p); return p.now; }
static void blocker(void *user, double dt) { (void)user; (void)dt; }
void ol_test_before_init(ol_plugin_id_t id, const vise_host_api_v1 *api)
{
    if (id != OL_PLUGIN_HALFHP || !p.fill_slots) return;
    for (unsigned i = 0; i < PS5_VISE_MAX_TICKS - 1; ++i)
        CHECK(api->register_tick(api->ctx, blocker, NULL, &p.blockers[p.nblockers++]) == VISE_OK);
}
void ol_test_stopped(ol_plugin_id_t id)
{
    if (p.nstopped < 8) p.stopped[p.nstopped++] = id;
}
static int fake_send(void *user, uint64_t handler, const uint64_t slots[PS5_OL_MAX_SLOTS], uint32_t count, uint64_t lanes[4])
{
    CHECK(user == &p);
    uint64_t hash = 0;
    for (size_t i = 0; i < table.count; ++i) if (entries[i].handler == handler) hash = entries[i].hash;
    CHECK(hash != 0);
    if (p.nlog < sizeof p.log / sizeof *p.log)
        p.log[p.nlog++] = (native_event_t){p.tick, hash};
    memset(lanes, 0, 4 * sizeof *lanes);
    if (hash == GET_PED) {
        CHECK(count == 1 && slots[0] == 0);
        lanes[0] = PED_LO; lanes[1] = PED_HI; ++p.ped_calls;
    } else if (hash == EXISTS || hash == DEAD) {
        CHECK(count >= 2 && slots[0] == PED_LO && slots[1] == PED_HI);
        lanes[0] = hash == EXISTS ? !p.missing : p.dead;
    } else if (hash == HEALTH) lanes[0] = (uint32_t)p.health;
    else if (hash == MAX_HEALTH) lanes[0] = (uint32_t)p.max;
    else if (hash == SET_HEALTH) {
        CHECK(count >= 3 && slots[0] == PED_LO && slots[1] == PED_HI);
        p.health = (int)slots[2]; ++p.writes;
    } else if (hash == COORD) {
        CHECK(count == 5);
        memcpy(p.placed, slots, sizeof p.placed);
        ++p.placements;
    }
    return 1;
}
static ol_vise_config_t config(uint32_t enable, uint32_t disable)
{
    ol_vise_config_t c = {.clock = fake_clock, .user = &p, .send = fake_send,
        .table = &table, .entity = {PED_LO, PED_HI}, .z = 1,
        .plugin_enable = enable, .plugin_disable = disable};
    return c;
}
static void reset(void)
{
    ol_vise_shutdown();
    memset(&p, 0, sizeof p);
    p.health = 180; p.max = 200;
    CHECK(setenv("VISE_HALFHP_RATIO", "0.5", 1) == 0);
}
static void tick(unsigned n)
{
    for (unsigned i = 0; i < n; ++i) { p.now += 50; ++p.tick; ol_vise_tick(); }
}
static void oracle(void)
{
    FILE *f = fopen("data/native_table.tsv", "r");
    CHECK(f != NULL);
    if (!f) return;
    char line[8192], *part[16];
    static const char *const names[] = {
        "ENTITY::GET_ENTITY_HEALTH", "ENTITY::IS_ENTITY_DEAD", "PLAYER::GET_PLAYER_PED",
        "ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "ENTITY::SET_ENTITY_HEALTH",
        "ENTITY::GET_ENTITY_MAX_HEALTH", "ENTITY::DOES_ENTITY_EXIST"
    };
    CHECK(fgets(line, sizeof line, f) != NULL &&
          !strncmp(line, "joaat-hash\tnaam\tps5_handler\tbron\tverificatie\t",
                   sizeof("joaat-hash\tnaam\tps5_handler\tbron\tverificatie\t") - 1));
    unsigned matched = 0;
    while (fgets(line, sizeof line, f)) {
        unsigned n = 0;
        char *cur = line;
        while (n < 16) { part[n++] = cur; char *tab = strchr(cur, '\t'); if (!tab) break; *tab = 0; cur = tab + 1; }
        if (n < 5) continue;
        char *end;
        errno = 0;
        uint64_t hash = strtoull(part[0], &end, 16);
        CHECK(errno == 0 && *end == 0);
        for (size_t i = 0; i < table.count; ++i) if (entries[i].hash == hash) {
            uint64_t addr = strtoull(part[2], &end, 16);
            CHECK(*end == 0 && addr != 0);
            CHECK(!strcmp(part[1], names[i]) && !strcmp(part[4], "kandidaat"));
            printf("TSV native %s %s %s %s\n", part[0], part[1], part[2], part[4]);
            CHECK(!(matched & (1u << i)));
            uint64_t generated = 0;
            CHECK(ps5_ol_table_lookup((void *)&ol_native_table, hash, &generated) && generated == addr);
            matched |= 1u << i;
        }
    }
    CHECK(!ferror(f));
    CHECK(fclose(f) == 0 && matched == (1u << table.count) - 1);
}
static void modes(void)
{
    reset();
    ol_vise_config_t plain = {.clock = fake_clock};
    CHECK(ol_vise_init(&plain) == VISE_OK);
    CHECK(!ol_vise_plugin_active(OL_PLUGIN_HALFHP) && !ol_vise_plugin_info(OL_PLUGIN_HALFHP));
    /* Een defecte standaardconfig mag op de host geen echte adressen aanroepen. */
    if (ol_vise_plugin_active(OL_PLUGIN_HALFHP)) { ol_vise_shutdown(); return; }
    tick(2);
    CHECK(ol_vise_stats()->calls == 0);
    CHECK(deck_plugin_stats().ticks == 2 && p.ped_calls == 0 && p.nlog == 0);
    ol_vise_shutdown();
    const struct { uint32_t enable, disable; int deck, half; } cases[] = {
        {0, 0, 1, 0}, {HALF, 0, 1, 1}, {HALF, DECK, 0, 1},
        {0, HALF, 1, 0}, {0, DECK | HALF, 0, 0}, {HALF, HALF, 1, 0}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        reset(); ol_vise_config_t c = config(cases[i].enable, cases[i].disable);
        CHECK(ol_vise_init(&c) == VISE_OK);
        CHECK(!!ol_vise_plugin_active(OL_PLUGIN_DECK) == cases[i].deck);
        CHECK(!!ol_vise_plugin_active(OL_PLUGIN_HALFHP) == cases[i].half);
        if (cases[i].deck) CHECK(deck_plugin_start_motion(&(deck_motion_params_t){1,-2.5f,1,0,1,2}));
        tick(3);
        CHECK(deck_plugin_stats().ticks == (uint64_t)(cases[i].deck ? 3 : 0));
        CHECK(p.ped_calls == (cases[i].half ? 3 : 0));
        CHECK(p.writes == (cases[i].half ? 1 : 0));
        CHECK(p.placements == (cases[i].deck ? 3 : 0));
        if (cases[i].half) CHECK(p.health == 100);
        if (cases[i].deck && cases[i].half) {
            CHECK(p.nlog > 1 && p.log[0].hash == COORD && p.log[1].hash == GET_PED);
            for (unsigned j = 0; j < p.nlog; ++j) if (p.log[j].hash == COORD)
                CHECK(j + 1 < p.nlog && p.log[j+1].hash == GET_PED &&
                      p.log[j].tick == p.log[j+1].tick);
        }
    }
}
static void toggles(void)
{
    reset(); ol_vise_config_t c = config(0,0);
    CHECK(ol_vise_init(&c) == VISE_OK);
    CHECK(deck_plugin_start_motion(&(deck_motion_params_t){1,-2.5f,1,0,1,2}));
    tick(2);
    uint64_t before = deck_plugin_stats().ticks;
    int places = p.placements;
    CHECK(ol_vise_plugin_set(OL_PLUGIN_HALFHP, 1) == VISE_OK);
    tick(2);
    CHECK(deck_plugin_stats().ticks == before + 2 && p.placements == places + 2);
    CHECK(ol_vise_plugin_set(OL_PLUGIN_HALFHP, 0) == VISE_OK);
    tick(2);
    CHECK(deck_plugin_stats().ticks == before + 4 && p.placements == places + 4 && p.ped_calls == 2);
    deck_plugin_stop_motion();
    CHECK(ol_vise_set_entity(31, 32, 2.0f) == VISE_OK);
    CHECK(ol_vise_plugin_set(OL_PLUGIN_DECK, 0) == VISE_OK);
    CHECK(!ol_vise_plugin_info(OL_PLUGIN_DECK));
    CHECK(ol_vise_plugin_set(OL_PLUGIN_HALFHP, 1) == VISE_OK);
    p.nlog = 0;
    CHECK(ol_vise_plugin_set(OL_PLUGIN_DECK, 1) == VISE_OK);
    CHECK(deck_plugin_start_motion(&(deck_motion_params_t){1,-2.5f,1,0,1,2}));
    tick(1);
    CHECK(p.nlog > 1 && p.log[0].hash == COORD && p.log[1].hash == GET_PED);
    CHECK(p.placed[0] == 31 && p.placed[1] == 32 && p.placed[4] == 0x40000000);
    const vise_plugin_info_v1 *di = ol_vise_plugin_info(OL_PLUGIN_DECK);
    const vise_plugin_info_v1 *hi = ol_vise_plugin_info(OL_PLUGIN_HALFHP);
    CHECK(di && hi);
    if (di && hi) {
        CHECK(di->name.len && hi->name.len && (di->name.len != hi->name.len ||
            memcmp(di->name.data, hi->name.data, di->name.len)));
        CHECK(di->version.len == strlen("0.1.0-ps5") &&
              !memcmp(di->version.data, "0.1.0-ps5", di->version.len));
        CHECK(hi->version.len == strlen("1.0.0-ps5") &&
              !memcmp(hi->version.data, "1.0.0-ps5", hi->version.len));
    }
    p.nstopped = 0;
    ol_vise_shutdown();
    CHECK(p.nstopped == 2 && p.stopped[0] == OL_PLUGIN_HALFHP && p.stopped[1] == OL_PLUGIN_DECK);
    int old = p.ped_calls;
    ol_vise_shutdown(); tick(1);
    CHECK(p.ped_calls == old && !ol_vise_plugin_active(OL_PLUGIN_HALFHP));
    CHECK(deck_plugin_stats().ticks == 0 && ol_vise_api() == NULL);
    CHECK(ol_vise_plugin_set(OL_PLUGIN_HALFHP, 1) == VISE_ERR_UNAVAILABLE);
    CHECK(ol_vise_init(&c) == VISE_OK);
    ol_vise_shutdown();
}
static void crowded_toggle(void)
{
    reset();
    ol_vise_config_t c = config(HALF, DECK);
    CHECK(ol_vise_init(&c) == VISE_OK);
    const vise_host_api_v1 *api = ol_vise_api();
    CHECK(api != NULL);
    if (!api) return;
    vise_handle_t handles[PS5_VISE_MAX_TICKS - 1] = {0};
    for (size_t i = 0; i < sizeof handles / sizeof *handles; ++i)
        CHECK(api->register_tick(api->ctx, blocker, NULL, &handles[i]) == VISE_OK);
    CHECK(ol_vise_plugin_set(OL_PLUGIN_DECK, 1) == VISE_ERR_OUT_OF_MEMORY);
    CHECK(!ol_vise_plugin_active(OL_PLUGIN_DECK) && ol_vise_plugin_active(OL_PLUGIN_HALFHP));
    tick(1);
    CHECK(p.ped_calls == 1 && deck_plugin_stats().ticks == 0);
    for (size_t i = 0; i < sizeof handles / sizeof *handles; ++i)
        CHECK(api->unregister_tick(api->ctx, handles[i]) == VISE_OK);
    ol_vise_shutdown();
}
static void ratio_and_guards(void)
{
    reset();
    CHECK(setenv("VISE_HALFHP_RATIO", "0.25", 1) == 0);
    ol_vise_config_t c = config(HALF, DECK);
    CHECK(ol_vise_init(&c) == VISE_OK);
    CHECK(ol_vise_plugin_set(OL_PLUGIN_COUNT, 1) == VISE_ERR_INVALID_ARG);
    CHECK(ol_vise_plugin_info((ol_plugin_id_t)-1) == NULL);
    p.missing = 1;
    tick(1);
    p.missing = 0;
    p.dead = 1;
    tick(1);
    CHECK(p.ped_calls == 2 && !p.writes);
    p.dead = 0;
    tick(1);
    CHECK(p.writes == 1 && p.health == 50);
    ol_vise_shutdown();
}
static void rollback(void)
{
    reset(); p.fill_slots = 1; ol_vise_config_t c = config(HALF, 0);
    CHECK(ol_vise_init(&c) == VISE_ERR_OUT_OF_MEMORY);
    CHECK(!ol_vise_plugin_active(OL_PLUGIN_DECK) && !ol_vise_plugin_active(OL_PLUGIN_HALFHP));
    CHECK(p.nstopped == 1 && p.stopped[0] == OL_PLUGIN_DECK);
    p.fill_slots = 0; p.nblockers = 0;
    CHECK(ol_vise_init(&c) == VISE_OK);
    ol_vise_shutdown();
}
static int32_t bare_capability(void *ud, const char *name, size_t len)
{
    (void)ud;
    return (len == 11 && !memcmp(name, "script_tick", len)) ||
           (len == 7 && !memcmp(name, "natives", len));
}
static vise_status_t bare_native(void *ud, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    uint64_t lanes[4] = {0};
    uint64_t address = 0;
    if (!ps5_ol_table_lookup((void *)&table, hash, &address)) return VISE_ERR_NOT_FOUND;
    if (!fake_send(ud, address, ctx->args, ctx->arg_count, lanes)) return VISE_ERR_UNAVAILABLE;
    memcpy(ctx->returns, lanes, sizeof lanes);
    ctx->return_count = hash == GET_PED ? 2 : 1;
    return VISE_OK;
}
static uint32_t bare_clock(void *ud) { (void)ud; return p.now; }
static void bare_place(void *ud, float x, float y)
{
    (void)ud; (void)x; (void)y;
    uint64_t slots[PS5_OL_MAX_SLOTS] = {PED_LO, PED_HI};
    uint64_t lanes[4];
    CHECK(fake_send(&p, 0x104, slots, 5, lanes));
}
static void bare(void)
{
    reset();
    ps5_vise_backend_t be = {.ud = &p, .invoke_native = bare_native,
        .has_capability = bare_capability};
    ps5_vise_host_t host;
    ps5_vise_host_init(&host, &be);
    vise_plugin_info_v1 a = {0}, b = {0};
    CHECK(vise_halfhp_init(&host.api, &b) == VISE_OK);
    CHECK(vise_plugin_init(&host.api, &a) == VISE_OK);
    deck_plugin_configure(&(deck_plugin_config_t){.clock = bare_clock, .place = bare_place});
    CHECK(a.name.len && b.name.len && (a.name.len != b.name.len ||
        memcmp(a.name.data, b.name.data, a.name.len)));
    CHECK(host.ticks[0].used && host.ticks[1].used && host.ticks[0].id != host.ticks[1].id);
    CHECK(deck_plugin_start_motion(&(deck_motion_params_t){1,-2.5f,1,0,1,2}));
    p.now += 50; ++p.tick;
    ps5_vise_host_run_ticks(&host, 0.05);
    CHECK(p.nlog > 1 && p.log[0].hash == GET_PED && p.log[p.nlog-1].hash == COORD);
    CHECK(p.ped_calls == 1 && deck_plugin_stats().ticks == 1);
    vise_halfhp_shutdown(&host.api);
    CHECK(!host.ticks[0].used && host.ticks[1].used);
    p.now += 50; ++p.tick;
    ps5_vise_host_run_ticks(&host, 0.05);
    CHECK(p.ped_calls == 1 && deck_plugin_stats().ticks == 2);
    vise_plugin_shutdown(&host.api);
    CHECK(!host.ticks[0].used && !host.ticks[1].used);
    ps5_vise_host_run_ticks(&host, 0.05);
    CHECK(deck_plugin_stats().ticks == 0);
}
int main(void)
{
    oracle(); modes(); toggles(); crowded_toggle(); ratio_and_guards(); rollback(); bare();
    reset();
    printf("MULTI CHECKS: %u/%u\n", checks - failures, checks);
    return failures != 0;
}
