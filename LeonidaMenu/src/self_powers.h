#ifndef LEONIDA_SELF_POWERS_H
#define LEONIDA_SELF_POWERS_H
/* Self > Abilities > "Powers" (v0.6 p80, rows under the "Powers" header): "Ghost rider" and
 * "Hulk: god, jump, punch". Transcribed from the v0.6 menu-ELF: FUN_00199239 (.text 0x99239..0x99b79) is
 * the per-tick function both rows live in; see self_powers.c for the call lists. The toggles themselves are
 * the Self rows g_selfGhostRider and g_selfHulk (self_menu.h). Only Ghost rider is wired to the shared tick;
 * Hulk remains a separate harness until the punch effects have a proven consumer. */
#include <stdint.h>
#include "fx.h"

/* Hulk, the ownership loop of v0.6 .text 0x99702..0x9979c, without game calls: while hulk is nonzero all
 * five toggle words are switched on, but only a word that was 0 is switched on by Hulk and remembered in
 * *owned (bit i for words[i]); a word the player already had on is left alone and stays on when Hulk goes
 * off. A word Hulk owns that turned 0 by another hand is released. Turning Hulk off clears only the owned
 * words. *last_want remembers the previous request so each word is written on its transition only.
 * Returns *owned. */
uint32_t self_powers_hulk_step(int32_t *const words[5], uint32_t *owned, uint32_t *last_want, int32_t hulk);

/* Once per script tick: the Hulk ownership loop, then the Ghost rider paths of FUN_00199239 (three looped
 * Fire effects on the player's bones, the engine fire flag with its saved bit and ped-change cleanup, and the
 * loop colour tint). Safe without a player ped and silent (no game call at all) while nothing is on. */
void self_powers_tick(void);
/* Integrated path: do not switch on unported Hulk punch controls. */
void self_powers_ghost_tick(void);

/* 1 while this module holds the engine fire flag on a ped (v0.6 word 0x182cf8). */
int self_powers_fire_owned(void);

/* The four handle slots of the v0.6 group 1 record (0x182c90..): the looped Fire effects of Ghost rider. */
void self_powers_flame_ids(uint32_t out[4]);

#ifdef SELF_POWERS_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_powers_reset(void);
#endif
#endif
