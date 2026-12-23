#ifndef OL_WORLD_REST_MENU_H
#define OL_WORLD_REST_MENU_H
#include "types.h"
#include "fun_menu.h"

/* v0.6 p86, p87, p149, p218, and dynamic p150, respectively. */
enum {
    OL_WORLD_CLEAR_PAGE = 149,
    OL_WORLD_TRAFFIC_PAGE = 150,
    OL_WORLD_PED_GOD_PAGE = 151,
    OL_WORLD_INTERIORS_PAGE = 152,
    OL_WORLD_PICK_PEDS_PAGE = 153,
    WORLD_REST_PAGE_COUNT = 5,
};

typedef struct WorldRestPage {
    int32_t page;
    int32_t count;
    const MenuItem* items;
    const char* title;
} WorldRestPage;
extern const WorldRestPage kWorldRestPages[WORLD_REST_PAGE_COUNT];
extern const char* const kWorldRestBlackoutNames[4];

extern int32_t g_worldBlackout, g_worldEmp, g_worldGhostTown;
extern int32_t g_worldClearRadius, g_worldClearVehicles, g_worldClearPeds;
extern int32_t g_worldClearAnimals, g_worldClearObjects;
extern int32_t g_worldTrafficDensity, g_worldTrafficFreeze, g_worldTrafficGhost, g_worldTrafficDoors;
extern int32_t g_worldGodAllies, g_worldGodNearby, g_worldMissionProps;

/* Append to kWorld. v0.6 p29 records 0xc1700..0xc1880; the header is out of scope.
 * The last two rows are v0.7.1's: CONFIG.md ("Not saved on purpose") lists Chaos & Zombies and Sky & Physics under
 * World. They open the port's v0.6 p209 and p212 pages, which keep their v0.6 titles and rows; their v0.7.1
 * content is not known. */
#define WORLD_REST_ROOT_ROWS \
    {.type = 4, .label = "Blackout", .value = &g_worldBlackout, .max = 2, .names = kWorldRestBlackoutNames}, \
    {.type = 2, .label = "EMP mode", .value = &g_worldEmp}, \
    {.type = 1, .page = OL_WORLD_CLEAR_PAGE, .label = "Clear area"}, \
    {.type = 2, .label = "Ghost town", .value = &g_worldGhostTown}, \
    {.type = 1, .page = OL_WORLD_PED_GOD_PAGE, .label = "Ped god mode"}, \
    {.type = 1, .page = OL_WORLD_INTERIORS_PAGE, .label = "Interiors"}, \
    {.type = 1, .page = OL_WORLD_TRAFFIC_PAGE, .label = "Traffic"}, \
    {.type = 1, .page = FUN_MENU_CHAOS_PAGE, .label = "Chaos & Zombies"}, \
    {.type = 1, .page = FUN_MENU_WORLD_PAGE, .label = "Sky & Physics"}

/* Latest unsupported action, with a sequence counter for observers. */
extern int32_t g_worldRestReqPage, g_worldRestReqArg;
extern uint8_t g_worldRestReqAction;
extern uint32_t g_worldRestReq;

int world_rest_menu_page(int32_t page);
int32_t world_rest_menu_count(int32_t page);
int world_rest_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* world_rest_menu_title(int32_t page);
bool world_rest_menu_action(int32_t page, uint8_t action, int32_t arg);
void world_rest_menu_tick(void);

int world_rest_effects_action(int32_t page, uint8_t action, int32_t arg);
void world_rest_effects_tick(void);
#endif
