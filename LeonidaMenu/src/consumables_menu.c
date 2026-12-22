/* Consumables page state and the action-61 hand-off (menu_consumables.c holds the rows).
 * consumables_effects_action() validates the category and reserves the slot before posting here.
 * The Inventory tick consumes one request; a rejected Ground request never enters that tick.
 * effect: needs the Ground world-prop path and carried six-pack objects. */
#include "consumables_menu.h"

int32_t g_consAmount = 1;  /* Amount: one at a time is the safe default */
int32_t g_consSpawnTo;     /* Spawn to: Inventory */
int32_t g_consHand;        /* Hand: Game picks */
int32_t g_consReq;         /* nothing pending until a row is used */
int32_t g_consItem = -1;

void consumables_menu_action(unsigned action, int index)
{
	if (action != CONSUMABLES_MENU_SPAWN) return;
	if (index < 0 || index >= CONSUMABLES_MENU_ITEMS) return; /* the tables only hold 0-75 */
	g_consItem = index;
	g_consReq = g_consAmount > 0 ? g_consAmount : 1;
}

/* 1 when a request was waiting; clears it. Called by the game-side spawner, never by the menu. */
int consumables_menu_take(int32_t* item, int32_t* amount)
{
	if (!g_consReq) return 0;
	if (item) *item = g_consItem;
	if (amount) *amount = g_consReq;
	g_consReq = 0;
	return 1;
}
