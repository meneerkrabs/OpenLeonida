#include "teleport_rest_menu.h"
#include "tables.h"
#include "fx.h"
#include "spooner_more.h"

/* v0.6 .text 0x291fb loads the choice into r9d; 0x29224 calls FUN_0015c7e7.
 * That scan uses filter == 0 || FUN_0015ee07(object) == filter before finding a seat.
 * FUN_0015ee07 reads the model (object+0x20 -> info+0x60) then compares the model and byte +0xd
 * in the 327 ordered 16-byte rows at vaddr 0xf1e30. Open kVeh preserves those models and flag bytes.
 * The caller obtains the model through the existing vehsub_game_vehicle_model seam. This function is pure. */
int teleport_rest_nearest_matches(int32_t filter, uint64_t model)
{
    if (filter == 0) return 1;
    if (filter < 1 || filter > 4 || !model) return 0;
    for (unsigned i = 0; i < sizeof kVeh / sizeof kVeh[0]; ++i) {
        const VehicleRow* row = &kVeh[i];
        if ((row->u_00 | ((uint64_t)row->u_04 << 32)) != model) continue;
        unsigned flags = (row->u_0c >> 8) & 0xff;
        if (flags & 4) return filter == 3;
        if (flags & 8) return filter == 4;
        if (flags & 3) return 0;
        return filter == (i - 0x9fu < 0x1bu ? 2 : 1);
    }
    return 0;
}

/* Local analogue of vehx boost (0x6ca6f / 0x6cab7), not an assertion
 * about the unknown 55/6 scalar. Only the occupied vehicle, no last car. */
#define TR_CAR 0x6eeeb50u /* v0.6 0x197a5 */
#define TR_SPEED 0x6f64340u /* v0.6 0x6ca61 */
#define TR_VELOCITY 0x6f61490u /* v0.6 0x6caac */
static int launch(void)
{
    FxEntity ped;
    if (!fx_player(&ped)) return 0;
    uint64_t args[] = {ped.slot[0], ped.slot[1], 0, 0}, out[4] = {0};
    fx_native(TR_CAR, args, 3, out);
    if (!(out[0] | out[1]) || (out[0] == ped.slot[0] && out[1] == ped.slot[1]) ||
        !fx_entity_from_handle(out)) return 0;
    args[0] = out[0]; args[1] = out[1];
    fx_native(TR_SPEED, args, 3, out);
    FxVec3 speed = fx_vec3(out);
    if (!__builtin_isfinite(speed.x) || !__builtin_isfinite(speed.y) || !(speed.z < 15.f) ||
        !__builtin_isfinite(speed.z)) return 0;
    args[2] = fx_xy(speed.x, speed.y);
    args[3] = fx_float(15.f);
    fx_native(TR_VELOCITY, args, 4, 0);
    return 1;
}

/* FUN_001ab7a9 case 0x36 (0xab958/0xab95b) only publishes arg at 0x146b90.
 * The identified consumer at 0x6ad0 reads and clears it, 0x6b33 logs it, and 0x7c9e can requeue it.
 * Arg 8 (Reveal map) is transcribed in spooner_more.c: 0x1104 cells of 0x30 per tick over
 * 0x6d15a90, exactly as v0.6 .text 0x88ad/0x77f3 do it. Arg 6 uses the bounded velocity path above. */
int teleport_rest_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    if (action == 55 && page == 45 && arg == 8) {
        spooner_more_reveal_begin();
        return 1;
    }
    if (action == 55 && page == TELEPORT_REST_VEHICLES_PAGE && arg == 6) {
        if (launch()) { fx_sound_ok(); return 1; }
        fx_sound_fail();
    }
    return 0;
}

void teleport_rest_effects_tick(void)
{
    /* The type choice is read when a Nearest vehicle request is served. No per-frame mutation. */
    if (spooner_more_reveal_tick() && spooner_more_reveal_done_pending())
        fx_sound_ok(); /* v0.6 raises "Map fog revealed" once; the port has no toast primitive */
}
