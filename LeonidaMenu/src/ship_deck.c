#include "ship_deck.h"
#include "spooner_spawn.h"
#include "fx.h"
#include "globals.h"
#include "tables.h"
#include "runtime.h"
#include "spooner_effects.h"
#include "ship_vehicle.h"
#include <stdint.h>

extern uint8_t ol_scratch[0x400];
extern uint32_t g_padButtons;
extern int32_t g_flatdeckHelm;   /* menu p124/1 (menu_vehx.c): 1 = verzoek, 0 = uit */

#define DECK_OFF 0x300u
#define DECK_MAGIC 0x314b4544u     /* "DEK1" */
#define DECK_MAX 32
#define DECK_ARM 0x5ca9deefu
#define NATIVE_MOVE_OBJECT ((uintptr_t)0x6f69ae0u)   /* TSV 2170: [H, H, XY(x,y), F(z), 1, 0, 0, 0] */
#define PAD_UP 0x10u
#define PAD_RIGHT 0x20u
#define PAD_DOWN 0x40u
#define PAD_LEFT 0x80u

typedef struct { volatile uint32_t magic, op; volatile int32_t result; uint32_t pad;
                 float x, y, z, dx, dy; uint64_t h[2]; } DeckReq;

/* Het dek is de groep objecten die wij zelf hebben neergezet (de roster van de Spooner, waar de
 * kaartlader ook in adopteert). Bij de start lezen we van elk blok de beginstand; daarna schuift de
 * hele groep met dezelfde delta en krijgt de speler die delta ook, via tp_finish (de werkende
 * teleportroute). Zo hoeft er geen enkel handle van buitenaf te komen. */
static int s_warpVeh;
static uint64_t s_lastVeh[2];
static uint64_t s_wantModel;
static uint64_t s_driveH[2];
static int s_follow; static float s_fx, s_fy;
static int s_verify;
static uint64_t s_tryH[2];
static uint64_t s_skipH[8][2]; static int s_skipN;
static int s_scan; static uint32_t s_si; static float s_sbest; static uint64_t s_sbestH[2];
static uint32_t s_scount; static float s_sradius;
static uint32_t s_scanArm, s_verifyArm, s_followArm;
static float s_px, s_py, s_pz; static int s_pcTick;
static int s_tries, s_wait;

static struct {
    int n;
    FxEntity e[DECK_MAX];
    float bx[DECK_MAX], by[DECK_MAX], bz[DECK_MAX];
    float dx, dy, fx, fy, cx, cy, top;
    float driveSpeed; int driveTicks;
    int active;
} s_deck;

static void apply_group(float dx, float dy)
{
    int i;
    for (i = 0; i < s_deck.n; ++i) {
        uint64_t a[8];
        a[0] = s_deck.e[i].slot[0]; a[1] = s_deck.e[i].slot[1];
        a[2] = fx_xy(s_deck.bx[i] + dx, s_deck.by[i] + dy);
        a[3] = fx_float(s_deck.bz[i]);
        a[4] = 1; a[5] = 0; a[6] = 0; a[7] = 0;
        fx_native(NATIVE_MOVE_OBJECT, a, 8, 0);
    }
}

/* De speler staat op het dek als hij horizontaal binnen de plaat valt en niet meer dan 2,5 m boven
 * de dekhoogte hangt. Alleen dan verplaatsen we hem mee; anders blijft hij staan. */
static int carry_player(float dx, float dy)
{
    FxEntity pe;
    FxVec3 pc;
    float ddx, ddy;
    if (!fx_player(&pe) || !fx_coords(pe, &pc)) return 0;
    ddx = pc.x - s_deck.cx;
    ddy = pc.y - s_deck.cy;
    if (ddx * ddx + ddy * ddy > 64.0f) return 0;          /* 8 m rond het dekcentrum */
    if (pc.z < s_deck.top - 1.5f || pc.z > s_deck.top + 2.5f) return 0;
    {
        uint64_t h[2];
        h[0] = pe.slot[0]; h[1] = pe.slot[1];
        g_tp.heading = 0.0f;
        tp_finish(pc.x + dx, pc.y + dy, pc.z, h, 0);
    }
    return 1;
}

static int deck_start(void)
{
    int i, n = 0;
    float sx = 0.0f, sy = 0.0f, top = -1e9f;
    FxEntity e, pe;
    FxVec3 pc;
    int have_player = fx_player(&pe) && fx_coords(pe, &pc);
    for (i = 0; i < DECK_MAX && spooner_effects_entry(i, &e); ++i) {
        FxVec3 c;
        if (!fx_coords(e, &c)) continue;
        /* alleen blokken rond de speler: het dek is de plaat waar hij bij staat, niet elke proefplaat */
        if (have_player) {
            float ddx = c.x - pc.x, ddy = c.y - pc.y;
            if (ddx * ddx + ddy * ddy > 225.0f) continue;      /* 15 m */
        }
        s_deck.e[n] = e;
        s_deck.bx[n] = c.x; s_deck.by[n] = c.y; s_deck.bz[n] = c.z;
        if (c.z > top) top = c.z;
        sx += c.x; sy += c.y;
        ++n;
    }
    if (!n) return 0;
    s_deck.n = n;
    s_deck.cx = sx / (float)n;
    s_deck.cy = sy / (float)n;
    s_deck.top = top + 2.0f;      /* bovenkant van een blok: pivot + 2,0 m (gemeten op de console) */
    s_deck.dx = s_deck.dy = 0.0f;
    s_deck.fx = 0.0f; s_deck.fy = 1.0f;
    s_deck.active = 1;
    return n;
}


/* Graden zonder libm: Taylor tot x^11 na vouwen naar [-90,90], fout < 1e-7. */
static float sin_deg(float d)
{
    while (d >= 360.0f) d -= 360.0f;
    while (d < 0.0f) d += 360.0f;
    if (d > 180.0f) d -= 360.0f;
    if (d > 90.0f) d = 180.0f - d;
    if (d < -90.0f) d = -180.0f - d;
    {
        float x = d * 0.017453292f, t = x * x;
        return x * (1.0f + t * (-1.0f/6.0f + t * (1.0f/120.0f + t * (-1.0f/5040.0f +
                     t * (1.0f/362880.0f - t/39916800.0f)))));
    }
}

/* Bootbesturing op een echt voertuig: dpad omhoog gas, omlaag achteruit, links/rechts koers.
 * Water, drijving en botsingen blijven van het spel; wij zetten alleen koers en snelheid. */
static struct { int active; float heading, speed; } s_boat;
static float s_boatSpeed; static int s_boatTicks; static float s_boatHeading;

static void boat_tick(void)
{
    FxEntity pe, veh;
    FxVec3 pos;
    uint64_t out[4] = {0, 0, 0, 0};
    const float dt = 0.02f;
    float target, vx, vy;
    if (s_boatTicks > 0) {
        FxEntity pv; uint64_t q[4] = {0,0,0,0};
        if (!fx_player(&pe)) return;
        { uint64_t a2[3] = {pe.slot[0], pe.slot[1], 0}; fx_native(0x6eeeb50u, a2, 3, q); }
        pv.slot[0] = q[0]; pv.slot[1] = q[1];
        if (!fx_valid(pv) && (s_driveH[0] | s_driveH[1])) { pv.slot[0] = s_driveH[0]; pv.slot[1] = s_driveH[1]; }
        if (!fx_valid(pv)) { s_boatTicks = 0; return; }
        {
            float vx = sin_deg(s_boatHeading) * s_boatSpeed;
            float vy = sin_deg(s_boatHeading + 90.0f) * s_boatSpeed;
            uint64_t a4[4]; a4[0]=pv.slot[0]; a4[1]=pv.slot[1]; a4[2]=fx_xy(vx,vy); a4[3]=fx_float(0.0f);
            fx_native((uintptr_t)0x6f61490u, a4, 4, 0);   /* alleen SET_ENTITY_VELOCITY: dat pad is op 16:13 bewezen */
        }
        --s_boatTicks;
        return;
    }
    if (!s_boat.active) return;
    if (!fx_player(&pe)) return;
    {
        uint64_t a[3] = {pe.slot[0], pe.slot[1], 0};
        fx_native(0x6eeeb50u, a, 3, out);        /* GET_VEHICLE_PED_IS_IN */
    }
    veh.slot[0] = out[0]; veh.slot[1] = out[1];
    if (!fx_valid(veh) || !fx_coords(veh, &pos)) { s_boat.active = 0; return; }
    target = (g_padButtons & PAD_UP) ? 2.0f : ((g_padButtons & PAD_DOWN) ? -1.0f : 0.0f);
    if (s_boat.speed < target) { s_boat.speed += 1.0f * dt; if (s_boat.speed > target) s_boat.speed = target; }
    else if (s_boat.speed > target) { s_boat.speed -= 2.0f * dt; if (s_boat.speed < target) s_boat.speed = target; }
    if (g_padButtons & PAD_LEFT)  s_boat.heading -= 12.0f * dt;
    if (g_padButtons & PAD_RIGHT) s_boat.heading += 12.0f * dt;
    while (s_boat.heading >= 360.0f) s_boat.heading -= 360.0f;
    while (s_boat.heading < 0.0f) s_boat.heading += 360.0f;
    {
        /* SET_ENTITY_HEADING heeft twee slots; de hoek gaat als float-slot mee */
        uint64_t a[3];
        a[0] = veh.slot[0]; a[1] = veh.slot[1]; a[2] = fx_float(s_boat.heading);
        fx_native((uintptr_t)0x6f5fa60u, a, 3, 0);
    }
    vx = sin_deg(s_boat.heading) * s_boat.speed;
    vy = sin_deg(s_boat.heading + 90.0f) * s_boat.speed;
    {
        uint64_t a[4];
        a[0] = veh.slot[0]; a[1] = veh.slot[1];
        a[2] = fx_xy(vx, vy); a[3] = fx_float(0.0f);
        fx_native((uintptr_t)0x6f61490u, a, 4, 0);   /* SET_ENTITY_VELOCITY */
    }
}

static int s_poolActive, s_poolI;
static float s_poolBest;
static uint64_t s_poolH[2];

static void pool_step(void)
{
    if (!s_poolActive) return;
    {
        uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
        uint8_t* entries;
        uint32_t stride, count;
        uint32_t* flags;
        FxEntity pe;
        uint64_t pa[3];
        NativeVector3 pp;
        if (!pool || !fx_player(&pe)) { s_poolActive = 0; return; }
        entries = *(uint8_t**)pool;
        stride = *(uint32_t*)(pool + 8);
        count = *(uint32_t*)(pool + 0xc);
        flags = *(uint32_t**)(pool + 0x20);
        if (!entries || !flags || stride < 8 || stride > 0x4000 || !count || count > 0x1000) { s_poolActive = 0; return; }
        pa[0] = pe.slot[0]; pa[1] = pe.slot[1]; pa[2] = 0;
        pp = nat_vec3(NATIVE_GET_ENTITY_COORDS, pa, 3);
        {
            extern uint8_t ol_scratch[0x400];
            volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3c0);
            d[0] = count; d[1] = stride; d[2] = 0; d[3] = 0;
        }
        {
            uint32_t stop = s_poolI + 40u;
            if (stop > count) stop = count;
            for (; s_poolI < stop; ++s_poolI) {
                uint8_t* veh;
                uint64_t h[4] = { 0, 0, 0, 0 };
                uint64_t ca[3];
                NativeVector3 cp;
                float dx, dy, dz, d2;
                /* Filter op het info-pointer-veld: dat is gevuld voor bezette slots en leeg voor vrije.
                 * De flags-array geeft in deze build nul bezette slots en de modelhashes in de tabel
                 * komen niet overeen met de live waarden, dus model-matching werkt hier niet. */
                (void)flags;
                veh = entries + (uint64_t)s_poolI * (uint64_t)stride;
                {
                    uint64_t info = *(uint64_t*)(veh + 0x20);
                    extern uint8_t ol_scratch[0x400];
                    volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3c0);
                    if (info >= 0x10000ull && info <= 0x7fffffff0000ull && !(info & 7ull)) ++d[2];
                    if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) continue;
                }
                ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)veh, h, 2);
                if (!(h[0] | h[1])) continue;
                { extern uint8_t ol_scratch[0x400];
                  volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3c0); ++d[3]; }
                ca[0] = h[0]; ca[1] = h[1]; ca[2] = 0;
                cp = nat_vec3(NATIVE_GET_ENTITY_COORDS, ca, 3);
                dx = cp.x - pp.x; dy = cp.y - pp.y; dz = cp.z - pp.z;
                d2 = dx * dx + dy * dy + dz * dz;
                if (d2 < s_poolBest) { s_poolBest = d2; s_poolH[0] = h[0]; s_poolH[1] = h[1]; }
            }
            if (s_poolI < count) return;   /* volgende tick verder */
        }
        s_poolActive = 0;
        if (s_poolH[0] | s_poolH[1]) {
            uint64_t a4[4];
            a4[0] = pe.slot[0]; a4[1] = pe.slot[1]; a4[2] = s_poolH[0]; a4[3] = s_poolH[1];
            fx_native((uintptr_t)0x6ef1830u, a4, 4, 0);   /* SET_PED_INTO_VEHICLE */
        }
    }
}

static int veh_table_index(uint64_t model)
{
    int i;
    if (!model) return -1;
    for (i = 0; i < 327; ++i) {
        uint64_t m = (uint64_t)kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32);
        if (m == model) return i;
    }
    return -1;
}

static void scan_tick(void)
{
    uint8_t* pool;
    volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3b0);
    if (s_scanArm != DECK_ARM) return;
    if (!s_scan) return;
    pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
    if (!pool) { s_scan = 0; return; }
    {
        uint8_t* e = *(uint8_t**)pool;
        uint32_t st = *(uint32_t*)(pool + 8);
        uint32_t n = *(uint32_t*)(pool + 0xc);
        if (!e || st < 16 || st > 0x4000 || !n || n > 0x1000) { s_scan = 0; return; }
        s_scount = n;
        {
            uint32_t step = 0;
            while (s_si < n && step < 2) {
                uint8_t* v = e + (uint64_t)s_si * (uint64_t)st;
                uint64_t info = *(uint64_t*)(v + 0x20);
                uint64_t h[4] = { 0, 0, 0, 0 };
                ++s_si; ++step;
                if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) continue;
                ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)v, h, 2);
                if (!(h[0] | h[1])) continue;
                {
                    int sk = 0, sj;
                    for (sj = 0; sj < s_skipN; ++sj)
                        if (s_skipH[sj][0] == h[0] && s_skipH[sj][1] == h[1]) { sk = 1; break; }
                    if (sk) continue;
                }
                {
                    FxEntity pe;
                    uint64_t ca[3] = { h[0], h[1], 1 };
                    NativeVector3 cp;
                    if (!fx_player(&pe)) continue;
                    if ((s_pcTick-- <= 0)) {
                        uint64_t pa[3] = { pe.slot[0], pe.slot[1], 1 };
                        NativeVector3 pp = nat_vec3(NATIVE_GET_ENTITY_COORDS, pa, 3);
                        s_px = pp.x; s_py = pp.y; s_pz = pp.z; s_pcTick = 10;
                    }
                    cp = nat_vec3(NATIVE_GET_ENTITY_COORDS, ca, 3);
                    {
                        float dx = cp.x - s_px, dy = cp.y - s_py, dz = cp.z - s_pz;
                        float dd = dx * dx + dy * dy + dz * dz;
                        if (dd < s_sbest) { s_sbest = dd; s_sbestH[0] = h[0]; s_sbestH[1] = h[1]; }
                    }
                }
                break;      /* één coördinaatpaar per tick */
            }
        }
        d[0] = s_si; d[1] = n;
        d[2] = (uint32_t)((s_sbestH[0] | s_sbestH[1]) ? 1u : 0u);
        d[3] = (uint32_t)(s_sbest > 1e8f ? 0xffffffffu : (uint32_t)s_sbest);
        if (s_si >= n) {
            s_scan = 0;
            if (s_sbestH[0] | s_sbestH[1]) {
                FxEntity pe;
                if (fx_player(&pe)) {
                    uint64_t a4[4];
                    a4[0] = pe.slot[0]; a4[1] = pe.slot[1]; a4[2] = s_sbestH[0]; a4[3] = s_sbestH[1];
                    fx_native((uintptr_t)0x6ef1830u, a4, 4, 0);
                    s_driveH[0] = s_sbestH[0]; s_driveH[1] = s_sbestH[1];
                    s_tryH[0] = s_sbestH[0]; s_tryH[1] = s_sbestH[1];
                    *(volatile uint32_t*)(void*)(ol_scratch + 0x3f0) = 0;
                    s_verify = 40;
                }
            } else {
                *(volatile uint32_t*)(void*)(ol_scratch + 0x3f0) = 0xffffffffu;
            }
        }
    }
}

static void verify_tick(void)
{
    FxEntity pe;
    uint64_t out[4] = { 0, 0, 0, 0 };
    volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3f0);
    if (s_verifyArm != DECK_ARM || s_verify <= 0) return;
    if (fx_player(&pe)) {
        uint64_t a[3] = { pe.slot[0], pe.slot[1], 0 };
        fx_native(0x6eeeb50u, a, 3, out);
        if (out[0] | out[1]) { d[0] = 1; s_verify = 0; s_skipN = 0; return; }
    }
    if (--s_verify == 0) {
        d[0] = 0xffffffffu;      /* -1: warp verstuurd maar niet gelukt */
        if ((s_tryH[0] | s_tryH[1]) && s_skipN < 8) {
            s_skipH[s_skipN][0] = s_tryH[0];
            s_skipH[s_skipN][1] = s_tryH[1];
            ++s_skipN;
        }
    }
}

static uint64_t s_objH[2], s_objH2[2];
static float s_objOff[3], s_objOff2[3];
static int s_objOn, s_objOn2;
static uint64_t s_vehH[2];
static uint64_t s_vehEntry;
static uint32_t s_dbgN;

static int veh_entry_coords(uint64_t entry, float* out)
{
    uint64_t info = *(uint64_t*)((uintptr_t)entry + 0x20);
    float lx, ly, lz;
    int16_t sx, sy;
    if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) return 0;
    lx = *(float*)((uintptr_t)entry + 0x70);
    ly = *(float*)((uintptr_t)entry + 0x74);
    lz = *(float*)((uintptr_t)entry + 0x78);
    sx = *(int16_t*)((uintptr_t)entry + 0x7c);
    sy = *(int16_t*)((uintptr_t)entry + 0x7e);
    if (lx > 40.0f || lx < -40.0f || ly > 40.0f || ly < -40.0f) return 0;
    if (lz < -200.0f || lz > 900.0f) return 0;
    out[0] = (float)sx * 32.0f + lx;
    out[1] = (float)sy * 32.0f + ly;
    out[2] = lz;
    return 1;
}

static void obj_place(const uint64_t* h, const float* off, float bx, float by, float bz)
{
    uint64_t a[9];
    a[0] = h[0]; a[1] = h[1];
    a[2] = fx_xy(bx + off[0], by + off[1]);
    a[3] = fx_float(bz + off[2]);
    a[4] = 1; a[5] = 0; a[6] = 0; a[7] = 0;
    a[8] = fx_float(5.0f);
    fx_native((uintptr_t)0x6f5e540u, a, 9, 0);   /* SET_ENTITY_COORDS */
}

/* Plaatst de gevolgde objecten op het voertuig van de speler (of op de ped als er geen
 * voertuig is). Zo vaart het scheepsmodel mee en blijft het platform op dekhoogte. */
static void obj_follow_tick(void)
{
    FxEntity pe;
    uint64_t v[4] = { 0, 0, 0, 0 };
    NativeVector3 c;
    if (!s_objOn && !s_objOn2) return;
    if (!fx_player(&pe)) return;
    {
        uint64_t pa[3] = { pe.slot[0], pe.slot[1], 0 };
        fx_native((uintptr_t)0x6eeeb50u, pa, 3, v);   /* GET_VEHICLE_PED_IS_IN */
    }
    if (v[0] | v[1]) { s_vehH[0] = v[1]; s_vehH[1] = v[0]; }
    {
        uint64_t ca[3] = { pe.slot[0], pe.slot[1], 1 };
        c = nat_vec3(0x6f5d2e0u, ca, 3);   /* ped-coordinaten: de betrouwbare route */
    }
    if (0) {
        uint64_t ca[3] = { pe.slot[0], pe.slot[1], 1 };
        c = nat_vec3(0x6f5d2e0u, ca, 3);
    }
    {
        extern uint8_t ol_scratch[0x400];
        volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3c0);
        d[0] = ++s_dbgN;
        d[1] = (uint32_t)(int32_t)c.x;
        d[2] = (uint32_t)(int32_t)c.y;
        d[3] = (uint32_t)(int32_t)c.z;
    }
    if (s_objOn) obj_place(s_objH, s_objOff, c.x, c.y, c.z);
    if (s_objOn2) obj_place(s_objH2, s_objOff2, c.x, c.y, c.z);
}

static void follow_tick(void)
{
    NativeVector3 c;
    uint64_t ca[3];
    if (s_followArm != DECK_ARM || !s_follow || !(s_driveH[0] | s_driveH[1]) || !s_deck.active) return;
    ca[0] = s_driveH[0]; ca[1] = s_driveH[1]; ca[2] = 1;
    c = nat_vec3(NATIVE_GET_ENTITY_COORDS, ca, 3);
    if (s_fx == 0.0f && s_fy == 0.0f) { s_fx = c.x; s_fy = c.y; return; }
    {
        float dx = c.x - s_fx, dy = c.y - s_fy;
        float d2 = dx * dx + dy * dy;
        if (d2 > 0.0001f && d2 < 400.0f) {
            apply_group(dx, dy);
            carry_player(dx, dy);
            s_fx = c.x; s_fy = c.y;
        }
    }
}

/* Vloerzone: een gedraaide rechthoek (midden, halve lengte/breedte, yaw als cos/sin) met een
 * vloerhoogte. Zolang de speler erbinnen is houdt de tick een dragend object recht onder zijn
 * voeten (MOVE_OBJECT neemt de botsing mee), geklemd binnen de zone. Zo is het hele bereik hard,
 * zonder naden en zonder dat er per vierkante meter iets geplaatst wordt. */
/* Vloerzone: gedraaide rechthoek met een vloerhoogte, gevuld met een raster van cellen. Vier
 * bevroren dragers (uit de Spooner-roster, zelfde yaw als de zone) bezetten elk de cellen van hun
 * eigen pariteit. De tick houdt de 2x2 cellen rond de speler bezet. De drager waar de speler op
 * staat verspringt nooit: een verschoven drager neemt de speler mee, en dat gaf een op hol
 * geslagen lus toen een enkele drager de speler achterna ging. */
static struct { int on; float cx, cy, fz, hx, hy, cs, sn, pivot, gx, gy; uint64_t h[4][2];
                int ci[4], cj[4], placed[4]; uint32_t n, in, mv; float vx, vy; int vticks, force; float yaw, spd, tgt, rate; int nav; uint64_t hull[2]; float hox, hoy, hoz, hyaw; int strip, stripPlaced, stripNoRot; float stripGap, hsign; uint64_t sh[8][2]; } s_zone;

/* SET_ENTITY_ROTATION 0x6f61090: [H, H, XY(pitch,roll), F(yaw), order 2, 1] */
static void zone_rot(const uint64_t* h, float yawdeg)
{
    uint64_t a[6];
    /* de native rekent in radialen (gemeten: 90 gaf 2,04 terug = 90 rad mod 2pi) */
    a[0] = h[0]; a[1] = h[1]; a[2] = fx_xy(0.0f, 0.0f); a[3] = fx_float(yawdeg * 0.01745329252f); a[4] = 2; a[5] = 1;
    fx_native((uintptr_t)0x6f61090u, a, 6, 0);
}

static void zone_hull(void)
{
    uint64_t a[8];
    if (!(s_zone.hull[0] | s_zone.hull[1])) return;
    a[0] = s_zone.hull[0]; a[1] = s_zone.hull[1];
    a[2] = fx_xy(s_zone.cx + s_zone.hox * s_zone.cs - s_zone.hoy * s_zone.sn,
                 s_zone.cy + s_zone.hox * s_zone.sn + s_zone.hoy * s_zone.cs);
    a[3] = fx_float(s_zone.hoz);
    a[4] = 1; a[5] = 0; a[6] = 0; a[7] = 0;
    fx_native(NATIVE_MOVE_OBJECT, a, 8, 0);
    zone_rot(s_zone.hull, (s_zone.hsign < 0.0f ? -s_zone.yaw : s_zone.yaw) + s_zone.hyaw);
}

/* Strook: N botsvloeren op een rij langs lokale X, vast ten opzichte van het schip. Een bound
 * droeg in de meting niet verder dan ongeveer 24 m van zijn pivot, dus het dek is een rij tegels. */
static void zone_strip(void)
{
    for (int k = 0; k < s_zone.strip; ++k) {
        float lx = ((float)k - (float)(s_zone.strip - 1) * 0.5f) * s_zone.stripGap;
        uint64_t a[8];
        a[0] = s_zone.sh[k][0]; a[1] = s_zone.sh[k][1];
        a[2] = fx_xy(s_zone.cx + lx * s_zone.cs, s_zone.cy + lx * s_zone.sn);
        a[3] = fx_float(s_zone.fz - s_zone.pivot);
        a[4] = 1; a[5] = 0; a[6] = 0; a[7] = 0;
        fx_native(NATIVE_MOVE_OBJECT, a, 8, 0);
        /* een tegel roteren smijt een speler die niet op de pivot staat over het dek (gemeten);
         * met stripNoRot blijven de tegels as-gericht en dragen ze alleen door verplaatsing */
        if (!s_zone.stripNoRot) zone_rot(s_zone.sh[k], s_zone.yaw);
    }
    s_zone.stripPlaced = 1; s_zone.mv += (uint32_t)s_zone.strip;
}

static int zone_round(float v) { return (int)(v + (v >= 0.0f ? 0.5f : -0.5f)); }

static void zone_cell(int i, int j)
{
    int k = (((i % 2) + 2) % 2) | ((((j % 2) + 2) % 2) << 1);
    float lx = (float)i * s_zone.gx, ly = (float)j * s_zone.gy;
    uint64_t a[8];
    if (lx > s_zone.hx - s_zone.gx * 0.5f || lx < -(s_zone.hx - s_zone.gx * 0.5f)) return;
    if (ly > s_zone.hy - s_zone.gy * 0.5f || ly < -(s_zone.hy - s_zone.gy * 0.5f)) return;
    if (!(s_zone.h[k][0] | s_zone.h[k][1])) return;
    if (!s_zone.force && s_zone.placed[k] && s_zone.ci[k] == i && s_zone.cj[k] == j) return;
    a[0] = s_zone.h[k][0]; a[1] = s_zone.h[k][1];
    a[2] = fx_xy(s_zone.cx + lx * s_zone.cs - ly * s_zone.sn, s_zone.cy + lx * s_zone.sn + ly * s_zone.cs);
    a[3] = fx_float(s_zone.fz - s_zone.pivot);
    a[4] = 1; a[5] = 0; a[6] = 0; a[7] = 0;
    fx_native(NATIVE_MOVE_OBJECT, a, 8, 0);
    if (s_zone.nav) zone_rot(s_zone.h[k], s_zone.yaw);
    s_zone.ci[k] = i; s_zone.cj[k] = j; s_zone.placed[k] = 1; ++s_zone.mv;
}

static void zone_tick(void)
{
    FxEntity pe;
    NativeVector3 c;
    float rx, ry, lx, ly;
    int ci, cj, si, sj;
    extern uint8_t ol_scratch[0x400];
    volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3e0);
    if (!s_zone.on) return;
    if (!fx_player(&pe)) return;
    {
        uint64_t ca[3] = { pe.slot[0], pe.slot[1], 1 };
        c = nat_vec3(0x6f5d2e0u, ca, 3);
    }
    d[0] = ++s_zone.n;
    /* varende zone: het midden schuift per tick; de vier dragers gaan elke tick mee */
    s_zone.force = 0;
    if (s_zone.vticks > 0 && s_zone.nav) {
        /* autopilot: draai met hooguit `rate` graden per tick naar de doelkoers, vaar langs lokale +X */
        float df = s_zone.tgt - s_zone.yaw, w, cw, sw, nc, ns, nn;
        while (df > 180.0f) df -= 360.0f;
        while (df < -180.0f) df += 360.0f;
        if (df > s_zone.rate) df = s_zone.rate;
        if (df < -s_zone.rate) df = -s_zone.rate;
        s_zone.yaw += df;
        w = df * 0.01745329f; sw = w - w * w * w / 6.0f; cw = 1.0f - w * w * 0.5f + w * w * w * w / 24.0f;
        nc = s_zone.cs * cw - s_zone.sn * sw; ns = s_zone.sn * cw + s_zone.cs * sw;
        nn = (3.0f - (nc * nc + ns * ns)) * 0.5f;
        s_zone.cs = nc * nn; s_zone.sn = ns * nn;
        s_zone.cx += s_zone.spd * s_zone.cs; s_zone.cy += s_zone.spd * s_zone.sn;
        --s_zone.vticks; s_zone.force = 1;
        zone_hull();
    } else if (s_zone.vticks > 0) {
        s_zone.cx += s_zone.vx; s_zone.cy += s_zone.vy;
        --s_zone.vticks; s_zone.force = 1;
    }
    {
        volatile float* zy = (volatile float*)(void*)(ol_scratch + 0x3d0);
        zy[0] = s_zone.yaw; zy[1] = s_zone.cs; zy[2] = s_zone.sn;
    }
    if (s_zone.strip > 0) {
        if (s_zone.force || !s_zone.stripPlaced) zone_strip();
        {
            volatile float* zf = (volatile float*)(void*)(ol_scratch + 0x3ec);
            zf[0] = s_zone.cx; zf[1] = s_zone.cy; zf[2] = c.x; zf[3] = c.y; zf[4] = c.z;
        }
        d[2] = s_zone.mv;
        return;
    }
    {
        volatile float* zf = (volatile float*)(void*)(ol_scratch + 0x3ec);
        zf[0] = s_zone.cx; zf[1] = s_zone.cy; zf[2] = c.x; zf[3] = c.y; zf[4] = c.z;
    }
    rx = c.x - s_zone.cx; ry = c.y - s_zone.cy;
    lx = rx * s_zone.cs + ry * s_zone.sn;
    ly = -rx * s_zone.sn + ry * s_zone.cs;
    if (lx > s_zone.hx || lx < -s_zone.hx || ly > s_zone.hy || ly < -s_zone.hy) return;
    if (c.z < s_zone.fz - 3.0f || c.z > s_zone.fz + 6.0f) return;
    d[1] = ++s_zone.in;
    ci = zone_round(lx / s_zone.gx); cj = zone_round(ly / s_zone.gy);
    si = (lx - (float)ci * s_zone.gx >= 0.0f) ? 1 : -1;
    sj = (ly - (float)cj * s_zone.gy >= 0.0f) ? 1 : -1;
    zone_cell(ci, cj);
    zone_cell(ci + si, cj);
    zone_cell(ci, cj + sj);
    zone_cell(ci + si, cj + sj);
    d[2] = s_zone.mv;
}

/* Botsvloer: de bound van het laatst gespawnde objectmodel oprekken tot hx x hy (halve maten).
 * Ketting: entity+0x28 = physics-instance, +0x08 = fragType, +0xc8 = samengestelde bound.
 * De bound is gedeeld per model; hx <= 0 zet de bewaarde oorspronkelijke waarden terug. */
static struct { uintptr_t comp, frag, info; int n, saved; float bvh[20], compv[12], fragv[12], infov[12], kid[16][12]; uint8_t wide[16]; } s_bf;

static int bf_ptr(uintptr_t v) { return v >= 0x10000u && v < 0x800000000000ull && !(v & 7u); }

static int bound_floor(float hx, float hy)
{
    uint32_t id = spooner_spawn_object_id();
    uintptr_t ent = id ? spooner_spawn_resolve(id) : 0, inst, frag, comp, info, kids, bvh;
    float *f, rad;
    int n;
    if (hx <= 0.0f) {
        if (!s_bf.saved) return -3;
        f = (float*)(void*)(*(uintptr_t*)(void*)(s_bf.comp + 0xa0));
        for (int i = 0; i < 20; ++i) f[i] = s_bf.bvh[i];
        f = (float*)(void*)(s_bf.comp + 0x10); for (int i = 0; i < 12; ++i) f[i] = s_bf.compv[i];
        f = (float*)(void*)(s_bf.frag + 0x20); for (int i = 0; i < 12; ++i) f[i] = s_bf.fragv[i];
        f = (float*)(void*)(s_bf.info + 0x20); for (int i = 0; i < 12; ++i) f[i] = s_bf.infov[i];
        kids = *(uintptr_t*)(void*)(s_bf.comp + 0x70);
        for (int k = 0; k < s_bf.n; ++k) {
            f = (float*)(void*)(*(uintptr_t*)(void*)(kids + (uintptr_t)k * 8) + 0x10);
            for (int i = 0; i < 12; ++i) f[i] = s_bf.kid[k][i];
        }
        s_bf.saved = 0;
        return 2;
    }
    if (!bf_ptr(ent)) return -6;
    info = *(uintptr_t*)(void*)(ent + 0x20);
    inst = *(uintptr_t*)(void*)(ent + 0x28);
    if (!bf_ptr(info) || !bf_ptr(inst)) return -7;
    frag = *(uintptr_t*)(void*)(inst + 0x08);
    if (!bf_ptr(frag)) return -8;
    comp = *(uintptr_t*)(void*)(frag + 0xc8);
    if (!bf_ptr(comp)) return -9;
    kids = *(uintptr_t*)(void*)(comp + 0x70);
    bvh = *(uintptr_t*)(void*)(comp + 0xa0);
    n = (int)*(uint16_t*)(void*)(comp + 0x98);
    if (!bf_ptr(kids) || !bf_ptr(bvh) || n < 1 || n > 16) return -10;
    if (s_bf.saved && s_bf.comp != comp) return -11;
    if (!s_bf.saved) {
        float cx = ((float*)(void*)(comp + 0x20))[0], cy = ((float*)(void*)(comp + 0x20))[1];
        f = (float*)(void*)bvh; for (int i = 0; i < 20; ++i) s_bf.bvh[i] = f[i];
        f = (float*)(void*)(comp + 0x10); for (int i = 0; i < 12; ++i) s_bf.compv[i] = f[i];
        f = (float*)(void*)(frag + 0x20); for (int i = 0; i < 12; ++i) s_bf.fragv[i] = f[i];
        f = (float*)(void*)(info + 0x20); for (int i = 0; i < 12; ++i) s_bf.infov[i] = f[i];
        for (int k = 0; k < n; ++k) {
            uintptr_t c = *(uintptr_t*)(void*)(kids + (uintptr_t)k * 8);
            if (!bf_ptr(c) || *(uint32_t*)(void*)(c + 0x10) != 0x103u) return -12;
            f = (float*)(void*)(c + 0x10);
            for (int i = 0; i < 12; ++i) s_bf.kid[k][i] = f[i];
            /* liggende plaat: beide horizontale halve maten ruim de helft van het geheel */
            s_bf.wide[k] = (f[4] > cx * 0.5f && f[5] > cy * 0.5f) ? 1 : 0;
        }
        s_bf.comp = comp; s_bf.frag = frag; s_bf.info = info; s_bf.n = n; s_bf.saved = 1;
    }
    rad = hx + hy;   /* ruime bovengrens voor de omsluitende bol */
    f = (float*)(void*)bvh;
    f[0] = -(hx + 0.1f); f[1] = -(hy + 0.1f); f[4] = hx + 0.1f; f[5] = hy + 0.1f; f[8] = 0.0f; f[9] = 0.0f;
    f[12] = 32767.0f / (hx + 0.1f); f[13] = 32767.0f / (hy + 0.1f);
    f[16] = (hx + 0.1f) / 32767.0f; f[17] = (hy + 0.1f) / 32767.0f;
    f = (float*)(void*)(comp + 0x10); f[1] = rad; f[4] = hx; f[5] = hy; f[8] = -hx; f[9] = -hy;
    f = (float*)(void*)(frag + 0x20); f[3] = rad; f[4] = -hx; f[5] = -hy; f[8] = hx; f[9] = hy;
    f = (float*)(void*)(info + 0x20); f[3] = rad; f[4] = -hx; f[5] = -hy; f[8] = hx; f[9] = hy;
    {
        int w = 0;
        for (int k = 0; k < n; ++k) {
            if (!s_bf.wide[k]) continue;
            f = (float*)(void*)(*(uintptr_t*)(void*)(kids + (uintptr_t)k * 8) + 0x10);
            f[1] = rad; f[4] = hx; f[5] = hy; f[8] = -hx; f[9] = -hy;
            ++w;
        }
        return 100 + w;
    }
}

/* alle roster-objecten op hun eigen plek terugzetten, zodat de broadphase de nieuwe omvang neemt */
static int bound_refresh(void)
{
    int n = 0;
    for (int k = 0; k < 64; ++k) {
        FxEntity e;
        NativeVector3 c;
        uint64_t ca[3], a[8];
        if (!spooner_effects_entry(k, &e)) break;
        ca[0] = e.slot[0]; ca[1] = e.slot[1]; ca[2] = 1;
        c = nat_vec3(0x6f5d2e0u, ca, 3);
        a[0] = e.slot[0]; a[1] = e.slot[1]; a[2] = fx_xy(c.x, c.y); a[3] = fx_float(c.z);
        a[4] = 1; a[5] = 0; a[6] = 0; a[7] = 0;
        fx_native(NATIVE_MOVE_OBJECT, a, 8, 0);
        ++n;
    }
    return n;
}

/* ---- Flatdeck-stuurstoel (standaard uit; g_flatdeckHelm 1 = verzoek) -------------------------------
 * Bewijs dat we gebruiken:
 *  - modelhash 0xc5bd523449a93c6f, boat=1 (docs/metingen/flatdeck238.json); dezelfde 64 bits staan in kVeh;
 *  - poolkoppeling entry -> handle -> model (info+0x60): bestaand pad van op 12/16/23;
 *  - GET_VEHICLE_PED_IS_IN 0x6eeeb50, GET_ENTITY_TYPE 0x6f5ba70, GET_PED_IN_VEHICLE_SEAT 0x71a74c0 (seat -1),
 *    SET_ENTITY_VELOCITY 0x6f61490 (op 16:13), SET_ENTITY_HEADING 0x6f5fa60, GET_ENTITY_HEADING 0x6f5eaf0;
 *  - lokale +Y is de reisrichting (B-bewijs, flatdeck-assen205.json); bounds Y -31,18 .. +29,89.
 * GEBLOKKEERD zonder bewijs: de richtingsconventie van SET/GET_ENTITY_HEADING op dit voertuig (aanname:
 * graden tegen de klok in, bearing = 360 - heading) is op de PS5 niet gemeten. Zolang
 * DECK_FLATDECK_HEADING_PROVEN niet 1 is, valideert de tick wel, maar past hij NIETS toe en zet hij
 * g_flatdeckHelm terug op 0 (status FLATDECK_BLOCKED_HEADING). Ook niet bewezen: stoelpositie/vloer
 * (de modelstap gebruikt die niet) en de echte draaisnelheid. Geen adressen geraden: alleen bestaande. */
#define FD_HASH UINT64_C(0xc5bd523449a93c6f)
#define FD_DT 0.02
#ifndef DECK_FLATDECK_HEADING_PROVEN
#define DECK_FLATDECK_HEADING_PROVEN 0
#endif
#ifndef DECK_POOL
#define DECK_POOL() (*(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL)
#endif
#ifndef DECK_HANDLE
#define DECK_HANDLE(entry, h) ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)(entry), (h), 2)
#endif

static struct { int on, status; FxEntity veh, ped; ShipVehicle m; } s_fd;
int ship_deck_flatdeck_status(void) { return s_fd.status; }

static int fd_same(FxEntity a, FxEntity b) { return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1]; }

static int fd_finite(float v) { return v == v && v > -1e6f && v < 1e6f; }

/* identiteit: poolslot met modelhash Flatdeck waarvan de handle gelijk is aan het voertuig van de speler */
static int fd_model_is_flatdeck(FxEntity veh)
{
    uint8_t* pool = DECK_POOL();
    uint8_t* e; uint32_t st, n, i;
    if (!pool) return 0;
    e = *(uint8_t**)pool; st = *(uint32_t*)(pool + 8); n = *(uint32_t*)(pool + 0xc);
    if (!e || st < 16 || st > 0x4000 || !n || n > 0x1000) return 0;
    for (i = 0; i < n; ++i) {
        uint8_t* v = e + (uint64_t)i * (uint64_t)st;
        uint64_t info = *(uint64_t*)(v + 0x20), h[4] = {0, 0, 0, 0};
        if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) continue;
        if (*(uint64_t*)((uintptr_t)info + 0x60) != FD_HASH) continue;
        DECK_HANDLE(v, h);
        if (h[0] == veh.slot[0] && h[1] == veh.slot[1]) return 1;
    }
    return 0;
}

static int fd_player_vehicle(FxEntity ped, FxEntity* veh)
{
    uint64_t a[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
    fx_native(0x6eeeb50u, a, 3, out);
    veh->slot[0] = out[0]; veh->slot[1] = out[1];
    return fx_valid(*veh);
}

static int fd_driver_is(FxEntity veh, FxEntity ped)
{
    uint64_t a[3] = {veh.slot[0], veh.slot[1], (uint32_t)-1}, out[4] = {0, 0, 0, 0};
    FxEntity d;
    fx_native(0x71a74c0u, a, 3, out);
    d.slot[0] = out[0]; d.slot[1] = out[1];
    return fx_valid(d) && fd_same(d, ped);
}

static void fd_stop(int status)
{
    s_fd.on = 0; s_fd.status = status;
    g_flatdeckHelm = 0;
}

static void flatdeck_tick(void)
{
    FxEntity ped, veh;
    FxVec3 pos;
    unsigned id;
    uint32_t pad;
    if (g_flatdeckHelm != 0 && g_flatdeckHelm != 1) { fd_stop(FLATDECK_INVALID); return; }
    if (!s_fd.on && g_flatdeckHelm == 0) return;
    if (s_fd.on && g_flatdeckHelm == 0) { s_fd.on = 0; s_fd.status = FLATDECK_OFF; return; }
    if (!fx_player(&ped) || !fd_player_vehicle(ped, &veh) || !fx_coords(veh, &pos) ||
        !fd_finite(pos.x) || !fd_finite(pos.y) || !fd_finite(pos.z)) { fd_stop(FLATDECK_EXITED); return; }
    if (!s_fd.on) {
        uint64_t t[4] = {0, 0, 0, 0}, ha[2];
        ShipPoint bow = {0, 29.89, 0}, stern = {0, -31.18, 0}, mid = {0, 0, 0};
        float hd = 0.0f;
        /* een andere bediening heeft de dpad al: niet delen */
        if (s_boat.active || s_boatTicks > 0 || s_deck.active || s_follow) { fd_stop(FLATDECK_CONFLICT); return; }
        fx_native(0x6f5ba70u, veh.slot, 2, t);
        if ((t[0] & UINT64_C(0xffffffff)) != 2) { fd_stop(FLATDECK_NOT_VEHICLE); return; }
        if (!fd_driver_is(veh, ped)) { fd_stop(FLATDECK_NOT_DRIVER); return; }
        if (!fd_model_is_flatdeck(veh)) { fd_stop(FLATDECK_WRONG_MODEL); return; }
        if (!DECK_FLATDECK_HEADING_PROVEN) { fd_stop(FLATDECK_BLOCKED_HEADING); return; }
        ha[0] = veh.slot[0]; ha[1] = veh.slot[1];
        { uint64_t o[4] = {0, 0, 0, 0}; fx_native(0x6f5eaf0u, ha, 2, o); hd = *(float*)(void*)&o[0]; }
        if (!fd_finite(hd) || hd < 0.0f || hd >= 360.0f) { fd_stop(FLATDECK_INVALID); return; }
        if (!(ped.slot[1] & 0xffffffffu) ||
            !ship_vehicle_init(&s_fd.m, bow, stern, mid, mid, hd > 0.0f ? 360.0 - hd : 0.0, (unsigned)ped.slot[1])) {
            fd_stop(FLATDECK_INVALID); return;
        }
        s_fd.veh = veh; s_fd.ped = ped; s_fd.on = 1; s_fd.status = FLATDECK_ON;
    }
    /* elke tick: zelfde voertuig, zelfde bestuurder, anders stoppen (uitgestapt, ander voertuig, overgenomen) */
    if (!fd_same(veh, s_fd.veh) || !fd_same(ped, s_fd.ped) || !fd_driver_is(veh, ped)) { fd_stop(FLATDECK_EXITED); return; }
    id = (unsigned)ped.slot[1];
    pad = g_open ? 0u : g_padButtons;         /* menu open: dpad is menunavigatie */
    s_fd.m.pose.x = pos.x; s_fd.m.pose.y = pos.y; s_fd.m.pose.z = pos.z;
    if (!ship_vehicle_step_flatdeck(&s_fd.m, id, pad, FD_DT)) { fd_stop(FLATDECK_INVALID); return; }
    {
        float b = (float)s_fd.m.pose.heading, sp = (float)s_fd.m.pose.speed, gh = b > 0.0f ? 360.0f - b : 0.0f;
        uint64_t a[3], v[4];
        a[0] = veh.slot[0]; a[1] = veh.slot[1]; a[2] = fx_float(gh);
        fx_native((uintptr_t)0x6f5fa60u, a, 3, 0);                  /* SET_ENTITY_HEADING */
        v[0] = veh.slot[0]; v[1] = veh.slot[1];
        v[2] = fx_xy(sin_deg(b) * sp, sin_deg(b + 90.0f) * sp); v[3] = fx_float(0.0f);
        fx_native((uintptr_t)0x6f61490u, v, 4, 0);                  /* SET_ENTITY_VELOCITY */
    }
}

void ship_deck_tick(void)
{
    DeckReq *r = (DeckReq *)(void *)(ol_scratch + DECK_OFF);
    if (r->magic == DECK_MAGIC) {
        if (r->op == 12) {
            /* alleen geheugen lezen: veilig, geen gamefuncties */
            uint64_t want = r->h[0];
            int hit = -1;
            uint64_t hitEntry = 0, hitModel = 0;
            uint32_t slots = 0;
            uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
            if (pool) {
                uint8_t* e = *(uint8_t**)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint32_t n = *(uint32_t*)(pool + 0xc);
                slots = n;
                if (e && st >= 16 && st <= 0x4000 && n && n <= 0x1000) {
                    /* x >= 0: alleen dat slot bekijken; x < 0: hele pool */
                    int only = (int)r->x;
                    uint32_t from = (only >= 0 && (uint32_t)only < n) ? (uint32_t)only : 0u;
                    uint32_t to = (only >= 0 && (uint32_t)only < n) ? (uint32_t)only + 1u : n;
                    for (uint32_t i = from; i < to; ++i) {
                        uint8_t* v = e + (uint64_t)i * (uint64_t)st;
                        uint64_t info = *(uint64_t*)(v + 0x20);
                        uint64_t m;
                        if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) continue;
                        m = *(uint64_t*)((uintptr_t)info + 0x60);
                        /* want == 0: eerste bezette slot, ongeacht model */
                        if (!want || m == want) { hit = (int)i; hitEntry = (uint64_t)(uintptr_t)v; hitModel = m; break; }
                    }
                }
            }
            {
                volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3d0);
                d[0] = (uint32_t)hit; d[1] = slots;
                d[2] = (uint32_t)(hitModel & 0xffffffffu); d[3] = (uint32_t)(hitModel >> 32);
                *(volatile uint64_t*)(void*)(ol_scratch + 0x3e0) = hitEntry;
            }
            r->result = hit;
            r->magic = 0;
            return;
        }
        if (r->op == 25) {
            /* alle spooner-objecten: aantal + coördinaten naar 0x1d0 (geen afstandsfilter) */
            volatile uint32_t* h = (volatile uint32_t*)(void*)(ol_scratch + 0x1d0);
            volatile float* f = (volatile float*)(void*)(ol_scratch + 0x1d4);
            int i, n = 0;
            for (i = 0; i < 12; ++i) {
                FxEntity e;
                FxVec3 c;
                if (!spooner_effects_entry(i, &e)) break;
                if (!fx_coords(e, &c)) continue;
                if (n < 8) { f[n * 3] = c.x; f[n * 3 + 1] = c.y; f[n * 3 + 2] = c.z; }
                ++n;
            }
            h[0] = (uint32_t)n;
            r->result = n;
            r->magic = 0;
            return;
        }
        if (r->op == 23) {
            /* dichtstbijzijnde voertuig volledig uit geheugen: sector (i16) x 32 + lokale float.
             * Eén coördinaten-aanroep voor de speler en één conversie voor de winnaar. */
            FxEntity pe;
            float px, py, pz, best = 1e30f;
            uint32_t bi = 0xffffffffu;
            if (!fx_player(&pe)) { r->result = -5; r->magic = 0; return; }
            {
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 1 };
                NativeVector3 pp = nat_vec3(NATIVE_GET_ENTITY_COORDS, pa, 3);
                px = pp.x; py = pp.y; pz = pp.z;
            }
            {
                uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
                if (pool) {
                    uint8_t* e = *(uint8_t**)pool;
                    uint32_t st = *(uint32_t*)(pool + 8);
                    uint32_t n = *(uint32_t*)(pool + 0xc);
                    if (e && st >= 160 && st <= 0x4000 && n && n <= 0x1000) {
                        for (uint32_t i = 0; i < n; ++i) {
                            uint8_t* v = e + (uint64_t)i * (uint64_t)st;
                            uint64_t info = *(uint64_t*)(v + 0x20);
                            float lx, ly, lz, wx, wy, wz, dx, dy, dz, d2;
                            int16_t sx, sy;
                            if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) continue;
                            lx = *(float*)(v + 0x70); ly = *(float*)(v + 0x74); lz = *(float*)(v + 0x78);
                            sx = *(int16_t*)(v + 0x7c); sy = *(int16_t*)(v + 0x7e);
                            if (lx > 40.0f || lx < -40.0f || ly > 40.0f || ly < -40.0f) continue;
                            if (lz < -200.0f || lz > 900.0f) continue;
                            if (r->h[0] && *(uint64_t*)((uintptr_t)info + 0x60) != r->h[0]) continue;   /* alleen dit model */
                            if (r->y > 1.5f) {
                                int vi = veh_table_index(*(uint64_t*)((uintptr_t)info + 0x60));
                                if (vi < 186 || vi > 193) continue;   /* kleine motorboten */
                            } else if (r->y > 0.5f) {
                                int vi = veh_table_index(*(uint64_t*)((uintptr_t)info + 0x60));
                                if (vi < 186 || vi > 215) continue;   /* watervaartuigen (klasse 13) */
                            }
                            wx = (float)sx * 32.0f + lx;
                            wy = (float)sy * 32.0f + ly;
                            wz = lz;
                            dx = wx - px; dy = wy - py; dz = wz - pz;
                            d2 = dx * dx + dy * dy + dz * dz;
                            if (d2 < best) { best = d2; bi = i; }
                        }
                    }
                }
            }
            {
                volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3b0);
                d[0] = bi; d[1] = (uint32_t)(best > 1e9f ? 0xffffffffu : (uint32_t)(best * 10.0f));
            }
            if (bi != 0xffffffffu) {
                /* wereldcoördinaten van de winnaar naar 0x1b0, zodat de speler erheen kan */
                uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
                uint8_t* e = *(uint8_t**)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint8_t* v = e + (uint64_t)bi * (uint64_t)st;
                volatile float* o = (volatile float*)(void*)(ol_scratch + 0x1b0);
                o[0] = (float)*(int16_t*)(v + 0x7c) * 32.0f + *(float*)(v + 0x70);
                o[1] = (float)*(int16_t*)(v + 0x7e) * 32.0f + *(float*)(v + 0x74);
                o[2] = *(float*)(v + 0x78);
                *(volatile uint64_t*)(void*)(ol_scratch + 0x1c0) =
                    *(uint64_t*)((uintptr_t)(*(uint64_t*)(v + 0x20)) + 0x60);   /* modelhash */
            }
            if (bi != 0xffffffffu) {
                uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
                uint8_t* e = *(uint8_t**)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint8_t* v = e + (uint64_t)bi * (uint64_t)st;
                uint64_t h[4] = { 0, 0, 0, 0 };
                ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)v, h, 2);
                if (h[0] | h[1]) {
                    /* TASK_ENTER_VEHICLE: de taak die ook achter de driehoek-knop zit */
                    uint64_t a4[4];
                    a4[0] = pe.slot[0]; a4[1] = pe.slot[1]; a4[2] = h[0]; a4[3] = h[1];
                    fx_native((uintptr_t)0x6ee1070u, a4, 4, 0);
                    s_driveH[0] = h[0]; s_driveH[1] = h[1];
                    s_tryH[0] = h[0]; s_tryH[1] = h[1];
                    *(volatile uint32_t*)(void*)(ol_scratch + 0x3f0) = 0;
                    s_verify = 40; s_verifyArm = DECK_ARM;
                    r->result = 1;
                    r->magic = 0;
                    return;
                }
            }
            r->result = 0;
            r->magic = 0;
            return;
        }
        if (r->op == 22) {
            /* in één tick: slot dumpen (128 bytes naar 0x100) en zijn wereldcoördinaten lezen (naar 0x190).
             * Nodig omdat een slot tussen twee ticks van inhoud wisselt. */
            uint32_t slot = (r->x > 0.0f) ? (uint32_t)r->x : 0u;
            uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
            r->result = 0;
            if (pool) {
                uint8_t* e = *(uint8_t**)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint32_t n = *(uint32_t*)(pool + 0xc);
                if (e && st >= 16 && st <= 0x4000 && slot < n) {
                    uint8_t* v = e + (uint64_t)slot * (uint64_t)st;
                    uint64_t info = *(uint64_t*)(v + 0x20);
                    uint64_t h[4] = { 0, 0, 0, 0 };
                    for (int i = 0; i < 160; ++i) ol_scratch[0x100 + i] = v[i];
                    if (info >= 0x10000ull && info <= 0x7fffffff0000ull && !(info & 7ull)) {
                        ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)v, h, 2);
                        if (h[0] | h[1]) {
                            uint64_t ca[3] = { h[0], h[1], 1 };
                            NativeVector3 cp = nat_vec3(NATIVE_GET_ENTITY_COORDS, ca, 3);
                            volatile float* o = (volatile float*)(void*)(ol_scratch + 0x1a0);
                            o[0] = cp.x; o[1] = cp.y; o[2] = cp.z;
                            r->result = 1;
                        }
                    }
                    r->magic = 0;
                    return;
                }
            }
            r->magic = 0;
            return;
        }
        if (r->op == 21) {
            /* geheugendump van een poolslot: x = slot, y = byte-offset; 64 bytes naar ol_scratch+0x200.
             * Geen enkele gamefunctie, dus dit kan niet crashen. */
            uint32_t slot = (r->x > 0.0f) ? (uint32_t)r->x : 0u;
            uint32_t off = (r->y > 0.0f) ? (uint32_t)r->y : 0u;
            uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
            if (off > 0xc0u) off = 0xc0u;
            if (pool) {
                uint8_t* e = *(uint8_t**)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint32_t n = *(uint32_t*)(pool + 0xc);
                if (e && st >= 16 && st <= 0x4000 && slot < n) {
                    uint8_t* v = e + (uint64_t)slot * (uint64_t)st + off;
                    for (int i = 0; i < 64; ++i) ol_scratch[0x200 + i] = v[i];
                    r->result = 1;
                    r->magic = 0;
                    return;
                }
            }
            r->result = 0;
            r->magic = 0;
            return;
        }
        if (r->op == 20) {
            /* start een gespreide zoekactie: per tick twee slots bekijken, één coordinaatpaar */
            s_scan = 1; s_scanArm = DECK_ARM; s_pcTick = 0; s_si = 0; s_sbest = 1e30f; s_sbestH[0] = s_sbestH[1] = 0;
            *(volatile uint32_t*)(void*)(ol_scratch + 0x3b0) = 0;
            *(volatile uint32_t*)(void*)(ol_scratch + 0x3f0) = 0xfffffffeu;   /* loopt */
            r->result = 1;
            r->magic = 0;
            return;
        }
        if (r->op == 19) {
            s_skipN = 0;
            r->result = 1;
            r->magic = 0;
            return;
        }
        if (r->op == 17) {
            /* dek volgt het voertuig waarin de speler zat */
            s_follow = 1; s_followArm = DECK_ARM; s_fx = s_fy = 0.0f;
            r->result = (s_driveH[0] | s_driveH[1]) ? 1 : -6;
            r->magic = 0;
            return;
        }
        if (r->op == 18) {
            s_follow = 0; s_followArm = 0;
            r->result = 1;
            r->magic = 0;
            return;
        }
        if (r->op == 16) {
            /* zoek, zet om en stap in: alles in dezelfde tick, zodat het slot niet kan verschuiven.
             * x = eerste slot, y = aantal slots (max 24), dx = zoekstraal in meters */
            FxEntity pe;
            uint32_t start = (r->x > 0.0f) ? (uint32_t)r->x : 0u;
            uint32_t span = (r->y > 0.0f) ? (uint32_t)r->y : 20u;
            float radius = (r->dx > 1.0f) ? r->dx : 30.0f;
            float best = radius * radius;
            uint64_t bh[2] = { 0, 0 };
            if (span > 2u) span = 2u;      /* twee kandidaten per tick: meer vector-aanroepen per tick lieten het spel vallen */
            if (!fx_player(&pe)) {
                r->result = -5;
                r->magic = 0;
                return;
            }
            {
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 1 };
                NativeVector3 pp = nat_vec3(NATIVE_GET_ENTITY_COORDS, pa, 3);
                if (pp.z < 0.5f) { r->result = -9; r->magic = 0; return; }   /* in het water: niet scannen */
                uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
                if (pool) {
                    uint8_t* e = *(uint8_t**)pool;
                    uint32_t st = *(uint32_t*)(pool + 8);
                    uint32_t n = *(uint32_t*)(pool + 0xc);
                    if (e && st >= 16 && st <= 0x4000 && n && n <= 0x1000) {
                        uint32_t to = start + span;
                        if (to > n) to = n;
                        for (uint32_t i = start; i < to; ++i) {
                            uint8_t* v = e + (uint64_t)i * (uint64_t)st;
                            uint64_t info = *(uint64_t*)(v + 0x20);
                            uint64_t h[4] = { 0, 0, 0, 0 };
                            if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) continue;
                            ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)v, h, 2);
                            if (!(h[0] | h[1])) continue;
                            {
                                int sk = 0, sj;
                                for (sj = 0; sj < s_skipN; ++sj)
                                    if (s_skipH[sj][0] == h[0] && s_skipH[sj][1] == h[1]) { sk = 1; break; }
                                if (sk) continue;
                            }
                            {
                                uint64_t ca[3] = { h[0], h[1], 1 };
                                NativeVector3 cp = nat_vec3(NATIVE_GET_ENTITY_COORDS, ca, 3);
                                float ddx = cp.x - pp.x, ddy = cp.y - pp.y, ddz = cp.z - pp.z;
                                float d2 = ddx * ddx + ddy * ddy + ddz * ddz;
                                if (d2 < best) { best = d2; bh[0] = h[0]; bh[1] = h[1]; }
                            }
                        }
                    }
                }
            }
            if (bh[0] | bh[1]) {
                uint64_t a4[4];
                a4[0] = pe.slot[0]; a4[1] = pe.slot[1]; a4[2] = bh[0]; a4[3] = bh[1];
                fx_native((uintptr_t)0x6ef1830u, a4, 4, 0);
                s_driveH[0] = bh[0]; s_driveH[1] = bh[1];
                s_tryH[0] = bh[0]; s_tryH[1] = bh[1];
                *(volatile uint32_t*)(void*)(ol_scratch + 0x3f0) = 0;
                s_verify = 40; s_verifyArm = DECK_ARM;
                r->result = 1;
            } else {
                r->result = 0;
            }
            r->magic = 0;
            return;
        }
        if (r->op == 15) {
            /* eenmalig: het aangewezen slot omzetten, coordinaten lezen en de speler erin zetten */
            uint64_t entry = *(volatile uint64_t*)(void*)(ol_scratch + 0x3e0);
            FxEntity pe;
            uint64_t h[4] = { 0, 0, 0, 0 };
            volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x330);
            d[0] = d[1] = d[2] = 0; d[3] = 0;
            if (!entry || !fx_player(&pe)) { r->result = -6; r->magic = 0; return; }
            {
                uint64_t info = *(uint64_t*)((uintptr_t)entry + 0x20);
                if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) { r->result = -7; r->magic = 0; return; }
            }
            ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)entry, h, 2);
            if (!(h[0] | h[1])) { r->result = -7; r->magic = 0; return; }
            {
                uint64_t ca[3] = { h[0], h[1], 1 };
                NativeVector3 cp = nat_vec3(NATIVE_GET_ENTITY_COORDS, ca, 3);
                d[0] = 1;
                *(volatile float*)(void*)(ol_scratch + 0x330) = cp.x;
                *(volatile float*)(void*)(ol_scratch + 0x334) = cp.y;
                *(volatile float*)(void*)(ol_scratch + 0x338) = cp.z;
                d[3] = 1;
            }
            {
                /* vier slots, zonder stoelnummer: zo werkte de warp bij de boot ook */
                uint64_t a4[4];
                a4[0] = pe.slot[0]; a4[1] = pe.slot[1]; a4[2] = h[0]; a4[3] = h[1];
                fx_native((uintptr_t)0x6ef1830u, a4, 4, 0);
            }
            r->result = 1;
            r->magic = 0;
            return;
        }
        if (r->op == 11) {
            /* uitgezet: de handle-conversie op een poolslot zonder bewezen bezet-filter liet het spel vallen.
             * Pas weer aanzetten als het echte bezet-signaal uit de pool zelf is afgeleid. */
            r->result = -8;
            r->magic = 0;
            return;
        }
        if (r->op == 14) {
            /* poolheader en de eerste acht flags van binnenuit vastleggen; geen enkele gamefunctie */
            uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
            volatile uint32_t* hh = (volatile uint32_t*)(void*)(ol_scratch + 0x360);
            volatile uint32_t* ff = (volatile uint32_t*)(void*)(ol_scratch + 0x340);
            for (int i = 0; i < 8; ++i) { hh[i] = 0; ff[i] = 0; }
            if (pool) {
                uint64_t e = *(uint64_t*)(void*)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint32_t n = *(uint32_t*)(pool + 0xc);
                uint64_t fl = *(uint64_t*)(void*)(pool + 0x20);
                uintptr_t pp = (uintptr_t)pool;
                hh[0] = (uint32_t)pp; hh[1] = (uint32_t)(pp >> 32);
                hh[2] = (uint32_t)e;  hh[3] = (uint32_t)(e >> 32);
                hh[4] = st; hh[5] = n;
                hh[6] = (uint32_t)fl; hh[7] = (uint32_t)(fl >> 32);
                if (fl) {
                    uint32_t* fp = (uint32_t*)(uintptr_t)fl;
                    for (int i = 0; i < 8; ++i) ff[i] = fp[i];
                }
            }
            r->result = 1;
            r->magic = 0;
            return;
        }
        if (r->op == 1) {
            r->result = deck_start();
        } else if (r->op == 2) {
            s_deck.active = 0;
            r->result = 1;
        } else if (r->op == 3) {
            /* eenmalige verplaatsing van de hele groep, met de speler erbij */
            if (s_deck.active) {
                s_deck.dx += r->dx;
                s_deck.dy += r->dy;
                apply_group(s_deck.dx, s_deck.dy);
                r->result = carry_player(r->dx, r->dy) ? 2 : 1;
            } else {
                r->result = -3;
            }
        } else if (r->op == 4) {
            /* gescript rijden zonder controller: x = snelheid (m/s), y = aantal ticks, dx/dy = richting */
            if (s_deck.active) {
                s_deck.driveSpeed = r->x;
                s_deck.driveTicks = (int)r->y;
                if (r->dx != 0.0f || r->dy != 0.0f) { s_deck.fx = r->dx; s_deck.fy = r->dy; }
                r->result = s_deck.driveTicks;
            } else {
                r->result = -3;
            }
        } else if (r->op == 5) {
            /* voertuig uit de kVeh-tabel spawnen: x = rijindex 0..326, de tick doet de rest */
            int32_t idx = (int32_t)r->x;
            if (idx >= 0 && idx < 327) { g_vsIdx = idx; r->result = idx; }
            else r->result = -4;
        } else if (r->op == 6) {
            /* voertuig spawnen en de speler er meteen in zetten; x = rijindex */
            int32_t idx = (int32_t)r->x;
            if (g_vsDist <= 0) g_vsDist = 14;   /* boten bleken op 5 m niet te ontstaan, op 14 m wel */
            if (idx >= 0 && idx < 327) { g_vsIdx = idx; s_warpVeh = 1; r->result = idx; }
            else r->result = -4;
        } else if (r->op == 7) {
            s_boat.active = (int)r->x;
            s_boat.speed = 0.0f;
            if (!s_boat.active) s_boat.heading = 0.0f;
            r->result = s_boat.active;
        } else if (r->op == 8) {
            /* voertuig op modelhash spawnen, met een eigen wachtlus en drie pogingen: h0 = hash */
            s_lastVeh[0] = s_lastVeh[1] = 0;
            /* afstand tot de speler: met 0 staat het voertuig in de speler en weigert de aanvraag (status 2) */
            if (g_vsDist <= 0) g_vsDist = 14;   /* boten bleken op 5 m niet te ontstaan, op 14 m wel */
            s_wantModel = r->h[0];
            s_tries = 0; s_wait = 60;
            s_warpVeh = 1;
            if (s_wantModel) { g_vsReq = (uintptr_t)s_wantModel; r->result = 1; }
            else r->result = -4;
        } else if (r->op == 9) {
            /* gescripte vaart op het voertuig waar de speler in zit: x = m/s, y = ticks, dx = koers in graden */
            s_boatSpeed = r->x; s_boatTicks = (int)r->y; s_boatHeading = r->dx;
            r->result = s_boatTicks;
        } else if (r->op == 11) {
            /* zoek en betreed het dichtstbijzijnde voertuig: verdeeld over ticks, met dezelfde
             * bezet-filter als de bestaande poolscan, zodat er nooit op een leeg slot wordt gelezen */
            s_poolActive = 1; s_poolI = 0; s_poolBest = (r->x > 0.5f ? r->x : 6.0f);
            s_poolBest *= s_poolBest;
            s_poolH[0] = s_poolH[1] = 0;
            r->result = 1;
        } else if (r->op == 12) {
            /* zoek een poolslot met modelhash h[0]; alleen geheugen lezen, geen gamefuncties */
            uint64_t want = r->h[0];
            int hit = -1;
            uint64_t hitEntry = 0, hitModel = 0;
            uint32_t slots = 0;
            uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
            if (pool) {
                uint8_t* e = *(uint8_t**)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint32_t n = *(uint32_t*)(pool + 0xc);
                slots = n;
                if (e && st >= 16 && st <= 0x4000 && n && n <= 0x1000) {
                    /* x >= 0: alleen dat slot bekijken; x < 0: hele pool */
                    int only = (int)r->x;
                    uint32_t from = (only >= 0 && (uint32_t)only < n) ? (uint32_t)only : 0u;
                    uint32_t to = (only >= 0 && (uint32_t)only < n) ? (uint32_t)only + 1u : n;
                    for (uint32_t i = from; i < to; ++i) {
                        uint8_t* v = e + (uint64_t)i * (uint64_t)st;
                        uint64_t info = *(uint64_t*)(v + 0x20);
                        if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull)) continue;
                        {
                            uint64_t m = *(uint64_t*)((uintptr_t)info + 0x60);
                            if (m == want) { hit = (int)i; hitEntry = (uint64_t)(uintptr_t)v; hitModel = m; break; }
                        }
                    }
                }
            }
            {
                volatile uint32_t* d = (volatile uint32_t*)(void*)(ol_scratch + 0x3d0);
                d[0] = (uint32_t)hit; d[1] = slots;
                d[2] = (uint32_t)(hitModel & 0xffffffffu); d[3] = (uint32_t)(hitModel >> 32);
                *(volatile uint64_t*)(void*)(ol_scratch + 0x3e0) = hitEntry;
            }
            r->result = hit;
        } else if (r->op == 13) {
            /* zet de speler in het poolslot dat op 0x3e0 is vastgelegd (alleen na een treffer) */
            uint64_t entry = *(volatile uint64_t*)(void*)(ol_scratch + 0x3e0);
            FxEntity pe;
            /* alleen doorgaan als op12 dit slot heeft aangewezen en het model nog klopt */
            if (entry) {
                uint64_t info = *(uint64_t*)((uintptr_t)entry + 0x20);
                uint64_t want = *(volatile uint64_t*)(void*)(ol_scratch + 0x3d8);
                if (info < 0x10000ull || info > 0x7fffffff0000ull || (info & 7ull) ||
                    *(uint64_t*)((uintptr_t)info + 0x60) != want) entry = 0;
            }
            if (!entry || !fx_player(&pe)) {
                r->result = -6;
            } else {
                uint64_t h[4] = { 0, 0, 0, 0 };
                ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)entry, h, 2);
                if (!(h[0] | h[1])) {
                    r->result = -7;
                } else {
                    uint64_t a4[4];
                    a4[0] = pe.slot[0]; a4[1] = pe.slot[1]; a4[2] = h[0]; a4[3] = h[1];
                    fx_native((uintptr_t)0x6ef1830u, a4, 4, 0);
                    r->result = 1;
                }
            }
        } else if (r->op == 27) {
            /* Object aan het huidige voertuig hangen (de UFO-truc): h[0],h[1] = object-handle.
             * ATTACH_ENTITY_TO_ENTITY heeft 14 lanes, meer dan native_call aan kan, dus hier in C.
             * Lane-indeling: child(2), parent(2), bone(1), pos(2), rot(2), 4 bools, vertex(1). */
            FxEntity pe;
            uint64_t out[4] = { 0, 0, 0, 0 };
            if (!r->h[0] && !r->h[1]) { r->result = -5; r->magic = 0; return; }
            if (!fx_player(&pe)) { r->result = -6; r->magic = 0; return; }
            {
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 0 };
                fx_native((uintptr_t)0x6eeeb50u, pa, 3, out);   /* GET_VEHICLE_PED_IS_IN(ped, 0) */
            }
            if (!(out[0] | out[1])) {
                /* terugval: dichtstbijzijnde voertuig-entiteit (zoals op 34) */
                float px, py, pz, best = 1e30f;
                uint64_t bent = 0;
                uint64_t pa2[3] = { pe.slot[0], pe.slot[1], 1 };
                NativeVector3 pp2 = nat_vec3(0x6f5d2e0u, pa2, 3);
                uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
                px = pp2.x; py = pp2.y; pz = pp2.z;
                if (pool) {
                    uint8_t* e = *(uint8_t**)pool;
                    uint32_t st = *(uint32_t*)(pool + 8);
                    uint32_t nn = *(uint32_t*)(pool + 0xc);
                    if (e && st >= 160 && st <= 0x4000 && nn && nn <= 0x1000) {
                        for (uint32_t i = 0; i < nn; ++i) {
                            uint64_t v = (uint64_t)(uintptr_t)(e + (uint64_t)i * (uint64_t)st);
                            float w[3];
                            float dx, dy, dz, d2;
                            if (!veh_entry_coords(v, w)) continue;
                            dx = w[0] - px; dy = w[1] - py; dz = w[2] - pz;
                            d2 = dx * dx + dy * dy + dz * dz;
                            if (d2 < best) { best = d2; bent = v; }
                        }
                    }
                }
                if (bent) {
                    uint64_t hh[2] = { 0, 0 };
                    ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)bent, hh, 2);
                    if (hh[0] | hh[1]) { out[0] = hh[0]; out[1] = hh[1]; }
                }
            }
            if (!(out[0] | out[1])) { r->result = -7; r->magic = 0; return; }
            {
                /* 12 lanes: Entity is in deze ABI 1 lane (zie SET_ENTITY_VELOCITY), dus
                 * child(1), parent(1), bone(1), pos(2), rot(2), 4 bools, vertex(1). */
                uint64_t at[12];
                at[0] = r->h[0];                        /* child: het object */
                at[1] = out[1];                         /* parent: het voertuig (pointer-woord, niet het type-woord) */
                at[2] = 0;                              /* boneIndex */
                at[3] = fx_xy(r->x, r->y);              /* offset x,y */
                at[4] = fx_float(r->z);                 /* offset z */
                at[5] = 0;                              /* rot x,y */
                at[6] = 0;                              /* rot z */
                at[7] = 0; at[8] = 1; at[9] = 1; at[10] = 0;
                at[11] = 0;                             /* vertexIndex */
                fx_native((uintptr_t)0x6f63bb0u, at, 12, out);
                r->result = 1;
            }
        } else if (r->op == 28) {
            /* object laten volgen: h[0],h[1] = objecthandle, x,y,z = offset */
            if (!r->h[0] && !r->h[1]) { r->result = -5; r->magic = 0; return; }
            s_objH[0] = r->h[0]; s_objH[1] = r->h[1];
            s_objOff[0] = r->x; s_objOff[1] = r->y; s_objOff[2] = r->z;
            s_objOn = 1;
            r->result = 1;
        } else if (r->op == 29) {
            /* tweede volger: h[0],h[1] = handle, x,y,z = offset */
            if (!r->h[0] && !r->h[1]) { r->result = -5; r->magic = 0; return; }
            s_objH2[0] = r->h[0]; s_objH2[1] = r->h[1];
            s_objOff2[0] = r->x; s_objOff2[1] = r->y; s_objOff2[2] = r->z;
            s_objOn2 = 1;
            r->result = 1;
        } else if (r->op == 30) {
            /* het laatst geziene voertuig aandrijven: x,y,z = snelheid */
            {
                uint64_t hh[2] = { s_vehH[0], s_vehH[1] };
                uint64_t a[4];
                if (!(hh[0] | hh[1]) && s_vehEntry) {
                    ((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)((uintptr_t)s_vehEntry, hh, 2);
                }
                if (!(hh[0] | hh[1])) { r->result = -5; r->magic = 0; return; }
                a[0] = hh[0]; a[1] = hh[1];
                a[2] = fx_xy(r->x, r->y); a[3] = fx_float(r->z);
                fx_native((uintptr_t)0x6f61490u, a, 4, 0);   /* SET_ENTITY_VELOCITY */
                r->result = 1;
            }
        } else if (r->op == 31) {
            /* onthoud het dichtstbijzijnde voertuig-entry zodat de volgers de boot kunnen volgen */
            FxEntity pe;
            float px, py, pz, best = 1e30f;
            uint64_t bentry = 0;
            if (!fx_player(&pe)) { r->result = -5; r->magic = 0; return; }
            {
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 1 };
                NativeVector3 pp = nat_vec3(0x6f5d2e0u, pa, 3);
                px = pp.x; py = pp.y; pz = pp.z;
            }
            {
                uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
                if (pool) {
                    uint8_t* e = *(uint8_t**)pool;
                    uint32_t st = *(uint32_t*)(pool + 8);
                    uint32_t n = *(uint32_t*)(pool + 0xc);
                    if (e && st >= 160 && st <= 0x4000 && n && n <= 0x1000) {
                        for (uint32_t i = 0; i < n; ++i) {
                            uint64_t v = (uint64_t)(uintptr_t)(e + (uint64_t)i * (uint64_t)st);
                            float w[3];
                            float dx, dy, dz, d2;
                            if (!veh_entry_coords(v, w)) continue;
                            dx = w[0] - px; dy = w[1] - py; dz = w[2] - pz;
                            d2 = dx * dx + dy * dy + dz * dz;
                            if (d2 < best) { best = d2; bentry = v; }
                        }
                    }
                }
            }
            s_vehEntry = bentry;
            r->result = bentry ? 1 : -6;
        } else if (r->op == 32) {
            /* sonde: pools in de buurt van de voertuigpool aftasten en hun eerste modelhash loggen */
            extern uint8_t ol_scratch[0x400];
            volatile uint32_t* out = (volatile uint32_t*)(void*)(ol_scratch + 0x240);
            uintptr_t base = (uintptr_t)GAME_VEHICLE_POOL;
            int n = 0;
            for (int i = 0; i < 8; ++i) out[i * 6 + 0] = 0;
            for (int32_t off = -0x200; off <= 0x200; off += 8) {
                uintptr_t g = base + (uintptr_t)(intptr_t)off;
                uint8_t* pool;
                uint8_t* e;
                uint32_t st, cnt;
                uint64_t info, hash;
                if (g < 0x10000ull) continue;
                pool = *(uint8_t**)(void*)g;
                if ((uintptr_t)pool < 0x100000000ull || ((uintptr_t)pool & 7ull)) continue;
                e = *(uint8_t**)(void*)pool;
                st = *(uint32_t*)(void*)(pool + 8);
                cnt = *(uint32_t*)(void*)(pool + 0xc);
                if (!e || (uintptr_t)e < 0x100000000ull || st < 16 || st > 0x4000 || !cnt || cnt > 0x1000) continue;
                info = *(uint64_t*)(void*)(e + 0x20);
                if (info < 0x10000ull || (info & 7ull)) continue;
                hash = *(uint64_t*)(void*)((uintptr_t)info + 0x60);
                if (!hash) continue;
                out[n * 6 + 0] = (uint32_t)(g & 0xffffffffu);
                out[n * 6 + 1] = (uint32_t)(g >> 32);
                out[n * 6 + 2] = st;
                out[n * 6 + 3] = cnt;
                out[n * 6 + 4] = (uint32_t)(hash & 0xffffffffu);
                out[n * 6 + 5] = (uint32_t)(hash >> 32);
                if (++n >= 8) break;
            }
            out[8 * 6] = (uint32_t)n;
            r->result = n;
        } else if (r->op == 33) {
            /* model-info van het gespawnde object: id, entity, info, hash naar 0x280 */
            extern uint8_t ol_scratch[0x400];
            volatile uint64_t* o = (volatile uint64_t*)(void*)(ol_scratch + 0x280);
            uint32_t id = spooner_spawn_object_id();
            uintptr_t ent = id ? spooner_spawn_resolve(id) : 0;
            uint64_t info = 0, hh = 0;
            if (ent) {
                info = *(uint64_t*)(void*)(ent + 0x20);
                if (info >= 0x10000ull && !(info & 7ull)) hh = *(uint64_t*)(void*)((uintptr_t)info + 0x60);
            }
            o[0] = id; o[1] = (uint64_t)ent; o[2] = info; o[3] = hh;
            r->result = ent ? 1 : -6;
        } else if (r->op == 34) {
            /* model-info van het dichtstbijzijnde voertuig: entity, info, hash naar 0x2a0 */
            extern uint8_t ol_scratch[0x400];
            volatile uint64_t* o = (volatile uint64_t*)(void*)(ol_scratch + 0x2a0);
            FxEntity pe; float px, py, pz, best = 1e30f; uint64_t bent = 0, info = 0, hh = 0;
            o[0] = o[1] = o[2] = o[3] = 0;
            if (!fx_player(&pe)) { r->result = -5; r->magic = 0; return; }
            {
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 1 };
                NativeVector3 pp = nat_vec3(0x6f5d2e0u, pa, 3);
                px = pp.x; py = pp.y; pz = pp.z;
            }
            {
                uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
                if (pool) {
                    uint8_t* e = *(uint8_t**)pool;
                    uint32_t st = *(uint32_t*)(pool + 8);
                    uint32_t n = *(uint32_t*)(pool + 0xc);
                    if (e && st >= 160 && st <= 0x4000 && n && n <= 0x1000) {
                        for (uint32_t i = 0; i < n; ++i) {
                            uint64_t v = (uint64_t)(uintptr_t)(e + (uint64_t)i * (uint64_t)st);
                            float w[3];
                            float dx, dy, dz, d2;
                            if (!veh_entry_coords(v, w)) continue;
                            dx = w[0] - px; dy = w[1] - py; dz = w[2] - pz;
                            d2 = dx * dx + dy * dy + dz * dz;
                            if (d2 < best) { best = d2; bent = v; }
                        }
                    }
                }
            }
            if (bent) {
                info = *(uint64_t*)(void*)(bent + 0x20);
                if (info >= 0x10000ull && !(info & 7ull)) hh = *(uint64_t*)(void*)((uintptr_t)info + 0x60);
            }
            o[0] = bent; o[1] = info; o[2] = hh; o[3] = (uint64_t)(int64_t)best;
            r->result = bent ? 1 : -6;
        } else if (r->op == 35) {
            /* 0x80 bytes van h[0] naar scratch+0x340 */
            extern uint8_t ol_scratch[0x400];
            uint8_t* src = (uint8_t*)(uintptr_t)r->h[0];
            uint8_t* dst = ol_scratch + 0x340;
            uint64_t v;
            if (!r->h[0] || ((r->h[0]) & 7ull)) { r->result = -5; r->magic = 0; return; }
            for (int i = 0; i < 16; ++i) {
                v = *(uint64_t*)(void*)(src + i * 8);
                *(uint64_t*)(void*)(dst + i * 8) = v;
            }
            r->result = 1;
        } else if (r->op == 36) {
            /* poke: schrijf h[1] als u64 naar adres h[0] */
            if (!r->h[0] || (r->h[0] & 7ull)) { r->result = -5; r->magic = 0; return; }
            *(volatile uint64_t*)(void*)(uintptr_t)r->h[0] = r->h[1];
            r->result = 1;
        } else if (r->op == 38) {
            /* modelhash -> spawnindex van het menu */
            int ix = veh_table_index(r->h[0]);
            r->result = ix;
        } else if (r->op == 39) {
            /* speler uit het voertuig zetten zonder controller: SET_PED_INTO_VEHICLE(ped,0,-2) */
            FxEntity pe;
            uint64_t a[5];
            if (!fx_player(&pe)) { r->result = -5; r->magic = 0; return; }
            a[0] = pe.slot[0]; a[1] = pe.slot[1];
            a[2] = 0; a[3] = 0;
            a[4] = (uint64_t)(int64_t)(-2);
            fx_native((uintptr_t)0x6eed140u, a, 5, 0);
            {
                uint64_t v[4] = { 0, 0, 0, 0 };
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 0 };
                fx_native((uintptr_t)0x6eeeb50u, pa, 3, v);
                r->result = (v[0] | v[1]) ? 1 : 0;
            }
        } else if (r->op == 40) {
            /* TASK_LEAVE_VEHICLE met negen lanes: [ped(2), vehicle(2), 5x vlag] */
            FxEntity pe;
            uint64_t v[4] = { 0, 0, 0, 0 };
            uint64_t a[9];
            if (!fx_player(&pe)) { r->result = -5; r->magic = 0; return; }
            {
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 0 };
                fx_native((uintptr_t)0x6eeeb50u, pa, 3, v);
            }
            if (!(v[0] | v[1])) { r->result = -6; r->magic = 0; return; }
            a[0] = pe.slot[0]; a[1] = pe.slot[1];
            a[2] = v[1]; a[3] = v[0];
            a[4] = 0; a[5] = 0; a[6] = 0; a[7] = 0; a[8] = 0;
            fx_native((uintptr_t)0x7125e90u, a, 9, 0);
            {
                uint64_t w[4] = { 0, 0, 0, 0 };
                uint64_t pa[3] = { pe.slot[0], pe.slot[1], 0 };
                fx_native((uintptr_t)0x6eeeb50u, pa, 3, w);
                r->result = (w[0] | w[1]) ? 1 : 0;
            }
        } else if (r->op == 41) {
            /* vloerzone: de eerste vier roster-objecten worden de dragers. x = pivot onder ped-Z,
             * y,z = celmaat langs de zone-assen */
            int got = 0;
            int maxk = (r->dx >= 1.0f && r->dx <= 4.0f) ? (int)r->dx : 4;
            for (int k = 0; k < 4; ++k) {
                FxEntity e;
                s_zone.h[k][0] = s_zone.h[k][1] = 0; s_zone.placed[k] = 0;
                if (k < maxk && spooner_effects_entry(k, &e)) {
                    uint64_t fz[3] = { e.slot[0], e.slot[1], 1 };
                    s_zone.h[k][0] = e.slot[0]; s_zone.h[k][1] = e.slot[1];
                    fx_native((uintptr_t)0x6f641e0u, fz, 3, 0);
                    ++got;
                }
            }
            s_zone.pivot = r->x; s_zone.gx = r->y; s_zone.gy = r->z;
            r->result = got;
        } else if (r->op == 42) {
            /* vloerzone: x,y = midden, z = ped-Z op de vloer, dx,dy = halve lengte/breedte,
             * h[0] = cos (laag) en sin (hoog) van de yaw als floatbits, h[1] = 1 aan / 0 uit */
            uint32_t cb = (uint32_t)(r->h[0] & 0xffffffffu), sb = (uint32_t)(r->h[0] >> 32);
            uint32_t yb = (uint32_t)(r->h[1] >> 32);
            __builtin_memcpy(&s_zone.yaw, &yb, 4); s_zone.nav = 0; s_zone.vticks = 0;
            if ((r->h[1] & 0xffffffffu) && !s_zone.strip && (s_zone.gx < 0.2f || s_zone.gy < 0.2f)) { r->result = -5; r->magic = 0; return; }
            s_zone.cx = r->x; s_zone.cy = r->y; s_zone.fz = r->z;
            s_zone.hx = r->dx; s_zone.hy = r->dy;
            __builtin_memcpy(&s_zone.cs, &cb, 4); __builtin_memcpy(&s_zone.sn, &sb, 4);
            s_zone.on = (r->h[1] & 0xffffffffu) ? 1 : 0; s_zone.n = s_zone.in = s_zone.mv = 0;
            for (int k = 0; k < 4; ++k) s_zone.placed[k] = 0;
            s_zone.stripPlaced = 0;
            if (s_zone.on && s_zone.strip) zone_strip();
            else if (s_zone.on) { zone_cell(0, 0); zone_cell(1, 0); zone_cell(0, 1); zone_cell(1, 1); }
            r->result = s_zone.on;
        } else if (r->op == 43) {
            /* varende zone: x,y = verplaatsing per tick in meters, z = aantal ticks */
            s_zone.vx = r->x; s_zone.vy = r->y; s_zone.vticks = (int)r->z;
            r->result = s_zone.vticks;
        } else if (r->op == 45) {
            /* autopilot: x = snelheid in m/tick (negatief = achteruit), y = doelkoers in graden,
             * z = ticks, dx = maximale draaisnelheid in graden/tick */
            s_zone.spd = r->x; s_zone.tgt = r->y; s_zone.rate = r->dx > 0.0f ? r->dx : 0.05f;
            s_zone.nav = 1; s_zone.vticks = (int)r->z;
            r->result = s_zone.vticks;
        } else if (r->op == 46) {
            /* romp: roster-index x volgt de zone met lokale offset (y, z), hoogte dx en yaw-offset dy */
            FxEntity e;
            if (r->x < 0.0f) { s_zone.hull[0] = s_zone.hull[1] = 0; r->result = 0; }
            else if (!spooner_effects_entry((int)r->x, &e)) { r->result = -6; }
            else {
                s_zone.hull[0] = e.slot[0]; s_zone.hull[1] = e.slot[1];
                s_zone.hox = r->y; s_zone.hoy = r->z; s_zone.hoz = r->dx; s_zone.hyaw = r->dy;
                s_zone.hsign = r->h[0] == 1 ? -1.0f : 1.0f;
                { uint64_t fz[3] = { e.slot[0], e.slot[1], 1 }; fx_native((uintptr_t)0x6f641e0u, fz, 3, 0); }
                zone_hull();
                r->result = 1;
            }
        } else if (r->op == 48) {
            /* romp uitlezen naar 0x2c0: positie (3 floats), heading, rotatie (3 floats), zone-yaw */
            extern uint8_t ol_scratch[0x400];
            volatile float* o = (volatile float*)(void*)(ol_scratch + 0x2c0);
            uint64_t ca[3] = { s_zone.hull[0], s_zone.hull[1], 1 };
            uint64_t ra[3] = { s_zone.hull[0], s_zone.hull[1], 2 };
            NativeVector3 c, rt;
            NativeResult hr;
            if (!(s_zone.hull[0] | s_zone.hull[1])) { r->result = -6; r->magic = 0; return; }
            c = nat_vec3(0x6f5d2e0u, ca, 3);
            hr = nat_result((uintptr_t)0x6f5eaf0u, ca, 2);
            rt = nat_vec3(0x6f60530u, ra, 3);
            o[0] = c.x; o[1] = c.y; o[2] = c.z; o[3] = *(float*)(void*)&hr.slot[0];
            o[4] = rt.x; o[5] = rt.y; o[6] = rt.z; o[7] = s_zone.yaw;
            r->result = 1;
        } else if (r->op == 47) {
            /* strook: x = aantal tegels (0 = uit), y = hart-op-hart afstand, z = roster-index om over
             * te slaan (de romp), dx = pivot onder ped-Z. Neemt roster-objecten op volgorde. */
            int want = (int)r->x, skip = (int)r->z, got = 0;
            if (want < 0 || want > 8) { r->result = -5; r->magic = 0; return; }
            for (int k = 0; k < 64 && got < want; ++k) {
                FxEntity e;
                if (k == skip) continue;
                if (!spooner_effects_entry(k, &e)) break;
                s_zone.sh[got][0] = e.slot[0]; s_zone.sh[got][1] = e.slot[1];
                { uint64_t fz[3] = { e.slot[0], e.slot[1], 1 }; fx_native((uintptr_t)0x6f641e0u, fz, 3, 0); }
                ++got;
            }
            s_zone.strip = got; s_zone.stripGap = r->y; s_zone.pivot = r->dx; s_zone.stripPlaced = 0;
            s_zone.stripNoRot = r->dy != 0.0f ? 1 : 0;
            r->result = got;
        } else if (r->op == 44) {
            /* botsvloer: x,y = halve maten van het bereik; x <= 0 herstelt. z != 0: daarna verversen */
            int rc = bound_floor(r->x, r->y);
            if (rc > 0 && r->z != 0.0f) bound_refresh();
            r->result = rc;
        } else if (r->op == 26) {
            /* Model-info hash van een poolslot vervangen: x = slot, h[0] = nieuwe hash.
             * Dit is de UFO-truc: het voertuig houdt zijn physics en besturing, alleen het
             * gerenderde model verandert. De host vindt het slot met op 23. */
            uint8_t* pool = *(uint8_t**)(uintptr_t)GAME_VEHICLE_POOL;
            uint32_t idx = (uint32_t)r->x;
            if (!pool || !r->h[0]) { r->result = -5; r->magic = 0; return; }
            {
                uint8_t* e = *(uint8_t**)pool;
                uint32_t st = *(uint32_t*)(pool + 8);
                uint32_t n = *(uint32_t*)(pool + 0xc);
                if (!e || st < 160 || st > 0x4000 || idx >= n) { r->result = -6; r->magic = 0; return; }
                {
                    uint8_t* v = e + (uint64_t)idx * (uint64_t)st;
                    uint64_t info = *(uint64_t*)(v + 0x20);
                    if (info < 0x10000ull || info > 0x7fffffff0000ull) { r->result = -7; r->magic = 0; return; }
                    *(uint64_t*)((uintptr_t)info + 0x60) = r->h[0];
                    r->result = (int32_t)idx;
                }
            }
        } else {
            r->result = -2;
        }
        r->magic = 0;
    }
    /* pool_step(); voorlopig uit */
    scan_tick();
    verify_tick();
    follow_tick();
    obj_follow_tick();
    zone_tick();
    boat_tick();
    flatdeck_tick();
    /* De voertuighaak vult g_vsLast en wist hem de volgende tick weer. Daarom onthouden we elke
     * niet-lege waarde meteen, zodat de warp niet afhangt van de volgorde van de twee ticks. */
    if (g_vsLast[0] | g_vsLast[1]) {
        s_lastVeh[0] = g_vsLast[0];
        s_lastVeh[1] = g_vsLast[1];
    }
    if (s_wantModel) {
        if (!s_warpVeh) s_wantModel = 0;                 /* gewarpt: klaar */
        else if (s_wait > 0) --s_wait;
        else if (s_tries < 3) { g_vsReq = (uintptr_t)s_wantModel; ++s_tries; s_wait = 60; }
        else s_wantModel = 0;                            /* opgegeven na drie pogingen */
    }
    if (s_warpVeh && (s_lastVeh[0] | s_lastVeh[1])) {
        FxEntity pe;
        if (fx_player(&pe)) {
            uint64_t a[4];
            a[0] = pe.slot[0]; a[1] = pe.slot[1]; a[2] = s_lastVeh[0]; a[3] = s_lastVeh[1];
            fx_native((uintptr_t)0x6ef1830u, a, 4, 0);   /* SET_PED_INTO_VEHICLE(ped, veh, seat) */
            s_warpVeh = 0;
        }
    }
    if (!s_deck.active) return;
    if (s_deck.driveTicks > 0) {
        const float dt = 0.02f;
        float stepx = s_deck.fx * s_deck.driveSpeed * dt;
        float stepy = s_deck.fy * s_deck.driveSpeed * dt;
        --s_deck.driveTicks;
        s_deck.dx += stepx;
        s_deck.dy += stepy;
        s_deck.cx += stepx;
        s_deck.cy += stepy;
        apply_group(s_deck.dx, s_deck.dy);
        carry_player(stepx, stepy);
        return;
    }
    {
        const float dt = 0.02f;
        float target = (g_padButtons & PAD_UP) ? 2.0f : ((g_padButtons & PAD_DOWN) ? -1.0f : 0.0f);
        static float speed;
        float stepx = 0.0f, stepy = 0.0f;
        if (speed < target) { speed += 1.0f * dt; if (speed > target) speed = target; }
        else if (speed > target) { speed -= 2.0f * dt; if (speed < target) speed = target; }
        if (g_padButtons & PAD_LEFT) { float t = s_deck.fx; s_deck.fx = t - s_deck.fy * 0.0042f; s_deck.fy = s_deck.fy + t * 0.0042f; }
        if (g_padButtons & PAD_RIGHT) { float t = s_deck.fx; s_deck.fx = t + s_deck.fy * 0.0042f; s_deck.fy = s_deck.fy - t * 0.0042f; }
        if (speed == 0.0f) return;
        stepx = s_deck.fx * speed * dt;
        stepy = s_deck.fy * speed * dt;
        s_deck.dx += stepx;
        s_deck.dy += stepy;
        s_deck.cx += stepx;
        s_deck.cy += stepy;
        apply_group(s_deck.dx, s_deck.dy);
        carry_player(stepx, stepy);
    }
}
