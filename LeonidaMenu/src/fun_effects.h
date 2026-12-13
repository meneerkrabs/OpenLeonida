#ifndef LEONIDA_FUN_EFFECTS_H
#define LEONIDA_FUN_EFFECTS_H

#include <stdint.h>

/* Page 62, action 45 args 11..14 only. Returns 1 if queued, 0 otherwise.
 * Safe from the pad hook: no game calls. One pending command, first writer wins. */
int fun_effects_action(int32_t page, uint8_t action, int32_t arg);

/* Script thread only: bounded vehicle, world and screen effects through fx.h. */
void fun_effects_tick(void);
/* Same tick without the time-scale write: the runtime entry, self_effects.c writes the
 * time scale (shared Self/Fun preset and ESP menu override). fun_effects_set_menu_slow()
 * and fun_effects_tick() only matter for fun_effects_tick() itself (host tests). */
void fun_effects_tick_without_time(void);
/* Set before tick: the menu-open ESP override has priority over Fun Slow motion. */
void fun_effects_set_menu_slow(int active);
/* Notify immediately before an explicit postfx request changes the shared effect. */
void fun_effects_postfx_override(void);

/* Script thread/test only. Reset forgets state without calling the game; only for
 * tests or a fresh game session, not a way to turn off active effects. */
int fun_effects_busy(void);
void fun_effects_reset(void);

#endif
