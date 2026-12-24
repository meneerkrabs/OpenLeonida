#include "ship_stationary_game.h"
#include "fx.h"
#include <stddef.h>

#define SHIP_HOME_X 1500.0f
#define SHIP_HOME_Y (-2600.0f)

typedef union { float f; uint32_t u; } ss_float_bits;

static int finite32(float v)
{
    ss_float_bits b = {.f = v};
    return (b.u & 0x7f800000u) != 0x7f800000u;
}

static int game_probe(void *ctx, uint64_t token, ss_reading *out)
{
    (void)ctx;
    (void)token;
    if (!out) return -1;
    ss_reading r = {0};
    FxEntity ped = {{0, 0}};
    FxVec3 pos = {0, 0, 0};
    if (fx_player(&ped) && fx_coords(ped, &pos) &&
        finite32(pos.x) && finite32(pos.y) && finite32(pos.z)) {
        r.player_valid = true;
        r.px = pos.x; r.py = pos.y; r.pz = pos.z;
        float heading = 0;
        if (fx_heading(ped, &heading) && finite32(heading)) {
            r.heading_valid = true;
            r.heading = heading;
        }
    }
    float water = 0;
    if (fx_water_height(SHIP_HOME_X, SHIP_HOME_Y, 10.0f, &water)) {
        r.water_valid = true;
        r.water_ok = finite32(water) != 0;
    }
    FxLos los = {0, 0, 0, 0};
    if (fx_los(SHIP_HOME_X, SHIP_HOME_Y, 20.0f, SHIP_HOME_X, SHIP_HOME_Y, 0.0f,
               NULL, 0x1ffu, &los)) {
        r.los_valid = true;
        r.los_hit = los.hit != 0;
        r.los_ok = true;
        r.ground_z = los.hit ? los.z : water;
    }
    *out = r;
    return 1;
}

void ship_stationary_game_ops(ss_ops *out)
{
    if (!out) return;
    *out = (ss_ops){.ctx = NULL, .probe = game_probe, .spawn_plate = NULL,
                    .read_plate = NULL, .remove_plate = NULL};
}
