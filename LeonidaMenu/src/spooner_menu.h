#ifndef LEONIDA_SPOONER_MENU_H
#define LEONIDA_SPOONER_MENU_H

#include "types.h"

/* Object Spooner (Leonida v0.6 pages 64 and 91..94 / 160).
 *
 * The rows live in tables/menu_spooner.c and are served as generated pages:
 * items.c already claims 73..78 in its generated-row bitmask, so these pages
 * must answer through get_item instead of kPages. Everything the rows can
 * change is state this module owns (one int32 per toggle/slider). Actions that
 * would place or delete anything in the world are requests: they record what
 * was asked for and touch no game memory, because the spawn/delete natives are
 * not known for this build. Each of those rows carries an "effect: needs ..."
 * comment naming the missing piece. */

#define SPOONER_MENU_PAGE_FIRST 73
#define SPOONER_MENU_PAGE_OBJECTS 73
#define SPOONER_MENU_PAGE_SPAWN 74
#define SPOONER_MENU_PAGE_REMOVE 75
#define SPOONER_MENU_PAGE_EXTRAS 76
#define SPOONER_MENU_PAGE_SETTINGS 77
#define SPOONER_MENU_PAGE_TOWING 78
#define SPOONER_TOW_TEST_MARKER 22
#define SPOONER_MENU_PAGE_LAST 78

#define SPOONER_MENU_OBJECTS_TITLE "Object Spooner"
#define SPOONER_MENU_SPAWN_TITLE "Spawn Entity Into World"
#define SPOONER_MENU_REMOVE_TITLE "Remove Entities"
#define SPOONER_MENU_EXTRAS_TITLE "Extras"
#define SPOONER_MENU_SETTINGS_TITLE "Settings"
#define SPOONER_MENU_TOWING_TITLE "Towing"

/* Row actions. The v0.6 action/argument that each one replaces is named in the
 * comment, and the row keeps the v0.6 argument in .arg. 220..228 are free in
 * pad.c's run_action switch. */
enum {
	SPOONER_MENU_ACTION_UNAVAILABLE = 220, /* v0.6 type-1 row whose page has no rows in the area JSON */
	SPOONER_MENU_ACTION_TYPE_NAME,         /* v0.6 action 55 arg 32/33: type a model name */
	SPOONER_MENU_ACTION_DELETE,            /* v0.6 action 55 arg 1/2/5/13: delete spawned entities */
	SPOONER_MENU_ACTION_MAP_ICONS,         /* v0.6 action 55 arg 12: remove leftover map icons */
	SPOONER_MENU_ACTION_DROP_STASH,        /* v0.6 action 55 arg 3: drop the stash bag */
	SPOONER_MENU_ACTION_SPAWN_ANIMAL,      /* v0.6 action 55 arg 4: spawn the chosen animal */
	SPOONER_MENU_ACTION_ATTACH_TRAILER,    /* v0.6 action 74 arg 4 */
	SPOONER_MENU_ACTION_DETACH_TRAILER,    /* v0.6 action 74 arg 5 */
	SPOONER_MENU_ACTION_TOW_PART,          /* v0.6 action 74 arg 16..21: spawn a tow part */
};

/* v0.6 p93 row 4: seven animal groups plus the 0 terminator slot. */
#define SPOONER_ANIMAL_COUNT 8
extern const char* const kSpoonerAnimals[SPOONER_ANIMAL_COUNT];
extern const MenuPage kSpoonerPages[SPOONER_MENU_PAGE_LAST - SPOONER_MENU_PAGE_FIRST + 1];

/* State behind the ported rows. Defaults are the menu's opening state. */
extern int32_t g_spoonerCash;     /* Extras > Cash in bag, 1000..1000000 in steps of 1000 */
extern int32_t g_spoonerAnimal;   /* Extras > Animal, index into kSpoonerAnimals */
extern int32_t g_spoonerRain;     /* Extras > Raining animals */
extern int32_t g_spoonerRainMax;  /* Extras > Rain max count, 4..30 in steps of 2 */
extern int32_t g_spoonerFreeze;   /* Settings > Freeze spawned objects */
extern int32_t g_spoonerMapIcons; /* Settings > Show spawned on map */
extern int32_t g_spoonerReq;      /* last requested action, 0 when none */
extern int32_t g_spoonerArg;      /* argument that came with it */

/* Generated-page interface, same shape as community_presets_menu_*(). */
int spooner_menu_count(int page);
int spooner_menu_item(int page, int row, MenuItem* item, char* label);
void spooner_menu_action(unsigned action, int arg);

#endif
