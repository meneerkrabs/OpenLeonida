#ifndef LEONIDA_CHAOS_MORE_H
#define LEONIDA_CHAOS_MORE_H

#include <stdint.h>

/* Fun > Chaos & zombies (Open page 61, v0.6 p209): the rows that fun_storm.c, fun_ped_effects.c and
 * fun_extra.c do not serve. Transcribed from the v0.6 menu-ELF (leonida06-menu.elf); see chaos_more.c for the
 * address of every call site.
 *
 *   Chaos mode        g_funChaosMode   event scheduler (menu .text 0x310e0..0x31228)
 *   Chaos every (s)   g_funChaosEvery  interval = every * 30 frames (150 when every <= 4)
 *   Ped chaos         g_funPedChaos    Riot / Aggressive / Purge: group swap, combat task, restore (0x12c3c..0x12d11,
 *                                      0x131b7..0x133aa)
 *   Massacre          g_funMassacre    weather save/restore (FUN_0019a373) + alternating vehicle/ped blast (FUN_0019d37b)
 *   Waypoint blasts   g_funWaypointBlasts  blast near the waypoint (FUN_0019d37b), filtered by FUN_0019dad6
 *   Lightning strike (aim)  page 61, action 45, arg 2 (consumer at 0x12d98..0x12f4e)
 *
 * NOT ported (see wat_ontbreekt in the report): Arm nearby peds (action 45 arg 1: weapon grant FUN_00160e3a),
 * Zombie mode, Zombies (ped create machine 0x1d07e80 / 0x2ec0430 and the owned-ped sweep). */

/* Once per script tick (hooks.c next to fun_ped_effects_tick). Safe without a player, a pool or a camera. */
void chaos_more_tick(void);

/* Script thread. Posts action 45 arg 2 on page FUN_MENU_CHAOS_PAGE (61); the next tick with a player consumes it.
 * Returns 1 when the arg was accepted, 0 when it is not ours or a request is already pending. */
int chaos_more_action(int32_t page, uint8_t action, int32_t arg);

/* Puts everything the module owns back (chaos event, weather, ped groups and tasks, massacre weather) without
 * waiting for the toggles. For the unload path. */
void chaos_more_reset(void);

#ifdef CHAOS_MORE_TEST
void chaos_more_seed(uint32_t state);           /* the xorshift state of FUN_00164185 (.data 0x118ff0) */
int32_t chaos_more_ped_tracked(void);            /* entries in the ped-chaos list (v0.6 0x15364c) */
int32_t chaos_more_pending(void);                /* posted action arg (v0.6 0x153644) */
#endif

#endif
