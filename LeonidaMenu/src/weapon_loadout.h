#ifndef OL_WEAPON_LOADOUT_H
#define OL_WEAPON_LOADOUT_H
#include "weapon_inventory2.h"

void weapon_loadout_tick(void);
WiOwned weapon_loadout_saved(void); /* script-thread snapshot, no restore */
#endif
