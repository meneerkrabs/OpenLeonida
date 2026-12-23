#ifndef WEAPON_MENU_H
#define WEAPON_MENU_H

#include "types.h"

/* Leonida v0.6 Weapon Menu (top level p46) and the five pages its rows open (p220, p221, p222, p223, p82).
 * This build has the ids 90-95 free, so every page below names the v0.6 page it reproduces. Row order, types,
 * actions and args are the v0.6 ones (parity/v06/rea/leonida06-menu-tree.txt, rows in the order of
 * scratch/v06-areas/weapon.json); the strings of the type-4 choice lists are not in that dump and are
 * marked as placeholders in tables/menu_weapon.c. */
#define WEAPON_MENU_PAGE 90      /* v0.6 p46: submenus, then Ammo and Crosshair */
#define WEAPON_INVENTORY_PAGE 91 /* v0.6 p220 */
#define WEAPON_AIMBOT_PAGE 92    /* v0.6 p221 */
#define WEAPON_BULLETS_PAGE 93   /* v0.6 p222 */
#define WEAPON_FUNGUNS_PAGE 94   /* v0.6 p223 */
#define WEAPON_GUNMODES_PAGE 95  /* v0.6 p82 */

#define WEAPON_MENU_TITLE "Weapon Menu"
#define WEAPON_INVENTORY_TITLE "Inventory"
#define WEAPON_AIMBOT_TITLE "Aimbot"
#define WEAPON_BULLETS_TITLE "Bullets"
#define WEAPON_FUNGUNS_TITLE "Fun guns"
#define WEAPON_GUNMODES_TITLE "Gun modes and aim"

/* Row counts: the tables in tables/menu_weapon.c are sized with them, the v0.6 row count per page. */
#define WEAPON_MENU_ROWS 16
#define WEAPON_INVENTORY_ROWS 12 /* v0.6 p220 had 13; row 0 (Give all weapons) is retired, see tables/menu_weapon.c */
#define WEAPON_AIMBOT_ROWS 11
#define WEAPON_BULLETS_ROWS 8
#define WEAPON_FUNGUNS_ROWS 16
#define WEAPON_GUNMODES_ROWS 19
#define WEAPON_MENU_TOTAL_ROWS                                                                                         \
	(WEAPON_MENU_ROWS + WEAPON_INVENTORY_ROWS + WEAPON_AIMBOT_ROWS + WEAPON_BULLETS_ROWS + WEAPON_FUNGUNS_ROWS +       \
	 WEAPON_GUNMODES_ROWS)

/* v0.6 action ids, kept verbatim so pad.c can forward the row unchanged. */
enum {
	/* Ammo/inventory operation; arg picks the operation: 1 max ammo, 2 refill clip, 4 remove all weapons (reset
	 * owned), 5 put moved weapons back, 6 next carried gun, 7 reset owned. Arg 3 (Give all weapons) was removed
	 * upstream in v0.7.1 after reports of stalled story progress; this menu records no request for it. */
	WEAPON_ACTION_AMMO = 41,
	/* Single row, arg 2 (Type weapon name); the game side is where the text entry belongs. */
	WEAPON_ACTION_TYPE = 53,
	/* Item operation; arg is the item id the v0.6 row carries: 770 give parachute, 774 save loadout,
	 * 775 restore loadout. */
	WEAPON_ACTION_ITEM = 58,
};

/* What the module asks the game side to do. Nothing in this module reaches the game yet: each action only
 * records its request, and the game-side handler is the missing half (see "effect: needs" in the sources). */
typedef enum {
	WEAPON_REQ_NONE = 0,
	WEAPON_REQ_MAX_AMMO,       /* 41/1 */
	WEAPON_REQ_REFILL_CLIP,    /* 41/2 */
	WEAPON_REQ_GIVE_ALL,       /* 41/3, retired: never recorded; weapon_loadout_tick drains a stale value without granting */
	WEAPON_REQ_REMOVE_ALL,     /* 41/4 */
	WEAPON_REQ_PUT_BACK,       /* 41/5 */
	WEAPON_REQ_NEXT_CARRIED,   /* 41/6 */
	WEAPON_REQ_RESET_OWNED,    /* 41/7 */
	WEAPON_REQ_TYPE_NAME,      /* 53/2 */
	WEAPON_REQ_GIVE_PARACHUTE, /* 58/770 */
	WEAPON_REQ_SAVE_LOADOUT,   /* 58/774 */
	WEAPON_REQ_RESTORE_LOADOUT /* 58/775 */
} WeaponRequest;

/* Every v0.6 toggle, slider and choice of the Weapon Menu. The rows in tables/menu_weapon.c point at these
 * fields, so a toggle's value lives here and the game side is what still has to act on it. request/handled are
 * dispatch bookkeeping, not menu settings; all fields are int32_t so change() can treat them as menu values. */
typedef struct WeaponMenuState {
	int32_t infiniteAmmo;
	int32_t noReload;
	int32_t crosshairStyle;
	int32_t carryEveryGun;
	int32_t infiniteParachutes;
	int32_t aimbotHold;
	int32_t silentAim;
	int32_t silentAimMode;
	int32_t aimAt;
	int32_t targetAnimals;
	int32_t targetPolice;
	int32_t targetVehicleOccupants;
	int32_t noRecoil;
	int32_t noSway;
	int32_t explosiveBullets;
	int32_t oneShotKill;
	int32_t rapidFire;
	int32_t noExplosionFx;
	int32_t noExplosionShake;
	int32_t fireAmmo;
	int32_t bulletType;
	int32_t teleportGun;
	int32_t shootVehicles;
	int32_t gravityGun;
	int32_t blackHole;
	int32_t blackHoleStrength;
	int32_t shootPeds;
	int32_t shootAnywhere;
	int32_t launchPower;
	int32_t grabReach;
	int32_t pullInOut;
	int32_t superPunch;
	int32_t punchPower;
	int32_t explosivePunch;
	int32_t oneHitMelee;
	int32_t airstrikeGun;
	int32_t tenfoldBullets;
	int32_t guidedRocket;
	int32_t gunMode;
	int32_t propIndex;
	int32_t slowMoAim;
	int32_t nightVisionAim;
	int32_t invisibleWeapon;
	int32_t triggerbot;
	int32_t aimSnap;
	int32_t laserSight;
	int32_t laserColour;
	int32_t impactFx;
	int32_t flamethrower;
	int32_t fireworkMuzzle;
	int32_t request; /* WeaponRequest the last action asked for, 0 when nothing is pending */
	int32_t handled; /* actions accepted so far (dispatch bookkeeping, never shown in the menu) */
} WeaponMenuState;
extern WeaponMenuState g_weapon;

extern const MenuItem kWeaponMenu[WEAPON_MENU_ROWS];
extern const MenuItem kWeaponInventory[WEAPON_INVENTORY_ROWS];
extern const MenuItem kWeaponAimbot[WEAPON_AIMBOT_ROWS];
extern const MenuItem kWeaponBullets[WEAPON_BULLETS_ROWS];
extern const MenuItem kWeaponFunGuns[WEAPON_FUNGUNS_ROWS];
extern const MenuItem kWeaponGunModes[WEAPON_GUNMODES_ROWS];

/* Menu plumbing, same shape as community_presets_menu_*: 0 for a page/row the module does not own. */
int weapon_menu_count(int page);
int weapon_menu_item(int page, int row, MenuItem* item, char* label);
const char* weapon_menu_title(int page);
void weapon_menu_action(unsigned action, int32_t arg);
/* Only commands with a live ammo/name consumer; never overwrite a pending request. */
int weapon_menu_try_action(unsigned action, int32_t arg);
/* Reads and clears g_weapon.request; the game-side handler calls this once when it runs the request. */
int32_t weapon_menu_take(void);

#endif
