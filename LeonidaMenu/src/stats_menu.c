#include "stats_menu.h"

int32_t g_statsRelation = -1;
int32_t g_statsPoints = -1;
int32_t g_statsLuciaProfile = 0;
int32_t g_statsLuciaHealth = 0;
int32_t g_statsLuciaStamina = 0;
int32_t g_statsLuciaMelee = 0;
int32_t g_statsLuciaFocus = 0;
int32_t g_statsJasonProfile = 0;
int32_t g_statsJasonHealth = 0;
int32_t g_statsJasonStamina = 0;
int32_t g_statsJasonMelee = 0;
int32_t g_statsJasonFocus = 0;
int32_t g_statsCashAdd = 2;
int32_t g_statsBankAdd = 2;
int32_t g_statsCashRemove = 2;
int32_t g_statsBankRemove = 2;

/* Pad/MCP only enqueue. Native calls run on the script tick. */
static uint32_t pending;

int stats_menu_page(int32_t page) { return page == kStatsPages[0].page; }
int32_t stats_menu_count(int32_t page) { return stats_menu_page(page) ? kStatsPages[0].count : 0; }
const char* stats_menu_title(int32_t page) { return stats_menu_page(page) ? kStatsPages[0].title : 0; }

int stats_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    (void)label;
    if (!item || row < 0 || row >= stats_menu_count(page)) return 0;
    *item = kStatsPages[0].items[row];
    return 1;
}

bool stats_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    if (!stats_menu_page(page)) return false;
    if (!((action == 42 && arg >= 1 && arg <= 4) ||
          (action == 44 && (arg == 1 || arg == 2 || arg == 9 || arg == 10)))) return false;
    __atomic_store_n(&pending, ((uint32_t)action << 8) | (uint32_t)arg, __ATOMIC_RELEASE);
    return true;
}

void stats_menu_tick(void)
{
    uint32_t request = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    if (request) (void)stats_effects_action(STATS_MENU_PAGE, request >> 8, request & 255);
    stats_effects_tick();
}
