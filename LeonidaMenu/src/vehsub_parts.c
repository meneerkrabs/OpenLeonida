/* Additional p37/p81/p110 effects. All game access goes through fx.h.
 * Addresses in .text and .rodata comments refer to the v0.6 menu ELF, not runtime. */
#include "vehsub_parts.h"
#include "bodyguard_effects.h" /* shared v0.6 task-pool gate */
#include "vehsub_menu.h"
#include "vehx_menu.h"
#include "fx.h"
#include "globals.h"
#include "offsets.h"

static uint32_t pending;
enum { DOOR_REQUEST = 0x100, EXPLODE_REQUEST = 0x200, NEXT_SEAT_REQUEST = 0x400,
       SHUFFLE_SEAT_REQUEST = 0x800, STOP_CHORD = 0x4100 };

int vehsub_parts_post(int32_t page, uint8_t action, int32_t arg)
{
    uint32_t command, empty = 0;
    if (page == OL_VEHSUB_EXTRAS_PAGE && action == 58 && arg == 514) command = NEXT_SEAT_REQUEST;
    else if (page == OL_VEHSUB_EXTRAS_PAGE && action == 58 && arg == 516) command = SHUFFLE_SEAT_REQUEST;
    else if (page != VEHX_PAGE) return 0;
    else if (action == 38 && !arg) command = EXPLODE_REQUEST;
    else if (action == 58 && arg == 522) {
        unsigned index = (unsigned)g_vehxDoorIndex, mode = (unsigned)g_vehxDoor;
        if (index > 8 || mode > 2) return -1;
        command = DOOR_REQUEST | (index << 2) | mode;
    } else return 0;
    return __atomic_compare_exchange_n(&pending, &empty, command, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED) ? 1 : -1;
}

static FxEntity current_vehicle(void)
{
    FxEntity ped;
    if (!fx_player(&ped)) return (FxEntity){{0, 0}};
    const uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
    uint64_t out[4] = {0};
    fx_native(0x6eeeb50, args, 3, out); /* v0.6 .text 0x180de..0x180f6, vehx_effects.c */
    return (FxEntity){{out[0], out[1]}};
}

static int same(FxEntity a, FxEntity b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static void slot(FxEntity car, uintptr_t handler, uint64_t value)
{
    const uint64_t args[] = {car.slot[0], car.slot[1], value};
    fx_native(handler, args, 3, 0);
}

static uintptr_t vehicle_object(FxEntity car)
{
    if (!fx_valid(car)) return 0;
    /* Existing hook_vehicle.inc veh_resolve; v0.6 FUN_0015bae8. The type byte
     * at +0x30 is checked by FUN_0016d5d7 and FUN_0016d9de before a lookup. */
    const uint64_t args[] = {(uintptr_t)&car};
    uintptr_t obj = fx_call(GAME_ENTITY_FROM_HANDLE, args, 1);
    return obj && (fx_read32(obj + 0x30) & 255) == 2 ? obj : 0;
}

static unsigned seat_count(const uint64_t key[1])
{
    /* v0.6 0x15ee68.c: model lookup and unsigned seat count. */
    uintptr_t model = fx_call(GAME_VEHICLE_LAYOUT, key, 1);
    if (!model) return 0;
    uintptr_t seats = fx_read64(model + 0x670);
    if (!seats) seats = fx_read64(model + 0x668);
    return seats ? (fx_read32(seats + 0x83c) >> 8 & 0xffu) : 0;
}

static int shuffle_seat(FxEntity car)
{
    uintptr_t obj = vehicle_object(car);
    FxEntity ped;
    if (!obj || !fx_player(&ped)) return 0;
    const uint64_t key[] = {fx_read32(obj + 0x9c)};
    unsigned count = seat_count(key);
    /* v0.6 0x19b609.c VMA 0x9b609: refuse the mission class. Do not copy the
     * exceptions for v0.6-owned handles, which this module does not track. */
    if (count < 2 || (fx_read32(obj + 0xe8) & 0x380000u) == 0x180000u ||
        !ol_bodyguard_task_room()) return 0;

    /* v0.6 0x13e60e.c VMA 0x4537e, case 4; 0x15eb86.c for flag 0x33.
     * TSV 5757 (seat), 1687 (flag), 1724 (task). The task's fifth slot is
     * zero from the driver seat, all ones otherwise, not the current index. */
    uint64_t out[4] = {UINT64_MAX, 0, 0, 0};
    fx_native(0x6eecd00, ped.slot, 2, out);
    int32_t seat = (int32_t)out[0];
    if (seat < -1 || seat >= (int32_t)count - 1) return 0;
    const uint64_t flag[] = {ped.slot[0], ped.slot[1], 0x33, seat == -1};
    const uint64_t task[] = {ped.slot[0], ped.slot[1], car.slot[0], car.slot[1], seat == -1 ? 0 : UINT64_MAX};
    fx_native(0x703ee80, flag, 4, 0);
    fx_native(0x71425b0, task, 5, 0);
    return 1;
}

static int next_seat(FxEntity car)
{
    uintptr_t obj = vehicle_object(car);
    FxEntity ped;
    if (!obj || !fx_player(&ped)) return 0;
    /* v0.6 0x15ea2c.c: occupancy lookup. */
    const uint64_t key[] = {fx_read32(obj + 0x9c)};
    unsigned count = seat_count(key);
    if (count < 2) return 0;
    uintptr_t occupancy = fx_call(GAME_VEHICLE_SEATS, key, 1);
    if (!occupancy) return 0;

    /* v0.6 0x13e60e.c VMA 0x3f737 case 2. Seat -1 (driver) is table index zero. */
    uint64_t out[4] = {0};
    fx_native(0x6eecd00, ped.slot, 2, out); /* TSV:5757 */
    int32_t seat = (int32_t)out[0];
    if (seat < -1 || seat >= (int32_t)count - 1) return 0;
    for (unsigned step = 1; step < count && step < 16; ++step) {
        unsigned index = ((unsigned)(seat + 1) + step) % count;
        if (index >= 16 || (fx_read32(occupancy + 0x84 + 4 * index) & 0x1ffffu) != 0x1ffffu) continue;
        /* v0.6 0x15eb86.c VMA 0x5eb86: flag 0x33 distinguishes passenger from driver. */
        const uint64_t flag[] = {ped.slot[0], ped.slot[1], 0x33, index != 0};
        const uint64_t move[] = {ped.slot[0], ped.slot[1], car.slot[0], car.slot[1], (uint64_t)((int64_t)index - 1)};
        fx_native(0x703ee80, flag, 4, 0); /* TSV:1687 */
        fx_native(0x6eed140, move, 5, 0); /* TSV:2552 */
        return 1;
    }
    return 0;
}

static int doors(FxEntity car, unsigned mode, unsigned row)
{
    uintptr_t obj = vehicle_object(car);
    if (!obj) return 0;
    /* v0.6 .text 0x3f80d..0x3f84e, FUN_0016d5d7. The same game data
     * lookup and record layout are used inside game handler 0x71a1600
     * at 0x71a168d..0x71a16b6. The table stores door tokens, not ordinal IDs. */
    const uint64_t key[] = {fx_read32(obj + 0x9c)};
    uintptr_t data = fx_call(0x411310, key, 1);
    if (!data) return 0;
    int32_t count = (int32_t)fx_read32(data + 0x24);
    uintptr_t list = fx_read64(data + 0x30);
    if (!list || count <= 0) return 0;
    unsigned n = count > 16 ? 16u : (unsigned)count;
    if (row > n) return 0;
    unsigned i = row ? row - 1 : 0, end = row ? row : n;
    /* v0.6 handlers table .rodata 0x101f70, call at .text 0x452da.
     * Slots 5/4/4: game handlers read through +0x20/+0x18/+0x18 respectively
     * (0x719aa93, 0x719ab6d, 0x71a1641). */
    const uintptr_t handlers[] = {0x719aa50, 0x719ab30, 0x71a1600};
    for (; i < end; ++i) {
        const uint64_t args[] = {car.slot[0], car.slot[1], fx_read32(list + 0xc0 * i + 0x60), mode == 1, 0};
        fx_native(handlers[mode], args, mode == 0 ? 5 : 4, 0);
    }
    return 1;
}

static int last_doors(unsigned mode, unsigned row)
{
    uint64_t out[4] = {0};
    /* Action 58/522: .text 0x3e902..0x3e929 -> 0x9b422..0x9b45b,
     * the same last-vehicle getter and zero-slot ABI as vehx_effects.c. */
    fx_native(0x719f040, 0, 0, out);
    return doors((FxEntity){{out[0], out[1]}}, mode, row);
}

static int explode(FxEntity car)
{
    if (!fx_valid(car)) return 0;
    int god = g_vGod != 0;
    if (god) slot(car, 0x6f63a70, 0); /* v0.6 .text 0x181ab..0x181cf */
    /* Action 38, pending 8: .text 0x181e3..0x1822a, 6 slots. The prior
     * resolver count of 2 missed slot 3 and slots 4..5 at 0x7192ab4 and
     * 0x7192aa7; v0.6 initializes all six. See shapes.json 0x6d92a70. */
    const uint64_t args[] = {car.slot[0], car.slot[1], 1, 0, 0, 0};
    fx_native(0x7192a70, args, 6, 0);
    if (god) slot(car, 0x6f63a70, 1); /* v0.6 .text 0x1822f..0x1825b */
    return 1;
}

/* v0.6 .text 0x3597e..0x35991 iterates 0x184f30..0x184f7c;
 * the Head row uses 0x184f78 (.data.rel.ro 0xcbf30), Tail 0x184f7c (0xcbef0). */
static const int32_t* const values[] = {
    &g_vehsubRideHeight, &g_vehsubRideHeightFront, &g_vehsubRideHeightRear,
    &g_vehsubCamber, &g_vehsubCamberFront, &g_vehsubCamberRear,
    &g_vehsubTrackWidth, &g_vehsubTrackWidthFront, &g_vehsubTrackWidthRear,
    &g_vehsubRimSize, &g_vehsubRimSizeFront, &g_vehsubRimSizeRear,
    &g_vehsubWheelSize, &g_vehsubWheelSizeFront, &g_vehsubWheelSizeRear,
    &g_vehsubWheelWidth, &g_vehsubWheelWidthFront, &g_vehsubWheelWidthRear,
    &g_vehsubHeadTint, &g_vehsubTailTint,
};
enum { STANCE_COUNT = sizeof values / sizeof values[0] };
/* Category lookup at .text 0x35d5d, table at menu ELF 0x1159a0. */
static const uint32_t categories[STANCE_COUNT] = {
    0xe6de018f, 0x5dabd1fe, 0xd2ba6a19, 0x22102152, 0xf75a745a, 0x96c92330,
    0x2709d15c, 0x45331854, 0x7c20a488, 0x39d5e253, 0xc603838c, 0x8cbb1281,
    0x70cc453c, 0x011a656d, 0xf58f0e57, 0xaff34718, 0x5b3d6626, 0x3e67c803,
    0x1ead7c99, 0x95786aeb,
};
static FxEntity stance_car, lights_car, doors_car;
static uint32_t desired[STANCE_COUNT], applied[STANCE_COUNT], stock[STANCE_COUNT];
static unsigned lights_mode, stop_held;

/* v0.6 FUN_001a7fd3, called at .text 0x35da6. Only the exact lower-case ASCII
 * strings of FUN_001a7e48 are emitted here, so no case folding is necessary. */
static uint32_t hash_append(uint32_t hash, const char* text)
{
    for (; *text; ++text) {
        hash = (hash + (uint8_t)*text) * 0x401u;
        hash ^= hash >> 6;
    }
    return hash;
}

static uint32_t stance_token(unsigned i, int32_t v)
{
    /* FUN_001a7e48: strings at ELF 0x115a70 and 0x1159f0, bounds at
     * 0x115a5f and 0x115a65, including the omitted underscore on some widths. */
    static const char* const group[] = {"suspension", "wheel_camber", "wheel_spacing", "rim_size", "wheel_size", "wheel_width"};
    static const char* const axle[] = {"_", "_front_", "_rear_"};
    static const uint8_t neg[] = {30, 10, 8, 15, 8, 6}, pos[] = {30, 10, 30, 20, 15, 10};
    static const char* const tint[] = {"none", "red_01", "black_30", "black_50", "black_70", "black_90", "blue_01",
                                      "cyan_01", "green_01", "orange_01", "pink_01", "purple_01", "yellow_01"};
    if (!v) return 0;
    uint32_t h;
    if (i >= 18) {
        if (v < 1 || v > 13) return 0;
        h = hash_append(hash_append(0, i == 18 ? "light_tint_front_" : "light_tint_rear_"), tint[v - 1]);
    } else {
        unsigned g = i / 3, a = i % 3;
        if (v < -neg[g] || v > pos[g]) return 0;
        unsigned mag = (unsigned)(v < 0 ? -v : v);
        char digits[] = {(char)('0' + mag / 10), (char)('0' + mag % 10), 0};
        h = hash_append(hash_append(hash_append(0, "cmn_statmod_"), group[g]), axle[a]);
        h = hash_append(h, g == 0 ? (v < 0 ? "lower" : "raise") : (v < 0 ? "decrease" : "increase"));
        if (v < 4 || i < 15 || !a) h = hash_append(h, "_");
        h = hash_append(h, digits);
    }
    h *= 9u;
    return (h ^ (h >> 11)) * 0x8001u;
}

static uintptr_t item_data(FxEntity car)
{
    uintptr_t obj = vehicle_object(car);
    if (!obj) return 0;
    const uint64_t args[] = {fx_read32(obj + 0x9c)};
    /* hook_vehicle.inc veh_customization_data_raw; v0.6 FUN_0016d9de. */
    return fx_call(GAME_VEHICLE_DATA_LOOKUP, args, 1);
}

static uint32_t category_token(uintptr_t data, uint32_t category)
{
    /* v0.6 FUN_0016d9de; same fields as hook_vehicle.inc veh_item_tick. */
    uint32_t count = fx_read32(data + 0x304);
    if (!count || count > 0x3ff) return 0;
    uintptr_t list = fx_read64(data + 0x308);
    if (!list) return 0;
    for (unsigned i = 0; i < count; ++i) {
        uintptr_t item = fx_read64(list + 8 * i);
        uintptr_t cat = item ? fx_read64(item + 0x10) : 0;
        if (cat && fx_read32(cat + 0xc) == category) return fx_read32(item + 0x1c);
    }
    return 0;
}

static void replace(FxEntity car, uint32_t before, uint32_t after)
{
    if (before == after) return;
    if (before) slot(car, 0x71a0790, before); /* v0.6 .text 0x35f88, 3 slots */
    if (after) slot(car, 0x7193a60, after); /* v0.6 .text 0x35faa, 3 slots */
}

static void stance(FxEntity car)
{
    if (fx_valid(stance_car) && !same(stance_car, car)) {
        uintptr_t old_data = item_data(stance_car);
        for (unsigned i = 0; i < STANCE_COUNT; ++i) {
            if (old_data && applied[i] && category_token(old_data, categories[i]) == applied[i])
                replace(stance_car, applied[i], stock[i]);
            applied[i] = stock[i] = 0;
        }
        stance_car = (FxEntity){{0, 0}};
    }
    if (!fx_valid(car)) return;
    uintptr_t data = 0;
    for (unsigned i = 0; i < STANCE_COUNT; ++i) {
        if (desired[i] == applied[i]) continue;
        if (!data && !(data = item_data(car))) return;
        uint32_t before = category_token(data, categories[i]);
        if (desired[i]) {
            if (!applied[i]) stock[i] = before;
            replace(car, before, desired[i]);
        } else if (before == applied[i]) {
            replace(car, before, stock[i]);
        }
        applied[i] = desired[i];
        stance_car = car;
    }
}

void vehsub_parts_tick(uint32_t buttons)
{
    uint32_t command = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    if (command & DOOR_REQUEST) {
        if (last_doors(command & 3, (command >> 2) & 15)) fx_sound_ok();
        else fx_sound_fail();
    }
    unsigned chord = (buttons & STOP_CHORD) == STOP_CHORD;
    unsigned stop = chord && !stop_held && g_vehsubInstantStop;
    stop_held = chord;
    unsigned any_stance = 0;
    for (unsigned i = 0; i < STANCE_COUNT; ++i) {
        desired[i] = stance_token(i, *values[i]);
        any_stance |= desired[i] | applied[i];
    }
    unsigned light = (unsigned)g_vehxLights;
    if (light > 2) light = 0;
    unsigned open = g_vehxOpenDoors != 0;
    if (command != EXPLODE_REQUEST && command != NEXT_SEAT_REQUEST && command != SHUFFLE_SEAT_REQUEST &&
        !stop && !any_stance && !light && !open && !fx_valid(lights_car) && !fx_valid(doors_car)) return;
    FxEntity car = current_vehicle();
    if (command == NEXT_SEAT_REQUEST || command == SHUFFLE_SEAT_REQUEST) {
        int ok = command == NEXT_SEAT_REQUEST ? next_seat(car) : shuffle_seat(car);
        if (ok) fx_sound_ok();
        else fx_sound_fail();
    }
    if (command == EXPLODE_REQUEST) {
        if (explode(car)) fx_sound_ok();
        else fx_sound_fail();
    }
    if (stop && fx_valid(car)) {
        const uint64_t args[] = {car.slot[0], car.slot[1], 0, 0};
        fx_native(0x71a6830, args, 4, 0); /* v0.6 .text 0x420d8..0x42124 */
    }
    if (any_stance) stance(car);

    /* v0.6 .text 0x15895..0x158ef, three-slot light mode and refresh. */
    if (fx_valid(lights_car) && (!light || !same(lights_car, car))) {
        if (vehicle_object(lights_car)) slot(lights_car, 0x7196ba0, 0);
        lights_car = (FxEntity){{0, 0}};
        lights_mode = 0;
    }
    if (fx_valid(car) && light && (lights_mode != light || (uint32_t)g_frame % 30 == 19)) {
        slot(car, 0x7196ba0, light);
        lights_car = car;
        lights_mode = light;
    }
    if (fx_valid(doors_car) && (!open || !same(doors_car, car))) {
        /* FUN_0016d5d7 off branch, called at .text 0x157aa. */
        if (vehicle_object(doors_car)) slot(doors_car, 0x719e3b0, 1);
        doors_car = (FxEntity){{0, 0}};
    }
    /* Refresh phase in v0.6 .text 0x15771..0x15781. */
    if (open && fx_valid(car) && (!same(doors_car, car) || (uint32_t)g_frame % 10 == 3))
        if (doors(car, 0, 0)) doors_car = car; /* FUN_0016d5d7 on branch: all doors, not the command's selector */
}
