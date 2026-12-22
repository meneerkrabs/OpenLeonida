/* v0.6 image offsets become runtime handlers by adding 0x400000.
 * All native slot counts below are from parity/v06/actions/shapes.json,
 * except GET_ENTITY_FORWARD_VECTOR (resolve_shape.py --offset 0x6b67370). */
#include "vehx_menu.h"
#include "vehx_effects.h"
#include "fx.h"
#include "globals.h"

static uint32_t pending;
static FxEntity visual_car, alarm_car;

static FxEntity current_vehicle(void)
{
    FxEntity ped;
    if (!fx_player(&ped)) return (FxEntity){{0, 0}};
    const uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
    uint64_t out[4] = {0};
    /* .text 0x180de..0x180f6: GET_VEHICLE_PED_IS_IN(ped, false). */
    fx_native(0x6eeeb50, args, 3, out);
    return (FxEntity){{out[0], out[1]}};
}

static int same(FxEntity a, FxEntity b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static void entity_call(uintptr_t handler, FxEntity car)
{
    const uint64_t args[] = {car.slot[0], car.slot[1]};
    fx_native(handler, args, 2, 0);
}

static void slot_call(uintptr_t handler, FxEntity car, uint64_t slot)
{
    const uint64_t args[] = {car.slot[0], car.slot[1], slot};
    fx_native(handler, args, 3, 0);
}

static uint64_t entity_get(uintptr_t handler, FxEntity car)
{
    const uint64_t args[] = {car.slot[0], car.slot[1]};
    uint64_t out[4] = {0};
    fx_native(handler, args, 2, out);
    return out[0];
}

static void fuel(FxEntity car, float level)
{
    /* Actions 33/35: .text 0x18132..0x18166 and 0x1825b; tick 0x352bb..0x352ca.
     * TSV 1040: (Entity veh, float p1). */
    slot_call(0x719a840, car, fx_float(level));
}

static void flip(FxEntity car)
{
    /* Action 39: .text 0x181e3..0x1822a, BSS request 9. Low slot at 0xd38b4 = 1,
     * v0.6 vmovss clears the remaining used lanes. Auto flip 0x15b54..0x15bb4 uses the same arguments. */
    const uint64_t args[] = {car.slot[0], car.slot[1], 1, 0, 0};
    uint64_t out[4] = {0};
    fx_native(0x71b2690, args, 5, out);
}

static void repair(FxEntity car)
{
    const uint64_t full = fx_float(1.0f);
    slot_call(0x71a6780, car, full); /* 0x18110 / 0x18bfe */
    slot_call(0x71a1450, car, full); /* 0x18c29 */
    slot_call(0x71b2700, car, full); /* 0x18c3b */
    for (unsigned i = 0; i < 8; ++i) slot_call(0x719ea20, car, i); /* 0x18c4a..0x18c75 */
    slot_call(0x71a3fa0, car, 0); /* 0x18c77..0x18ca2 */
    entity_call(0x7195430, car); /* 0x18cc0 -> 0x1822a; TSV 2230 SET_VEHICLE_FIXED */
}

static void damage(FxEntity car, uint32_t token)
{
    /* FUN_0016d943, 0x6d959..0x6d98d: token, four qwords at 0xd3d20, then two zeroes. */
    const uint64_t args[] = {car.slot[0], car.slot[1], token, fx_float(1.0f), 1, 0, 0, 0, 0};
    fx_native(0x52f2620, args, 9, 0);
}

static int boost(FxEntity car)
{
    /* Action 29: 0xab988 -> 0x15e63..0x15e86, scalar 15.0 at 0xd360c.
     * FUN_0016ca09 calls 0x6b64340(car, 0) @ 0x6ca6f, then adds the forward
     * vector * 15 and calls 0x6b61490 @ 0x6cab7. Read the forward vector via the
     * named GET_ENTITY_FORWARD_VECTOR native (TSV 4223) rather than reading object+0x50..0x58. */
    uint64_t args[] = {car.slot[0], car.slot[1], 0, 0};
    uint64_t out[4] = {0};
    fx_native(0x6f64340, args, 3, out);
    FxVec3 speed = fx_vec3(out);
    fx_native(0x6f67370, args, 2, out);
    FxVec3 front = fx_vec3(out);
    float length2 = front.x * front.x + front.y * front.y + front.z * front.z;
    if (!(length2 > 0.5f && length2 < 1.5f)) return 0;
    args[2] = fx_xy(speed.x + 15.0f * front.x, speed.y + 15.0f * front.y);
    args[3] = fx_float(speed.z + 15.0f * front.z);
    fx_native(0x6f61490, args, 4, 0);
    return 1;
}

/* 58 dispatches its arg to 0x11a3a0 (0xab94d). Both 525 and 529 take the last-car
 * branch (.text 0x3e853..0x3e929 -> 0x9b422..0x9b45b). The resolver miscounts
 * 0x6d9f040 as one slot by counting the negative-arg debug write at 0x719f0fe;
 * the actual game body 0x719f068..0x719f0f9 never reads an arg. v0.6 passes zero. */
static int last_command(uint32_t command)
{
    uint64_t out[4] = {0};
    fx_native(0x719f040, 0, 0, out);
    FxEntity last = {{out[0], out[1]}};
    if (!fx_valid(last)) return 0;
    if (command == 529) {
        entity_call(0x7195430, last); /* .text 0x45212..0x45226: SET_VEHICLE_FIXED(last) */
    } else {
        /* .text 0x45100..0x4517a: .rodata 0xd3ce0; option 0 calls once with 2 slots,
         * options 1..3 run index 0..11 with 3 slots. See resolve_shape.py for each handler. */
        const uintptr_t handlers[] = {0x7194ae0, 0x71921c0, 0x719b0c0, 0x719d9a0};
        unsigned choice = command & 3;
        if (!choice) entity_call(handlers[0], last);
        else for (unsigned i = 0; i < 12; ++i) slot_call(handlers[choice], last, i);
    }
    return 1;
}

enum { WINDOW_COMMAND = 0x400 };
static uint32_t encode(int32_t page, uint8_t action, int32_t arg)
{
    if (page != VEHX_PAGE) return 0;
    if (action == 58 && arg == 529) return 529;
    if (action == 58 && arg == 525 && (uint32_t)g_vehxAllWindows <= 3)
        return WINDOW_COMMAND | (uint32_t)g_vehxAllWindows;
    if (arg) return 0;
    switch (action) {
    case 29: case 31: case 32: case 33: case 34: case 35: case 36: case 37: case 39: return action;
    default: return 0;
    }
}

int vehx_effects_post(int32_t page, uint8_t action, int32_t arg)
{
    uint32_t empty = 0, command = encode(page, action, arg);
    return command &&
        __atomic_compare_exchange_n(&pending, &empty, command, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

static int execute(FxEntity car, uint8_t action)
{
    if (!fx_valid(car)) return 0;
    /* Cases 31..39: FUN_001ab7a9 (0xab824) stores action-30; consumer 0x18070ff.
     * 33/35 take a separate branch before invincibility, as does boost (action 29).
     * Restore invincibility immediately after the unchanged game command rather
     * than waiting for its periodic refresh on repair. */
    if (action == 29) return boost(car);
    if (action == 33 || action == 35) {
        fuel(car, action == 33 ? 1.0f : 0.0f);
        return 1;
    }
    int god = g_vGod != 0;
    if (god) slot_call(0x6f63a70, car, 0); /* 0x181cf */
    switch (action) {
    case 31: repair(car); break;
    case 32: slot_call(0x71a6780, car, fx_float(1.0f)); break; /* engine only, as in repair */
    case 34: slot_call(0x71a6780, car, fx_float(0.0f)); break; /* 0x18bda..0x18bfe */
    case 36: damage(car, 0x85be39be); break; /* 0x18bc0..0x18bd0 */
    case 37: { /* 0x18a7f..0x18ab7, four little-endian uint32 at 0xd45e0. */
        const uint32_t tokens[] = {0xdd48ef5e, 0x87c4912b, 0xbf7dcc43, 0x7570e9f7};
        for (unsigned i = 0; i < 4; ++i) damage(car, tokens[i]);
        break;
    }
    case 39: flip(car); break;
    }
    if (god) slot_call(0x6f63a70, car, 1); /* 0x1825b */
    return 1;
}

int vehx_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    uint32_t command = encode(page, action, arg);
    if (!command) return 0;
    if (command > UINT8_MAX) return last_command(command);
    return execute(current_vehicle(), (uint8_t)command);
}

static void visual(FxEntity car, unsigned on)
{
    /* .text 0x15c75/0x15cae -> FUN_0016d6dd, five (car, bool) calls. */
    slot_call(0x71ba9a0, car, on ^ 1);
    slot_call(0x7196f10, car, on);
    slot_call(0x719a970, car, on ^ 1);
    slot_call(0x71bd140, car, on);
    slot_call(0x71ae260, car, on ^ 1);
}

static void alarm(FxEntity car, int on)
{
    unsigned active = (unsigned)(entity_get(0x71a9040, car) & 1); /* 0x15837 */
    if (on && !active) entity_call(0x7198850, car); /* 0x15867 */
    if (!on) slot_call(0x71a9ec0, car, 0); /* 0x15884 */
}

void vehx_effects_tick(void)
{
    uint32_t action = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    uint32_t frame = (uint32_t)g_frame;
    int fuel_due = g_vehxInfiniteFuel && frame % 30 == 5;
    int flip_due = g_vehxAutoFlip && frame % 30 == 11;
    if (action > UINT8_MAX) {
        if (last_command(action)) fx_sound_ok();
        else fx_sound_fail();
        action = 0;
    }
    if (!action && !fuel_due && !flip_due && !g_vehxNoVisualDamage && !g_vehxAlarm &&
        !fx_valid(visual_car) && !fx_valid(alarm_car)) return;
    FxEntity car = current_vehicle();
    if (action) {
        if (execute(car, (uint8_t)action)) fx_sound_ok();
        else fx_sound_fail();
    }

    if (fx_valid(visual_car) && (!g_vehxNoVisualDamage || !same(visual_car, car))) {
        visual(visual_car, 0);
        visual_car = (FxEntity){{0, 0}};
    }
    if (fx_valid(alarm_car) && (!g_vehxAlarm || !same(alarm_car, car))) {
        alarm(alarm_car, 0);
        alarm_car = (FxEntity){{0, 0}};
    }
    if (!fx_valid(car)) return;
    if (g_vehxNoVisualDamage) {
        if (!same(visual_car, car)) visual(car, 1);
        visual_car = car;
        if (frame % 30 == 9) {
            entity_call(0x6f50df0, car); /* 0x15ce8 */
            if (!g_vDirt) entity_call(0x7191510, car); /* 0x15cf4..0x15d0e */
        }
    }
    if (g_vehxAlarm && (!same(alarm_car, car) || frame % 30 == 17)) {
        alarm(car, 1);
        alarm_car = car;
    }
    if (fuel_due && action != 33 && action != 35) fuel(car, 1.0f);
    if (flip_due && action != 39 && (entity_get(0x6f62940, car) & 1)) { /* 0x15b77 */
        /* FUN_0016c9b8, 0x6c9f3: return binary32 speed; 0x15b8e compares to 3.0f. */
        union { uint32_t u; float f; } speed = {.u = (uint32_t)entity_get(0x6f5c270, car)};
        if (speed.f < 3.0f) flip(car);
    }
}
