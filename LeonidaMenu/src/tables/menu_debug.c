#include "debug_menu.h"

/* ELF v0.6 page 169: records at 0xcc910, 0xcc950, 0xcc990, in that order. */
static const MenuItem kDebugNavigation[3] __attribute__((section(".table.kDebugNavigation"), used)) = {
    {.type = 2, .label = "Remember submenu rows", .value = &g_debugRememberRows},
    {.type = 2, .label = "Search this page (R3)", .value = &g_debugSearchPage},
    {.type = 2, .label = "Button hints", .value = &g_debugButtonHints},
};

const DebugPage kDebugPages[1] __attribute__((section(".table.kDebugPages"), used)) = {
    {OL_DEBUG_NAV_PAGE, 3, "Navigation", kDebugNavigation},
};
