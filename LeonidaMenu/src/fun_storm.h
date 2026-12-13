#ifndef LEONIDA_FUN_STORM_H
#define LEONIDA_FUN_STORM_H

#include <stdint.h>

/* Fun > Chaos & zombies > "Lightning storm" (Open page 61 row 9, v0.6 p209; the toggle published as
 * g_funLightningStorm). Transcribed from the v0.6 menu-ELF: the reader of menu global 0x153648 in the big
 * per-frame function, .text 0x12d23 (gate), 0x12f6e (cadence) and the strike pass 0x12fd0..0x133be.
 *
 * Every 91 frames at most, the ped pool is walked by slot index and the first living human ped that stands
 * 15..80 m from the player (horizontal), is not the player or the second playable character, and whose slot
 * index satisfies (frame + index) % 7 == 0 gets FORCE_LIGHTNING_FLASH plus an owned explosion of type 33 on
 * its position. Off: no strike and nothing to restore (a strike leaves no state behind). See fun_storm.c. */

/* Once per script tick. Safe without a player ped and with the pool absent. */
void fun_storm_tick(void);

#ifdef FUN_STORM_TEST
/* Host-test isolation: forgets the last-strike frame and the strike counter. Not a runtime reset. */
void fun_storm_reset(void);
/* Strikes issued since the reset, for tests and a status row. */
int32_t fun_storm_strikes(void);
#endif

#endif
