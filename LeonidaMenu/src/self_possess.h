#ifndef LEONIDA_SELF_POSSESS_H
#define LEONIDA_SELF_POSSESS_H
#include <stdint.h>
#include "fx.h"

/* Self > "Possess, clone, forcefield" (v0.6 p208, port page OL_SELF_POSSESS_PAGE 89).
 * The seven rows of the page, the v0.6 facts of each and what this module does with
 * them live in self_possess.c. Four rows use the same swap (Possess nearest ped, Possess
 * radius, Hold Square and Return to my character); three rows stay
 * inert with a named blocker (Forcefield, Clone yourself,
 * Delete clones). */

void self_possess_hold_tick(uint32_t buttons, int blocked);

/* The row actions of page 89: action 50 (v0.6 case block .text 0xabd47, pending word
 * 0x1510c4) with arg 1 possess nearest, 2 return, 3 clone, 4 delete clones.
 * Returns 1 when the row was consumed, 0 when it is inert or failed. */
int self_possess_action(int32_t page, uint8_t action, int32_t arg);

/* The ownership latch of the built rows: 1 while the player possesses another ped,
 * with the possessed ped and the remembered original character handle. */
int self_possess_latch(FxEntity* possessed, FxEntity* original);

#ifdef SELF_POSSESS_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_possess_reset(void);
#endif
#endif
