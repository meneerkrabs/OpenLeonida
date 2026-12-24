#include "ship_stationary_game.h"
#include "fx.h"
#include "spooner_effects.h"
#include <stddef.h>

#define SHIP_HOME_X 1500.0f
#define SHIP_HOME_Y (-2600.0f)

/* Only a hosted unit test may exercise the fake task. A pad tick does not
 * establish a script maker, Native module type or a pinned Task<Prop>. */
#if defined(SS_HOST_PLATE_FAKE) && __STDC_HOSTED__ && !defined(OL_VISE)
#define SS_TEST_CREATOR 1
#define PLATE_Z 28.0f
#define PLATE_MODEL UINT64_C(0xdf8cca00be5bd741) /* prop_am_barge_01a */
#define CREATE_OBJECT_ASYNC UINT64_C(0x7018150)
#define TASK_ENTITY_LO 0x28u
#define TASK_ENTITY_HI 0x30u

static uintptr_t plate_task;

static int handle_valid(ss_handle h)
{
    return (h.slot[0] | h.slot[1]) != 0;
}

static FxEntity as_entity(ss_handle h)
{
    FxEntity e = {{h.slot[0], h.slot[1]}};
    return e;
}
#endif

static int game_probe(void *ctx, uint64_t token, ss_reading *out)
{
    (void)ctx;
    (void)token;
    ss_reading r = {0};
    FxEntity ped = {{0, 0}};
    FxVec3 pos = {0, 0, 0};
    if (fx_player(&ped) && fx_coords(ped, &pos)) {
        r.player_valid = true;
        float heading = 0;
        if (fx_heading(ped, &heading)) r.heading_valid = true;
    }
    float water = 0;
    if (fx_water_height(SHIP_HOME_X, SHIP_HOME_Y, 10.0f, &water)) {
        r.water_valid = true;
        r.water_ok = true;
    }
    FxLos los = {0, 0, 0, 0};
    if (fx_los(SHIP_HOME_X, SHIP_HOME_Y, 20.0f, SHIP_HOME_X, SHIP_HOME_Y, 0.0f,
               NULL, 0x1ffu, &los)) {
        r.los_valid = true;
        r.los_hit = los.hit != 0;
        r.los_ok = true;
    }
    *out = r;
    return 1;
}

#ifdef SS_TEST_CREATOR
static int game_spawn_plate(void *ctx, uint64_t token, ss_handle *out)
{
    (void)ctx;
    (void)token;
    out->slot[0] = 0;
    out->slot[1] = 0;
    if (!plate_task) {
        uint64_t cells[11] = {
            PLATE_MODEL, fx_xy(SHIP_HOME_X, SHIP_HOME_Y), fx_float(PLATE_Z),
            0, 1, 0, 0, 0, 0, 0, 0,
        };
        uint64_t r[4] = {0, 0, 0, 0};
        fx_native(CREATE_OBJECT_ASYNC, cells, 11, r);
        plate_task = (uintptr_t)r[0];
        if (!plate_task) return -1;
        return 0;
    }
    if (plate_task < 0x10000u || plate_task >= UINT64_C(0x800000000000) || (plate_task & 7u))
        return -1;
    uint32_t status = (fx_read32(plate_task + 0x10u) >> 16) & 0xffu;
    if (status != 5u && status != 6u && status != 7u) return 0;
    uint64_t lo = fx_read64(plate_task + TASK_ENTITY_LO);
    uint64_t hi = fx_read64(plate_task + TASK_ENTITY_HI);
    plate_task = 0;
    if (status != 5u || !(lo | hi)) return -1;
    FxEntity e = {{lo, hi}};
    if (!fx_exists(e) || fx_model(e) != PLATE_MODEL) return -1;
    out->slot[0] = lo;
    out->slot[1] = hi;
    return 1;
}

static int game_read_plate(void *ctx, uint64_t token, ss_handle handle, bool *alive)
{
    (void)ctx;
    (void)token;
    *alive = false;
    if (!handle_valid(handle)) return 1;
    FxEntity e = as_entity(handle);
    *alive = fx_exists(e) && fx_model(e) == PLATE_MODEL;
    return 1;
}

static int game_remove_plate(void *ctx, uint64_t token, ss_handle handle, bool *removed)
{
    (void)ctx;
    (void)token;
    *removed = false;
    if (!handle_valid(handle)) return -1;
    FxEntity e = as_entity(handle);
    if (!fx_exists(e)) { *removed = true; return 1; }
    if (fx_model(e) != PLATE_MODEL) return 0; /* foreign model: quarantine, never delete */
    if (!spooner_effects_remove_object(e)) return 0;
    *removed = !fx_exists(e);
    return *removed ? 1 : 0;
}
#endif

void ship_stationary_game_ops(ss_ops *out)
{
    if (!out) return;
    *out = (ss_ops){.probe = game_probe};
#ifdef SS_TEST_CREATOR
    out->spawn_plate = game_spawn_plate;
    out->read_plate = game_read_plate;
    out->remove_plate = game_remove_plate;
#endif
}
