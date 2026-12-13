/* Consumables page state and the action-61 hand-off (menu_consumables.c holds the rows).
 *
 * The menu itself is complete: the slider and the two choice rows write their own globals and every item row
 * dispatches v0.6 action 61 with the item index in .arg. What is missing is the game side, so an item row only
 * records a request here; consumables_menu_take() is the interface a game tick uses to pick it up.
 *
 * effect: needs a consumable spawn path in game code - resolve the v0.6 item index to a consumable hash/model,
 * create the object (or the health/armor/snack effect for medical rows) and give it to the player's right or left
 * hand, or add it to the inventory when Spawn to = Inventory. None of those natives are recovered in this port. */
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
