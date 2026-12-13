#ifndef LEONIDA_SHIP_STEER_H
#define LEONIDA_SHIP_STEER_H

/* Host convention: metres, seconds, degrees; 0 = +Y, 90 = +X.
 * Heading must be in [0,360), speed in [-1,2] m/s. Z is held constant. */
typedef struct { double x, y, z, heading, speed; } ShipSteerState;
typedef struct { int throttle, rudder, brake; } ShipSteerInput;

/* Deterministic step; no I/O or globals. Returns 0 and leaves *s unchanged
 * on invalid state, input, or dt outside (0,0.25]. Throttle/rudder: -1..1;
 * brake: 0 or 1. Brake overrides both throttle and rudder. */
int ship_steer_step(ShipSteerState *s, ShipSteerInput input, double dt);

typedef struct { double x, y, z; } ShipPoint;
/* Move a world point rigidly from one ship pose to another. Supports in-place
 * output. Return 0 without changing output for missing or invalid values. */
int ship_transform_point(const ShipSteerState *from, const ShipSteerState *to,
                         const ShipPoint *point, ShipPoint *out);
#endif
