#ifndef OL_GAMEMODS_MENU_H
#define OL_GAMEMODS_MENU_H
#include "types.h"
#include <stdbool.h>

enum { GAMEMODS_PAGE_228 = 117, GAMEMODS_PAGE_105 = 118, GAMEMODS_PAGE_198 = 119, GAMEMODS_PAGE_200 = 121, GAMEMODS_PAGE_199 = 122, GAMEMODS_PAGE_COUNT = 5 };
typedef struct GamemodsPage {
    int32_t page, count;
    const MenuItem* items;
    const char* title;
} GamemodsPage;
extern const GamemodsPage kGamemodsPages[GAMEMODS_PAGE_COUNT];
extern int32_t gGamemodsWebBroweser;
extern int32_t gGamemodsCustomTv;

int gamemods_menu_page(int32_t page);
int32_t gamemods_menu_count(int32_t page);
int gamemods_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* gamemods_menu_title(int32_t page);
bool gamemods_menu_action(int32_t page, uint8_t action, int32_t arg);
void gamemods_menu_tick(void);
int gamemods_effects_action(int32_t page, uint8_t action, int32_t arg);
void gamemods_effects_tick(void);
#endif
