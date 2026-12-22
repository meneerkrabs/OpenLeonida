#ifndef COMMUNITY_PRESETS_MENU_H
#define COMMUNITY_PRESETS_MENU_H

#include "types.h"

#define COMMUNITY_GARAGE_MENU_PAGE 51
#define COMMUNITY_GARAGE_MENU_TITLE "Garage (XML)"
#define COMMUNITY_OUTFIT_MENU_PAGE 52
#define COMMUNITY_OUTFIT_MENU_TITLE "Outfit presets (XML)"
#define COMMUNITY_PRESETS_MENU_RELOAD 211
#define COMMUNITY_PRESETS_MENU_READ 212

/* Dynamic rows; label points to the caller's >= 191-byte menu scratch. */
int community_presets_menu_count(int page);
int community_presets_menu_item(int page, int row, MenuItem* item, char* label);
/* Page-scoped reload only: no caller-supplied filename or selection. */
bool community_presets_menu_reload(int page);
void community_presets_menu_action(unsigned action, int index);
void community_presets_menu_tick(void);

#endif
