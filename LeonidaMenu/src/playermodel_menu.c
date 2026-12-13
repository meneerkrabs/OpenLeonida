/* Player Model Menu pages (v0.6 p19 rest, p62, p213, p196, p197).
 *
 * The rows live in tables/menu_playermodel.c; this file is the lookup the shared menu code
 * uses for these pages (page_items, get_item, tick_title) and the single place where their
 * commands are turned into a request. Like the Self pages these pages are dynamic: they must
 * be answered before kPages[page] is touched (see playermodel_menu.h).
 *
 * Effects: no game call is made here. A command only publishes g_pmPage/g_pmAction/g_pmArg
 * and bumps g_pmReq; playermodel_effects.c turns the request into game calls through fx.h
 * where the v0.6 evidence proves them, and leaves the rest as a request. */
#include "playermodel_menu.h"

int32_t g_pmSlot = 1;          /* v0.6 default (.data 0x1186a8); range 1..20 */
int32_t g_pmLockOutfit;
int32_t g_pmKeepLook;
int32_t g_pmRandomEvery;
int32_t g_pmKeepWeapons;
int32_t g_pmAnimalAttack = 1;  /* v0.6 default (.data 0x11928c) */
int32_t g_pmLuciaAnims;
int32_t g_pmJasonAnims;
int32_t g_pmLuciaPlays;
int32_t g_pmJasonPlays;
int32_t g_pmKeepWalkVoice;

int32_t g_pmPage;
int32_t g_pmAction;
int32_t g_pmArg;
uint32_t g_pmReq;

char g_pmSlotText[PM_TEXT_CAP] = "empty"; /* v0.6 .bss 0x139760, "empty" for an untouched slot */
char g_pmPresetsFileText[PM_TEXT_CAP];     /* v0.6 .bss 0x139720, filled after a save (.text 0xba3) */

static const PmPageRow* pm_page(int32_t page)
{
	for (unsigned i = 0; i < sizeof kPlayerModelPages / sizeof kPlayerModelPages[0]; ++i)
		if (kPlayerModelPages[i].page == page) return &kPlayerModelPages[i];
	return 0;
}

int playermodel_menu_page(int32_t page)
{
	return pm_page(page) != 0;
}

int32_t playermodel_menu_count(int32_t page)
{
	const PmPageRow* p = pm_page(page);
	return p ? p->count : 0;
}

int playermodel_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
	const PmPageRow* p = pm_page(page);
	(void)label; /* every Player Model row carries a static label */
	if (!p || row < 0 || row >= p->count) return 0;
	*item = p->items[row];
	return 1;
}

const char* playermodel_menu_title(int32_t page)
{
	const PmPageRow* p = pm_page(page);
	return p ? p->title : "Player Model Menu";
}

/* The v0.6 player model actions. Only the (action, argument) pairs that appear on the given
 * page are claimed, so Self keeps its own (50, 2) "Return to my character" row. */
bool playermodel_menu_action(int32_t page, uint8_t action, int32_t arg)
{
	const PmPageRow* p = pm_page(page);
	if (!p) return false;
	int found = 0;
	for (int32_t i = 0; i < p->count && !found; ++i) {
		const MenuItem* row = &p->items[i];
		if (row->type == 0 && row->action == action && row->arg == arg) found = 1;
	}
	if (!found) return false;
	g_pmPage = page;
	g_pmAction = action;
	g_pmArg = arg;
	++g_pmReq;
	return true;
}

void playermodel_menu_tick(void)
{
	/* The slot description is rebuilt by the effect layer when a slot is saved or cleared
	 * (playermodel_effects.c writes g_pmSlotText); nothing periodic happens here yet. */
}
