#ifndef OL_WEAPON_GAMEPLAY_H
#define OL_WEAPON_GAMEPLAY_H
#include "fx.h"

/* v0.6 camera trace from the explosive-bullets path. Returns 1 for a completed hit. */
int weapon_gameplay_camera_hit(FxEntity ped, FxVec3* point);

/* Filter only the game-facing sample, not the raw input used by the script. */
uint32_t weapon_gravity_filter(uint32_t buttons, int blocked);

/* Script tick only. Returns the aim slow-motion override (0 = use the existing preset, 1 = 0.30x).
 * blocked: menu/OSK active. night_blocked: camera or drunk mode owns PostFX. */
int weapon_gameplay_tick(uint32_t frame, int blocked, int night_blocked);
/* Call immediately before applying an explicit PostFX request. */
void weapon_gameplay_postfx_override(void);
#endif
