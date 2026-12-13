#include "gamemods_menu.h"

static const MenuItem kGamemods228[] __attribute__((section(".table.kGamemods228"), used)) = {
    /* 0xd0530 */ {.type = 1, .label = "Radio Menu", .page = 118},
    /* 0xd0570 */ {.type = 1, .label = "TV Menu", .page = 119},
    /* 0xd05b0 */ {.type = 2, .label = "Web Broweser (phone app)", .value = &gGamemodsWebBroweser},
};

/* p105: row generator FUN_0019f705, offline/base labels. See REPORT.md for live fields. */
static const MenuItem kGamemods105[] __attribute__((section(".table.kGamemods105"), used)) = {
    {.type = 6, .label = "Now playing"},
    {.type = 5, .label = "Station", .text = ""},
    {.type = 5, .label = "Track", .text = ""},
    {.type = 5, .label = "Artist", .text = ""},
    {.type = 5, .label = "Time", .text = ""},
    {.type = 6, .label = "Menus"},
    {.type = 1, .label = "Controls", .page = 121},
    {.type = 1, .label = "Stations & songs", .page = 121},
    {.type = 1, .label = "Options", .page = 121},
    {.type = 1, .label = "AirPlay", .page = 121},
    {.type = 1, .label = "Leonida Player", .page = 121},
};

/* p198: row generator FUN_0019f705, offline/base labels. See REPORT.md for live fields. */
static const MenuItem kGamemods198[] __attribute__((section(".table.kGamemods198"), used)) = {
    {.type = 2, .label = "Custom TV", .value = &gGamemodsCustomTv},
    {.type = 5, .label = "Status", .text = ""},
    {.type = 5, .label = "Stream", .text = ""},
    {.type = 5, .label = "Television", .text = ""},
    {.type = 5, .label = "Reload playlist", .action = 73, .arg = 1, .text = "Needs loader update"},
    {.type = 5, .label = "Stop", .action = 73, .arg = 2, .text = "Needs loader update"},
    {.type = 6, .label = "Channels"},
    {.type = 1, .label = "All channels", .page = 122, .arg = -1},
};

const GamemodsPage kGamemodsPages[GAMEMODS_PAGE_COUNT] __attribute__((section(".table.kGamemodsPages"), used)) = {
    {GAMEMODS_PAGE_228, sizeof kGamemods228 / sizeof kGamemods228[0], kGamemods228, "Game Mods Menu"},
    {GAMEMODS_PAGE_105, sizeof kGamemods105 / sizeof kGamemods105[0], kGamemods105, "Radio Menu"},
    {GAMEMODS_PAGE_198, sizeof kGamemods198 / sizeof kGamemods198[0], kGamemods198, "TV Menu"},
    {GAMEMODS_PAGE_200, 0, 0, "Radio submenus"},
    {GAMEMODS_PAGE_199, 0, 0, "All channels"},
};
