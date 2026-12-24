#include "ship_stationary_game.h"
#include "fx.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int have_player, have_coords, have_heading, have_water, have_los;
static float px = -2352.0f, py = -5528.0f, pz = 6.4f, ph = 0.0f, water = 0.13f, lz = 0.0f;
static int los_hit, los_done;
static int player_calls, coords_calls, heading_calls, water_calls, los_calls;

int fx_player(FxEntity *out)
{
    player_calls++;
    if (!have_player) return 0;
    out->slot[0] = 11; out->slot[1] = 22;
    return 1;
}

int fx_coords(FxEntity e, FxVec3 *out)
{
    coords_calls++;
    assert(e.slot[0] == 11 && e.slot[1] == 22);
    if (!have_coords) return 0;
    out->x = px; out->y = py; out->z = pz;
    return 1;
}

int fx_heading(FxEntity e, float *out)
{
    heading_calls++;
    assert(e.slot[0] == 11 && e.slot[1] == 22);
    if (!have_heading) return 0;
    *out = ph;
    return 1;
}

int fx_water_height(float x, float y, float z, float *out)
{
    water_calls++;
    assert(x == 1500.0f && y == -2600.0f && z == 10.0f);
    if (!have_water) return 0;
    *out = water;
    return 1;
}

int fx_los(float ax, float ay, float az, float bx, float by, float bz,
           const uint64_t *ignore, uint32_t flags, FxLos *out)
{
    los_calls++;
    assert(ax == 1500.0f && ay == -2600.0f && az == 20.0f);
    assert(bx == 1500.0f && by == -2600.0f && bz == 0.0f);
    assert(ignore == NULL && flags == 0x1ffu);
    if (!have_los) return 0;
    out->hit = los_hit;
    out->x = los_hit ? 1500.0f : 0.0f;
    out->y = los_hit ? -2600.0f : 0.0f;
    out->z = los_hit ? lz : 0.0f;
    return los_done;
}

static ss_adapter make_adapter(ss_ops *ops)
{
    ss_adapter a;
    ship_stationary_game_ops(ops);
    ss_init(&a, ops);
    ss_set_enabled(&a, true);
    return a;
}

static ss_result run_probe(ss_adapter *a)
{
    ss_result r = ss_probe(a, 0x53545031u);
    for (int i = 0; i < 4 && r == SS_WAIT; ++i) r = ss_tick(a);
    return r;
}

static void reset_all(void)
{
    have_player = have_coords = have_heading = have_water = have_los = 1;
    los_hit = 0; los_done = 1; lz = 0;
    px = -2352.0f; py = -5528.0f; pz = 6.4f; ph = 0.0f; water = 0.13f;
    player_calls = coords_calls = heading_calls = water_calls = los_calls = 0;
}

int main(void)
{
    reset_all();
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ops.probe && !ops.spawn_plate && !ops.read_plate && !ops.remove_plate);
    assert(run_probe(&a) == SS_OK);
    assert(a.state == SS_PROBED && !ss_aboard(&a));
    assert(a.reading.player_valid && a.reading.heading_valid && a.reading.water_valid);
    assert(a.reading.water_ok && a.reading.los_valid && a.reading.los_ok && !a.reading.los_hit);
    assert(a.reading.px == px && a.reading.py == py && a.reading.pz == pz);
    assert(a.reading.heading == ph && a.reading.ground_z == water);
    assert(player_calls == 1 && coords_calls == 1 && heading_calls == 1);
    assert(water_calls == 1 && los_calls == 1);
    assert(ss_board_request(&a, 0x53545032u) == SS_BUSY);
    assert(ss_leave(&a) == SS_OK);
    assert(ss_board_request(&a, 0x53545032u) == SS_UNAVAILABLE);

    reset_all(); have_player = 0;
    a = make_adapter(&ops);
    assert(run_probe(&a) == SS_NOT_SAFE);
    assert(!a.reading.player_valid && coords_calls == 0);
    assert(ss_leave(&a) == SS_OK);

    reset_all(); have_heading = 0;
    a = make_adapter(&ops);
    assert(run_probe(&a) == SS_NOT_SAFE && !a.reading.heading_valid);
    assert(ss_leave(&a) == SS_OK);

    reset_all(); have_water = 0;
    a = make_adapter(&ops);
    assert(run_probe(&a) == SS_NOT_SAFE && !a.reading.water_valid);
    assert(ss_leave(&a) == SS_OK);

    reset_all(); los_done = 0;
    a = make_adapter(&ops);
    assert(run_probe(&a) == SS_NOT_SAFE && !a.reading.los_valid);
    assert(ss_leave(&a) == SS_OK);

    reset_all(); los_hit = 1; lz = 0.5f;
    a = make_adapter(&ops);
    assert(run_probe(&a) == SS_OK);
    assert(a.reading.los_hit && a.reading.ground_z == 0.5f);
    assert(ss_leave(&a) == SS_OK);

    puts("PASS ship_stationary game probe fake");
    return 0;
}
