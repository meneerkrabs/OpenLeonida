#include "world_rest_menu.h"
#include "fx.h"

int32_t g_worldBlackout, g_worldEmp, g_worldGhostTown;
int32_t g_worldClearRadius = 50, g_worldClearVehicles = 1, g_worldClearPeds = 1;
int32_t g_worldClearAnimals, g_worldClearObjects;
int32_t g_worldTrafficDensity = 100, g_worldTrafficFreeze, g_worldTrafficGhost, g_worldTrafficDoors;
int32_t g_worldGodAllies, g_worldGodNearby, g_worldMissionProps;

int32_t g_worldRestReqPage, g_worldRestReqArg;
uint8_t g_worldRestReqAction;
uint32_t g_worldRestReq;

static const WorldRestPage* lookup(int32_t page)
{
    const uint32_t index = (uint32_t)page - OL_WORLD_CLEAR_PAGE;
    if (index >= WORLD_REST_PAGE_COUNT || kWorldRestPages[index].page != page) return 0;
    return &kWorldRestPages[index];
}

int world_rest_menu_page(int32_t page)
{
    return lookup(page) != 0;
}

int32_t world_rest_menu_count(int32_t page)
{
    const WorldRestPage* p = lookup(page);
    return p ? p->count : 0;
}

int world_rest_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const WorldRestPage* p = lookup(page);
    (void)label;
    if (!p || !item || row < 0 || row >= p->count) return 0;
    *item = p->items[row];
    return 1;
}

const char* world_rest_menu_title(int32_t page)
{
    const WorldRestPage* p = lookup(page);
    return p ? p->title : 0;
}

bool world_rest_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    const WorldRestPage* p = lookup(page);
    if (!p) return false;
    for (int32_t i = 0; i < p->count; ++i) {
        const MenuItem* r = &p->items[i];
        if (r->type != 0 || r->action != action || r->arg != arg) continue;
        /* All current commands are requests only. Never dispatch through a shared action ID. */
        g_worldRestReqPage = page;
        g_worldRestReqAction = action;
        g_worldRestReqArg = arg;
        ++g_worldRestReq;
        fx_sound_fail(); /* Queues feedback; no native is run on the pad path. */
        return true;
    }
    return false;
}

void world_rest_menu_tick(void)
{
    world_rest_effects_tick();
}
