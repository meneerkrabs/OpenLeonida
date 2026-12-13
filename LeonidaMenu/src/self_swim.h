#ifndef LEONIDA_SELF_SWIM_H
#define LEONIDA_SELF_SWIM_H

/* Self > Abilities > "Fast swim" (v0.6 p80 row 2, the choice 0x182328 Off/x2/x3/x4 that the
 * port publishes as g_selfFastSwim). Transcribed from the v0.6 menu-ELF, FUN_0013e60e block
 * .text 0x404ac..0x406b6: per tick, while the ped swims and moves at least 0.5 m/s, the
 * ped is placed one step further along its velocity, but only when the synchronous ray to
 * the target point comes back without a hit. See self_swim.c for the call list. */

/* Once per script tick, after self_effects_tick(). Safe without a player ped. */
void self_swim_tick(void);

#ifdef SELF_SWIM_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_swim_reset(void);
#endif
#endif
