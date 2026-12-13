#include "world_rest_menu.h"

/* RELR-resolved records from v0.6; tools/v06_row_metadata.py. */
const char* const kWorldRestBlackoutNames[4] = {"Off", "City", "Everything", 0}; /* p29, 0xc1700 */

static const MenuItem kWorldRestClear[] __attribute__((section(".table.kWorldRestClear"), used)) = {
    /* p86, 0xc92f0..0xc9430. These inputs are retained as requests. */
    {.type = 3, .label = "Radius (m)", .value = &g_worldClearRadius, .min = 10, .max = 200, .step = 10},
    {.type = 2, .label = "Vehicles", .value = &g_worldClearVehicles},
    {.type = 2, .label = "Peds", .value = &g_worldClearPeds},
    {.type = 2, .label = "Animals", .value = &g_worldClearAnimals},
    {.type = 2, .label = "Objects", .value = &g_worldClearObjects},
    {.type = 0, .action = 45, .arg = 3, .label = "Clear area"},
};

static const MenuItem kWorldRestTraffic[] __attribute__((section(".table.kWorldRestTraffic"), used)) = {
    /* p87, 0xc9470..0xc9570. Only density has an effect. */
    {.type = 3, .label = "Traffic density (%)", .value = &g_worldTrafficDensity, .min = 0, .max = 100, .step = 10},
    {.type = 2, .label = "Freeze traffic", .value = &g_worldTrafficFreeze},
    {.type = 2, .label = "Ghost traffic (hidden cars)", .value = &g_worldTrafficGhost},
    {.type = 2, .label = "Open doors (parked cars)", .value = &g_worldTrafficDoors},
    {.type = 0, .action = 58, .arg = 1027, .label = "Push cars away"},
};

static const MenuItem kWorldRestPedGod[] __attribute__((section(".table.kWorldRestPedGod"), used)) = {
    /* p149, 0xcc430..0xcc4b0. p150 has no static rows in v0.6. */
    {.type = 2, .label = "Partner & mission allies", .value = &g_worldGodAllies},
    {.type = 2, .label = "All nearby peds", .value = &g_worldGodNearby},
    {.type = 1, .page = OL_WORLD_PICK_PEDS_PAGE, .label = "Pick nearby peds"},
};

static const MenuItem kWorldRestInteriors[] __attribute__((section(".table.kWorldRestInteriors"), used)) = {
    /* p218, 0xcf000..0xcf280. The embedded header is out of scope. */
    {.type = 2, .label = "Mission props (entity sets)", .value = &g_worldMissionProps},
    {.type = 0, .action = 68, .arg = 0, .label = "Cecilia's Mansion"},
    {.type = 0, .action = 68, .arg = 1, .label = "Cellerica Center"},
    {.type = 0, .action = 68, .arg = 2, .label = "Anglin Courthouse"},
    {.type = 0, .action = 68, .arg = 3, .label = "Galina Opera House"},
    {.type = 0, .action = 68, .arg = 4, .label = "Vice-Dale Police Dept."},
    {.type = 0, .action = 68, .arg = 5, .label = "Limit Tower"},
    {.type = 0, .action = 68, .arg = 6, .label = "Kensinger Tower"},
    {.type = 0, .action = 68, .arg = 7, .label = "Leonida State Prison"},
    {.type = 0, .action = 68, .arg = -1, .label = "Unload interior"},
};

#define PAGE(id, rows, title) {id, sizeof(rows) / sizeof((rows)[0]), rows, title}
const WorldRestPage kWorldRestPages[WORLD_REST_PAGE_COUNT] __attribute__((section(".table.kWorldRestPages"), used)) = {
    PAGE(OL_WORLD_CLEAR_PAGE, kWorldRestClear, "Clear area"),
    PAGE(OL_WORLD_TRAFFIC_PAGE, kWorldRestTraffic, "Traffic"),
    PAGE(OL_WORLD_PED_GOD_PAGE, kWorldRestPedGod, "Ped god mode"),
    PAGE(OL_WORLD_INTERIORS_PAGE, kWorldRestInteriors, "Interiors"),
    {OL_WORLD_PICK_PEDS_PAGE, 0, 0, "Pick nearby peds"},
};
#undef PAGE
