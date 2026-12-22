#ifndef OL_WEAPON_LOADOUT_H
#define OL_WEAPON_LOADOUT_H
#include "weapon_inventory2.h"

void weapon_loadout_tick(void);
WiOwned weapon_loadout_saved(void); /* read-only copy of the script-thread snapshot */
#endif
