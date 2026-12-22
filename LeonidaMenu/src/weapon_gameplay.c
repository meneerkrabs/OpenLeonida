/* Per-frame weapon effects beyond weapon_effects.c (ammo/inventory). Game build PPSA38500 01.002.001.
 * Addresses labelled .text/.rodata below are v0.6 ELF virtual addresses. Handler constants are runtime. */
#include "weapon_gameplay.h"
#include "weapon_menu.h"
#include "fx.h"
#include "pad.h"
#include "weapon_funguns2.h"
#include "abilities_more.h"
#include "weapon_effects.h"

#define W_SHOOTING  0x70392e0u /* TSV 1326, 2 slots {ped0,ped1}, result bit 0: v0.6 .text 0x19183..0x191b3 */
#define W_CAMERA_ORIGIN 0x6f1b410u /* TSV 547, 0 slots, result XYZ: v0.6 .text 0x19120 and FUN_00167d8f */
#define W_CAMERA_FORWARD 0xdc26980u /* v0.6 absolute vector at .text 0x1909a/0x190c9/0x190e4, FUN_00167d8f */
#define W_RAY_START 0x70d06f0u /* TSV 2435, 8 slots: v0.6 FUN_0015ebd4 .text 0x5ec2d..0x5ec5d */
#define W_RAY_GET   0x70cf0a0u /* TSV 4496, 6 slots: v0.6 FUN_0015ebd4 .text 0x5ec60..0x5ed04 */
#define W_EXPLOSION 0x6f54b00u /* TSV 3994 ADD_OWNED_EXPLOSION, 9 slots: v0.6 .text 0x19374..0x193ec */
#define W_AIMING    0x707db30u /* v0.6 .text 0x96032..0x9604b and FUN_0015d01a: arg 0, result bit 0.
                               * That helper allocates 2 generic slots; shapes.json and game 0x707db30 read only slot 0. */
#define W_POSTFX_SET   0x6f87970u /* TSV 5791, 1 slot: v0.6 .text 0x961e4..0x96202 */
#define W_POSTFX_LEVEL 0x6f88150u /* TSV 1522, 1 slot: v0.6 .text 0x96207..0x9622d */
#define W_POSTFX_CLEAR 0x6f84040u /* TSV 1095, 0 slots: v0.6 .text 0x96224..0x9622d */

/* v0.6 .rodata 0xfc340: type and radius, indexed by the selected menu row. */
static const uint8_t kExplosion[29][2] = {
    {0,0}, {0,6}, {1,3}, {2,2}, {3,6}, {4,5}, {5,7}, {6,9}, {7,9}, {17,9},
    {39,10}, {45,6}, {56,8}, {11,7}, {38,7}, {22,5}, {25,6}, {26,9}, {33,5},
    {21,3}, {15,3}, {24,3}, {13,3}, {14,3}, {8,3}, {9,2}, {10,3}, {16,2}, {20,1}
};

static uint32_t last_explosion, last_shot;
static int had_explosion, had_shot, was_shooting;
/* 0 idle, 1 owns the effect, 2 superseded until aim is released. */
static int night;

static float lane_float(uint32_t bits)
{
    union { uint32_t u; float f; } cvt = {.u = bits};
    return cvt.f;
}

static float distance2(FxVec3 a, FxVec3 b)
{
    float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return x*x + y*y + z*z;
}

static int camera(FxVec3* origin, FxVec3* forward)
{
    uint64_t out[4];
    fx_native(W_CAMERA_ORIGIN, 0, 0, out);
    FxVec3 cam = fx_vec3(out);
    FxVec3 dir;
    dir.x = lane_float(fx_read32(W_CAMERA_FORWARD));
    dir.y = lane_float(fx_read32(W_CAMERA_FORWARD + 4));
    dir.z = lane_float(fx_read32(W_CAMERA_FORWARD + 8));
    float norm = distance2(dir, (FxVec3){0,0,0});
    *origin = cam;
    *forward = dir;
    return norm > 0.0f && norm < 4.0f && __builtin_isfinite(cam.x) &&
           __builtin_isfinite(cam.y) && __builtin_isfinite(cam.z);
}

/* 1: hit, 0: completed miss, -1: failed or pending. */
static int camera_trace(FxEntity ped, FxVec3* point, FxVec3* direction, FxEntity* target, FxVec3* origin)
{
    uint64_t out[4];
    FxVec3 cam, dir;
    if (!camera(&cam, &dir)) return -1;
    if (origin) *origin = cam;
    /* v0.6 .text 0x19129..0x19181 and 0x1925e: start at cam + 0.5*dir, end at cam + 300*dir.
     * Ignore the player, with the original trace mask 0x1f and flags 0. */
    const FxVec3 end = {cam.x + 300.0f*dir.x, cam.y + 300.0f*dir.y, cam.z + 300.0f*dir.z};
    uint64_t ray[8] = {fx_xy(cam.x + 0.5f*dir.x, cam.y + 0.5f*dir.y), fx_float(cam.z + 0.5f*dir.z),
                       fx_xy(end.x,end.y), fx_float(end.z), 0x1f, ped.slot[0], ped.slot[1], 0};
    fx_native(W_RAY_START, ray, 8, out);
    /* shapes.json misses this result write: game 0x70d0a8d..0x70d0a93 writes the handle to ctx->result. */
    if ((int32_t)out[0] <= 0) return -1;
    uint32_t hit = 0;
    uint64_t pos[4] = {0}, normal[4] = {0}, entity[4] = {0};
    uint64_t result[6] = {out[0], (uintptr_t)&hit, (uintptr_t)pos, (uintptr_t)normal, (uintptr_t)entity, 0};
    fx_native(W_RAY_GET, result, 6, out);
    if ((uint32_t)out[0] != 2) return -1;
    *point = hit ? fx_vec3(pos) : end;
    if (direction) *direction = dir;
    if (target) *target = (FxEntity){{entity[0], entity[1]}};
    return hit != 0;
}

int weapon_gameplay_camera_hit(FxEntity ped, FxVec3* point)
{
    return camera_trace(ped, point, 0, 0, 0) == 1;
}

/* v0.6 v06-disasm.txt .text 0x191ba..0x1924d; 0x15c18a.c queries the held hash (TSV 1833). */
static uint32_t rapid_weapon(FxEntity ped, uint8_t* flags)
{
    uint32_t hash = 0;
    const uint64_t args[5] = {ped.slot[0], ped.slot[1], (uintptr_t)&hash, 0, 0};
    fx_native(0x717d7e0u, args, 5, 0);
    if (!hash || hash == 0x5595784fu || hash == 0xa2719263u) return 0;
    for (unsigned i = 0; i < WEAPON_LIST_COUNT; ++i) {
        if (kWeaponList[i].hash != hash) continue;
        *flags = kWeaponList[i].flags;
        return (*flags & 0x11u) ? 0 : hash;
    }
    return 0; /* Do not generate projectiles for an unclassified weapon. */
}

static void rapid_shot(FxEntity ped, FxVec3 origin, FxVec3 target, FxVec3 dir,
                       int hit, uint32_t hash, uint8_t flags, uint32_t frame)
{
    static uint32_t last;
    static int fired;
    /* v0.6 v06-disasm.txt .text 0x1958d..0x196a4; TSV 1468, 12 slots. */
    if (flags & 6u) {
        if ((fired && frame - last < 6u) || (hit && !(distance2(origin, target) > 100.0f))) return;
        last = frame;
        fired = 1;
    } else if (frame & 1u) return;
    const uint64_t args[12] = {fx_xy(origin.x + 1.2f*dir.x, origin.y + 1.2f*dir.y),
        fx_float((origin.z + 0.6f) + 1.2f*dir.z), fx_xy(target.x,target.y), fx_float(target.z),
        30, 1, (flags & 2u) ? hash : 0x7115d13au, ped.slot[0], ped.slot[1], 1, fx_float(-1.0f), 1};
    fx_native(0x6fc89d0u, args, 12, 0);
}

static uintptr_t resolve_other(FxEntity ped, FxEntity target)
{
    if (!fx_valid(target) || (target.slot[0] == ped.slot[0] && target.slot[1] == ped.slot[1])) return 0;
    /* v0.6 v06-disasm.txt .text 0x19443..0x19524; 0x15c049.c (+0x0..0x55) guards the ped class. */
    _Alignas(16) const FxEntity handle = target;
    const uint64_t resolve[] = {(uintptr_t)&handle};
    const uintptr_t obj = fx_call(0xaccc70u, resolve, 1);
    return obj >= 0x10000 && obj < 0x800000000000ull && !(obj & 7) ? obj : 0;
}

static int eligible_ped(uintptr_t obj)
{
    if (!obj || (fx_read32(obj + 0x30) & 0xffu) != 3u) return 0;
    const uint64_t model[] = {fx_read32(obj + 0x9c)};
    if (!fx_call(0x4226d0u, model, 1)) return 0;
    const uint64_t link = fx_read64(obj + 0x38);
    if ((link & 7u) || link - 0x800000000000ull <= 0xffff80000000ffffull ||
        !fx_call(0x897140u, model, 1)) return 0;
    return 1;
}

static void one_shot(FxEntity ped, FxEntity target)
{
    if (!eligible_ped(resolve_other(ped, target))) return;
    const uint64_t args[7] = {target.slot[0], target.slot[1], 0, ped.slot[0], ped.slot[1], 0, 0};
    fx_native(0x6f5e690u, args, 7, 0); /* TSV 3019, .text 0x1951f..0x19524 */
}

/* v0.6 0x15b90e.c (+0x0..0x111): atan2 of negative camera X, camera Y, in radians. */
static float shot_heading(FxVec3 dir)
{
    const float y = -dir.x, x = dir.y;
    const float ay = y < 0 ? -y : y, ax = x < 0 ? -x : x;
    const int steep = ay > ax;
    const float hi = steep ? ay : ax;
    if (!(hi > 0.0f)) return 0.0f;
    const float t = (steep ? ax : ay) / hi, s = t*t;
    float a = t * (((((-0.0117212003f*s + 0.0526533201f)*s - 0.116432868f)*s
                    + 0.193543464f)*s - 0.332623482f)*s + 0.999977231f);
    if (steep) a = 1.57079637f - a;
    if (x < 0.0f) a = 3.14159274f - a;
    return a == 0.0f ? 0.0f : (y < 0.0f ? -a : a);
}

static void teleport_shot(FxEntity ped, FxVec3 point, FxVec3 dir)
{
    /* v0.6 0x15e899.c (+0x0..0x73), TSV 5942: prefer the vehicle the ped currently occupies. */
    const uint64_t query[3] = {ped.slot[0], ped.slot[1], 0};
    uint64_t out[4];
    fx_native(0x6eeeb50u, query, 3, out);
    FxEntity vehicle = {{out[0], out[1]}};
    const FxEntity mover = fx_valid(vehicle) ? vehicle : ped;
    /* v0.6 v06-disasm.txt 0x196f0..0x19743; 0x15e809.c (+0x0..0x8f), TSV 4210. */
    const uint64_t args[8] = {mover.slot[0], mover.slot[1], fx_xy(point.x,point.y),
                             fx_float(point.z + 1.0f), fx_float(shot_heading(dir)), 0, 0, 0};
    fx_native(0x6f753e0u, args, 8, 0);
}

static void explosives(FxVec3 origin, FxEntity ped, FxVec3 impact, unsigned type, uint32_t frame)
{
    float min = kExplosion[type][1] + 2.0f; /* v0.6 .text 0x1935a..0x1936e; .rodata 0xd37bc */
    if (!(distance2(origin, impact) > min*min)) return;
    /* v0.6 .rodata 0xd3ae0: 1.0, audible, visible, 0.3. */
    uint64_t args[9] = {ped.slot[0], ped.slot[1], fx_xy(impact.x,impact.y), fx_float(impact.z),
                        kExplosion[type][0], fx_float(1.0f), 1, 0, fx_float(0.3f)};
    fx_native(W_EXPLOSION, args, 9, 0);
    last_explosion = frame;
    had_explosion = 1;
}

void weapon_gameplay_postfx_override(void)
{
    if (night == 1) night = 2;
}

static void night_tick(int want, int other_owner)
{
    if (!want) {
        if (night == 1 && !other_owner) fx_native(W_POSTFX_CLEAR, 0, 0, 0);
        night = 0;
    } else if (other_owner) {
        weapon_gameplay_postfx_override();
    } else if (!night) {
        const uint64_t hash[1] = {0x8655eac1u};
        const uint64_t level[1] = {fx_float(1.0f)};
        fx_native(W_POSTFX_SET, hash, 1, 0);
        fx_native(W_POSTFX_LEVEL, level, 1, 0);
        night = 1;
    }
}

static struct {
    FxEntity owner, target;
    uintptr_t obj;
    uint32_t id;
    float distance;
    int type, pressed;
} grab;

/* Only this bit is shared with the pad thread, never the transient handle. */
static int suppress_shoulders;
uint32_t weapon_gravity_filter(uint32_t buttons, int blocked)
{
    return funguns2_pad_suppress(buttons, __atomic_load_n(&suppress_shoulders, __ATOMIC_ACQUIRE),
                                 1, buttons, blocked, 0);
}

static FunGunsVec vec(FxVec3 v) { return (FunGunsVec){v.x,v.y,v.z}; }

/* One acquisition per R2 edge. Never re-use a pointer to read the next
 * frame: resolve both lanes again and compare the record and generation. */
static void gravity(FxEntity ped)
{
    int held = funguns2_held(g_weapon.gravityGun, 0, g_padButtons, 0);
    int acquire = funguns2_pressed(grab.pressed, held);
    grab.pressed = held;
    uintptr_t prior = grab.obj;
    grab.obj = 0;
    if (!acquire && (!prior || ped.slot[0] != grab.owner.slot[0] || ped.slot[1] != grab.owner.slot[1])) return;
    if (!funguns2_ped_on_foot(ped)) return;
    FxVec3 origin, dir, point;
    if (acquire) {
        if (camera_trace(ped, &point, &dir, &grab.target, &origin) != 1) return;
        int reach = g_weapon.grabReach;
        float dist = __builtin_sqrtf(distance2(origin, point));
        if (reach < 20 || reach > 300 || !(dist > 0 && dist <= reach)) return;
        grab.distance = dist;
        grab.owner = ped;
    } else if (!camera(&origin, &dir)) return;
    float norm = distance2(dir, (FxVec3){0});
    if (!(norm > 0.9f && norm < 1.1f)) return;
    uintptr_t obj = resolve_other(ped, grab.target);
    if (!obj) return;
    uint32_t id = fx_read32(obj + 0x9c);
    int type = fx_read32(obj + 0x30) & 255;
    if (!acquire && (prior != obj || id != grab.id || type != grab.type)) return;
    if (type == 2) {
        const uint64_t a[] = {id};
        if (!fx_call(0x422430u, a, 1)) return; /* FUN_00165cc8 */
    } else if (!eligible_ped(obj)) return;
    FxVec3 pos;
    if (!fx_coords(grab.target, &pos) || !(distance2(origin, pos) <= 300.f * 300.f)) return;
    FunGunsVec velocity;
    if (held) {
        grab.distance = funguns_hold_distance(grab.distance, g_weapon.pullInOut ? g_padButtons : 0, type);
        if (!funguns2_hold_velocity(vec(origin), vec(dir), grab.distance, vec(pos), &velocity)) return;
        grab.id = id;
        grab.type = type;
        grab.obj = obj;
    } else {
        int power = g_weapon.launchPower;
        if (power < 1 || power > 20) return;
        funguns_release_impulse(vec(dir), power, &velocity);
    }
    funguns_force_apply(grab.target, funguns_release_activate(type), velocity.x, velocity.y, velocity.z);
}

/* Ped branch of .text 0x3b31f..0x3b5e2. Unlike the permissive car
 * scan, require an uninterrupted melee target, fresh HP loss AND local
 * damage attribution. No implicit kill on Super punch, no proof writes. */
static struct {
    FxEntity owner, target;
    uintptr_t obj;
    uint32_t generation;
    int health, pushes;
    FunGunsVec direction;
} punch;

static int same_handle(FxEntity a, FxEntity b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static void melee(FxEntity ped)
{
    if (!funguns2_ped_on_foot(ped)) { punch.target = (FxEntity){0}; return; }
    /* The old helper name is misleading: 0x7046ca0 returns the melee target. */
    FxEntity t = funguns_last_attacker(ped);
    uintptr_t obj = resolve_other(ped, t);
    if (!eligible_ped(obj)) { punch.target = (FxEntity){0}; return; }
    uint32_t generation = fx_read32(obj + 0x9c);
    uint64_t out[4] = {0};
    fx_native(AM_N_HEALTH, t.slot, 2, out);
    int hp = (int32_t)out[0], previous = punch.health;
    punch.health = hp;
    if (!same_handle(t, punch.target) || !same_handle(ped, punch.owner) ||
        punch.obj != obj || punch.generation != generation) {
        punch.obj = obj;
        punch.generation = generation;
        punch.owner = ped;
        punch.target = t;
        punch.pushes = 0;
        return;
    }
    if (!g_weapon.superPunch) punch.pushes = 0;
    if (punch.pushes) {
        FunGunsVec v;
        int wake;
        funguns_melee_impulse_b(punch.direction, g_weapon.punchPower, &v, &wake);
        funguns_force_apply(t, wake, v.x, v.y, v.z);
        --punch.pushes;
        return;
    }
    if (hp <= 0 || hp >= previous || !funguns_damaged_by(t, ped) || !am_weapon_is_melee(ped)) return;
    FxVec3 me, pos;
    if (!fx_coords(ped, &me) || !fx_coords(t, &pos) || !(distance2(me, pos) <= AM_PUNCH_RADIUS2)) return;
    if (g_weapon.oneHitMelee) funguns_kill_call(t, ped);
    if (g_weapon.explosivePunch) {
        uint64_t args[9];
        lr_explosion_args(ped.slot, (float[]){pos.x,pos.y,pos.z}, args);
        fx_native(LR_H_EXPLOSION, args, 9, 0);
    }
    if (g_weapon.superPunch) {
        float xy[2];
        funguns2_damage_dir(pos.x, pos.y, me.x, me.y, xy);
        punch.direction = (FunGunsVec){xy[0],xy[1],0};
        punch.pushes = AM_PUNCH_PHASES_PED;
    }
}

int weapon_gameplay_tick(uint32_t frame, int blocked, int night_blocked)
{
    const unsigned type = (unsigned)g_weapon.explosiveBullets;
    const int explosive = type > 0 && type < sizeof kExplosion / sizeof kExplosion[0];
    const int slow = g_weapon.slowMoAim;
    const int aim_query = g_weapon.nightVisionAim || slow == 1;
    const int rapid_input = g_weapon.rapidFire && (g_padButtons & (1u << 9)); /* v0.6 .text 0x191c7 */
    const int impact_query = explosive || g_weapon.oneShotKill || g_weapon.teleportGun;
    int aim = 0, shooting = 0;
    FxEntity ped;
    if (blocked || !g_weapon.gravityGun) grab.obj = grab.pressed = 0;
    int grab_input = g_weapon.gravityGun && ((g_padButtons & 0x200u) || grab.pressed);
    int punching = g_weapon.superPunch || g_weapon.explosivePunch || g_weapon.oneHitMelee;
    if (!punching) punch.target = (FxEntity){0};
    if (blocked || (!punching && !grab_input && !impact_query && !rapid_input && !aim_query && slow != 2) || !fx_player(&ped)) {
        grab.obj = grab.pressed = 0;
        punch.target = (FxEntity){0};
        __atomic_store_n(&suppress_shoulders, 0, __ATOMIC_RELEASE);
        night_tick(0, night_blocked);
        had_shot = was_shooting = 0;
        return 0;
    }
    uint64_t out[4];
    if (grab_input) gravity(ped);
    __atomic_store_n(&suppress_shoulders, grab.obj && g_weapon.pullInOut, __ATOMIC_RELEASE);
    if (punching) melee(ped);
    if (aim_query) {
        const uint64_t arg[1] = {0};
        fx_native(W_AIMING, arg, 1, out);
        aim = (out[0] & 1u) != 0;
    }
    if (impact_query || slow == 2) {
        fx_native(W_SHOOTING, ped.slot, 2, out);
        shooting = (out[0] & 1u) != 0;
    }
    const int teleport = g_weapon.teleportGun && shooting && !was_shooting;
    const int kill = g_weapon.oneShotKill && shooting;
    FxVec3 origin;
    uint8_t flags = 0;
    const uint32_t hash = rapid_input ? rapid_weapon(ped, &flags) : 0;
    const int blast_ready = explosive && shooting && (!had_explosion || frame - last_explosion >= 3);
    const int have_origin = (blast_ready || hash) && fx_coords(ped, &origin);
    const int blast = blast_ready && have_origin;
    const int rapid = hash && have_origin && ((flags & 6u) || !(frame & 1u));
    if (blast || kill || teleport || rapid) {
        FxVec3 impact, direction;
        FxEntity target;
        const int hit = camera_trace(ped, &impact, &direction, &target, 0);
        if (hit == 1) {
            if (blast) explosives(origin, ped, impact, type, frame);
            if (kill) one_shot(ped, target);
        }
        if (rapid && hit >= 0) rapid_shot(ped, origin, impact, direction, hit, hash, flags, frame);
        if (teleport && hit == 1) teleport_shot(ped, impact, direction);
    }
    was_shooting = shooting;
    night_tick(aim && g_weapon.nightVisionAim, night_blocked);
    /* v0.6 .text 0x9612b..0x961b8: 0.30x while aiming or until 15 frames including the last shot
     * (30 at high FPS in v0.6; this module uses 15 script ticks). Self remains the single writer. */
    if (slow != 2) had_shot = 0;
    else if (shooting) { last_shot = frame; had_shot = 1; }
    return (slow == 1 && aim) || (slow == 2 && had_shot && frame - last_shot < 15);
}
