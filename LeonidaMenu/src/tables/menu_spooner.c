/* Object Spooner rows, in v0.6 order (area JSON: Object Spooner Menu).
 *
 * Pages 73..78 serve v0.6 pages 64 and 91..94 / 160. Generated browser pages
 * are explicit links. Unsupported actions keep their rows. The local towing
 * test is not a v0.6 row. */
#include "spooner_menu.h"
#include "spooner_browser.h"

/* Extras > Animal, v0.6 p93 row 4: the seven animal groups of the v0.6 image, in v0.6 order (tools/
 * v06_row_metadata.py; parity/v06/row-metadata.json). Not static: spooner_menu.h declares this array, with
 * SPOONER_ANIMAL_COUNT (8) slots. That is the seven options plus the 0 terminator, so the row's max is 6. */
const char* const kSpoonerAnimals[SPOONER_ANIMAL_COUNT] __attribute__((section(".table.kSpoonerAnimals"), used)) = {"Dogs", "Cats", "Birds", "Sea life", "Reptiles", "Farm", "Wild", 0};

/* Options in kSpoonerAnimals without its terminator slot. */
enum { SPOONER_ANIMAL_OPTIONS = SPOONER_ANIMAL_COUNT - 1 };

const MenuItem kSpoonerRoot[8] __attribute__((section(".table.kSpoonerRoot"), used)) = {
    {.type = 1, .page = SPOONER_MENU_PAGE_SPAWN, .label = "Spawn Entity Into World"},
    {.type = 1, .page = OL_SPOONER_DATABASE, .label = "Manage Entity Database"}, /* effect: v0.6 p76 .text 0x6e35..0x6e58; test_spooner_menu.c and spooner_browse_worker.c */
    {.type = 1, .page = SPOONER_MENU_PAGE_REMOVE, .label = "Remove Entities"},
    {.type = 1, .page = SPOONER_MENU_PAGE_EXTRAS, .label = "Extras"},
    {.type = 1, .page = SPOONER_MENU_PAGE_SETTINGS, .label = "Settings"},
    {.type = 0, .action = SPOONER_MENU_ACTION_UNAVAILABLE, .arg = 186, .label = "Saved maps (XML)"}, /* effect: needs the mapindex lister (0x15d6cc/0x15d6f0), the XML writer and the action-0x43 consumer; constants are pinned in spooner_more.c (BLOCKED_SAVED_FILES) */
    {.type = 0, .action = SPOONER_MENU_ACTION_UNAVAILABLE, .arg = 187, .label = "Saved vehicles (XML)"}, /* effect: needs the same mapindex, XML writer and action-0x50 consumer as p186, plus a vehicle XML fixture; constants are pinned in spooner_more.c (BLOCKED_SAVED_FILES) */
    {.type = 1, .page = SPOONER_MENU_PAGE_TOWING, .label = "Towing"},
};

const MenuItem kSpoonerSpawn[9] __attribute__((section(".table.kSpoonerSpawn"), used)) = {
    {.type = 6, .label = "Objects"},
    {.type = 1, .page = OL_SPOONER_FAVOURITES, .label = "Favourite objects"}, /* effect: v0.6 p65 .text 0x7f09..0x7f45; test_spooner_menu.c and spooner_browse_worker.c */
    {.type = 1, .page = OL_SPOONER_CATEGORIES, .label = "All objects"}, /* effect: v0.6 p72/p73 .text 0x90bd; exact catalog needs LSP1; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_TYPE_NAME, .arg = 32, .label = "Type object name"}, /* effect: existing typed name/hex -> object queue; v0.6 leonida06-menu.elf .text 0x7f62..0x7fa1, 0x841b..0x84ad, 0x90cf..0x931d and 0x1667a6.c; spooner_browse_worker.c */
    {.type = 6, .label = "Peds"},
    {.type = 0, .action = SPOONER_MENU_ACTION_UNAVAILABLE, .arg = 74, .label = "Peds & animals"}, /* effect: needs p74 generated category/provider records and the ped create machine; row selection is validated in spooner_more.c (BLOCKED_PED_CREATE) */
    {.type = 0, .action = SPOONER_MENU_ACTION_TYPE_NAME, .arg = 33, .label = "Type ped / animal name"}, /* effect: needs a console run; name-to-row lookup built (spooner_more_joaat/find_ped_row, table 0xea758, 0x680 rows); needs the ped create machine (BLOCKED_PED_CREATE) (built in spooner_more.c) */
    {.type = 6, .label = "Vehicles"},
    {.type = 1, .page = 38, .label = "Spawn Vehicle"}, /* v0.6 p38: this menu's vehicle class list */
};

const MenuItem kSpoonerRemove[5] __attribute__((section(".table.kSpoonerRemove"), used)) = {
    {.type = 0, .action = SPOONER_MENU_ACTION_DELETE, .arg = 1, .label = "Delete last object"}, /* effect: existing owned roster; v0.6 .text 0x86a4 -> 0x64b40; test_spooner_effects.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_DELETE, .arg = 2, .label = "Delete all objects"}, /* effect: existing owned roster; v0.6 .text 0x8666 -> 0x64b40; test_spooner_effects.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_DELETE, .arg = 5, .label = "Delete spawned animals"}, /* effect: needs a real animal producer to adopt its handles and the type-3 removal path (0x165ab8.c -> 0x164b40.c); only mocked animals reach the roster */
    {.type = 0, .action = SPOONER_MENU_ACTION_MAP_ICONS, .arg = 12, .label = "Remove leftover map icons (50 m)"}, /* effect: needs ownership/protection rules from 0x165b04.c (+0x88 types, +0x140 generation and active-handle exclusions) before removing any blips */
    {.type = 0, .action = SPOONER_MENU_ACTION_DELETE, .arg = 13, .label = "Delete everything spawned"}, /* effect: needs ped and vehicle ownership tracking and typed retire paths in addition to the object roster; ELF 0x8efc..0x8f33 */
};

const MenuItem kSpoonerExtras[8] __attribute__((section(".table.kSpoonerExtras"), used)) = {
    {.type = 6, .label = "Stash bag"},
    {.type = 3, .label = "Cash in bag", .value = &g_spoonerCash, .min = 1000, .max = 1000000, .step = 1000},
    {.type = 0, .action = SPOONER_MENU_ACTION_DROP_STASH, .arg = 3, .label = "Drop stash bag"}, /* effect: needs a console run; plan and model-register lookup built (3 hashes at 0xfb230, cash global 0x11902c); needs the 4-slot queue 0x649b1/0x64d83 and the cash branch 0x651ba (BLOCKED_BAG_CONSUMER) (built in spooner_more.c) */
    {.type = 6, .label = "Animals"},
    {.type = 4, .label = "Animal", .value = &g_spoonerAnimal, .min = 0, .max = SPOONER_ANIMAL_OPTIONS - 1, .names = kSpoonerAnimals},
    {.type = 0, .action = SPOONER_MENU_ACTION_SPAWN_ANIMAL, .arg = 4, .label = "Spawn animal"}, /* effect: needs a console run; group and variant roll built (0x65c5d, xorshift seed 0x9e3779b9, groups at 0xfb5fc, rows at 0xea750); needs the ped create machine and a second return register (BLOCKED_PED_CREATE) (built in spooner_more.c) */
    {.type = 2, .label = "Raining animals", .value = &g_spoonerRain},
    {.type = 3, .label = "Rain max count", .value = &g_spoonerRainMax, .min = 4, .max = 30, .step = 2},
};

const MenuItem kSpoonerSettings[2] __attribute__((section(".table.kSpoonerSettings"), used)) = {
    {.type = 2, .label = "Freeze spawned objects", .value = &g_spoonerFreeze},
    {.type = 2, .label = "Show spawned on map", .value = &g_spoonerMapIcons},
};

const MenuItem kSpoonerTowing[11] __attribute__((section(".table.kSpoonerTowing"), used)) = {
    {.type = 0, .action = SPOONER_MENU_ACTION_ATTACH_TRAILER, .arg = 4, .label = "Attach nearest trailer"}, /* effect: existing validated tow pair; v0.6 leonida06-menu.elf .text 0x1456c..0x14696 and 0x11b33..0x11b9c, TSV:599/3020; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_DETACH_TRAILER, .arg = 5, .label = "Detach trailer"}, /* effect: existing current-vehicle path; v0.6 .text 0x11ad1..0x11adb, TSV:5048; spooner_browse_worker.c */
    {.type = 1, .page = 39, .arg = 22, .label = "Spawn a trailer"}, /* v0.6 p39: this menu's vehicle class list, arg 22 = trailer class */
    {.type = 6, .label = "Tow parts (Spooner objects)"},
    {.type = 0, .action = SPOONER_MENU_ACTION_TOW_PART, .arg = 16, .label = "Tow hook"}, /* effect: existing loose prop; v0.6 .text 0x11c36..0x11cf8, model 0xfbb60[0]; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_TOW_PART, .arg = 17, .label = "Tow hook (large)"}, /* effect: existing loose prop; v0.6 .text 0x11c36..0x11cf8, model 0xfbb60[1]; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_TOW_PART, .arg = 18, .label = "Tow hook (small)"}, /* effect: existing loose prop; v0.6 .text 0x11c36..0x11cf8, model 0xfbb60[2]; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_TOW_PART, .arg = 19, .label = "Tow hook (extra small)"}, /* effect: existing loose prop; v0.6 .text 0x11c36..0x11cf8, model 0xfbb60[3]; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_TOW_PART, .arg = 20, .label = "Airport tow bar 1"}, /* effect: existing loose prop; v0.6 .text 0x11c36..0x11cf8, model 0xfbb60[4]; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_TOW_PART, .arg = 21, .label = "Airport tow bar 2"}, /* effect: existing loose prop; v0.6 .text 0x11c36..0x11cf8, model 0xfbb60[5]; spooner_browse_worker.c */
    {.type = 0, .action = SPOONER_MENU_ACTION_TOW_PART, .arg = SPOONER_TOW_TEST_MARKER, .label = "Test: attach nearby prop"},
};

/* Indexed by page - SPOONER_MENU_PAGE_FIRST. */
const MenuPage kSpoonerPages[6] __attribute__((section(".table.kSpoonerPages"), used)) = {
    {kSpoonerRoot, 8u},
    {kSpoonerSpawn, 9u},
    {kSpoonerRemove, 5u},
    {kSpoonerExtras, 8u},
    {kSpoonerSettings, 2u},
    {kSpoonerTowing, 11u},
};
