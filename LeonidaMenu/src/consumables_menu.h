#ifndef CONSUMABLES_MENU_H
#define CONSUMABLES_MENU_H

#include "types.h"

/* Main > Consumables Menu (menu_consumables.c). v0.6 numbered these pages 99/102/103/104/106; this port owns the
 * five free ids 79-83: 79 is the area page, 80-83 are the Food/Drinks/Medical & armor/Other subpages. */
#define CONSUMABLES_MENU_PAGE 79
#define CONSUMABLES_FOOD_PAGE 80
#define CONSUMABLES_DRINKS_PAGE 81
#define CONSUMABLES_MEDICAL_PAGE 82
#define CONSUMABLES_OTHER_PAGE 83
#define CONSUMABLES_MENU_TITLE "Consumables Menu"

/* Action stamped on every item row by v0.6 (61) and the number of items the four subpages list (args 0-75). */
#define CONSUMABLES_MENU_SPAWN 61
#define CONSUMABLES_MENU_ITEMS 76

/* The four category tables use global indices. Page 79 only holds settings and links. */
static inline int consumables_item_page(int32_t index)
{
	if ((unsigned)index >= CONSUMABLES_MENU_ITEMS) return -1;
	return index < 22 ? CONSUMABLES_FOOD_PAGE : index < 59 ? CONSUMABLES_DRINKS_PAGE :
	       index < 67 ? CONSUMABLES_MEDICAL_PAGE : CONSUMABLES_OTHER_PAGE;
}

/* Page state, owned here so the sliders/choices stay menu data (settings.c serialises rows with a value). */
extern int32_t g_consAmount;  /* Amount: how many to give, 1..10 */
extern int32_t g_consSpawnTo; /* Spawn to: 0 = Inventory, 1 = Ground */
extern int32_t g_consHand;    /* Hand: 0 = Game picks, 1 = Right, 2 = Left */
extern int32_t g_consReq;     /* pending request: amount to spawn, 0 = nothing pending */
extern int32_t g_consItem;    /* item of the pending request: v0.6 action-61 arg, 0-75 */

void consumables_menu_action(unsigned action, int index);
int consumables_menu_take(int32_t* item, int32_t* amount);

#endif
