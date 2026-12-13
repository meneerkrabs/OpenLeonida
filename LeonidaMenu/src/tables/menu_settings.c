/* Main > Settings Menu: every toggle, slider and list of the menu saved to and loaded from a file (settings.c), a
 * simplified mirror of Leonida v0.6's Settings menu. Hand written, same MenuItem layout as the generated tables.
 * The status row reads g_settings_status, which settings.c rewrites after every save or load. */
#include "tables.h"
#include "globals.h"
#include "layout_anchor.h"

static const char* const kAnchorNames[] = {
    [OL_LAYOUT_ANCHOR_RIGHT] = "Right",
    [OL_LAYOUT_ANCHOR_CENTRE] = "Centre",
    [OL_LAYOUT_ANCHOR_LEFT] = "Left",
};

const MenuItem kSettings[11] __attribute__((section(".table.kSettings"), used)) = {
    {0, 0, 200, 0, 0, "Save settings", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 201, 0, 0, "Load saved settings", 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, "Load on start", (int32_t *)&g_settingsLoadOnStart, 0, 0, 0, 0, 0, 0},
    /* Leonida v0.6 Settings > Size > Max visible options: rows drawn, 6..18 (the panel has 18 slots) */
    {3, 0, 0, 0, 0, "Max visible options", (int32_t *)&g_maxVisible, 6, 18, 1, 0, 0, 0},
    /* v0.6 Settings > Size > Menu scale and Position > Horizontal/Vertical offset (percent, stage pixels) */
    {3, 0, 0, 0, 0, "Menu scale (%)", (int32_t *)&g_menuScale, 50, 150, 5, 0, 0, 0},
    {.type = 4, .label = "Anchor", .value = &g_menuAnchor, .min = OL_LAYOUT_ANCHOR_RIGHT,
     .max = OL_LAYOUT_ANCHOR_LEFT, .names = kAnchorNames},
    {3, 0, 0, 0, 0, "Horizontal offset", (int32_t *)&g_menuOffX, -600, 600, 10, 0, 0, 0},
    {3, 0, 0, 0, 0, "Vertical offset", (int32_t *)&g_menuOffY, -600, 600, 10, 0, 0, 0},
    {.type = 2, .label = "Scrollbar", .value = &g_showScrollbar},
    /* v0.6 Settings > Reset layout (action 208) */
    {0, 0, 208, 0, 0, "Reset layout", 0, 0, 0, 0, 0, 0, 0},
    {5, 0, 0, 0, 0, "Status", 0, 0, 0, 0, 0, 0, (const char *)((char *)&g_settings_status + 0)},
};
