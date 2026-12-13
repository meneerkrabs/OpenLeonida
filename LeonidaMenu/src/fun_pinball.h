#ifndef LEONIDA_FUN_PINBALL_H
#define LEONIDA_FUN_PINBALL_H

#include <stdint.h>

/* Fun > Insanity > "Pinball mode" (Open page 63 row 4, v0.6 p211 row 4; the toggle published as g_funPinballMode).
 * Transcribed from the v0.6 menu-ELF: the reader of menu global 0x14f0d4 in the big per-frame function, .text
 * 0xed0b..0x1002f, which is the Forcefield machine of v0.6 p208 run with mode value 1 and constant-table index 1.
 * See fun_pinball.c for what is ported and what is not.
 *
 * What the tick does while the Forcefield choice is Off and Pinball is on:
 *   - two player stats (7 and 8) and one player flag are held at 0 / 0 / no, re-applied every 30 frames;
 *     leaving the mode restores them;
 *   - vehicles within 6 m: up to 8 per tick, one slot in four per frame, thrown away from the player;
 *   - peds within 6 m: dead, dying or flagged ones get a velocity, one living ped per tick gets a stumble
 *     blast, at most once per 20 frames per pool slot.
 */

/* v0.6 0xed0b..0xed34. `value` is the mode the machine runs in (0 off, 1 push, 2 destroy, 3 both): the
 * Forcefield choice when it is not Off, otherwise "Pinball is on". `index` selects the constant table:
 * 0 for Forcefield, 1 for Pinball. */
void fun_pinball_gate(int32_t forcefield, int32_t pinball, int32_t* value, int32_t* index);

/* v0.6 0x6e9ac..0x6e9b7 (FUN_0016e954, the Explosive punch handler): its temporary player state also restores
 * the flag of native 0x703b800 afterwards only while both the Forcefield choice is Off and Pinball is off,
 * because this machine owns that flag while it runs. */
int32_t fun_pinball_punch_restores(int32_t forcefield, int32_t pinball);

/* Once per script tick. Inert for every path that is not ported (Forcefield modes, Destroy). */
void fun_pinball_tick(void);

#ifdef FUN_PINBALL_TEST
/* Host-test isolation: forgets the saved player state, the cooldowns and the counters. Not a runtime reset. */
void fun_pinball_reset(void);
/* 1 while the player stats are held (v0.6 0x14f0d8). */
int32_t fun_pinball_state(void);
/* v0.6 counters 0x11a620 (velocity and blast pushes) and 0x11a624 (flagged peds). */
uint32_t fun_pinball_pushes(void);
uint32_t fun_pinball_flagged(void);
#endif

#endif
