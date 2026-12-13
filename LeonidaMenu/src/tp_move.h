#ifndef LEONIDA_TP_MOVE_H
#define LEONIDA_TP_MOVE_H
#include <stdbool.h>
#include <stdint.h>
/* Teleport > Movement & height (Leonida v0.6 page "Movement & height"). Pure math, no game access. */
#define TP_FWD_MIN 1
#define TP_FWD_MAX 1000
#define TP_UP_MIN 1
#define TP_UP_MAX 5000
int tp_clamp_distance(int meters);
int tp_up_height(int meters);
int tp_space_height(void);
/* out = pos + normalised horizontal heading * distance. Returns 0 (and leaves out alone) when the
 * heading is null/degenerate or the distance is not a positive finite number. */
#define TP_NEAR_MIN_MAX 500
/* Nearest vehicle: accept a vehicle at squared distance d only when it is at least min_m metres away. */
bool tp_nearest_distance_ok(float squared_distance, int min_m);
/* Auto teleport to waypoint: returns 1 exactly once per non-null waypoint blip; *seen tracks the last one. */
bool tp_auto_waypoint(uintptr_t waypoint, uintptr_t* seen);
bool tp_forward_target(const float pos[2], const float heading[2], float distance, float out[2]);
#endif
