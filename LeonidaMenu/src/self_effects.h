#ifndef LEONIDA_SELF_EFFECTS_H
#define LEONIDA_SELF_EFFECTS_H
#include <stdint.h>
#include "fx.h"

/* Script thread only: 1 = performed or started, 0 = unsupported or failed. */
int self_effects_action(int32_t page, uint8_t action, int32_t arg);

/* Pad/MCP producer: validates the row and posts one request without touching the
 * game. 0 = invalid row or mailbox busy; 1 = queued, not a gameplay receipt. */
int self_effects_request(int32_t page, uint8_t action, int32_t arg);

/* Script thread: when active, the ESP menu option overrides the Self time preset.
 * Set before the tick; do not run the old ESP time writer as well. */
void self_effects_set_menu_slow(int active);
void self_effects_set_weapon_slow(int active);

/* Once per script tick: consumes the mailbox and applies toggles/sliders. */
void self_effects_tick(void);

#ifdef SELF_EFFECTS_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_effects_reset(void);
#endif
#endif
