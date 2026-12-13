#include "wanted_menu.h"

int32_t g_wantedStars = 0;
int32_t g_wantedNever = 0;
int32_t g_wantedFreeze = 0;
int32_t g_wantedMax = 0;
int32_t g_wantedIgnore = 0;
int32_t g_wantedNoCrime = 0;
int32_t g_wantedDifficulty = 0;

/* Pad/MCP only enqueue. Native calls run on the script tick. */
static uint32_t pending;

int wanted_menu_page(int32_t page) { return page == kWantedPages[0].page; }
int32_t wanted_menu_count(int32_t page) { return wanted_menu_page(page) ? kWantedPages[0].count : 0; }
const char* wanted_menu_title(int32_t page) { return wanted_menu_page(page) ? kWantedPages[0].title : 0; }

int wanted_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    (void)label;
    if (!item || row < 0 || row >= wanted_menu_count(page)) return 0;
    *item = kWantedPages[0].items[row];
    if (item->type == 5) item->text = wanted_effects_status(row);
    return 1;
}

bool wanted_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    if (!wanted_menu_page(page)) return false;
    if (action != 46 || (arg != 1 && arg != 2)) return false;
    __atomic_store_n(&pending, ((uint32_t)action << 8) | (uint32_t)arg, __ATOMIC_RELEASE);
    return true;
}

void wanted_menu_tick(void)
{
    uint32_t request = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    if (request) (void)wanted_effects_action(WANTED_MENU_PAGE, request >> 8, request & 255);
    wanted_effects_tick();
}
