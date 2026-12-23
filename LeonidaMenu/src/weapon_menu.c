/* Leonida v0.6 Weapon Menu as one page module: the six pages (p46 top level plus p220, p221, p222, p223 and
 * p82), their rows (tables/menu_weapon.c) and the state those rows write. The rows are pure menu data; every
 * action records its request in g_weapon.request for the effect tick. "effect: needs ..." marks the aspects
 * not yet implemented. Nothing here touches a game address. */
#include "weapon_menu.h"

/* The four non-zero sliders start at the value v0.6 ships in its .data (parity/v06/row-metadata.json,
 * value_initial of p223 rows 4, 8, 9, 13); everything else starts off. */
WeaponMenuState g_weapon = {
    .blackHoleStrength = 5, /* ranges: 1..10, 1..20, 20..300 step 10, 1..10 */
    .launchPower = 4,
    .grabReach = 120,
    .punchPower = 3,
};

typedef struct WeaponPage {
	int page;
	const MenuItem* items;
	unsigned count;
	const char* title;
} WeaponPage;

static const WeaponPage kWeaponPages[] = {
    {WEAPON_MENU_PAGE, kWeaponMenu, WEAPON_MENU_ROWS, WEAPON_MENU_TITLE},
    {WEAPON_INVENTORY_PAGE, kWeaponInventory, WEAPON_INVENTORY_ROWS, WEAPON_INVENTORY_TITLE},
    {WEAPON_AIMBOT_PAGE, kWeaponAimbot, WEAPON_AIMBOT_ROWS, WEAPON_AIMBOT_TITLE},
    {WEAPON_BULLETS_PAGE, kWeaponBullets, WEAPON_BULLETS_ROWS, WEAPON_BULLETS_TITLE},
    {WEAPON_FUNGUNS_PAGE, kWeaponFunGuns, WEAPON_FUNGUNS_ROWS, WEAPON_FUNGUNS_TITLE},
    {WEAPON_GUNMODES_PAGE, kWeaponGunModes, WEAPON_GUNMODES_ROWS, WEAPON_GUNMODES_TITLE},
};

static const WeaponPage* page_of(int page)
{
	for (unsigned i = 0; i < sizeof kWeaponPages / sizeof *kWeaponPages; ++i)
		if (kWeaponPages[i].page == page) return &kWeaponPages[i];
	return 0;
}

int weapon_menu_count(int page)
{
	const WeaponPage* p = page_of(page);
	return p ? (int)p->count : 0;
}

int weapon_menu_item(int page, int row, MenuItem* item, char* label)
{
	const WeaponPage* p = page_of(page);
	(void)label; /* every weapon row is static: no label is formatted per frame */
	if (!p || !item || row < 0 || (unsigned)row >= p->count) return 0;
	*item = p->items[row];
	return 1;
}

const char* weapon_menu_title(int page)
{
	const WeaponPage* p = page_of(page);
	return p ? p->title : 0;
}

/* The v0.6 action ids and args map one to one onto a request; an id or arg this menu does not use is ignored,
 * which keeps run_action()'s shared switch safe. */
static int32_t weapon_request(unsigned action, int32_t arg)
{
	int32_t request;
	switch (action) {
	case WEAPON_ACTION_AMMO:
		/* Args 1/2 are consumed by weapon_effects_tick (v0.6 .text 0x18a13 / 0x18962). */
		switch (arg) {
		case 1: request = WEAPON_REQ_MAX_AMMO; break;
		case 2: request = WEAPON_REQ_REFILL_CLIP; break;
		/* Arg 3 was the v0.6 row "Give all weapons". v0.7.1 removed it after reports of stalled story
		 * progress, so it records nothing; "Give as pickup" is a different action, not a rename. */
		/* effect: needs the owned-weapon operations for args 4..7 */
		case 4: request = WEAPON_REQ_REMOVE_ALL; break;
		case 5: request = WEAPON_REQ_PUT_BACK; break;
		case 6: request = WEAPON_REQ_NEXT_CARRIED; break;
		case 7: request = WEAPON_REQ_RESET_OWNED; break;
		default: return WEAPON_REQ_NONE;
		}
		break;
	case WEAPON_ACTION_TYPE:
		/* weapon_give_tick handles the on-screen keyboard and give request. */
		if (arg != 2) return WEAPON_REQ_NONE;
		request = WEAPON_REQ_TYPE_NAME;
		break;
	case WEAPON_ACTION_ITEM:
		/* 770: parachute; 774/775: save and additive restore via weapon_loadout_tick. */
		switch (arg) {
		case 770: request = WEAPON_REQ_GIVE_PARACHUTE; break;
		case 774: request = WEAPON_REQ_SAVE_LOADOUT; break;
		case 775: request = WEAPON_REQ_RESTORE_LOADOUT; break;
		default: return WEAPON_REQ_NONE;
		}
		break;
	default: return WEAPON_REQ_NONE; /* not a weapon action */
	}
	return request;
}

void weapon_menu_action(unsigned action, int32_t arg)
{
	int32_t request = weapon_request(action, arg);
	if (!request) return;
	g_weapon.request = request;
	++g_weapon.handled;
}

int weapon_menu_try_action(unsigned action, int32_t arg)
{
	int32_t request = weapon_request(action, arg), empty = WEAPON_REQ_NONE;
	if (request != WEAPON_REQ_MAX_AMMO && request != WEAPON_REQ_REFILL_CLIP &&
	    request != WEAPON_REQ_TYPE_NAME) return 0;
	if (!__atomic_compare_exchange_n(&g_weapon.request, &empty, request, 0,
	                                 __ATOMIC_RELEASE, __ATOMIC_RELAXED)) return 0;
	++g_weapon.handled;
	return 1;
}

int32_t weapon_menu_take(void)
{
	int32_t request = g_weapon.request;
	g_weapon.request = WEAPON_REQ_NONE;
	return request;
}
