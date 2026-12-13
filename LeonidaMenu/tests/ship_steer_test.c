#include "ship_steer.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void near(double a, double b) { assert(fabs(a - b) < 0.000002); }

int main(void)
{
    const ShipSteerState zero = {0};
    const ShipSteerInput forward = {1, 0, 0};
    const ShipSteerInput right = {1, 1, 0};
    const ShipSteerInput reverse = {-1, 0, 0};
    const ShipSteerInput brake = {1, 1, 1};
    ShipSteerState s = zero;

    assert(ship_steer_step(&s, forward, 0.25));
    near(s.speed, 0.25); near(s.x, 0); near(s.y, 0.03125);
    assert(ship_steer_step(&s, brake, 0.25));
    near(s.speed, 0); near(s.y, 0.046875); near(s.heading, 0);
    assert(ship_steer_step(&s, brake, 0.25)); near(s.y, 0.046875);

    s = zero;
    for (int i = 0; i < 20; ++i) assert(ship_steer_step(&s, forward, 0.25));
    near(s.speed, 2); near(s.y, 8);
    for (int i = 0; i < 20; ++i) assert(ship_steer_step(&s, reverse, 0.25));
    near(s.speed, -1);

    s = (ShipSteerState){0, 0, 9, 359, 2};
    assert(ship_steer_step(&s, right, 0.25));
    near(s.heading, 2); near(s.z, 9);
    assert(s.x > 0 && s.y > 0);
    s = (ShipSteerState){0, 0, 9, 1, 2};
    assert(ship_steer_step(&s, (ShipSteerInput){1, -1, 0}, 0.25)); near(s.heading, 358);

    s = (ShipSteerState){0, 0, 9, 90, 2};
    assert(ship_steer_step(&s, forward, 0.25)); near(s.x, 0.5); near(s.y, 0);
    s = (ShipSteerState){0, 0, 9, 180, 2};
    assert(ship_steer_step(&s, forward, 0.25)); near(s.x, 0); near(s.y, -0.5);
    s = (ShipSteerState){0, 0, 9, 270, 2};
    assert(ship_steer_step(&s, forward, 0.25)); near(s.x, -0.5); near(s.y, 0);

    s = zero;
    assert(!ship_steer_step(&s, forward, NAN));
    assert(!ship_steer_step(&s, forward, 0.251));
    assert(!ship_steer_step(&s, forward, 0));
    assert(!ship_steer_step(&s, (ShipSteerInput){0, 2, 0}, 0.1));
    assert(!ship_steer_step(&s, (ShipSteerInput){1, 0, -1}, 0.1));
    near(s.x, 0); near(s.y, 0); near(s.z, 0); near(s.heading, 0); near(s.speed, 0);
    s.x = INFINITY;
    assert(!ship_steer_step(&s, forward, 0.1)); assert(isinf(s.x));
    assert(!ship_steer_step(NULL, forward, 0.1));
    puts("ship_steer: hosttests OK");
    return 0;
}
