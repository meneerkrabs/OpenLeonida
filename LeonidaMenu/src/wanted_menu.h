#ifndef OL_WANTED_MENU_H
#define OL_WANTED_MENU_H
#include "types.h"
#include <stdbool.h>

#define WANTED_MENU_PAGE 96

typedef struct {
    int32_t page;
    int32_t count;
    const char* title;
    const MenuItem* items;
} WantedPage;
extern const WantedPage kWantedPages[1];
extern int32_t g_wantedStars;
extern int32_t g_wantedNever;
extern int32_t g_wantedFreeze;
extern int32_t g_wantedMax;
extern int32_t g_wantedIgnore;
extern int32_t g_wantedNoCrime;
extern int32_t g_wantedDifficulty;

int wanted_menu_page(int32_t page);
int32_t wanted_menu_count(int32_t page);
int wanted_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* wanted_menu_title(int32_t page);
bool wanted_menu_action(int32_t page, uint8_t action, int32_t arg);
void wanted_menu_tick(void);
void wanted_menu_set_visible(int value);
int wanted_menu_take_dirty(void);
int wanted_effects_action(int32_t page, uint8_t action, int32_t arg);
void wanted_effects_tick(void);
const char* wanted_effects_status(int32_t row);
#endif
