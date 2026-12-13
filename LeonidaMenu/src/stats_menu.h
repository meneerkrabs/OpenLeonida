#ifndef OL_STATS_MENU_H
#define OL_STATS_MENU_H
#include "types.h"
#include <stdbool.h>

#define STATS_MENU_PAGE 97

typedef struct {
    int32_t page;
    int32_t count;
    const char* title;
    const MenuItem* items;
} StatsPage;
extern const StatsPage kStatsPages[1];
extern int32_t g_statsRelation;
extern int32_t g_statsPoints;
extern int32_t g_statsLuciaProfile;
extern int32_t g_statsLuciaHealth;
extern int32_t g_statsLuciaStamina;
extern int32_t g_statsLuciaMelee;
extern int32_t g_statsLuciaFocus;
extern int32_t g_statsJasonProfile;
extern int32_t g_statsJasonHealth;
extern int32_t g_statsJasonStamina;
extern int32_t g_statsJasonMelee;
extern int32_t g_statsJasonFocus;
extern int32_t g_statsCashAdd;
extern int32_t g_statsBankAdd;
extern int32_t g_statsCashRemove;
extern int32_t g_statsBankRemove;

int stats_menu_page(int32_t page);
int32_t stats_menu_count(int32_t page);
int stats_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* stats_menu_title(int32_t page);
bool stats_menu_action(int32_t page, uint8_t action, int32_t arg);
void stats_menu_tick(void);
void stats_menu_set_visible(int value);
int stats_menu_take_dirty(void);
int stats_effects_action(int32_t page, uint8_t action, int32_t arg);
void stats_effects_tick(void);
#endif
