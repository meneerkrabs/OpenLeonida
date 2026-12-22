#include "ol_vise_glue.h"
#include <string.h>

#include "ol_action_native.h"

#define SET_ENTITY_COORDS_NO_OFFSET UINT64_C(0x53E25C7ADC65CCAE)

const ol_plugin_entry_t ol_vise_plugins[OL_PLUGIN_COUNT] = {
    [OL_PLUGIN_DECK] = {"deck-plugin", vise_plugin_init, vise_plugin_shutdown},
    [OL_PLUGIN_HALFHP] = {"vise-halfhp", vise_halfhp_init, vise_halfhp_shutdown},
};

#ifdef OL_VISE_TEST
void ol_test_before_init(ol_plugin_id_t id, const vise_host_api_v1 *api);
void ol_test_stopped(ol_plugin_id_t id);
#endif

static struct ol_state {
    ps5_vise_host_t host;
    ps5_ol_backend_t backend;
    ps5_ol_table_t table;
    ol_vise_config_t cfg;
    uint32_t now;
    int loaded;
    uint32_t active;
    vise_plugin_info_v1 info[OL_PLUGIN_COUNT];
    vise_status_t status;
    uint64_t lanes[4];
} state;

static int denied(void *user, uint64_t hash)
{
    (void)user;
    return hash == UINT64_C(0x5CE1AA79C886F927) || hash == UINT64_C(0xAEF704E212175383);
}

static int32_t capability(void *user, const char *name, size_t n)
{
    (void)user;
    return name && ((n == 11 && !memcmp(name, "script_tick", 11)) ||
                    (n == 7 && !memcmp(name, "natives", 7)));
}

static int send_slots(void *user, uint64_t handler, const uint64_t slots[PS5_OL_MAX_SLOTS],
                      uint32_t count, uint64_t lanes[4])
{
    if (state.cfg.send)
        return state.cfg.send(state.cfg.user, handler, slots, count, lanes);
    /* Alleen het vijfslot-plaatsingsbericht omzetten naar de Vector3 van apply_group. */
    uint64_t address;
    if (count == 5 && ps5_ol_table_lookup(user, SET_ENTITY_COORDS_NO_OFFSET, &address)
        && handler == address) {
        uint64_t packed[8] = {slots[0], slots[1], slots[2] | (slots[3] << 32), slots[4], 1};
        return ol_action_native((uintptr_t)handler, packed, 8, lanes);
    }
    return ol_action_native((uintptr_t)handler, slots, (int)count, lanes);
}

static uint32_t tick_clock(void *user)
{
    (void)user;
    return state.now;
}

static uint64_t bits(float v)
{
    uint32_t u;
    memcpy(&u, &v, sizeof u);
    return u;
}

static void place(void *user, float x, float y)
{
    (void)user;
    const uint64_t *entity = state.cfg.entity;
    if (!(entity[0] | entity[1])) {
        state.status = VISE_ERR_INVALID_ARG;
        return;
    }
    vise_native_ctx_v1 call = {.size = sizeof call, .arg_count = 5,
        .args = {entity[0], entity[1], bits(x), bits(y), bits(state.cfg.z)}};
    const vise_host_api_v1 *api = &state.host.api;
    state.status = api->invoke_native(api->ctx, SET_ENTITY_COORDS_NO_OFFSET, &call);
    memcpy(state.lanes, call.returns, sizeof state.lanes);
}

int ol_vise_plugin_active(ol_plugin_id_t id)
{
    return (unsigned)id < OL_PLUGIN_COUNT && (state.active & (1u << id));
}

const vise_plugin_info_v1 *ol_vise_plugin_info(ol_plugin_id_t id)
{
    return ol_vise_plugin_active(id) ? &state.info[id] : NULL;
}

static vise_status_t start_plugin(ol_plugin_id_t id)
{
#ifdef OL_VISE_TEST
    ol_test_before_init(id, &state.host.api);
#endif
    vise_plugin_info_v1 info = {0};
    vise_status_t rc = ol_vise_plugins[id].init(&state.host.api, &info);
    if (rc != VISE_OK) return rc;
    if (id == OL_PLUGIN_DECK) {
        deck_plugin_config_t deck = {.clock = tick_clock, .place = place};
        deck_plugin_configure(&deck);
    }
    state.info[id] = info;
    state.active |= 1u << id;
    return VISE_OK;
}

static void stop_plugin(ol_plugin_id_t id)
{
    if (!ol_vise_plugin_active(id)) return;
    ol_vise_plugins[id].shutdown(&state.host.api);
    state.active &= ~(1u << id);
    state.info[id] = (vise_plugin_info_v1){0};
#ifdef OL_VISE_TEST
    ol_test_stopped(id);
#endif
}

vise_status_t ol_vise_plugin_set(ol_plugin_id_t id, int on)
{
    if ((unsigned)id >= OL_PLUGIN_COUNT) return VISE_ERR_INVALID_ARG;
    if (!state.loaded) return VISE_ERR_UNAVAILABLE;
    if (!!on == ol_vise_plugin_active(id)) return VISE_OK;
    if (!on) {
        stop_plugin(id);
        return VISE_OK;
    }
    /* Eerste vrije slot wint. Registreer een al actieve opvolger opnieuw. */
    if (id != OL_PLUGIN_DECK || !ol_vise_plugin_active(OL_PLUGIN_HALFHP))
        return start_plugin(id);
    stop_plugin(OL_PLUGIN_HALFHP);
    vise_status_t rc = start_plugin(id);
    if (rc == VISE_OK) {
        rc = start_plugin(OL_PLUGIN_HALFHP);
        if (rc == VISE_OK) return rc;
        stop_plugin(id);
    }
    /* Ook bij een volle host blijft het oorspronkelijke slot beschikbaar. */
    vise_status_t restored = start_plugin(OL_PLUGIN_HALFHP);
    return restored == VISE_OK ? rc : restored;
}

vise_status_t ol_vise_init(const ol_vise_config_t *config)
{
    if (state.loaded) return VISE_OK;
    if (!config || !config->clock) return VISE_ERR_INVALID_ARG;
    state.cfg = *config;
    state.table = config->table ? *config->table : ol_native_table;
    ps5_ol_backend_config_t callbacks = {
        .ud = &state.table, .lookup = ps5_ol_table_lookup, .send = send_slots,
        .deny = denied, .has_capability = capability
    };
    ps5_ol_backend_init(&state.backend, &callbacks);
    ps5_vise_host_init(&state.host, ps5_ol_backend_base(&state.backend));
    ps5_ol_backend_install_host_hooks(&state.host);
    state.now = config->clock(config->user);
    state.status = VISE_ERR_UNAVAILABLE;
    state.loaded = 1;
    uint32_t mask = ((1u << OL_PLUGIN_DECK) | config->plugin_enable) & ~config->plugin_disable;
    for (unsigned i = 0; i < OL_PLUGIN_COUNT; ++i) {
        if (!(mask & (1u << i))) continue;
        vise_status_t rc = start_plugin((ol_plugin_id_t)i);
        if (rc != VISE_OK) {
            ol_vise_shutdown();
            return rc;
        }
    }
    return VISE_OK;
}

vise_status_t ol_vise_set_entity(uint64_t lo, uint64_t hi, float z)
{
    if (!state.loaded || deck_plugin_stats().active) return VISE_ERR_UNAVAILABLE;
    state.cfg.entity[0] = lo;
    state.cfg.entity[1] = hi;
    state.cfg.z = z;
    return VISE_OK;
}

void ol_vise_tick(void)
{
    if (!state.loaded) return;
    uint32_t prev = state.now;
    state.now = state.cfg.clock(state.cfg.user);
    ps5_vise_host_run_ticks(&state.host, (state.now - prev) / 1000.0);
}

void ol_vise_shutdown(void)
{
    if (!state.loaded) return;
    for (unsigned i = OL_PLUGIN_COUNT; i > 0; --i) stop_plugin((ol_plugin_id_t)(i - 1));
    state = (struct ol_state){0};
}

const vise_host_api_v1 *ol_vise_api(void)
{
    return state.loaded ? &state.host.api : NULL;
}

const ps5_ol_stats_t *ol_vise_stats(void)
{
    return ps5_ol_backend_stats(&state.backend);
}

vise_status_t ol_vise_last_placement(uint64_t lanes[4])
{
    if (!state.loaded) return VISE_ERR_UNAVAILABLE;
    if (lanes && state.status == VISE_OK) memcpy(lanes, state.lanes, sizeof state.lanes);
    return state.status;
}
