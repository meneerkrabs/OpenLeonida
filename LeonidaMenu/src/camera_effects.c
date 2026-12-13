#include "camera_effects.h"
#include "camera_menu.h"
#include "fx.h"
#include "globals.h"

/* v0.6 ELF .text/.rodata addresses in comments are menu VAs; fx_native takes
 * runtime game addresses (the v0.6 handler immediate plus 0x400000). */
typedef struct Grade {
    int32_t* value;
    uint32_t hash;
    int32_t min, neutral;
} Grade;

/* p226 records .data.rel.ro 0xbcda0..0xbd0a0; hashes at 0xfa0f0,
 * defaults at 0xfa0dc; loop reads minima from 0xbcdb8 with stride 0x40. */
static const Grade grades[] = {
    {&g_cameraExposure,    0x21503bc7, -100,  0},
    {&g_cameraContrast,    0x71e83fea, -100,  0},
    {&g_cameraHighlights,  0x344e6782, -100,  0},
    {&g_cameraShadows,     0xd5765b94,    0, 50},
    {&g_cameraSaturation,  0x2ba93730,    0, 50},
    {&g_cameraSharpness,   0x0970d4e7,    0,  0},
    {&g_cameraGrain,       0xd1f4b132,    0,  0},
    {&g_cameraTemperature, 0xcc6151cd, -100,  0},
    {&g_cameraTint,        0xf7945daf, -100,  0},
    {&g_cameraGamma,       0x6fbf7afc,    0, 50},
    {&g_cameraLensFlare,   0x70daf639,    0, 50},
    {&g_cameraBloom,       0x266e317b,    0, 50},
    {&g_cameraChromatic,   0x82ae3e2f,    0,  0},
};
static struct GradeState { int32_t value; unsigned age; bool active; } applied[sizeof grades / sizeof grades[0]];

static void grading_tick(void)
{
    for (unsigned i = 0; i < sizeof grades / sizeof grades[0]; ++i) {
        const Grade* p = &grades[i];
        struct GradeState* state = &applied[i];
        int32_t value = *p->value;
        if (value < p->min || value > 100) { /* v0.6 0x511f..0x513b */
            value = *p->value = p->neutral;
            ++g_valRev;
        }
        uint64_t args[3] = {p->hash, 0, 0};
        if (value == p->neutral) {
            /* v0.6 0x51d5 -> 0x52f3: stop {hash}. */
            if (state->active) fx_native(0x6f88a90, args, 1, 0);
            state->active = false;
            continue;
        }
        if (state->active && state->value == value) {
            /* 0x5162..0x51bc: after >=30 ticks, test {hash} and reapply if gone.
             * Poll every 30 ticks here, without the original raw scene word at 0x5092. */
            if (++state->age < 30) continue;
            state->age = 0;
            uint64_t out[4];
            fx_native(0x6f8b430, args, 1, out); /* 0x519a */
            if ((uint8_t)out[0]) continue;
            state->active = false;
        }
        /* v0.6 0x520e: from neutral, start {hash}. */
        if (!state->active) fx_native(0x6f88760, args, 1, 0);
        if (p->neutral == p->min) {
            /* 0x5218..0x524a -> 0x52f3: {hash, value/100}. */
            args[1] = fx_float((float)value / 100.0f);
            fx_native(0x6f8acb0, args, 2, 0);
        } else {
            /* 0x524f..0x52f3 writes BOTH sides, explicitly zeroing the inactive side. */
            args[2] = fx_float(value < p->neutral ? (float)(p->neutral - value) / (float)(p->neutral - p->min) : 0.0f);
            fx_native(0x6f8b510, args, 3, 0); /* 0x529d: {hash, 0, fraction below neutral} */
            args[1] = 1;
            args[2] = fx_float(value > p->neutral ? (float)(value - p->neutral) / (float)(100 - p->neutral) : 0.0f);
            fx_native(0x6f8b510, args, 3, 0); /* 0x52f3: {hash, 1, fraction above neutral} */
        }
        *state = (struct GradeState){.value = value, .active = true};
    }
}

static void shake_tick(void)
{
    static uint32_t prev_hash;
    static int32_t prev_amount;
    static unsigned age;
    /* FUN_00199239 0x99a55..0x99b72; selected hashes at .rodata 0xd4e28. */
    static const uint32_t hashes[] = {0, 0xec6aa82d, 0x38208c89};
    unsigned mode = (unsigned)g_cameraShake;
    uint32_t hash = mode < sizeof hashes / sizeof hashes[0] ? hashes[mode] : 0;
    int32_t amount = g_cameraAmount;
    bool changed = hash != prev_hash || amount != prev_amount;
    if (changed && prev_hash)
        fx_native(0x6f1cd30, (uint64_t[]){1}, 1, 0); /* 0x99ac0: {1} */
    if (hash && (changed || ++age >= 30)) {
        uint64_t out[4];
        fx_native(0x6f1c0a0, 0, 0, out); /* 0x99ae2/0x99b44: zero slots, BOOL in bit 0 */
        if (changed || !(out[0] & 1))
            fx_native(0x6f1a130, (uint64_t[]){hash, fx_float((float)amount * 0.1f)}, 2, 0); /* 0x99b1b */
        age = 0;
    }
    prev_hash = hash;
    prev_amount = amount;
}

static void night_tick(void)
{
    static bool active;
    const int32_t night = (int32_t)UINT32_C(0x8655eac1);
    bool on = g_cameraNightVision != 0;
    /* FUN_00199239 0x997a5..0x99805: another pending PostFX request supersedes
     * active Night vision. Let that request, including Clear effect, through. */
    if (active && g_fxReq && g_fxReq != night) {
        active = false;
        if (on) { g_cameraNightVision = 0; ++g_valRev; }
    } else if (active != on && !g_fxReq) {
        g_fxReq = on ? night : 1; /* 0x99800 -> v0.6 0x13ff2c; open postfx_tick() consumes g_fxReq. */
        active = on;
    }
}

/* Supported modes keep one camera handle, as in FUN_00199b7a. The raw
 * entity/vtable and global-context dependencies of Free/Wardrobe are not used. */
enum { CAM_OFF, CAM_TOP = 2, CAM_ORBIT = 4 };
static uint64_t cam;
static unsigned mode, cam_age;
static FxEntity anchor;
static int32_t height;
static float phase;

static bool cam_test(uintptr_t handler)
{
    uint64_t out[4];
    /* Exists: FUN_0019e055 0x9e0cf and FUN_0019ae18 0x9ae57;
     * active: FUN_00199b7a 0x99da2 and FUN_0019ae18 0x9ae75.
     * Both use 0x5d01a, which explicitly marshals {cam, 0}, 2 slots (call at 0x5d047). */
    fx_native(handler, (uint64_t[]){cam, 0}, 2, out);
    return (out[0] & 1) != 0;
}

static void cam_destroy(bool rendering)
{
    /* FUN_0019ae18 0x9ae8e and 0x9aeb5: stop our render if active, then destroy our handle. */
    if (rendering) fx_native(0x6f1a040, (uint64_t[]){0, 0, 0, 1, 0, 0}, 6, 0);
    fx_native(0x6f18540, (uint64_t[]){cam, 1}, 2, 0);
    mode = CAM_OFF;
}

static void cam_stop(void)
{
    if (cam_test(0x6f18ac0)) cam_destroy(cam_age < 10 || cam_test(0x6f19270));
    else mode = CAM_OFF;
}

static void cam_target(FxEntity ped, float z, unsigned requested)
{
    /* FUN_0019e055 0x9e22d/0x9e2d4, FUN_0019e561 0x9e5c4, helper
     * FUN_0019ecd4 0x9ed1c: {cam, ped0, ped1, XY(0,0), Z, flag}. */
    fx_native(requested == CAM_TOP ? 0x6f1a190 : 0x6f19e00,
              (uint64_t[]){cam, ped.slot[0], ped.slot[1], 0, fx_float(z), requested == CAM_ORBIT}, 6, 0);
}

static void top_rotate(float yaw)
{
    /* FUN_0019e055 0x9e24a / FUN_0019e561 0x9e60e, helper FUN_0019ec77
     * 0x9ecc9: {cam, XY(-1.55,0), Z(yaw), 2, 0}. Pitch at 0xd38a4 (radians). */
    fx_native(0x6f19430, (uint64_t[]){cam, fx_xy(-1.55f, 0), fx_float(yaw), 2, 0}, 5, 0);
}

/* Bounded local sine polynomial (no libm). Reduce to [-pi/2, pi/2]. */
static float camera_sine(float a)
{
    const float pi = 3.14159265358979323846f;
    if (a > pi) a -= 2 * pi;
    if (a < -pi) a += 2 * pi;
    if (a > pi * 0.5f) a = pi - a;
    if (a < -pi * 0.5f) a = -pi - a;
    float a2 = a * a;
    return a * (1.0f + a2 * (-1.0f/6.0f + a2 * (1.0f/120.0f + a2 * (-1.0f/5040.0f + a2/362880.0f))));
}

static void orbit_position(FxVec3 at)
{
    uint64_t out[4];
    fx_native(0x6fc4550, 0, 0, out); /* FUN_0019e757 0x9e791: 0 slots, frame seconds. */
    union { uint32_t bits; float seconds; } dt = {.bits = (uint32_t)out[0]};
    float frame = dt.seconds > 0.0f && dt.seconds <= 0.1f ? dt.seconds : 1.0f/30.0f; /* 0x9e79a..0x9e7bc */
    const float pi = 3.14159265358979323846f;
    phase += frame * (float)g_cameraSpeed * 0.01745329238474369f; /* 0x9e7c0..0x9e7d0, 0xd3a9c */
    if (phase > pi) phase -= 2 * pi;
    if (phase < -pi) phase += 2 * pi;
    float d = g_cameraDistance < 2 ? 2.0f : (float)g_cameraDistance;
    float x = at.x + d * camera_sine(phase);
    float y = at.y + d * camera_sine(phase + pi * 0.5f);
    /* FUN_0019e757 0x9e87b..0x9e89f and FUN_0019ec77 0x9ecc9:
     * {cam, XY(player + orbit offset), Z(player.z + 1.5), 0}. */
    fx_native(0x6f18860, (uint64_t[]){cam, fx_xy(x, y), fx_float(at.z + 1.5f), 0}, 4, 0);
}

static void clear_mode(unsigned which)
{
    int32_t* value = which == CAM_TOP ? &g_cameraTop : &g_cameraOrbit;
    if (*value) { *value = 0; ++g_valRev; }
}

static void scripted_camera_tick(void)
{
    unsigned requested = CAM_OFF;
    if (g_cameraTop && g_cameraOrbit) {
        /* Last enabled wins (FUN_00199b7a 0x99b7a ff); Orbit is later in v0.6's priority order. */
        requested = mode == CAM_ORBIT ? CAM_TOP : CAM_ORBIT;
        clear_mode(requested == CAM_ORBIT ? CAM_TOP : CAM_ORBIT);
    } else if (g_cameraTop) requested = CAM_TOP;
    else if (g_cameraOrbit) requested = CAM_ORBIT;
    if (mode && mode != requested) cam_stop();
    if (!requested) return;

    FxEntity ped;
    FxVec3 at;
    /* FUN_0015c598 wraps PLAYER_PED_ID and GET_ENTITY_COORDS (same slots as fx.c). */
    if (!fx_player(&ped) || !fx_coords(ped, &at)) {
        if (mode) cam_stop();
        clear_mode(requested);
        return;
    }
    if (mode) {
        if (!cam_test(0x6f18ac0)) {
            mode = CAM_OFF;
            clear_mode(requested);
            return;
        }
        if (cam_age < 10) ++cam_age;
        else if (!cam_test(0x6f19270)) {
            cam_destroy(false);
            clear_mode(requested);
            return;
        }
    } else {
        uint64_t out[4];
        fx_native(0x6f1bc70, (uint64_t[]){0x19286a9, 0}, 2, out); /* FUN_0019e055 0x9e0b9 */
        cam = (uint64_t)(int64_t)(int32_t)out[0];
        if (!cam_test(0x6f18ac0)) { clear_mode(requested); return; }
        mode = requested;
        cam_age = 0;
        anchor = ped;
        height = g_cameraHeight;
        phase = 0.0f; /* v0.6 seeds from an internal entity direction; avoid dereferencing it. */
        cam_target(ped, mode == CAM_TOP ? (float)height : 0.5f, mode); /* 0xd3790: 0.5 */
        if (mode == CAM_TOP) top_rotate(0.0f);
        fx_native(0x6f18c30, (uint64_t[]){cam, 1}, 2, 0); /* FUN_0019e055 0x9e304 */
        fx_native(0x6f1a040, (uint64_t[]){1, 0, 0, 1, 0, 0}, 6, 0); /* 0x9e32f, 0xd3cc0 + zeroed slots */
    }

    bool ped_changed = ped.slot[0] != anchor.slot[0] || ped.slot[1] != anchor.slot[1];
    if (mode == CAM_TOP) {
        if (ped_changed || height != g_cameraHeight) {
            height = g_cameraHeight;
            cam_target(ped, (float)height, mode);
        }
        uint64_t out[4];
        fx_native(0x6f1a4d0, (uint64_t[]){2}, 1, out); /* FUN_0019e561 0x9e5e1: {2}, Vec3 */
        top_rotate(fx_vec3(out).z);
    } else {
        if (ped_changed) cam_target(ped, 0.5f, mode);
        orbit_position(at);
    }
    anchor = ped;
}

int camera_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    if (arg != 0) return 0;
    if (page == CAMERA_VIEW_PAGE && action == 59) {
        /* FUN_001ab7a9 0xabe31 -> 0x1622f0; reader 0x201e5..0x2020e writes 50. */
        g_cameraFov = 50;
    } else if (page == CAMERA_GRADING_PAGE && action == 69) {
        /* 0xabe87 -> 0x13ff74; reader 0x5118 copies .rodata defaults. */
        for (unsigned i = 0; i < sizeof grades / sizeof grades[0]; ++i)
            *grades[i].value = grades[i].neutral;
    } else return 0;
    ++g_valRev;
    return 1;
}

void camera_effects_tick(void)
{
    grading_tick();
    night_tick();
    shake_tick();
    scripted_camera_tick();
}
