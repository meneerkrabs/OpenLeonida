#include "spooner_trailer.h"
#include "fx.h"
#include "spooner_effects.h"
#include "spooner_menu.h"
#include "spooner_spawn.h"
#include "offsets.h"

#define N_ATTACH_TRAILER 0x71a4530u  /* TSV 3020; shapes 0x6da4530: 5 slots. */
#define N_IS_ATTACHED 0x719d6f0u     /* TSV 599; v0.6 .text 0x14600..0x14617. */
#define N_PED_SEAT 0x6eecd00u        /* TSV 5757; driver returns -1 (vehsub_parts.c). */
#define N_VEHICLE_OF_PED 0x6eeeb50u   /* TSV 5942; shapes 0x6aeeb50: [ped0,ped1,includeLast] -> Entity. */
#define N_HAS_TRAILER 0x71b2200u      /* TSV 5087; v0.6 .text 0x119a2..0x119b4: [vehicle0,vehicle1] -> bit 0. */
#define N_DETACH_TRAILER 0x71aaca0u   /* TSV 5048; v0.6 .text 0x11ad1..0x11adb: [vehicle0,vehicle1]. */
#define N_ENTITY_TYPE 0x6f5ba70u      /* TSV 2389; [entity0,entity1] -> type, 2 = vehicle. */
#define N_FORWARD 0x6f67370u          /* TSV 4223; GET_ENTITY_FORWARD_VECTOR, [entity0,entity1] -> vec3. */

/* v0.6 .text 0x11c36..0x11cf8: arg 16..21, six u64 models at VMA 0xfbb60.
 * These are loose props at player XY + 2.5 × ped forward, same Z. Not a weld or vehicle attachment. */
static const uint64_t kTowParts[] = {
    0xc1d577a256c0db87ULL, 0xb6410b08dd393fe1ULL, 0x874ee829afa7ec25ULL,
    0xb28d094657de7e73ULL, 0x0d814d61636381d2ULL, 0xcbd60d5438751751ULL,
};
static int s_pending;
static FxEntity s_confirm;
static unsigned s_confirm_ticks;

int spooner_trailer_action(int page, uint8_t action, int arg)
{
    if (page != SPOONER_MENU_PAGE_TOWING) return 0;
    if (!((action == SPOONER_MENU_ACTION_ATTACH_TRAILER && arg == 4) ||
          (action == SPOONER_MENU_ACTION_DETACH_TRAILER && arg == 5) ||
          (action == SPOONER_MENU_ACTION_TOW_PART && arg >= 16 && arg <= 21))) return 0;
    int empty = 0;
    return __atomic_compare_exchange_n(&s_pending, &empty, arg, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

static int has_trailer(const FxEntity* vehicle)
{
    uint64_t out[4] = {0, 0, 0, 0};
    fx_native(N_HAS_TRAILER, vehicle->slot, 2, out); /* .text 0x119ac and post-attach 0x11b9c */
    return (out[0] & 1u) != 0;
}

static int detach(void)
{
    uint64_t out[4] = {0, 0, 0, 0};
    FxEntity player;
    if (!fx_player(&player)) return 0;
    /* Use the named 3-slot native, not v0.6's unnamed context-vehicle lookup. */
    const uint64_t args[3] = {player.slot[0], player.slot[1], 0};
    fx_native(N_VEHICLE_OF_PED, args, 3, out);
    FxEntity vehicle = {{out[0], out[1]}};
    if (!fx_valid(vehicle)) return 0;
    fx_native(N_ENTITY_TYPE, vehicle.slot, 2, out);
    if ((uint32_t)out[0] != 2u || !has_trailer(&vehicle)) return 0;
    /* .text 0x11a7f uses 30 m in XY from player to vehicle; guard against a remote result. */
    FxVec3 p, v;
    if (!fx_coords(player, &p) || !fx_coords(vehicle, &v)) return 0;
    float dx = p.x - v.x, dy = p.y - v.y;
    if (!(dx * dx + dy * dy < 900.0f)) return 0;
    fx_native(N_DETACH_TRAILER, vehicle.slot, 2, 0);
    return !has_trailer(&vehicle);
}

/* FUN_00165cc8 and FUN_0015ee68: a resolved type-2 vehicle, valid layout,
 * and no seats on the trailer candidate. Do not treat an unknown layout as zero seats. */
static int vehicle_seats(FxEntity entity)
{
    const uint64_t resolve[] = {(uintptr_t)&entity};
    uintptr_t obj = fx_call(GAME_ENTITY_FROM_HANDLE, resolve, 1);
    if (!obj || (fx_read32(obj + 0x30) & 0xffu) != 2) return -1;
    const uint64_t key[] = {fx_read32(obj + 0x9c)};
    uintptr_t layout = fx_call(GAME_VEHICLE_LAYOUT, key, 1);
    if (!layout) return -1;
    uintptr_t seats = fx_read64(layout + 0x670);
    if (!seats) seats = fx_read64(layout + 0x668);
    /* A valid no-seat layout can omit both seat blocks (FUN_0015ee68). */
    return seats ? (int)((fx_read32(seats + 0x83c) >> 8) & 0xffu) : 0;
}

static float distance_xy(FxVec3 a, FxVec3 b)
{
    float dx = a.x - b.x, dy = a.y - b.y;
    return dx * dx + dy * dy;
}

static int attach(void)
{
    FxEntity player;
    FxVec3 from, at;
    if (s_confirm_ticks || !fx_player(&player) || !fx_coords(player, &from)) return 0;
    uint64_t out[4] = {0};
    const uint64_t current[] = {player.slot[0], player.slot[1], 0};
    fx_native(N_VEHICLE_OF_PED, current, 3, out);
    FxEntity car = {{out[0], out[1]}};
    if (!fx_valid(car) || vehicle_seats(car) <= 0 || !fx_coords(car, &at) ||
        !(distance_xy(from, at) < 900.0f) || has_trailer(&car)) return 0;
    out[0] = 0;
    fx_native(N_PED_SEAT, player.slot, 2, out);
    if ((int32_t)out[0] != -1) return 0;

    /* v0.6 .text 0x14525..0x1465c: nearest candidate in XY from the car,
     * below 30 m, distinct and not already attached. The port uses its bounded
     * handle scan and leaves v0.6's vehicle reconfiguration out. */
    FxEntity nearby[64], best = {{0, 0}};
    int n = fx_nearby_vehicles(60.0f, nearby, 64);
    float best_distance = 900.0f;
    for (int i = 0; i < n; ++i) {
        FxEntity candidate = nearby[i];
        if (!fx_valid(candidate) || (candidate.slot[0] == car.slot[0] && candidate.slot[1] == car.slot[1])) continue;
        FxVec3 target;
        if (!fx_coords(candidate, &target)) continue;
        float distance = distance_xy(at, target);
        if (!(distance < best_distance) || vehicle_seats(candidate) != 0) continue;
        out[0] = 0;
        fx_native(N_IS_ATTACHED, candidate.slot, 2, out);
        if (out[0] & 1u) continue;
        best = candidate;
        best_distance = distance;
    }
    if (!fx_valid(best)) return 0;
    const uint64_t args[] = {car.slot[0], car.slot[1], best.slot[0], best.slot[1], 0};
    fx_native(N_ATTACH_TRAILER, args, 5, 0); /* v0.6 .text 0x11b0f..0x11b3b */
    s_confirm = car;
    s_confirm_ticks = 15; /* v0.6 .text 0x11b77..0x11b9c */
    return 1;
}

static int tow_part(int arg)
{
    if (spooner_effects_count(SPOONER_KIND_ANY) >= SPOONER_ROSTER_MAX) return 0;
    FxEntity player;
    FxVec3 at;
    uint64_t out[4] = {0, 0, 0, 0};
    if (!fx_player(&player) || !fx_coords(player, &at)) return 0;
    fx_native(N_FORWARD, player.slot, 2, out);
    FxVec3 dir = fx_vec3(out);
    if (!(dir.x * dir.x + dir.y * dir.y > 0.0001f)) return 0;
    const float pos[3] = {at.x + 2.5f * dir.x, at.y + 2.5f * dir.y, at.z};
    return spooner_spawn_request_loose_at(kTowParts[arg - 16], pos);
}

void spooner_trailer_tick(void)
{
    int arg = __atomic_exchange_n(&s_pending, 0, __ATOMIC_SEQ_CST);
    if (s_confirm_ticks && !--s_confirm_ticks) {
        if (has_trailer(&s_confirm)) fx_sound_ok();
        else fx_sound_fail();
    }
    if (arg == 4) {
        if (!attach()) fx_sound_fail();
    } else if (arg == 5) {
        if (detach()) {
            s_confirm_ticks = 0;
            fx_sound_ok();
        } else fx_sound_fail();
    } else if (arg && !tow_part(arg)) {
        fx_sound_fail();
    }
}
