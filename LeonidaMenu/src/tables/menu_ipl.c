#include "ipl_menu.h"

static const MenuItem kIpl219[] __attribute__((section(".table.kIpl219"), used)) = {
    /* 0xcf2c0 */ {.type = 6, .label = "Minigame maps"},
    /* 0xcf300 */ {.type = 0, .label = "Street Trash III", .action = 70},
    /* 0xcf340 */ {.type = 0, .label = "Time Jackers", .action = 70, .arg = 1},
    /* 0xcf380 */ {.type = 0, .label = "Tenebrae Lux", .action = 70, .arg = 2},
    /* 0xcf3c0 */ {.type = 0, .label = "Bang For Your Buck 1", .action = 70, .arg = 3},
    /* 0xcf400 */ {.type = 0, .label = "Bang For Your Buck 2", .action = 70, .arg = 4},
    /* 0xcf440 */ {.type = 0, .label = "Bang For Your Buck 3", .action = 70, .arg = 5},
    /* 0xcf480 */ {.type = 6, .label = "Secret / hidden locations"},
    /* 0xcf4c0 */ {.type = 0, .label = "UFO mothership", .action = 70, .arg = 6},
    /* 0xcf500 */ {.type = 0, .label = "Telenovela town", .action = 70, .arg = 7},
    /* 0xcf540 */ {.type = 0, .label = "Malibu Club", .action = 70, .arg = 8},
    /* 0xcf580 */ {.type = 0, .label = "Cargo ship", .action = 70, .arg = 9},
    /* 0xcf5c0 */ {.type = 6, .label = "Story & end-game scenes"},
    /* 0xcf600 */ {.type = 0, .label = "President's office", .action = 70, .arg = 10},
    /* 0xcf640 */ {.type = 0, .label = "Jason's crash pad", .action = 70, .arg = 11},
    /* 0xcf680 */ {.type = 1, .label = "All IPLs", .page = 114},
    /* 0xcf6c0 */ {.type = 0, .label = "Unload / back", .action = 70, .arg = -1},
};

/* p253: row generator FUN_0019f705, offline/base labels. See REPORT.md for live fields. */
static const MenuItem kIpl253[] __attribute__((section(".table.kIpl253"), used)) = {
    {.type = 0, .label = "Unload / back", .action = 71, .arg = -1},
    {.type = 1, .label = "Showcase", .page = 120},
    {.type = 1, .label = "Minigames", .page = 120, .arg = 1},
    {.type = 1, .label = "Interiors", .page = 120, .arg = 2},
    {.type = 1, .label = "Story scenes & aftermath", .page = 120, .arg = 3},
    {.type = 1, .label = "Ships & sea", .page = 120, .arg = 4},
    {.type = 1, .label = "Sky & out-of-map", .page = 120, .arg = 5},
    {.type = 1, .label = "Drug labs", .page = 120, .arg = 6},
    {.type = 1, .label = "Events & set dressing", .page = 120, .arg = 7},
    {.type = 1, .label = "Active sets (turn off)", .page = 120, .arg = 8},
    {.type = 1, .label = "Misc", .page = 120, .arg = 9},
    {.type = 1, .label = "Empty (no data)", .page = 120, .arg = 10},
};

const IplPage kIplPages[IPL_PAGE_COUNT] __attribute__((section(".table.kIplPages"), used)) = {
    {IPL_PAGE_219, sizeof kIpl219 / sizeof kIpl219[0], kIpl219, "IPL Menu"},
    {IPL_PAGE_253, sizeof kIpl253 / sizeof kIpl253[0], kIpl253, "All hidden map sets"},
    {IPL_PAGE_254, 0, 0, "Hidden map sets"},
};
