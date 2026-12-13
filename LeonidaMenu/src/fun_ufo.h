#ifndef LEONIDA_FUN_UFO_H
#define LEONIDA_FUN_UFO_H

#include <stdint.h>

/* Fun > Alien & UFO > "Fly UFO" (Open page 65 row 4, v0.6 p190 row 4; the toggle published as g_funFlyUfo).
 * Transcribed from the v0.6 menu-ELF: the reader of toggle 0x1465d4 in the big per-frame function, .text
 * 0x597f..0x6ab2, with its helpers FUN_00164827 (teardown), FUN_00164925 (visibility flag), FUN_0016395b (retire),
 * FUN_00164aa7 / FUN_00164b04 / FUN_00164c93 (the 16-entry roster of owned entities), FUN_00164b40 and
 * FUN_0015e85c (typed delete). See fun_ufo.c for what is ported one to one and where the port maps differently.
 *
 * What the toggle does, frame by frame:
 *   state 0  ask the vehicle spawner for table row 218 (the helicopter, model 0x964e35f77d2e6f77); the UFO prop
 *            model must be valid, otherwise the toggle is switched off again;
 *   state 1  wait (at most 901 frames) until the spawner's tracked vehicle is that model with a new handle;
 *   state 2  wait until the player sits in the helicopter: warp him back once after 10 frames if he does not
 *            (gave up after 301 frames), then hide the helicopter, set the flight flag and queue the UFO prop
 *            at its position;
 *   state 3  wait (at most 901 frames) for the prop, then FREEZE 0, ATTACH_ENTITY_TO_ENTITY with 14 slots and
 *            SET_ENTITY_COLLISION 0, and take the prop into the owned roster;
 *   state 4  flying: nothing happens until the toggle goes off, the player leaves or the helicopter is gone.
 * Off runs the teardown in every state: DETACH the prop, drop it from the roster, delete it, show the
 * helicopter once more, and retire the helicopter unless the player still sits in it. */

/* Once per script tick, after the vehicle spawner (veh_spawn_tick) and after teleport_tick (warp_tick,
 * spooner_spawn_tick), like the v0.6 per-frame order. No game call while the toggle is off and idle.
 * Writes g_vsIdx (the spawner request) and, at the teardown, g_vsOld (the spawner's waiting vehicle);
 * g_vsLast is read only. The refusal sound (fx_sound_fail, v0.6 FUN_0015c645(6)) plays on the five ways out
 * that v0.6 announces: toggle off, unknown prop model, a wait that ran out (901 or 301 frames) and a Spooner
 * that stayed busy for 901 frames. */
void fun_ufo_tick(void);

/* v0.6 word 0x146638: 1 from the start of the flight until the teardown. The Invisible machine reads it
 * (.text 0x2c18b..0x2c19d: the player's vehicle is hidden while it is set), so self_effects.c has to OR it
 * into its "Invisible" gate. */
int32_t fun_ufo_flight(void);

/* FUN_00164c93: 1 when the handle is in the 16-entry roster (v0.6 0x146840). The v0.6 delete paths refuse such a
 * handle with "In use by another feature: turn that off" (.text 0x8240); the port's Spooner delete paths do not
 * ask yet. Bookkeeping only, no game call. */
int fun_ufo_owns(const uint64_t handle[2]);

#ifdef FUN_UFO_TEST
/* Host-test isolation: forgets the machine and the roster without touching the game. Not a runtime reset. */
void fun_ufo_reset(void);
int32_t fun_ufo_state(void);      /* v0.6 0x1465f8 */
int32_t fun_ufo_flight_word(void); /* v0.6 0x146638, read even when the toggle is off */
int32_t fun_ufo_stamp(void);      /* v0.6 0x1465fc */
int32_t fun_ufo_reseat(void);     /* v0.6 0x146600 */
void fun_ufo_heli(uint64_t out[2]);  /* v0.6 0x146608 */
void fun_ufo_ufo(uint64_t out[2]);   /* v0.6 0x146618 */
void fun_ufo_old(uint64_t out[2]);   /* v0.6 0x146628 */
int fun_ufo_test_code_ok(uint64_t p); /* is this a callable address for the vtable entry of set_visible? */
#endif

#endif
