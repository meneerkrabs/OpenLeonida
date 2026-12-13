#include "vehsub_parts.h"
#include "vehsub_menu.h"
#include "vehx_menu.h"
#include "fx.h"
#include <assert.h>
#include <stddef.h>

typedef struct { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_rules, fx_host_ok, fx_host_fail;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern void fx_host_reset(void);
int32_t g_vehsubInstantStop, g_vehxLights, g_vehxOpenDoors, g_vehxDoor, g_vehxDoorIndex, g_vGod, g_frame;
int32_t g_vehsubRideHeight, g_vehsubRideHeightFront, g_vehsubRideHeightRear;
int32_t g_vehsubCamber, g_vehsubCamberFront, g_vehsubCamberRear;
int32_t g_vehsubTrackWidth, g_vehsubTrackWidthFront, g_vehsubTrackWidthRear;
int32_t g_vehsubRimSize, g_vehsubRimSizeFront, g_vehsubRimSizeRear;
int32_t g_vehsubWheelSize, g_vehsubWheelSizeFront, g_vehsubWheelSizeRear;
int32_t g_vehsubWheelWidth, g_vehsubWheelWidthFront, g_vehsubWheelWidthRear;
int32_t g_vehsubTailTint, g_vehsubHeadTint;
static uint32_t installed = 0x1042;
static uint32_t occupancy[3], vehicle_flags;
static unsigned seat_count = 3;
static int task_room = 1;
int ol_bodyguard_task_room(void) { return task_room; }

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    assert(n == 1);
    if (fn == 0xaccc70) {
        const FxEntity* veh = (const FxEntity*)(uintptr_t)args[0];
        assert(veh->slot[1] == 0xaa);
        assert(veh->slot[0] == 0xab || veh->slot[0] == 0xac);
        return 0x10000;
    }
    assert(args[0] == 0x1234);
    if (fn == 0xa9cb50) return 0x20000;
    if (fn == 0x422430) return 0x80000;
    if (fn == 0x4029d0) return 0x90000;
    assert(fn == 0x411310);
    return 0x60000;
}
uint32_t fx_read32(uintptr_t addr)
{
    switch (addr) {
    case 0x10030: return 2;
    case 0x1009c: return 0x1234;
    case 0x100e8: return vehicle_flags;
    case 0x20304: return installed != 0;
    case 0x4001c: return installed;
    case 0x5000c: return 0xe6de018f;
    case 0x60024: return 2;
    case 0x70060: return 0xdd;
    case 0x70120: return 0xee;
    case 0xa083c: return seat_count << 8;
    case 0x90084: return occupancy[0];
    case 0x90088: return occupancy[1];
    case 0x9008c: return occupancy[2];
    default: assert(0); return 0;
    }
}
uint64_t fx_read64(uintptr_t addr)
{
    switch (addr) {
    case 0x20308: return 0x30000;
    case 0x30000: return 0x40000;
    case 0x40010: return 0x50000;
    case 0x60030: return 0x70000;
    case 0x80670: return 0;
    case 0x80668: return 0xa0000;
    default: assert(0); return 0;
    }
}
static void scene(uint64_t current, uint64_t last)
{
    fx_host_reset();
    fx_host_rules = 2;
    fx_host_rule_handler[0] = 0x6eeeb50;
    fx_host_rule_result[0][0] = current;
    fx_host_rule_result[0][1] = current ? 0xaa : 0;
    fx_host_rule_handler[1] = 0x719f040;
    fx_host_rule_result[1][0] = last;
    fx_host_rule_result[1][1] = last ? 0xaa : 0;
}
static void call(int i, uint64_t handler, int slots, const uint64_t* args)
{
    assert(i < fx_host_count);
    assert(fx_host_calls[i].handler == handler && fx_host_calls[i].slots == slots);
    for (int j = 0; j < slots; ++j) assert(fx_host_calls[i].args[j] == args[j]);
}
#define CALL(i, h, ...) call(i, h, sizeof((uint64_t[]){__VA_ARGS__}) / sizeof(uint64_t), (uint64_t[]){__VA_ARGS__})

static void next_seat_case(int32_t current, int free_index, uint64_t car)
{
    scene(car, 0);
    fx_host_rules = 3;
    fx_host_rule_handler[2] = 0x6eecd00;
    fx_host_rule_result[2][0] = (uint32_t)current;
    for (int i = 0; i < 3; ++i) occupancy[i] = i == free_index ? 0x3ffffu : 7u;
    assert(!vehsub_parts_post(VEHX_PAGE, 58, 514));
    assert(vehsub_parts_post(OL_VEHSUB_EXTRAS_PAGE, 58, 514) == 1);
    assert(vehsub_parts_post(OL_VEHSUB_EXTRAS_PAGE, 58, 514) == -1);
    assert(fx_host_count == 0);
    vehsub_parts_tick(0);
    if (free_index < 0 || !car || current == free_index - 1 || current < -1) {
        assert(fx_host_count == (car ? 2 : 1) && fx_host_fail == 1 && !fx_host_ok);
        return;
    }
    assert(fx_host_count == 4 && fx_host_ok == 1 && !fx_host_fail);
    CALL(1, 0x6eecd00, 0x1111, 0x2222);
    CALL(2, 0x703ee80, 0x1111, 0x2222, 0x33, free_index != 0);
    CALL(3, 0x6eed140, 0x1111, 0x2222, car, 0xaa, (uint64_t)(free_index - 1));
}

static void shuffle_case(int32_t seat, uint64_t car, unsigned seats, uint32_t flags, int room, int calls)
{
    scene(car, 0);
    seat_count = seats;
    vehicle_flags = flags;
    task_room = room;
    fx_host_rules = 3;
    fx_host_rule_handler[2] = 0x6eecd00;
    fx_host_rule_result[2][0] = (uint32_t)seat;
    assert(!vehsub_parts_post(VEHX_PAGE, 58, 516));
    assert(vehsub_parts_post(OL_VEHSUB_EXTRAS_PAGE, 58, 516) == 1);
    assert(vehsub_parts_post(OL_VEHSUB_EXTRAS_PAGE, 58, 516) == -1);
    assert(fx_host_count == 0);
    vehsub_parts_tick(0);
    assert(fx_host_count == calls && fx_host_ok == (calls == 4) && fx_host_fail == (calls != 4));
    if (calls == 4) {
        CALL(1, 0x6eecd00, 0x1111, 0x2222);
        CALL(2, 0x703ee80, 0x1111, 0x2222, 0x33, seat == -1);
        CALL(3, 0x71425b0, 0x1111, 0x2222, car, 0xaa, seat == -1 ? 0 : UINT64_MAX);
    }
    vehsub_parts_tick(0);
    assert(fx_host_count == calls);
}

int main(void)
{
    shuffle_case(-1, 0xab, 3, 0, 1, 4);
    shuffle_case(1, 0xab, 3, 0, 1, 4);
    shuffle_case(-1, 0, 3, 0, 1, 1);
    shuffle_case(-1, 0xab, 1, 0, 1, 1);
    shuffle_case(-1, 0xab, 3, 0x180000, 1, 1);
    shuffle_case(-1, 0xab, 3, 0, 0, 1);
    shuffle_case(-2, 0xab, 3, 0, 1, 2);
    shuffle_case(2, 0xab, 3, 0, 1, 2);
    next_seat_case(-1, 2, 0xab);
    next_seat_case(1, 0, 0xab);
    next_seat_case(0, -1, 0xab);
    next_seat_case(0, 1, 0xab);
    next_seat_case(-2, 2, 0xab);
    next_seat_case(-1, 2, 0);
    scene(0xab, 0xac);
    vehsub_parts_tick(0);
    assert(fx_host_count == 0);
    g_vehsubRideHeight = 1;
    g_vehsubWheelWidthFront = 4;
    g_vehsubHeadTint = 2;
    g_vehsubTailTint = 7;
    vehsub_parts_tick(0);
    assert(fx_host_count == 6);
    CALL(0, 0x6eeeb50, 0x1111, 0x2222, 0);
    CALL(1, 0x71a0790, 0xab, 0xaa, 0x1042);
    CALL(2, 0x7193a60, 0xab, 0xaa, 0xa43dc78e);
    CALL(3, 0x7193a60, 0xab, 0xaa, 0x4002785e);
    CALL(4, 0x7193a60, 0xab, 0xaa, 0x701cdf46);
    CALL(5, 0x7193a60, 0xab, 0xaa, 0x33003d0a);
    installed = 0xa43dc78e;
    g_vehsubRideHeight = -2;
    scene(0xab, 0xac);
    vehsub_parts_tick(0);
    assert(fx_host_count == 3);
    CALL(1, 0x71a0790, 0xab, 0xaa, 0xa43dc78e);
    CALL(2, 0x7193a60, 0xab, 0xaa, 0x1bf8da35);
    installed = 0x1bf8da35;
    g_vehsubRideHeight = g_vehsubWheelWidthFront = g_vehsubHeadTint = g_vehsubTailTint = 0;
    scene(0xab, 0xac);
    vehsub_parts_tick(0);
    assert(fx_host_count == 3);
    CALL(1, 0x71a0790, 0xab, 0xaa, 0x1bf8da35);
    CALL(2, 0x7193a60, 0xab, 0xaa, 0x1042);

    scene(0xab, 0xac);
    g_vehsubInstantStop = 1;
    vehsub_parts_tick(0x4100);
    assert(fx_host_count == 2);
    CALL(1, 0x71a6830, 0xab, 0xaa, 0, 0);
    scene(0xab, 0xac);
    vehsub_parts_tick(0x4100);
    assert(fx_host_count == 0);
    vehsub_parts_tick(0x4000);
    vehsub_parts_tick(0x4100);
    assert(fx_host_count == 2);
    g_vehsubInstantStop = 0;

    scene(0xab, 0xac);
    g_vehxLights = 2;
    g_vehxOpenDoors = 1;
    vehsub_parts_tick(0);
    assert(fx_host_count == 4);
    CALL(1, 0x7196ba0, 0xab, 0xaa, 2);
    CALL(2, 0x719aa50, 0xab, 0xaa, 0xdd, 0, 0);
    CALL(3, 0x719aa50, 0xab, 0xaa, 0xee, 0, 0);
    scene(0, 0xac);
    g_vehxLights = g_vehxOpenDoors = 0;
    vehsub_parts_tick(0);
    assert(fx_host_count == 3);
    CALL(1, 0x7196ba0, 0xab, 0xaa, 0);
    CALL(2, 0x719e3b0, 0xab, 0xaa, 1);

    scene(0xab, 0xac);
    g_vehxDoor = 1;
    g_vehxDoorIndex = 2;
    assert(!vehsub_parts_post(37, 58, 522));
    assert(vehsub_parts_post(VEHX_PAGE, 58, 522));
    assert(vehsub_parts_post(VEHX_PAGE, 58, 522) == -1);
    g_vehxDoorIndex = 1;
    g_vehxDoor = 2;
    assert(fx_host_count == 0);
    vehsub_parts_tick(0);
    assert(fx_host_count == 2 && fx_host_ok == 1);
    call(0, 0x719f040, 0, NULL);
    CALL(1, 0x719ab30, 0xac, 0xaa, 0xee, 1);

    for (int mode = 0; mode <= 2; mode += 2) {
        scene(0, 0xac);
        g_vehxDoorIndex = 0;
        g_vehxDoor = mode;
        assert(vehsub_parts_post(VEHX_PAGE, 58, 522));
        vehsub_parts_tick(0);
        assert(fx_host_count == 3 && fx_host_ok == 1);
        call(0, 0x719f040, 0, NULL);
        if (mode == 0) {
            CALL(1, 0x719aa50, 0xac, 0xaa, 0xdd, 0, 0);
            CALL(2, 0x719aa50, 0xac, 0xaa, 0xee, 0, 0);
        } else {
            CALL(1, 0x71a1600, 0xac, 0xaa, 0xdd, 0);
            CALL(2, 0x71a1600, 0xac, 0xaa, 0xee, 0);
        }
    }
    scene(0, 0);
    assert(vehsub_parts_post(VEHX_PAGE, 58, 522));
    vehsub_parts_tick(0);
    assert(fx_host_count == 1 && fx_host_fail == 1);

    scene(0xab, 0xac);
    g_vGod = 1;
    assert(vehsub_parts_post(VEHX_PAGE, 38, 0) == 1);
    vehsub_parts_tick(0);
    assert(fx_host_count == 4 && fx_host_ok == 1);
    CALL(0, 0x6eeeb50, 0x1111, 0x2222, 0);
    CALL(1, 0x6f63a70, 0xab, 0xaa, 0);
    CALL(2, 0x7192a70, 0xab, 0xaa, 1, 0, 0, 0);
    CALL(3, 0x6f63a70, 0xab, 0xaa, 1);

    /* Each menu slot has a distinct token, including axle and tint order. */
    int32_t* const rows[] = {
        &g_vehsubRideHeight, &g_vehsubRideHeightFront, &g_vehsubRideHeightRear,
        &g_vehsubCamber, &g_vehsubCamberFront, &g_vehsubCamberRear,
        &g_vehsubTrackWidth, &g_vehsubTrackWidthFront, &g_vehsubTrackWidthRear,
        &g_vehsubRimSize, &g_vehsubRimSizeFront, &g_vehsubRimSizeRear,
        &g_vehsubWheelSize, &g_vehsubWheelSizeFront, &g_vehsubWheelSizeRear,
        &g_vehsubWheelWidth, &g_vehsubWheelWidthFront, &g_vehsubWheelWidthRear,
        &g_vehsubHeadTint, &g_vehsubTailTint,
    };
    const uint32_t tokens[] = {
        0xa43dc78e, 0x541d7c35, 0xf4554a3a, 0x9b50ce8f, 0x75dacca4, 0xb7a12501,
        0x3356e64f, 0x28204ed3, 0x66b2cf93, 0x1c038781, 0x2a0cfe83, 0x987e2b16,
        0x81b0f228, 0x9fa815a7, 0x0089a21f, 0x8436fb70, 0x764949cd, 0x1b70dccf,
        0x23ec9125, 0xef849027,
    };
    installed = 0;
    for (unsigned i = 0; i < 20; ++i) *rows[i] = 1;
    scene(0xab, 0xac);
    vehsub_parts_tick(0);
    assert(fx_host_count == 21);
    for (unsigned i = 0; i < 20; ++i) CALL(1 + i, 0x7193a60, 0xab, 0xaa, tokens[i]);
    scene(0xab, 0xac);
    vehsub_parts_tick(0);
    assert(fx_host_count == 1); /* unchanged sliders have no mutations */
    return 0;
}
