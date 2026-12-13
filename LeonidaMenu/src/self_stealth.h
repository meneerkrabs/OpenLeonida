#ifndef LEONIDA_SELF_STEALTH_H
#define LEONIDA_SELF_STEALTH_H
#include <stdint.h>

/* Self > Stealth & invisibility > "Undetectable (NPCs and police can't see you)" (v0.6 p207
 * row 1, the toggle word 0x1510d0 that the port publishes as g_selfUndetectable).
 * Transcribed from the v0.6 menu-ELF, FUN_0012c0fe: the ownership block at
 * .text 0x2c301..0x2c622 (ped config flag 57, the wanted request and the ignore family)
 * and the NPC register at .text 0x2c627..0x2c8f5 (SET_BLOCKING_OF_NON_TEMPORARY_EVENTS on
 * the peds near the player). See self_stealth.c for the call list and the two parts of the
 * v0.6 row this port cannot reach yet. */

/* Once per script tick, after self_effects_tick(). Safe without a player ped. */
void self_stealth_tick(void);

/* The wanted request of v0.6 word 0x14ee30: 0 = none, 2 = "wanted level above 0, run the
 * wanted machine". The consumer machine (v0.6 .text 0xdc00..0xe0xx, the wanted-reset state
 * engine) is not ported yet - the wanted area would take() this each tick. */
int32_t self_stealth_take_wanted_request(void);

#ifdef SELF_STEALTH_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_stealth_reset(void);
#endif
#endif
