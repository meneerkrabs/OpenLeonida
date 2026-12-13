#include "esp_effects.h"
#include "esp_menu.h"
#include "fx.h"
#include "globals.h"

unsigned esp_npc_limit(void)
{
    /* v0.6 0x237d8..0x2380c: clamp the row's 0x118068 state to [1,16]. */
    int32_t n = g_espMaxDrawn;
    return n < 1 ? 1u : n > 16 ? 16u : (unsigned)n;
}

float esp_snap_y(void)
{
    /* v0.6 0x241bb..0x24232 (call to line helper 0x5b4d7): in screen space,
     * Top = 0xd38b8, Centre = 0xd3790, Bottom = 0xd3a58. The existing
     * esp_line() already applies the anchor-relative offset when needed. */
    if (g_espSnapFrom == 1) return 0.5f;
    if (g_espSnapFrom == 2) return 1.04f;
    return -0.04f;
}

int esp_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    (void)page;
    (void)action;
    (void)arg;
    return 0; /* no new commands; p34 action 24 stays with the existing dispatcher */
}

void esp_effects_tick(void)
{
    static bool applied;
    bool active = g_espMenuTime == 1 && g_open && !g_ui_active;
    if (active == applied && (!active || (uint32_t)g_frame % 30u)) return;

    /* v0.6 0xac76..0xac91 selects preset 3 for the visible menu; 0xac95..0xacc7
     * checks changes / retries every 30 frames and loads the binary32 slot from
     * 0xfb700 (preset 3 = 0.25, default 0 = 1.0). 0xacca..0xacd2 passes 1 slot
     * to offset 0x6bc4840. shapes.json 0x6bc4840 and native_handlers.tsv
     * 0x6fc4840: _0xAF7AB7A9697D509F(float level) -> void. */
    const uint64_t args[] = {fx_float(active ? 0.25f : 1.0f)};
    fx_native(0x6fc4840, args, 1, 0);
    applied = active;
}
