#ifndef LEONIDA_SELF_STANCE_H
#define LEONIDA_SELF_STANCE_H
#include "fx.h"

/* Self > Body, look, sound > "Stance", choice 1 "Crouch": the callback of the Crouch latch in self_effects.c
 * (v0.6 FUN_0019c202, .text 0x9c202). Script thread only.
 *   mode 0  release only the controller this latch actually asked to crouch
 *   mode 1  start it, only when the state word is 0
 *   mode 2  the 30-frame refresh: v0.6 tests the mode for non-zero only, so this is the same as 1
 * A ped without an object, or a handle without a controller object, makes no call at all.
 * Choice 2 "Action mode" stays in self_effects.c (action_mode_cb, v0.6 .text 0x9c270). */
typedef struct SelfCrouchOwner {
	uintptr_t controller;
	uint32_t handle;
} SelfCrouchOwner;

void self_stance_crouch(FxEntity ped, int mode, SelfCrouchOwner* owner);
#endif
