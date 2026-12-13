/* Self Menu pages (v0.6 p49, p205, p206, p80, p207, p208, p111, p112).
 *
 * The rows live in tables/menu_self.c; this file is the lookup the shared menu code
 * uses for these pages (page_items, get_item, tick_title) and the single place where
 * their commands are turned into a request. Like the community preset pages these
 * pages are dynamic: they must be answered before kPages[page] is touched, see
 * self_menu.h for why the get_item() mask makes that mandatory.
 *
 * Effects: no game call is made here. A command only publishes g_selfAction/g_selfArg
 * and bumps g_selfReq; the toggles and sliders are plain globals the pad handler
 * writes. What a real implementation of each row still needs is written at the row in
 * tables/menu_self.c ("effect: needs ..."), so nothing here pretends to work. */
#include "self_menu.h"

int32_t g_selfGod;
int32_t g_selfFirstPerson;
int32_t g_selfInfHealth;
int32_t g_selfNoRagdoll;
int32_t g_selfInfBreath;
int32_t g_selfHealth = 100; /* Health (%) default; the setter uses this value */
int32_t g_selfInfStamina;
int32_t g_selfInfFocus;
int32_t g_selfFocusAny;
int32_t g_selfLockSweat;
int32_t g_selfSweat;
int32_t g_selfWetClothes;
int32_t g_selfAutoClean;
int32_t g_selfSuperJump;
int32_t g_selfJumpHeight = 5;    /* v0.6 default; range 1..10 */
int32_t g_selfSuperRun;
int32_t g_selfRunSpeed;
int32_t g_selfSlowMotion;
int32_t g_selfNoClip;
int32_t g_selfNoClipSpeed;
int32_t g_selfThroughWalls;
int32_t g_selfSuperman;
int32_t g_selfFreeze;
int32_t g_selfFastSwim;
int32_t g_selfSeatbelt;
int32_t g_selfBurnMode;
int32_t g_selfGhostRider;
int32_t g_selfExplode;
int32_t g_selfHulk;
int32_t g_selfIgnore;
int32_t g_selfUndetectable;
int32_t g_selfInvisible;
int32_t g_selfInvisibleAlpha = 50;
int32_t g_selfForcefield;
int32_t g_selfPossessRadius = 150; /* v0.6 default; range 10..500 */
int32_t g_selfHoldSquare;
int32_t g_selfFlashInvis;
int32_t g_selfStance;
int32_t g_selfThinBody;
int32_t g_selfMutePain;
int32_t g_selfNoise;
int32_t g_selfKeepModel;
int32_t g_selfDamagePack;
int32_t g_selfWalkOn;
int32_t g_selfMagicCarpet;
int32_t g_selfJetpack;
int32_t g_selfPsychokinesis;
int32_t g_selfSinkWater;

int32_t g_selfAction;
int32_t g_selfArg;
uint32_t g_selfReq;

static const SelfPageRow* self_page(int32_t page)
{
	for (unsigned i = 0; i < sizeof kSelfPages / sizeof kSelfPages[0]; ++i)
		if (kSelfPages[i].page == page) return &kSelfPages[i];
	return 0;
}

int self_menu_page(int32_t page)
{
	return self_page(page) != 0;
}

int32_t self_menu_count(int32_t page)
{
	const SelfPageRow* p = self_page(page);
	return p ? p->count : 0;
}

int self_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
	const SelfPageRow* p = self_page(page);
	(void)label; /* every Self row carries a static label */
	if (!p || row < 0 || row >= p->count) return 0;
	*item = p->items[row];
	return 1;
}

const char* self_menu_title(int32_t page)
{
	const SelfPageRow* p = self_page(page);
	return p ? p->title : "Self Menu";
}

/* The v0.6 self actions. Only the (action, argument) pairs that appear on these pages
 * are claimed; everything else is left to the caller so another ported area can own
 * the same v0.6 action id with a different argument. */
bool self_menu_action(uint8_t action, int32_t arg)
{
	switch (action) {
	case 43: /* body care */
		if (arg != 1 && arg != 2 && arg != 5) return false;
		break;
	case 50: /* possess and clone */
		if (arg < 1 || arg > 5) return false;
		break;
	case 58: /* self effects; the arguments are sparse */
		if (arg != 257 && arg != 258 && arg != 259 && arg != 260 && arg != 264 && arg != 265 && arg != 1285)
			return false;
		break;
	default: return false;
	}
	g_selfAction = action;
	g_selfArg = arg;
	++g_selfReq;
	return true;
}

void self_menu_tick(void)
{
	/* Periodic effects run on the script thread via self_effects_tick().
	 * This menu module only owns rows, choices and request publication. */
}
