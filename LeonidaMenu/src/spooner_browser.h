#ifndef OL_SPOONER_BROWSER_H
#define OL_SPOONER_BROWSER_H
#include "types.h"

/* Generated pages, independent of the static Spooner range 73..78. */
enum {
    OL_SPOONER_CATEGORIES = 125, OL_SPOONER_CATALOG = 126,
    OL_SPOONER_FAVOURITES = 127, OL_SPOONER_DATABASE = 128,
    OL_SPOONER_PED_GROUPS = 178, OL_SPOONER_PED_LIST = 179,
};
int spooner_browser_page(int page);
const char* spooner_browser_title(int page);
void spooner_browser_route(int parent, MenuItem* item);
int spooner_browser_enter(int page, int arg); /* pad, before entering the page */
int spooner_browser_count(int page);
int spooner_browser_item(int page, int row, MenuItem* item, char* label);
int spooner_browser_action(int page, uint8_t action, int arg); /* pad; queues only */
int spooner_browser_keyboard_busy(void);
void spooner_browser_keyboard_tick(int available, int (*open)(const char*, const char*), int (*poll)(char*, unsigned));
void spooner_browser_tick(void); /* script thread */
#endif
