#ifndef LEONIDA_SELF_AIR_H
#define LEONIDA_SELF_AIR_H

/* Self > "Walk on water / air, flight" (v0.6 p.., the kSelfFlight rows of
 * docs/v06-worklist.csv rows 177..183). Transcribed from the v0.6 menu-ELF,
 * FUN_0013e60e (.text 0x3e60e..0x41554 and the surface tail 0x41559..0x43038).
 * Runtime handler addresses = v0.6 image offset + 0x400000, the convention of
 * tools/game/native_handlers.tsv. See self_air.c for the per-row call lists.
 *
 * Rows and their v0.6 choice words (read from the v0.6 row table at 0xcc278..0xcc400):
 *   Walk on                       0x182350  (Off / Water / "Air (R1 up, L1 down)") -> g_selfWalkOn
 *   Magic carpet (air + board)    0x18234c  -> g_selfMagicCarpet
 *   Jetpack (Superman keys)       0x182348  -> g_selfJetpack
 *   Smash (lift, then slam)       request 0x104 (menu action 58, arg 260)
 *   Psychokinesis                 0x182370  -> g_selfPsychokinesis
 *   Throw the floating cars       request 0x109 (menu action 265, arg 265 -> 0x109)
 *   Sink in water (infinite breath) 0x182344 -> g_selfSinkWater
 *
 * The menu words already exist (tables/menu_self.c); wiring the tick calls into the
 * shared tick loop is a separate step (hooks.c / self_effects.c are frozen). */
#include <stdint.h>
#include "fx.h"


/* Sink in water: per tick, while the choice word 0x182344 is set and the synchronous
 * water probe (1.2 m straight down) comes back WITHOUT a hit, the ped is placed 0.08 m
 * lower (v0.6 0x13e60e 0x406be..0x40774). Safe without a player ped. */
void self_air_sink_tick(void);

/* Jetpack: per tick while the choice word 0x182348 is set and the ped is on foot
 * (0x3feb3/0x3fec2 gate shared with the Abilities Superman row), the flight placement
 * runs: gravity off (latched), frame seconds, the 19-flag probe to the smoothed target,
 * and on a clear ray and enough ground clearance the ped placement plus heading.
 * The v0.6 direction axes live in its own menu state (image 0xdc26980..0xdc26988,
 * read here through fx_read32 at runtime +0x400000). */
void self_air_jetpack_tick(void);

/* Psychokinesis: while the choice word 0x182370 is set and the ped is NOT in a
 * vehicle (0x40c38 gate), every 61 ticks a float list is built and each car gets
 * ACTIVATE_PHYSICS + SET_ENTITY_VELOCITY (0x40d6d..0x40f99). The v0.6 eligibility
 * list is built by the menu-internal FUN_0019c479; the port takes the list from the
 * caller instead (see self_air_pk_set_targets). */
void self_air_pk_set_targets(const FxEntity* list, int n);
void self_air_psychokinesis_tick(void);

/* Walk on (Water/Air) and Magic carpet share one surface block (0x41559..0x416c4,
 * 0x42d0d..0x43038): mode entry grounds the hover height, L3/R3 trim it
 * (step table 0.025/0.05), the per-tick speed query feeds the placement. */
void self_air_surface_tick(void);

/* Smash and Throw are action requests, not choices (menu action 58, args 0x104/0x109).
 * A successful request only sets the phase/flag words (0x182374/0x182378/0x18239c);
 * the lift pick loop and the launch loop run from the shared float list. */
int self_air_smash_request(void); /* action 58, arg 0x104 */
int self_air_throw_request(void); /* action 58, arg 0x109 */
int self_air_smash_phase(void);   /* the timed request word 0x182374 */

#ifdef SELF_AIR_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_air_reset(void);
#endif
#endif
