#include "ship_steer.h"

static double abs_value(double a) { return a < 0 ? -a : a; }

static double wrap(double degrees)
{
    if (degrees >= 360) return degrees - 360;
    if (degrees < 0) return degrees + 360;
    return degrees;
}

/* Fold into [-90,90] and use the sine Taylor polynomial through x^11.
 * No libm needed; omitted term is below 6e-8 on the folded interval. */
static double sin_degrees(double degrees)
{
    double a = wrap(degrees);
    if (a > 180) a -= 360;
    if (a > 90) a = 180 - a;
    if (a < -90) a = -180 - a;
    double x = a * 0.017453292519943295;
    double t = x * x;
    return x * (1 + t * (-1.0/6 + t * (1.0/120 + t * (-1.0/5040 +
                    t * (1.0/362880 - t/39916800)))));
}

static int valid_point(double x, double y, double z)
{
    return abs_value(x) <= 1e6 && abs_value(y) <= 1e6 && abs_value(z) <= 1e6;
}

int ship_transform_point(const ShipSteerState *from, const ShipSteerState *to,
                         const ShipPoint *point, ShipPoint *out)
{
    if (!from || !to || !point || !out ||
        !valid_point(from->x, from->y, from->z) || !valid_point(to->x, to->y, to->z) ||
        !valid_point(point->x, point->y, point->z) ||
        !(from->heading >= 0 && from->heading < 360 &&
          to->heading >= 0 && to->heading < 360)) return 0;

    const double turn = to->heading - from->heading;
    const double s = sin_degrees(turn), c = sin_degrees(turn + 90);
    const double dx = point->x - from->x, dy = point->y - from->y;
    const ShipPoint moved = {to->x + c*dx + s*dy, to->y - s*dx + c*dy,
                             to->z + (point->z - from->z)};
    if (!valid_point(moved.x, moved.y, moved.z)) return 0;
    *out = moved;
    return 1;
}

int ship_steer_step(ShipSteerState *s, ShipSteerInput in, double dt)
{
    if (!s || !(dt > 0 && dt <= 0.25) || in.throttle < -1 || in.throttle > 1 ||
        in.rudder < -1 || in.rudder > 1 || (in.brake != 0 && in.brake != 1) ||
        !(abs_value(s->x) <= 1e6 && abs_value(s->y) <= 1e6 && abs_value(s->z) <= 1e6 &&
          s->heading >= 0 && s->heading < 360 && s->speed >= -1 && s->speed <= 2)) return 0;

    double target = in.brake ? 0 : in.throttle > 0 ? 2 : in.throttle;
    double accel = in.brake ? 2 : 1;
    double delta = target - s->speed;
    double ramp_time = abs_value(delta) / accel;
    if (ramp_time > dt) ramp_time = dt;
    double speed = ramp_time == dt ? s->speed + (delta < 0 ? -accel : accel)*dt : target;
    double distance = (s->speed + speed)*0.5*ramp_time + speed*(dt - ramp_time);
    /* Yaw per signed metre: 12 deg/s at +2 m/s, no rotation at rest. */
    double turn = in.brake ? 0 : 6*in.rudder*distance;
    double mid = wrap(s->heading + turn*0.5);
    double x = s->x + distance*sin_degrees(mid);
    double y = s->y + distance*sin_degrees(mid + 90);
    if (abs_value(x) > 1e6 || abs_value(y) > 1e6) return 0;
    s->x = x;
    s->y = y;
    s->heading = wrap(s->heading + turn);
    s->speed = speed;
    return 1;
}
