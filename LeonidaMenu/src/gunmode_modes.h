#ifndef LEONIDA_GUNMODE_MODES_H
#define LEONIDA_GUNMODE_MODES_H

#include "gunmode_aim.h"

/* Weapon > Gun modes and aim, the coordinator of batch 7: it installs the sibling effects of the v0.6 weapon block
 * (gunmode_bullets.c, gunmode_props.c) into gunmode_aim_tick through gunmode_aim_set_extra and owns the Gun mode
 * dispatcher gate (the choice word 0x18255c, rows "Gun mode" and "Objects: prop # (0 random)").
 *
 * Gun mode choices (v0.6 p82 row 5): 0 Off, 1 Delete, 2 Force, 3 Revive, 4 Repair, 5 Info, 6 Grapple, 7 Paint,
 * 8 Open doors, 9 Duplicate, 10 Objects, 11 Magnet, 12 Tether, 13 Speed (aim). Only Objects has game-side code in
 * this port; see gunmode_modes.c for what the other twelve still need. */
#define GUNMODE_MODE_OFF 0
#define GUNMODE_MODE_OBJECTS 10
#define GUNMODE_MODE_COUNT 14

/* 1 when the port has the game-side code of that choice (0 Off and 10 Objects), else 0. */
int gunmode_modes_supported(int32_t mode);

/* Install the hooks of this page; the caller (hooks.c) runs gunmode_aim_tick as before. Safe to call twice. */
void gunmode_modes_install(void);
/* Remove them again (the host tests and a menu unload). */
void gunmode_modes_uninstall(void);

#endif
