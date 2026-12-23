#include "self_noclip.h"
#include "natives.h"
#include "globals.h"
#include "fx.h"
#include "pad.h"
#include "self_menu.h"
#include "abilities_more.h"

/* Bewegingsmodus zonder collisie (v0.6 p206: "No clip / No clip speed / Walk through walls").
 *
 * Alles hier is op de console gemeten (2026-12-12):
 *  - NATIVE_0xA3DF0FC3F6E71CA9 (0x6f753e0) zet de pedpositie met de slots
 *    {Slot0, Slot1, x|y, z|heading}; dezelfde aanroep die de teleport gebruikt. Een losse
 *    native_call met +1,0 m in y verplaatste de speler precies 1,0 m en het spel bleef leven.
 *    (Eerder stond hier de HASH als adres: dat sprong naar 0xa3df0fc3... en dat was de crash.)
 *  - SET_ENTITY_COMPLETELY_DISABLE_COLLISION 0x6f76c60 met {Entity, toggle, keepPhysics}:
 *    toggle 0 = collisie uit, toggle 1 = collisie aan. GET_ENTITY_COLLISION_DISABLED 0x6f6cb40
 *    gaf na toggle 0 een 1 en de ped zakte door het dek; na toggle 1 weer 0 en bleef hij staan.
 */

#define NC_SPEED_SLOW 2.0f
#define NC_SPEED_MAX 48.0f
#define NC_FAST 4.0f                                    /* L3 */
/* De tick van het menu loopt op de console 20 keer per seconde (gemeten: op "Max" 48 m/s
 * legde een druk van 1,5 s 24,8 m af met dt 1/60, dus 3x te langzaam; met deze dt klopt het).
 * Zonder deze schaal zou elke snelheid een factor 3 te laag uitkomen. */
#define NC_DT (1.0f / 20.0f)
/* Vliegsnelheid van Superman; de rij heeft geen snelheidskeuze, v0.6 ook niet. */
#define NC_FLIGHT_SPEED 12.0f

#define NC_NATIVE_SET_POS ((uintptr_t)NATIVE_0xA3DF0FC3F6E71CA9) /* 0x6f753e0, zie hierboven */
#define NC_NATIVE_COLLISION ((uintptr_t)0x6f76c60)      /* SET_ENTITY_COMPLETELY_DISABLE_COLLISION */
#define NC_NATIVE_COLL_GET ((uintptr_t)0x6f6cb40)       /* GET_ENTITY_COLLISION_DISABLED */
#define NC_NATIVE_HEADING ((uintptr_t)0x6f5eaf0)        /* GET_ENTITY_HEADING */

/* Padbits zoals de pad-hook ze doorgeeft (pad.c). */
#define NC_DPAD_UP 0x0010u
#define NC_DPAD_RIGHT 0x0020u
#define NC_DPAD_DOWN 0x0040u
#define NC_DPAD_LEFT 0x0080u
#define NC_L1 0x0400u
#define NC_R1 0x0800u
#define NC_CIRCLE 0x2000u
#define NC_CROSS 0x4000u
#define NC_L3 0x0002u

#ifdef SELF_NOCLIP_TEST
/* De hosttest kan geen spelhandler aanroepen en levert de heading zelf. */
float nc_test_heading(FxEntity ped);
#endif

static float nc_heading(FxEntity ped)
{
#ifdef SELF_NOCLIP_TEST
    return nc_test_heading(ped);
#else
    uint64_t arg[2] = {ped.slot[0], ped.slot[1]};
    NativeResult r = nat_result(NC_NATIVE_HEADING, arg, 2);
    return *(float*)&r.slot[0];
#endif
}

static int s_state;            /* 0 uit, 1 aan, -1 gevraagd zonder ped */
_Alignas(16) static FxEntity s_owner;
static int s_applied;          /* collisie staat uit en de beginpositie is bewaard */
static int s_mode;             /* 1 = no clip, 2 = superman (vrij vliegen), 3 = door muren lopen */
static NcVec s_pos;            /* eigen positie tijdens no clip; nooit opnieuw inlezen */
static float s_lock_z;         /* vloerhoogte waarop "walk through walls" de speler houdt */
static uint32_t s_reassert;    /* tick waarop we de collisie opnieuw uitzetten */

static float nc_wrap(float a)
{
    while (a > 3.14159265358979f) a -= 6.28318530717959f;
    while (a < -3.14159265358979f) a += 6.28318530717959f;
    return a;
}

/* Taylorreeks op het verkleinde bereik: ruim genoeg voor stappen van centimeters per tick.
 * Geen libm in het menu. */
static float nc_sin(float a)
{
    float a2;
    a = nc_wrap(a);
    a2 = a * a;
    return a * (1.0f - a2 * (1.0f / 6.0f - a2 * (1.0f / 120.0f - a2 / 5040.0f)));
}

static float nc_cos(float a)
{
    float a2;
    a = nc_wrap(a);
    a2 = a * a;
    return 1.0f - a2 * (0.5f - a2 * (1.0f / 24.0f - a2 / 720.0f));
}

int self_noclip_step(NcVec *p, float heading, int fwd, int back, int left, int right, int up, int down, int fast,
                     float speed, float dt)
{
    float step, ax, ay, az, len, dx, dy, fx, fy;
    if (!p || !(speed > 0.0f) || !(dt > 0.0f)) return 0;
    ax = (float)((fwd ? 1 : 0) - (back ? 1 : 0));
    ay = (float)((right ? 1 : 0) - (left ? 1 : 0));
    az = (float)((up ? 1 : 0) - (down ? 1 : 0));
    if (ax == 0.0f && ay == 0.0f && az == 0.0f) return 0;
    len = ax * ax + ay * ay;
    len = len > 0.0f ? (len > 1.0f ? 0.70710678f : 1.0f) : 1.0f;   /* diagonaal gaat niet sneller */
    step = speed * (fast ? NC_FAST : 1.0f) * dt;
    /* Spelheading: 0 wijst naar +Y, 90 naar +X. Vooruit is (sin h, cos h), rechts is (cos h, -sin h). */
    fx = nc_sin(heading);
    fy = nc_cos(heading);
    dx = (ax * fx + ay * fy) * step * len;
    dy = (ax * fy - ay * fx) * step * len;
    p->x += dx;
    p->y += dy;
    p->z += az * step;
    return 1;
}

/* 0..4 van de rij "No clip speed" naar m/s. */
static float nc_speed(void)
{
    switch (g_selfNoClipSpeed) {
    case 0: return NC_SPEED_SLOW;          /* Slow */
    case 1: return 6.0f;                   /* Normal */
    case 2: return 12.0f;                  /* Fast */
    case 3: return 24.0f;                  /* Very fast */
    default: return NC_SPEED_MAX;          /* Max */
    }
}

static void nc_collision(FxEntity ped, int on)
{
    uint64_t a[8] = {ped.slot[0], ped.slot[1], on ? 1 : 0, 0, 0, 0, 0, 0};
    fx_native(NC_NATIVE_COLLISION, a, 8, 0);
}

static void nc_set_pos(FxEntity ped, float x, float y, float z, float heading)
{
    /* tp_finish-patroon: u32[16] met slot0, slot1, x|y, z|heading. */
    uint64_t a[8] = {ped.slot[0], ped.slot[1], fx_xy(x, y), fx_xy(z, heading), 0, 0, 0, 0};
    fx_native(NC_NATIVE_SET_POS, a, 8, 0);
}

void self_noclip_tick(void)
{
    FxEntity ped;
    FxVec3 pos;
    NcVec p;
    float heading;
    uint32_t b;
    int noclip = g_selfNoClip != 0;
    /* Superman gebruikt hetzelfde bewezen pad als No clip: dezelfde positie-aanroep en
     * dezelfde collisie-uit. Alleen de bediening verschilt (L1/R1 omhoog en omlaag). */
    int superman = !noclip && g_selfSuperman != 0;
    int walls = !noclip && !superman && g_selfThroughWalls != 0;
    int mode = noclip ? 1 : superman ? 2 : walls ? 3 : 0;
    if (!mode && !s_applied) { s_state = 0; return; }
    if (!fx_player(&ped)) { s_state = -1; return; }
    if (superman) {
        /* v0.6 0x3f9f9/0x3feb3: alleen te voet. Dit blijft de No clip-
         * variant, niet de pose/Jetpack-implementatie uit de referentie. */
        uint64_t args[] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0};
        fx_native(NATIVE_GET_VEHICLE_PED_IS_IN, args, 3, out);
        if (out[0]) mode = 0;
    }
    int same = ped.slot[0] == s_owner.slot[0] && ped.slot[1] == s_owner.slot[1];
    if (s_applied && (!same || mode != s_mode)) {
        /* Alleen de eigenaar herstellen; gebruik nooit de nieuwe ped als vervanger. */
        if (same || fx_entity_from_handle(s_owner.slot)) nc_collision(s_owner, 1);
        s_applied = 0;
    }
    if (!mode) { s_state = 0; return; }
    if (!s_applied) {
        if (!fx_coords(ped, &pos)) { s_state = -1; return; }
        s_pos.x = pos.x; s_pos.y = pos.y; s_pos.z = pos.z;
        s_lock_z = pos.z;
        nc_collision(ped, 0);
        s_owner = ped;
        s_mode = mode;
        s_applied = 1;
        s_reassert = (uint32_t)g_frame + 30;
        s_state = 1;
    }

    b = g_padButtons;
    heading = nc_heading(ped);

    if (noclip || superman) {
        p = s_pos;
        /* Invoer alleen als het menu dicht is: anders kaapt de D-pad de menunavigatie. */
        if (!g_open && !g_ui_active) {
            /* Superman: R1 omhoog en L1 omlaag (zoals het label zegt), verder dezelfde
             * knoppen als No clip; de snelheid is die van de vlucht, niet de rij. */
            int up = superman ? ((b & NC_R1) != 0) : ((b & NC_R1) != 0 || (b & NC_CROSS) != 0);
            int down = superman ? ((b & NC_L1) != 0) : ((b & NC_L1) != 0 || (b & NC_CIRCLE) != 0);
            (void)self_noclip_step(&p, heading,
                                   (b & NC_DPAD_UP) != 0, (b & NC_DPAD_DOWN) != 0,
                                   (b & NC_DPAD_LEFT) != 0, (b & NC_DPAD_RIGHT) != 0,
                                   up, down, (b & NC_L3) != 0,
                                   superman ? NC_FLIGHT_SPEED : nc_speed(), NC_DT);
        }
        s_pos = p;
        nc_set_pos(ped, p.x, p.y, p.z, heading);
    } else {
        /* Door muren lopen: de game laat de ped zelf lopen, wij zetten alleen de collisie uit en
         * houden de voet op de hoogte waarop de modus aanging, zodat hij niet door de vloer zakt. */
        if (!fx_coords(ped, &pos)) { s_state = -1; return; }
        nc_set_pos(ped, pos.x, pos.y, s_lock_z, heading);
        if ((int32_t)((uint32_t)g_frame - s_reassert) >= 0) {
            nc_collision(ped, 0);
            s_reassert = (uint32_t)g_frame + 30;
        }
    }
}

int self_noclip_state(void) { return s_state; }

/* Superman pose (v0.6 Abilities row "Superman (R1 up, L1 down, L3 fast)"): FUN_0019a193 (.text 0x9a193),
 * transcribed in abilities_more.c as am_superman_pose. v0.6 plays the flying clip next to its flight
 * block (the 0x3feb3 gate it shares with Jetpack). This port flies the row through the fallback above
 * (position and collision, the console-measured No clip natives); this tick couples the pose to that
 * same path so the row is one flight path with its pose, as the test plan asks. The frame word v0.6's
 * flight code counts (0x1823a8) is a local counter, zeroed on entry. The pose is released on the ped it
 * was applied to and never on a replacement; the v0.6 flight block itself (gravity latch, probe and
 * placement of self_air.c) is not used here. Once per script tick, after self_noclip_tick(). */
static AmSuper s_pose;
static _Alignas(16) FxEntity s_pose_owner;
static int s_pose_on;

void self_superman_pose_tick(void)
{
    int flying = s_state == 1 && s_mode == 2;
    int same = s_pose_owner.slot[0] == s_owner.slot[0] && s_pose_owner.slot[1] == s_owner.slot[1];
    if (s_pose_on && (!flying || !same)) {
        am_superman_pose(&s_pose, s_pose_owner, 0); /* 0x9a272..0x9a2c5: clear tasks (on foot), release the dict */
        s_pose_on = 0;
    }
    if (!flying) return;
    if (!s_pose_on) {
        s_pose_on = 1;
        s_pose_owner = s_owner;
        s_pose.frames = 0;
    }
    ++s_pose.frames;
    am_superman_pose(&s_pose, s_pose_owner, 1);
}

#ifdef SELF_NOCLIP_TEST
int self_superman_pose_state(void) { return s_pose.state; }
#endif
