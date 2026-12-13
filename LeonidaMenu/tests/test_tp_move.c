/* Host test: pure movement-target math for Teleport > Movement & height. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../src/tp_move.h"
int main(void)
{
	float out[2];
	/* forward: normalised heading times the picked distance, from the player's position */
	assert(tp_forward_target((float[]){10, 20}, (float[]){3, 4}, 10, out) == 1);
	assert(fabsf(out[0] - 16) < 1e-4f && fabsf(out[1] - 28) < 1e-4f);
	/* a zero or missing heading gives no target instead of a jump to a garbage spot */
	assert(tp_forward_target((float[]){0, 0}, (float[]){0, 0}, 10, out) == 0);
	assert(tp_forward_target((float[]){0, 0}, NULL, 10, out) == 0);
	/* non-finite or non-positive distance: no target */
	assert(tp_forward_target((float[]){0, 0}, (float[]){1, 0}, NAN, out) == 0);
	assert(tp_forward_target((float[]){0, 0}, (float[]){1, 0}, 0, out) == 0);
	/* slider ranges are clamped to the row's min/max */
	assert(tp_clamp_distance(0) == TP_FWD_MIN && tp_clamp_distance(100000) == TP_FWD_MAX && tp_clamp_distance(37) == 37);
	/* up: the picked altitude, clamped; space is the fixed 4 km of Leonida v0.6 */
	assert(tp_up_height(0) == TP_UP_MIN && tp_up_height(99999) == TP_UP_MAX && tp_up_height(250) == 250);
	assert(tp_space_height() == 4000);
	/* Nearest vehicle: "not closer than (m)" skips vehicles inside the ring (squared metres in) */
	assert(tp_nearest_distance_ok(100.0f, 0) && tp_nearest_distance_ok(100.0f, 10) && !tp_nearest_distance_ok(99.0f, 10));
	assert(!tp_nearest_distance_ok(100.0f, 11) && !tp_nearest_distance_ok(NAN, 0));
	/* Auto teleport to waypoint: one teleport per waypoint; the same blip again does nothing, a new one does */
	uintptr_t seen = 0;
	assert(tp_auto_waypoint(0, &seen) == 0 && seen == 0);
	assert(tp_auto_waypoint((uintptr_t)0x1000, &seen) == 1 && seen == (uintptr_t)0x1000);
	assert(tp_auto_waypoint((uintptr_t)0x1000, &seen) == 0);
	assert(tp_auto_waypoint(0, &seen) == 0 && seen == 0);
	assert(tp_auto_waypoint((uintptr_t)0x2000, &seen) == 1 && seen == (uintptr_t)0x2000);
	printf("tp_move ok\n");
	return 0;
}
