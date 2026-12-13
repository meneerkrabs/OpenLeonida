#ifndef COMMUNITY_FAVORITES_MENU_H
#define COMMUNITY_FAVORITES_MENU_H

#include "types.h"

#define COMMUNITY_FAVORITES_MENU_PAGE 50
#define COMMUNITY_FAVORITES_MENU_TITLE "Model favorites (XML)"
#define COMMUNITY_FAVORITES_MENU_RELOAD 209
#define COMMUNITY_FAVORITES_MENU_READ 210

int community_favorites_menu_count(void);
/* label has at least 191 bytes, as required by the menu row callers. */
int community_favorites_menu_item(int row, MenuItem* item, char* label);
void community_favorites_menu_action(unsigned action, int index);
/* Call after mailbox delivery, including when another page is open. */
void community_favorites_menu_tick(void);

#endif
