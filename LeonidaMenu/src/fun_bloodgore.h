#ifndef LEONIDA_FUN_BLOODGORE_H
#define LEONIDA_FUN_BLOODGORE_H

#include <stdint.h>

/* Fun > Insanity > "Blood & gore" (Open page 63 row 5, v0.6 p211 row 5; the choice published as g_funBloodGore:
 * 0 Game, 1 No blood, 2 Extra gore). Transcribed from the v0.6 menu-ELF: .text 0x34924..0x35110 inside
 * FUN_00130dca, the only reader of menu global 0x155cb4. See fun_bloodgore.c.
 *
 * Game: nothing is touched, and leaving another mode restores what that mode changed.
 * No blood: four game fields are held at 0.01 / 0.01 / 1 / 1; up to 32 nearby peds (30 m) are tracked with the
 *   decal types they carry, those decals are hidden, and while a tracked ped stays within 45 m it gets its two
 *   clear calls up to four times per tick. A ped that walks away or vanishes gets its decals back.
 * Extra gore: the four fields are held at 2.0 / 2.0 / 0 / 0; every fourth frame each dead or dying ped within
 *   40 m that is not one of the last 64 gets one blood call.
 */

/* Once per script tick. Safe without a player ped and with the pools absent. */
void fun_bloodgore_tick(void);

#ifdef FUN_BLOODGORE_TEST
/* Host-test isolation: forgets the applied mode, the saved fields, the slots and the ring. Not a runtime reset. */
void fun_bloodgore_reset(void);
/* The mode whose changes are currently applied (v0.6 0x155cb8). */
int32_t fun_bloodgore_applied(void);
/* Number of tracked slots in use (v0.6 0x155dd0..). */
int32_t fun_bloodgore_tracked(void);
#endif

#endif
