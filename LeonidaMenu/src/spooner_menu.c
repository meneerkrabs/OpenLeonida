#include "spooner_menu.h"

/* Object Spooner page module: the generated-page half of the port.
 *
 * The rows are static (tables/menu_spooner.c), so this file is only the page
 * interface plus the state those rows change. Nothing here reads or writes game
 * memory: this build has no world CREATE_OBJECT / DELETE_ENTITY native, so the
 * action rows stop at a request. A later consumer (a spooner_tick in the
 * veh/teleport style) can take g_spoonerReq and clear it. */

/* Toggles and sliders. The menu writes these through MenuItem.value, so the
 * value the row shows and the value the port keeps are the same int32. */
int32_t g_spoonerCash = 10000;    /* Extras > Cash in bag; v0.6 default, range 1000..1000000 */
int32_t g_spoonerAnimal;          /* Extras > Animal */
int32_t g_spoonerRain;            /* Extras > Raining animals */
int32_t g_spoonerRainMax = 16;    /* Extras > Rain max count; v0.6 default, range 4..30 step 2 */
int32_t g_spoonerFreeze;          /* Settings > Freeze spawned objects */
int32_t g_spoonerMapIcons;        /* Settings > Show spawned on map */

/* Last action a row asked for, with its v0.6 argument (see the enum's comments
 * in spooner_menu.h). 0 = nothing requested. */
int32_t g_spoonerReq;
int32_t g_spoonerArg;

static const MenuPage* page_for(int page)
{
	if (page < SPOONER_MENU_PAGE_FIRST || page > SPOONER_MENU_PAGE_LAST) return 0;
	return &kSpoonerPages[page - SPOONER_MENU_PAGE_FIRST];
}

int spooner_menu_count(int page)
{
	const MenuPage* entry = page_for(page);
	return entry && entry->items ? (int)entry->count : 0;
}

int spooner_menu_item(int page, int row, MenuItem* item, char* label)
{
	const MenuPage* entry = page_for(page);
	/* Every row is a static table entry, so there is no label to build. Keep
	 * the parameter: get_item() passes its scratch buffer to every page. */
	(void)label;
	if (!entry || !entry->items || row < 0 || (uint64_t)row >= entry->count) return 0;
	*item = entry->items[row];
	return 1;
}

void spooner_menu_action(unsigned action, int arg)
{
	if (action < SPOONER_MENU_ACTION_UNAVAILABLE || action > SPOONER_MENU_ACTION_TOW_PART) return;
	g_spoonerReq = (int32_t)action;
	g_spoonerArg = arg;
}
