/* Synthetic parts: rim 6 fits model 1; paint keys 10..14, 20..24, ... 50..54. */
#include "world.h"
#include <float.h>

static const struct {
    uint32_t key;
    float base;
} fields[] = {{VH_HANDLING_MASS, 1500},
              {VH_HANDLING_TOP_SPEED, 70},
              {VH_HANDLING_SPEED_CAP, 150},
              {VH_HANDLING_TURN_CAP, 6},
              {VH_HANDLING_UPSHIFT, .9f},
              {VH_HANDLING_GEAR_COUNT, 6},
              {VH_HANDLING_GRIP, 1},
              {VH_HANDLING_BRAKE_FORCE, .45f},
              {VH_HANDLING_TRACTION_BIAS, .5f},
              {VH_HANDLING_LOW_SPEED_TRACTION_LOSS, .7f},
              {VH_HANDLING_STEERING_LOCK, .735f},
              {VH_HANDLING_HANDBRAKE_FORCE, .5f},
              {VH_HANDLING_WHEEL_MASS, 19},
              {VH_HANDLING_GEAR_RATIO(0), -3},
              {VH_HANDLING_GEAR_RATIO(1), 3},
              {VH_HANDLING_GEAR_RATIO(2), 2},
              {VH_HANDLING_GEAR_RATIO(3), 1.5f},
              {VH_HANDLING_GEAR_RATIO(4), 1},
              {VH_HANDLING_GEAR_RATIO(5), .7f}};
enum { COUNT = sizeof fields / sizeof *fields };
typedef struct {
    float handling[COUNT], pedal[2];
    uint64_t since[2];
    int duration[2];
    bool siren, initialized;
    char plate[9];
    uint32_t parts[6];
} Car;
static Car cars[VW_POOL];
void vw_garage_reset(void)
{
    memset(cars, 0, sizeof cars);
}
void vw_garage_retire(int kind, int i)
{
    if (kind == VH_WORLD_VEHICLES) cars[i] = (Car){0};
}

static void defaults(Car *c)
{
    for (int i = 0; i < COUNT; i++) c->handling[i] = fields[i].base;
}
static Car *car(Vehicle v)
{
    int i = vw_in_script() ? vw_index(v, 1) : -1;
    if (i < 0) return NULL;
    Car *c = &cars[i];
    if (!c->initialized) {
        c->initialized = true;
        strcpy(c->plate, "        ");
        defaults(c);
    }
    return c;
}

static float *field(Vehicle v, uint32_t key)
{
    Car *c = car(v);
    if (c)
        for (int i = 0; i < COUNT; ++i)
            if (fields[i].key == key) return &c->handling[i];
    return NULL;
}
BOOL vehicleHandlingGet(Vehicle v, uint32_t key, float *out)
{
    float *f = field(v, key);
    if (!out || !f) return FALSE;
    *out = *f;
    return TRUE;
}
BOOL vehicleHandlingSet(Vehicle v, uint32_t key, float x)
{
    float *f = field(v, key);
    if (!f || !isfinite(x)) return FALSE;
    switch (key) {
    case VH_HANDLING_GEAR_COUNT:
        return FALSE;
    case VH_HANDLING_TRACTION_BIAS:
        if (x < 0 || x > 1) return FALSE;
        break;
    case VH_HANDLING_MASS:
        if (x <= 1) return FALSE;
        break;
    case VH_HANDLING_GRIP:
    case VH_HANDLING_BRAKE_FORCE:
    case VH_HANDLING_HANDBRAKE_FORCE:
    case VH_HANDLING_LOW_SPEED_TRACTION_LOSS:
        if (x <= 0 || x >= 10) return FALSE;
        break;
    case VH_HANDLING_STEERING_LOCK:
        if (x <= 0 || x >= 1.571f) return FALSE;
        break;
    case VH_HANDLING_WHEEL_MASS:
        if (x <= 0 || x >= 1000) return FALSE;
        break;
    case VH_HANDLING_SPEED_CAP:
    case VH_HANDLING_TURN_CAP:
        if (x <= 0) return FALSE;
        break;
    default:
        if (key - VH_HANDLING_GEAR_RATIO(0) < 6 && (x == 0 || fabsf(x) >= 100)) return FALSE;
    }
    *f = x;
    return TRUE;
}
void vehicleHandlingReset(Vehicle v)
{
    if (!vw_in_script()) return;
    if (!v.a && !v.b) {
        for (int i = 0; i < VW_POOL; ++i) defaults(&cars[i]);
    } else if (car(v))
        defaults(car(v));
}
BOOL vehiclePlateGet(Vehicle v, char *out, int cap)
{
    Car *c = car(v);
    if (!c || !out || cap < 9) return FALSE;
    memcpy(out, c->plate, 9);
    return TRUE;
}
BOOL vehiclePlateSet(Vehicle v, const char *s)
{
    Car *c = car(v);
    if (!c || !s || !*s || vw_now() - vw_units[1][c - cars].born >= 1000) return FALSE;
    char buf[] = "        ";
    for (int i = 0; s[i]; i++) {
        char x = s[i];
        if (x >= 'a' && x <= 'z') x -= 'a' - 'A';
        if (i == 8 || (!(x >= 'A' && x <= 'Z') && !(x >= '0' && x <= '9') && x != ' ')) return FALSE;
        buf[i] = x;
    }
    memcpy(c->plate, buf, 9);
    return TRUE;
}
BOOL vehicleSirenTraffic(Vehicle v, BOOL on)
{
    Car *c = car(v);
    if (c) c->siren = on != 0;
    return c != NULL;
}
BOOL vehiclePedal(Ped v, int pedal, float value, int ms)
{
    Car *c = car(v);
    if (!c || (unsigned)pedal > 1 || !(value >= 0 && value <= 1) || ms < 1 || ms > 200) return FALSE;
    c->pedal[pedal] = value;
    c->since[pedal] = vw_now();
    c->duration[pedal] = ms;
    return TRUE;
}
bool vw_controls(Vehicle v, VwControls *out)
{
    int i = vw_idle_driver() ? vw_index(v, 1) : -1;
    if (i < 0 || !out) return false;
    Car *c = &cars[i];
    *out = (VwControls){.siren = c->siren};
    if (vw_now() - c->since[0] < (unsigned)c->duration[0]) out->gas = c->pedal[0];
    if (vw_now() - c->since[1] < (unsigned)c->duration[1]) out->brake = c->pedal[1];
    return true;
}
int vehicleWheels(Ped v, VhWheel *out, int cap)
{
    float mass;
    if (!vehicleHandlingGet(v, VH_HANDLING_MASS, &mass)) return -1;
    VhWheel wheels[4];
    for (int i = 0; i < 4; i++)
        wheels[i] = (VhWheel){
            .radius = .3f, .load = mass * 2.4525f, .driven = i >= 2, .driveShare = i >= 2 ? .5f : 0};
    return vw_list(out, cap, wheels, 4, sizeof *out);
}
static int slot(uint32_t key)
{
    if (key == 6) return 5;
    return key >= 10 && key < 55 && key % 10 < 5 ? (int)(key / 10) - 1 : -1;
}
int vehicleModFits(Vehicle v, uint32_t key)
{
    Car *c = car(v);
    if (!c || slot(key) < 0) return -1;
    return key != 6 || vw_units[1][c - cars].model == 1;
}
BOOL vehiclePartValue(uint32_t key, uint32_t field_id, float *out)
{
    if (!vw_participant() || key != 6 || field_id != VH_PART_RIM_SIZE || !out) return FALSE;
    *out = .6f;
    return TRUE;
}
int getVehicleParts(Vehicle v, uint32_t *out, int cap)
{
    Car *c = car(v);
    if (!c) return -1;
    uint32_t keys[6];
    int n = 0;
    for (int i = 0; i < 6; ++i)
        if (c->parts[i]) keys[n++] = c->parts[i];
    return vw_list(out, cap, keys, n, sizeof *keys);
}
BOOL addVehiclePart(Vehicle v, uint32_t key)
{
    Car *c = car(v);
    int i = slot(key);
    if (!c || i < 0) return FALSE;
    c->parts[i] = key;
    return TRUE;
}
BOOL removeVehiclePart(Vehicle v, uint32_t key)
{
    Car *c = car(v);
    int i = slot(key);
    if (!c || i < 0 || c->parts[i] != key) return FALSE;
    c->parts[i] = 0;
    return TRUE;
}
/* IEC sRGB -> D65 Lab. Squared Euclidean distance orders CIE76 matches. */
static double linear(unsigned channel)
{
    double x = (channel & 255) / 255.;
    return x <= .04045 ? x / 12.92 : pow((x + .055) / 1.055, 2.4);
}
static double curve(double x)
{
    return x > 216. / 24389 ? cbrt(x) : (841. / 108) * x + 4. / 29;
}
static void lab(uint32_t rgb, double out[3])
{
    double r = linear(rgb >> 16), g = linear(rgb >> 8), b = linear(rgb);
    double x = curve((.4124564 * r + .3575761 * g + .1804375 * b) / .95047);
    double y = curve(.2126729 * r + .7151522 * g + .0721750 * b);
    double z = curve((.0193339 * r + .1191920 * g + .9503041 * b) / 1.08883);
    out[0] = 116 * y - 16;
    out[1] = 500 * (x - y);
    out[2] = 200 * (y - z);
}
BOOL paintNearest(int n, uint32_t rgb, uint32_t *part, uint32_t *colour, float *distance)
{
    static const uint32_t palette[] = {0, 0xffffff, 0xff0000, 0xff00, 0xff};
    if (!vw_participant() || n < 1 || n > 5) return FALSE;
    double target[3], best = DBL_MAX;
    int pick = 0;
    lab(rgb, target);
    for (int i = 0; i < 5; ++i) {
        double cur[3], d = 0;
        lab(palette[i], cur);
        for (int j = 0; j < 3; j++) {
            double x = cur[j] - target[j];
            d += x * x;
        }
        if (d < best) {
            best = d;
            pick = i;
        }
    }
    if (part) *part = n * 10 + pick;
    if (colour) *colour = palette[pick];
    if (distance) *distance = (float)sqrt(best);
    return TRUE;
}
BOOL vehiclePaintNearest(Vehicle v, int n, uint32_t rgb, uint32_t *part, uint32_t *colour, float *distance)
{
    uint32_t key;
    if (!vw_in_script() || !paintNearest(n, rgb, &key, colour, distance)) return FALSE;
    if (part) *part = key;
    return addVehiclePart(v, key);
}
