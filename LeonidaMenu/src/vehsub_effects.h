#ifndef LEONIDA_VEHSUB_EFFECTS_H
#define LEONIDA_VEHSUB_EFFECTS_H
/* Game side of the Vehicle Menu subpages (v0.6 p42, p81, p90, p110, p177; rows in tables/menu_vehsub.c).
 *
 * Reconstructed from the v0.6 per-frame function (.text 0x13ab9..0x13e68 paint, 0x41b00..0x43d0e vehicle options,
 * 0x4213b..0x42256 speed limiter) and FUN_0019c7ce (one entry per "Car" toggle), FUN_001ab7a9 (dispatcher) and the
 * action-58 consumer at .text 0x3e60e. vehsub_effects.c holds the flow and calls natives through fx.h only; the
 * two game functions and the memory reads the flow needs are behind the vehsub_game_* seam (vehsub_game.c on the
 * PS5, stubs in the host test), the same split as consumables_game.c. */
#include <stdint.h>

float vehsub_spawn_height(float z, unsigned flags, int indexed);

/* Result of the last command, for the host test and the status channel. */
enum {
	VEHSUB_FX_IDLE = 0,
	VEHSUB_FX_DONE,         /* performed */
	VEHSUB_FX_NO_PLAYER,    /* no player ped */
	VEHSUB_FX_NO_LAST_CAR,  /* Clone last car: the game gives no last vehicle */
	VEHSUB_FX_NO_MODEL,     /* Clone last car: the last vehicle has no model */
	VEHSUB_FX_UNSUPPORTED,  /* a command this port does not implement (the row stays a request) */
};
extern int32_t g_vehsubFxStatus;

/* 1 = performed, 0 = unsupported (the caller keeps its own handling and plays its refusal sound). Claims action
 * 30 (Reset to stock) and action 58 arg 533 (Clone last car); every other pair of these pages returns 0, so
 * action 26 (Delete last spawned) stays with pad.c. */
int vehsub_effects_action(int32_t page, uint8_t action, int32_t arg);
/* Once per script tick: the per-vehicle toggles of the Extras page (applied to the vehicle the player sits in,
 * undone on the vehicle they were applied to when switched off or when the player changes vehicle), the speed
 * limiter, and the Paint page. Reads the g_vehsub* state of vehsub_menu.h. */
void vehsub_effects_tick(void);

/* PURE: the v0.6 rainbow gradient of FUN_0016cd63. c in 0..140 walks seven segments of twenty steps between the
 * anchor colours at v0.6 .rodata 0xfbd00 (white, blue, cyan, green, yellow, red, magenta, black); each channel is
 * (end * (c % 20) + start * (20 - c % 20)) / 20. */
void vehsub_gradient(int c, int* r, int* g, int* b);
/* PURE: FUN_0019c7ce case 6. The See-through choice value -> the alpha v0.6 passes: (100 - T[v % 5]) * 255 / 100
 * with T = {0, 25, 50, 75, 90} (v0.6 .rodata 0x1022a8). */
int vehsub_seethrough_alpha(int choice);
#endif
