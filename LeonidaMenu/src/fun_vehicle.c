/* Vehicle > Extras page (v0.6 p81), ten rows transcribed from the v0.6 menu
 * ELF. All game access goes through fx.h; native handler constants are runtime
 * addresses (v0.6 dispatcher constant + 0x400000). The "v0.6 0x...." comments
 * on the handler defines name the ELF instruction that loads the dispatcher
 * constant, which tools/v06_port.py --verify re-reads from the ELF. */
#include "fun_vehicle.h"
#include "vehsub_menu.h"
#include "fx.h"
#include "offsets.h"

#define FV_SPEED_VECTOR 0x6f64340u      /* GET_ENTITY_SPEED_VECTOR, v0.6 0x9b504, 3 slots */
#define FV_SET_VELOCITY 0x6f61490u      /* SET_ENTITY_VELOCITY, v0.6 0x9b55e, 4 slots */
#define FV_SET_ANGULAR 0x6f64820u       /* SET_ENTITY_ANGULAR_VELOCITY, v0.6 0x9b5c1, 4 slots */
#define FV_ROTATION_VELOCITY 0x6f6bd50u /* rotation velocity read, v0.6 0x9ca3d, 2 slots */
#define FV_DETACH 0x6f5b310u            /* carry detach, v0.6 0x4297d, 4 slots */
#define FV_ATTACH 0x6f63bb0u            /* ATTACH_ENTITY_TO_ENTITY, v0.6 0x44c29, 14 slots */
#define FV_PED_SEAT 0x6eecd00u          /* seat of ped, v0.6 0x4288d, 2 slots */
#define FV_DRIVE_TASK 0x71293e0u        /* auto-drive task, v0.6 0x42912, 7 slots */
#define FV_LASTCAR_TASK 0x71425b0u      /* driver task, v0.6 0x453fd, 5 slots */
#define FV_BLAST 0x6f55d00u             /* blast, v0.6 0x43be4, 8 slots */
#define FV_COLLISION_QUERY 0x6f5df30u   /* collision flag, v0.6 0x43b0b, 2 slots */
#define FV_COLLISION_RESTORE 0x6f5ea90u /* collision field write, v0.6 0x43b3e, 4 slots */
#define FV_PED_VEHICLE 0x6eeeb50u       /* GET_VEHICLE_PED_IS_IN, v0.6 0x43dc2, 3 slots */
#define FV_LAST_VEHICLE 0x719f040u      /* last-vehicle getter, v0.6 0x9b422, 0 slots */
#define FV_TASK_FLAG 0x703ee80u         /* v0.6 FUN_0015eb86 flag write, 4 slots */

/* v0.6 .rodata constants (site references in the comments). */
static const float FV_DRIFT_GRIP[2] = {60.0f, 40.0f}; /* ints 0x3c/0x28 at 0x41bd4 */
static const float FV_HOP = 4.0f;                     /* 0xd3824, hydraulics 0x4243a */
static const float FV_STICK_SCALE[2] = {3.0f, -3.0f}; /* 0xd39c0/0xd38ec, 0x4241e */
static const float FV_STICK_DIV = 127.0f;             /* 0xd3860, 0x423f6 */
static const float FV_BOMB_MIN_SPEED = 12.0f;         /* 0xd3a80, 0x43a56 */
static const float FV_BOMB_DELTA = 8.0f;              /* 0xd369c, 0x43a6c */
static const float FV_BOMB_AHEAD = 1.5f;              /* 0xd36e4, 0x43b96 */
static const float FV_CARRY_PICK = 20.0f;            /* squared gate 0xd3704 = 400, 0x43639 */
static const float FV_CARRY_TOW = 3.0f;               /* 0xd39c0, 0x436b4 */
static const float FV_CARRY_ROOF = 0.8f;              /* 0xd3708, 0x44bf4 */
static const float FV_CARRY_ROT = 0.6f;               /* 0xd36ec, 0x44bea */
static const float FV_STUNT_BASE[3] = {0.45f, -0.35f, -0.45f}; /* 0xd3a30, 0xd4888[1], 0xd4888[0] */
static const float FV_STUNT_SCALE[2] = {8.0f, -8.0f}; /* 0xd48f8, 0x42551 */
static const float FV_STUNT_CLAMP = 4.0f;             /* 0xd3824, 0x42556 */
static const float FV_SPIN_RATE = 5.0f;               /* 0xd391c, 0x4258f */
static const float FV_ARRIVE_SQ = 9.0f;               /* 0xd385c, 0x42723 */
static const float FV_TRICK_ANG = 9.4f;               /* 0x41166666, impulse table 0x101ee0 */
/* Impulse table 0x101ee0, seven 20-byte rows {dz, fwd, right, forward, up}. */
static const float FV_TRICK[7][5] = {
    {8.0f, 0.0f, FV_TRICK_ANG, 0.0f, 0.0f},
    {9.0f, 0.0f, 0.0f, FV_TRICK_ANG, 0.0f},
    {7.0f, 0.0f, 0.0f, 0.0f, 0.0f},
    {6.0f, 0.0f, 0.0f, 0.0f, FV_TRICK_ANG},
    {40.0f, 0.0f, 0.0f, 0.0f, 0.0f},
    {9.0f, 0.0f, -FV_TRICK_ANG, 0.0f, 0.0f},
    {15.0f, 35.0f, 0.0f, 0.0f, 0.0f},
};

enum { FV_BOMB_SLOTS = 8 };
enum { FV_PAD_R3 = 0x4u, FV_PAD_L1 = 0x400u, FV_PAD_R1 = 0x800u };

extern int32_t g_frame;

static FxEntity carry_car;               /* v0.6 candidate 0x184488 */
static int32_t carry_applied;            /* v0.6 0x184480 */
static int32_t weapons_hold = -1;        /* v0.6 0x18440c latch */
static uint32_t weapons_start;           /* v0.6 0x1843f8 cadence start */
static int weapons_due;                  /* cadence fired on this tick */
static int32_t stunt_prev;               /* v0.6 0x184410 L1/R1 edge latches */
static int32_t hydraulics_prev;
static int drift_dirty;                  /* v0.6 0x184440 */
static int drift_grip[2] = {100, 100};   /* v0.6 0x11938c/0x119390 */
static int drift_saved[2];               /* v0.6 0x184444/0x184448 */
static FxEntity trick_car;               /* v0.6 0x1824f0 */
static int32_t trick_timer;              /* v0.6 0x1824e0 */
static float trick_ang[3];               /* v0.6 0x1824e4/0x1824e8/0x1824ec */
static int32_t drive_state;              /* v0.6 0x184450 (1 driving, 2 arrived) */
static FxVec3 drive_wp;                  /* v0.6 0x184470/74/78 */
static FxVec3 fun_vehicle_waypoint;      /* seam, v0.6 map waypoint copy */
static uint32_t drive_start;
static float bomb_speed, bomb_prev;      /* v0.6 0x1843f4 and the -0x1c0(%rbp) sample */
static uint32_t bomb_sampled;            /* v0.6 0x1843fc staleness mark */
static FxEntity bomb_car[FV_BOMB_SLOTS]; /* v0.6 0x184420 */
static uint32_t bomb_timer[FV_BOMB_SLOTS]; /* v0.6 0x184400 */
static int32_t bomb_field[FV_BOMB_SLOTS];  /* v0.6 0x184414 */
static int pending_trick, pending_lastcar;

static float bits(uint32_t b)
{
    float f;
    __builtin_memcpy(&f, &b, 4);
    return f;
}

static uint32_t low(float f)
{
    uint32_t b;
    __builtin_memcpy(&b, &f, 4);
    return b;
}

static int same(FxEntity a, FxEntity b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static FxEntity current_vehicle(void)
{
    FxEntity ped, out = {{0, 0}};
    uint64_t r[4] = {0};
    if (!fx_player(&ped)) return out;
    const uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
    fx_native(FV_PED_VEHICLE, args, 3, r);
    out.slot[0] = r[0];
    out.slot[1] = r[1];
    return out;
}

static uintptr_t vehicle_object(FxEntity car)
{
    if (!fx_valid(car)) return 0;
    const uint64_t args[] = {(uintptr_t)&car};
    uintptr_t obj = fx_call(GAME_ENTITY_FROM_HANDLE, args, 1);
    return obj && (fx_read32(obj + 0x30) & 255) == 2 ? obj : 0;
}

static FxVec3 column(uintptr_t obj, uintptr_t off)
{
    uint64_t xy = fx_read64(obj + off);
    FxVec3 c;
    c.x = bits((uint32_t)xy);
    c.y = bits((uint32_t)(xy >> 32));
    c.z = bits(fx_read32(obj + off + 8));
    return c;
}

static FxVec3 add(FxVec3 a, FxVec3 b) { return (FxVec3){a.x + b.x, a.y + b.y, a.z + b.z}; }
static FxVec3 scale(FxVec3 a, float s) { return (FxVec3){a.x * s, a.y * s, a.z * s}; }

/* FUN_0019b4ad (elf 0x9b4ad): velocity add along the forward column plus an
 * angular velocity set from the right (+0x40) and forward (+0x50) columns,
 * both through the entity object memory the v0.6 helper resolves first. */
static void matrix_helper(FxEntity veh, float dz, float fwd_scale, float ang_right, float ang_fwd)
{
    uintptr_t obj = vehicle_object(veh);
    if (!obj) return;
    uint64_t r[4] = {0};
    const uint64_t q[] = {veh.slot[0], veh.slot[1], 0};
    fx_native(FV_SPEED_VECTOR, q, 3, r); /* v0.6 0x9b4fd..0x9b50f, relative 0 */
    FxVec3 v = fx_vec3(r);
    FxVec3 fwd = column(obj, 0x50);
    FxVec3 nv = add(v, scale(fwd, fwd_scale));
    nv.z += dz;
    const uint64_t sv[] = {veh.slot[0], veh.slot[1], fx_xy(nv.x, nv.y), low(nv.z)};
    fx_native(FV_SET_VELOCITY, sv, 4, 0); /* v0.6 0x9b55e */
    FxVec3 right = column(obj, 0x40);
    FxVec3 ang = add(scale(right, ang_right), scale(fwd, ang_fwd));
    const uint64_t av[] = {veh.slot[0], veh.slot[1], fx_xy(ang.x, ang.y), low(ang.z)};
    fx_native(FV_SET_ANGULAR, av, 4, 0); /* v0.6 0x9b5c1 */
}

/* FUN_0019ca05 (elf 0x9ca05): omega' = omega + axis*(angle - omega.axis), the
 * axis-projection form of the v0.6 lane math at 0x9ca75..0x9ca9f. */
static void rotation_helper(FxEntity veh, const FxVec3* axis, int read_native, float angle)
{
    FxVec3 w = {0, 0, 0};
    if (read_native) {
        uint64_t r[4] = {0};
        fx_native(FV_ROTATION_VELOCITY, veh.slot, 2, r); /* v0.6 0x9ca3d */
        w = fx_vec3(r);
    }
    float dot = w.x * axis->x + w.y * axis->y + w.z * axis->z;
    float k = angle - dot;
    FxVec3 out = {w.x + axis->x * k, w.y + axis->y * k, w.z + axis->z * k};
    const uint64_t args[] = {veh.slot[0], veh.slot[1], fx_xy(out.x, out.y), low(out.z)};
    fx_native(FV_SET_ANGULAR, args, 4, 0); /* v0.6 0x9caab */
}

/* ---- Drift mode, v0.6 0x41b56..0x41bde (toggle 0x182494) ---- */
static void drift_tick(void)
{
    int mode = g_vehsubDrift != 0;
    if (mode) {
        if (!drift_dirty) {
            drift_saved[0] = drift_grip[0];
            drift_saved[1] = drift_grip[1];
            drift_grip[0] = (int)FV_DRIFT_GRIP[0]; /* v0.6 0x41bbc..0x41bde */
            drift_grip[1] = (int)FV_DRIFT_GRIP[1];
            drift_dirty = 1;
        }
    } else if (drift_dirty) {
        /* v0.6 0x41b7e..0x41bac: restore only untouched cells. */
        if (drift_grip[0] == (int)FV_DRIFT_GRIP[0]) drift_grip[0] = drift_saved[0];
        if (drift_grip[1] == (int)FV_DRIFT_GRIP[1]) drift_grip[1] = drift_saved[1];
        drift_dirty = 0;
    }
}

/* ---- Car weapons (hold R3), cadence v0.6 0x42272..0x42305 (choice 0x1824c8) ----
 * The latch counts release ticks (v0.6 0x4227d..0x42295: held -> -1, released
 * -> latch+1); the row fires when the latch passes 5 on foot / 10 in a vehicle
 * and the cadence (20 ticks, 30 for mode 5, doubled in a vehicle) elapsed. The
 * v0.6 shot itself goes through its weapon system; the native is not visible
 * from the Extras path, so this module only drives the cadence. */
static void weapons_tick(uint32_t buttons, int in_car)
{
    int held = (buttons & FV_PAD_R3) != 0;
    weapons_hold = held ? -1 : weapons_hold + 1; /* v0.6 0x4228b..0x42295 */
    weapons_due = 0;
    int mode = g_vehsubCarWeapons % 6;
    if (!mode) return;
    int latch = 5 + 5 * (in_car != 0); /* v0.6 0x422b9..0x422c7 */
    if (weapons_hold <= latch) return;
    uint32_t cooldown = (uint32_t)(mode == 5 ? 30 : 20) << (in_car != 0); /* 0x422db..0x422f8 */
    if ((uint32_t)g_frame - weapons_start < cooldown) return;
    weapons_due = 1;
    weapons_start = g_frame;
}

/* ---- Hydraulics (L1 + stick), v0.6 0x423bf..0x4244a (toggle 0x1824c4) ---- */
static void hydraulics_tick(uint32_t buttons, uint8_t sx, uint8_t sy, FxEntity veh, int in_car)
{
    int bit = (buttons & FV_PAD_L1) != 0;
    if (in_car && g_vehsubHydraulics && bit && !hydraulics_prev) {
        /* v0.6 0x423ef..0x42442: axis bytes 0x1180a8/0x1180a9 around 0x80. */
        float x = (float)((int)sx - 0x80) / FV_STICK_DIV * FV_STICK_SCALE[0];
        float y = (float)(0x80 - (int)sy) / FV_STICK_DIV * FV_STICK_SCALE[1];
        matrix_helper(veh, FV_HOP, 0.0f, x, y);
    }
    hydraulics_prev = bit;
}

/* ---- Collision bomb, v0.6 0x43a0f..0x43d0c (toggle 0x1824c0) ---- */
static void bomb_scan(FxEntity veh, int in_car)
{
    for (int i = 0; i < FV_BOMB_SLOTS; ++i) {
        /* v0.6 0x43c9f..0x43cb7: signed elapsed against 90 (in car) / 45. */
        int32_t elapsed = g_frame - (int32_t)bomb_timer[i];
        if (!bomb_timer[i] || elapsed <= (in_car ? 90 : 45)) continue;
        if (!fx_valid(bomb_car[i])) {
            bomb_timer[i] = 0;
            continue;
        }
        /* v0.6 0x43cbf..0x43cfa: only write the saved field back while the
         * query still reports the tripped value (low byte 0xff). */
        uint64_t r[4] = {0};
        fx_native(FV_COLLISION_QUERY, bomb_car[i].slot, 2, r); /* v0.6 0x43cc9 */
        if ((uint8_t)r[0] == 0xff) {
            const uint64_t args[] = {bomb_car[i].slot[0], bomb_car[i].slot[1],
                                     (uint64_t)(int64_t)bomb_field[i], 0};
            fx_native(FV_COLLISION_RESTORE, args, 4, 0); /* v0.6 0x43ce8 */
        }
        bomb_timer[i] = 0;
    }
    (void)veh;
}

static void bomb_tick(FxEntity veh, int in_car, int frozen)
{
    /* Speed bookkeeping, v0.6 0x43c0c..0x43c4f: the sample goes stale after
     * 3 ticks in a vehicle, 9 on foot. */
    if (!in_car || !g_vehsubCollisionBomb || (uint32_t)(g_frame - bomb_sampled) > (in_car ? 3u : 9u))
        bomb_prev = 0.0f;
    else
        bomb_prev = bomb_speed;
    uint64_t r[4] = {0};
    const uint64_t q[] = {veh.slot[0], veh.slot[1], 0};
    fx_native(FV_SPEED_VECTOR, q, 3, r); /* v0.6 0x40514 form, relative 0 */
    FxVec3 v = fx_vec3(r);
    bomb_speed = __builtin_sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    bomb_sampled = (uint32_t)g_frame;
    if (!in_car || !g_vehsubCollisionBomb || frozen) return;
    /* v0.6 0x43a4e..0x43a74: hard deceleration above 12. */
    if (!(bomb_speed > FV_BOMB_MIN_SPEED && bomb_speed - bomb_prev > FV_BOMB_DELTA)) return;
    uintptr_t obj = vehicle_object(veh);
    if (!obj) return;
    /* Impact loop, v0.6 0x43aa4..0x43b72, eight slots. The v0.6 scan walks its
     * own enumerator buffer; the port uses the fx nearby list instead. */
    FxEntity list[FV_BOMB_SLOTS];
    int total = fx_nearby_vehicles(30.0f, list, FV_BOMB_SLOTS);
    for (int i = 0; i < total && i < FV_BOMB_SLOTS; ++i) {
        if (same(list[i], veh) || !fx_valid(list[i])) continue;
        uint64_t qr[4] = {0};
        fx_native(FV_COLLISION_QUERY, list[i].slot, 2, qr); /* v0.6 0x43b0b */
        bomb_field[i] = (int32_t)qr[0];
        const uint64_t args[] = {list[i].slot[0], list[i].slot[1], 0xff, 0};
        fx_native(FV_COLLISION_RESTORE, args, 4, 0); /* v0.6 0x43b3e, field 0xff */
        bomb_car[i] = list[i];
        bomb_timer[i] = (uint32_t)g_frame | 1u; /* v0.6 0x43b6b: orl $1 */
    }
    /* Blast in front of the bumper, v0.6 0x43b7e..0x43bee. */
    FxVec3 at;
    if (!fx_coords(veh, &at)) return;
    FxVec3 fwd = column(obj, 0x50);
    float reach = bits(fx_read32(obj + 0x44)) + FV_BOMB_AHEAD;
    FxVec3 pos = add(at, scale(fwd, reach));
    const uint64_t args[] = {fx_xy(pos.x, pos.y), low(pos.z), 0, 0, 0,
                             (uint64_t)low(1.0f), 0, (uint64_t)low(1.0f)};
    fx_native(FV_BLAST, args, 8, 0); /* v0.6 0x43be4 */
}

static void trick_tick(FxEntity veh, uintptr_t obj, int in_car)
{
    if (trick_timer <= 0) return;
    if (!in_car || !same(veh, trick_car)) {
        trick_timer = 0; /* v0.6 0x42691: clear when the car changes */
        return;
    }
    int threshold = in_car ? 40 : 20; /* v0.6 0x42613: 0x28 / 0x14 */
    if (--trick_timer >= threshold || trick_timer < 0) return;
    if (!obj) return;
    if (!trick_ang[0] && !trick_ang[1] && !trick_ang[2]) return; /* v0.6 0x4263c: zero row skips */
    /* v0.6 0x42664..0x4268f: angular = right*F2 + forward*F1 + up*F3. */
    FxVec3 right = column(obj, 0x40), fwd = column(obj, 0x50), up = column(obj, 0x60);
    FxVec3 ang = add(add(scale(right, trick_ang[1]), scale(fwd, trick_ang[0])),
                     scale(up, trick_ang[2]));
    const uint64_t args[] = {veh.slot[0], veh.slot[1], fx_xy(ang.x, ang.y), low(ang.z)};
    fx_native(FV_SET_ANGULAR, args, 4, 0); /* v0.6 0x44bc8 */
}

/* ---- Auto-drive to waypoint, v0.6 0x426e3..0x42933 (toggle 0x1824dc) ---- */
static void drive_tick(FxEntity veh, FxEntity ped, int in_car)
{
    if (!in_car) {
        drive_state = 0;
        return;
    }
    if (g_vehsubAutoDrive && !drive_state) {
        uint64_t r[4] = {0};
        fx_native(FV_PED_SEAT, ped.slot, 2, r); /* v0.6 0x4288d */
        if ((int64_t)r[0] == -1) { /* -1 = driver seat: I steer */
            drive_wp = fun_vehicle_waypoint;
            drive_state = 1; /* v0.6 0x184450 = 1 */
            drive_start = (uint32_t)g_frame;
            /* v0.6 0x428fe..0x42919: task over the stored 0x184460 config; the
             * port carries the waypoint pair in those two lanes. */
            const uint64_t args[] = {fx_xy(drive_wp.x, drive_wp.y), low(drive_wp.z), 0, 0, 0, 0, 0};
            fx_native(FV_DRIVE_TASK, args, 7, 0); /* v0.6 0x42912 */
        } else {
            fx_sound_fail(); /* v0.6 0x436ce: not the driver */
        }
        return;
    }
    if (!drive_state) return;
    FxVec3 at;
    float dx = 0, dy = 0;
    if (fx_coords(veh, &at)) {
        dx = at.x - drive_wp.x;
        dy = at.y - drive_wp.y;
    }
    /* v0.6 0x42723..0x42797: arrive within 3 m, give up after 360 ticks. */
    if (dx * dx + dy * dy <= FV_ARRIVE_SQ || (uint32_t)(g_frame - drive_start) > 360u)
        drive_state = 2;
}

/* ---- R1 stunt, v0.6 0x4246e..0x4256f (choice 0x1824d8) ---- */
static void stunt_tick(uint32_t buttons, FxEntity veh, uintptr_t obj, int in_car)
{
    int bit = (buttons & FV_PAD_R1) != 0;
    int mode = g_vehsubStunt % 5;
    if (bit && in_car && g_vehsubStunt && obj && !stunt_prev) {
        /* v0.6 0x4247e..0x42563: base angle per stunt, trimmed by the live
         * pitch (+0x48) or roll (+0x58) field, scaled, clamped to +-4. */
        float base = mode == 1 || mode == 3 ? FV_STUNT_BASE[0]
                   : mode == 2 ? FV_STUNT_BASE[1]
                               : FV_STUNT_BASE[2];
        float live = bits(fx_read32(obj + (mode < 3 ? 0x48u : 0x58u)));
        float a = (base - live) * FV_STUNT_SCALE[mode >= 3];
        if (a > FV_STUNT_CLAMP) a = FV_STUNT_CLAMP;
        if (a < -FV_STUNT_CLAMP) a = -FV_STUNT_CLAMP;
        FxVec3 axis = mode < 3 ? column(obj, 0x40) : column(obj, 0x50);
        rotation_helper(veh, &axis, 1, a); /* v0.6 0x4256f, read native on */
    }
    stunt_prev = bit; /* v0.6 0x184410-style latch for the R1 bit */
}

/* ---- Spin, v0.6 0x42574..0x425af (toggle 0x1824d4) ---- */
static void spin_tick(FxEntity veh, uintptr_t obj, int in_car)
{
    if (!in_car || !obj || !g_vehsubSpin) return; /* v0.6 0x42580: mode | one-shot gate */
    FxVec3 up = column(obj, 0x60);
    rotation_helper(veh, &up, 0, FV_SPIN_RATE); /* v0.6 0x425aa */
}

/* ---- Carry nearest car, v0.6 0x4293e..0x42a3a detach, 0x43660..0x44c35 attach ---- */
static void carry_tick(FxEntity veh, int in_car)
{
    int mode = g_vehsubCarry & 3;
    if (mode != carry_applied) {
        if (fx_valid(carry_car)) {
            const uint64_t args[] = {carry_car.slot[0], carry_car.slot[1], 1, 1};
            fx_native(FV_DETACH, args, 4, 0); /* v0.6 0x4297d */
        }
        carry_car = (FxEntity){{0, 0}};
        carry_applied = mode; /* v0.6 0x44c35 */
        if (!mode) return;
    }
    if (!mode || !in_car) return;
    if (!fx_valid(carry_car)) {
        /* v0.6 picks the candidate through its own scan (0x43643); the port
         * takes the nearest vehicle within 20 m (pick distance 0xd3704). */
        FxEntity list[4];
        int n = fx_nearby_vehicles(FV_CARRY_PICK, list, 4);
        for (int i = 0; i < n; ++i)
            if (fx_valid(list[i]) && !same(list[i], veh)) {
                carry_car = list[i];
                break;
            }
        if (!fx_valid(carry_car)) return;
    }
    if (same(carry_car, veh)) { /* v0.6 0x429a1: never carry the own car */
        carry_car = (FxEntity){{0, 0}};
        return;
    }
    uintptr_t cobj = vehicle_object(carry_car);
    if (!cobj) return;
    float len = bits(fx_read32(cobj + 0x44));
    float width = bits(fx_read32(cobj + 0x48));
    float y, z;
    if (carry_applied == 1) { /* tow behind, v0.6 0x436b4..0x436ea */
        y = -(len + FV_CARRY_TOW);
        z = FV_CARRY_ROT;
    } else if (carry_applied == 2) { /* on my roof, v0.6 0x44bf4 */
        y = 0.0f;
        z = width + FV_CARRY_ROOF;
    } else { /* forks, v0.6 0x44bdc */
        y = len + FV_CARRY_TOW;
        z = FV_CARRY_ROT;
    }
    const uint64_t args[] = {carry_car.slot[0], carry_car.slot[1],
                             veh.slot[0], veh.slot[1], (uint64_t)-1,
                             fx_xy(0.0f, y), fx_xy(z, 0.0f), 0, 0, 0, 0, 0, 0, 2};
    fx_native(FV_ATTACH, args, 14, 0); /* v0.6 0x44c29 */
}

/* ---- Last car: come to me, v0.6 0x4574d..0x45414 (action 58/534) ---- */
static void lastcar_tick(void)
{
    uint64_t out[4] = {0};
    fx_native(FV_LAST_VEHICLE, 0, 0, out); /* v0.6 last-car getter */
    FxEntity last = {{out[0], out[1]}};
    uintptr_t obj = vehicle_object(last);
    if (!obj) {
        fx_sound_fail();
        return;
    }
    /* v0.6 0x4574d..0x4576e: seat occupancy via the game seat array. */
    const uint64_t key[] = {fx_read32(obj + 0x9c)};
    uintptr_t occ = fx_call(GAME_VEHICLE_SEATS, key, 1);
    if (occ && (~fx_read32(occ + 0x84) & 0x1ffffu)) {
        fx_sound_fail(); /* a seat is free: the 0x45823 branch is not ported */
        return;
    }
    if ((fx_read32(obj + 0xe8) & 0x380000u) == 0x180000u) {
        fx_sound_fail(); /* v0.6 0x9b609: mission class refuses */
        return;
    }
    FxEntity ped;
    if (!fx_player(&ped)) {
        fx_sound_fail();
        return;
    }
    uint64_t r[4] = {0};
    fx_native(FV_PED_SEAT, ped.slot, 2, r); /* v0.6 0x453a6 */
    int32_t seat = (int32_t)r[0];
    const uint64_t flag[] = {ped.slot[0], ped.slot[1], 0x33, seat != -1};
    fx_native(FV_TASK_FLAG, flag, 4, 0); /* v0.6 0x5eb86 builder, flag 0x33 */
    const uint64_t task[] = {ped.slot[0], ped.slot[1], last.slot[0], last.slot[1],
                             seat != -1 ? (uint64_t)-1 : (uint64_t)0};
    fx_native(FV_LASTCAR_TASK, task, 5, 0); /* v0.6 0x453fd */
    fx_sound_ok();
}

void fun_vehicle_tick(uint32_t buttons, uint8_t sx, uint8_t sy)
{
    ++g_frame;
    weapons_due = 0;
    FxEntity veh = current_vehicle();
    int in_car = fx_valid(veh);
    drift_tick();
    weapons_tick(buttons, in_car);
    FxEntity ped;
    int have_ped = fx_player(&ped);
    uintptr_t obj = in_car ? vehicle_object(veh) : 0;
    if (in_car && have_ped && obj) {
        hydraulics_tick(buttons, sx, sy, veh, in_car);
        stunt_tick(buttons, veh, obj, in_car);
        spin_tick(veh, obj, in_car);
        trick_tick(veh, obj, in_car);
        carry_tick(veh, in_car);
        drive_tick(veh, ped, in_car);
        if (pending_trick) {
            pending_trick = 0;
            int idx = g_vehsubTrick % 7;
            const float* t = FV_TRICK[idx];
            matrix_helper(veh, t[0], t[1], t[2], t[3]); /* v0.6 0x3ee9c */
            trick_car = veh;
            trick_ang[0] = t[2];
            trick_ang[1] = t[3];
            trick_ang[2] = t[4];
            trick_timer = in_car ? 46 : 23; /* v0.6 0x3eeab: 0x2e / 0x17 */
            fx_sound_ok();                  /* v0.6 0x3eede: sound 3 */
        }
        bomb_tick(veh, in_car, g_vehsubFreeze != 0); /* v0.6 0x43a2c: skip while frozen */
    }
    bomb_scan(veh, in_car); /* v0.6 0x43c78: cleanup runs outside the gates */
    if (pending_lastcar) {
        pending_lastcar = 0;
        lastcar_tick();
    }
}

int fun_vehicle_action(int32_t page, uint8_t action, int32_t arg)
{
    if (page != OL_VEHSUB_EXTRAS_PAGE || action != 58) return 0;
    if (arg == 513) {
        pending_trick = 1; /* v0.6 action 1, jump-table 0xd5120 -> 0x3ee63 */
        return 1;
    }
    if (arg == 534) {
        pending_lastcar = 1; /* v0.6 action 22, dispatch 0x456cf */
        return 1;
    }
    return 0;
}

void fun_vehicle_set_waypoint(float x, float y, float z)
{
    fun_vehicle_waypoint.x = x;
    fun_vehicle_waypoint.y = y;
    fun_vehicle_waypoint.z = z;
}

void fun_vehicle_reset(void)
{
    carry_car = (FxEntity){{0, 0}};
    carry_applied = 0;
    weapons_hold = -1;
    weapons_start = 0;
    weapons_due = 0;
    stunt_prev = 0;
    hydraulics_prev = 0;
    drift_dirty = 0;
    trick_car = (FxEntity){{0, 0}};
    trick_timer = 0;
    drive_state = 0;
    bomb_speed = bomb_prev = 0.0f;
    bomb_sampled = 0;
    for (int i = 0; i < FV_BOMB_SLOTS; ++i) {
        bomb_car[i] = (FxEntity){{0, 0}};
        bomb_timer[i] = 0;
        bomb_field[i] = 0;
    }
    pending_trick = pending_lastcar = 0;
}

#ifdef FUN_VEHICLE_TEST
int fun_vehicle_grip(int which)
{
    switch (which) {
    case 0: return drift_grip[0];
    case 1: return drift_grip[1];
    case 2: return drift_saved[0];
    case 3: return drift_saved[1];
    default: return drift_dirty;
    }
}
#endif

int fun_vehicle_car_weapons_due(void) { return weapons_due; }
