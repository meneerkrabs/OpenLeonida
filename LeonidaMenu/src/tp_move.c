#include "tp_move.h"
#include <stddef.h>
static int clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
int tp_clamp_distance(int meters) { return clamp(meters, TP_FWD_MIN, TP_FWD_MAX); }
int tp_up_height(int meters) { return clamp(meters, TP_UP_MIN, TP_UP_MAX); }
int tp_space_height(void) { return 4000; }
bool tp_nearest_distance_ok(float squared_distance, int min_m)
{
	if (!(squared_distance >= 0.0f) || !__builtin_isfinite(squared_distance)) return false;
	if (min_m <= 0) return true;
	const float limit = (float)min_m * (float)min_m;
	return squared_distance >= limit;
}
bool tp_auto_waypoint(uintptr_t waypoint, uintptr_t* seen)
{
	if (!seen) return false;
	if (!waypoint) { *seen = 0; return false; }
	if (waypoint == *seen) return false;
	*seen = waypoint;
	return true;
}
bool tp_forward_target(const float pos[2], const float heading[2], float distance, float out[2])
{
	if (!pos || !heading || !out || !(distance > 0.0f) || !__builtin_isfinite(distance)) return false;
	const float hx = heading[0], hy = heading[1];
	const float square = hx * hx + hy * hy;
	if (!(square > 1e-4f) || !__builtin_isfinite(square)) return false;
	const float length = __builtin_sqrtf(square);
	const float dx = hx / length, dy = hy / length;
	const float x = pos[0] + dx * distance, y = pos[1] + dy * distance;
	if (!__builtin_isfinite(x) || !__builtin_isfinite(y)) return false;
	out[0] = x;
	out[1] = y;
	return true;
}
