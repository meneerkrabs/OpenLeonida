#include "world_rest_menu.h"
#include "fx.h"

int world_rest_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    /* v0.6 dispatch is traced in REPORT.md. No command currently has a proven complete fx path. */
    (void)page;
    (void)action;
    (void)arg;
    return 0;
}

void world_rest_effects_tick(void)
{
    const int32_t density = g_worldTrafficDensity;
    /* v0.6 FUN_00198e5f @ 0x98e8e..0x98ecf: 0 <= slider < 100; vcvtsi2ss,
     * vmulss [0xd3858] (bytes 0a d7 23 3c), vmovd, zero-extend to slot 0;
     * edx=1, edi=0x6dc3b10, call 0x9ab7d. At 100 the override stops.
     * +0x400000 -> TSV line 85, 0x71c3b10; shapes.json: native, 1 slot, void.
     * eboot 0x71c3b58 confirms the slot is consumed as binary32. */
    if ((uint32_t)density < 100U) {
        const uint64_t args[] = {fx_float((float)density * 0.01f)};
        fx_native(0x71c3b10, args, 1, 0);
    }
}
