#ifndef LEONIDA_GUNMODE_BULLETS_H
#define LEONIDA_GUNMODE_BULLETS_H

#include "gunmode_aim.h"

/* Weapon > Gun modes and aim, the three bullet rows of batch 7: "Tenfold bullets", "Guided rocket" and
 * "Triggerbot (aim)". They live inside the v0.6 weapon block (.text 0x95f54..0x98a1e, FUN_00195f54) and share
 * its per-frame snapshot (GunmodeAimFrame). The coordinator that calls them in the v0.6 order is
 * gunmode_modes.c. See gunmode_bullets.c for the evidence. */

/* Any state word of these rows is set: the three toggles and the rocket in flight (the OR gate at .text
 * 0x95f54..0x95fbe and 0x96778..0x9677c). */
int gunmode_bullets_active(void);

/* FUN_0019cec4 (.text 0x9cec4): the weapon filter of Tenfold and Triggerbot. Returns the held weapon hash, or
 * 0 when the weapon may not fire them: flags & 0x13 never, flags & 4 only beyond 10 m (dist2 > 100) and on foot. */
uint32_t gunmode_bullets_filter(float dist2, uint32_t held, uint32_t flags, int inVehicle);

/* .text 0x969ac..0x96a6b, between the aim start and the aim snap: Triggerbot (aim). */
void gunmode_bullets_early(const GunmodeAimFrame* f);
/* .text 0x97498..0x975f4, after the flamethrower: steer the guided rocket towards the point 300 m along the aim. */
void gunmode_bullets_mid(const GunmodeAimFrame* f);
/* .text 0x97d7b..0x97ebd, inside the recorded-shot block (shotFlag only): Tenfold bullets. */
void gunmode_bullets_shot(const GunmodeAimFrame* f);
/* .text 0x988d3..0x98a94, after the Gun mode switch (shotFlag only): launch the guided rocket. */
void gunmode_bullets_launch(const GunmodeAimFrame* f);

#ifdef GUNMODE_BULLETS_TEST
void gunmode_bullets_reset(void);        /* host tests only: rocket, seen-set and Triggerbot stamp back to the start */
int gunmode_bullets_rocket_counter(void); /* v0.6 0x1825a8 */
FxEntity gunmode_bullets_rocket_handle(void); /* v0.6 0x182660 */
uint32_t gunmode_bullets_triggerbot_stamp(void); /* v0.6 0x1825f4 */
#endif

#endif
