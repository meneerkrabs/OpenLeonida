"""Weapon > Aimbot (v0.6 p221): the exact addresses, lanes and constants of the v0.6
disassembly (leonida06-menu.elf, tick .text 0xae50..0xb804 plus the helpers), pinned against
src/weapon_aimbot2.c.

The embedded C stub answers the game calls with scripted world state and records every
fx_native/fx_call; this file asserts the call sequences, the slot counts, the packed
arguments and the numeric results, plus the handler/constant defines in the source. The
recoil/sway tests also check exact writes and rollback in the recording arena.
"""
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / "src"
MODULE = SRC / "weapon_aimbot2.c"

PED0, PED1 = 0x1111, 0x2222
H_RELEASE = 0x6F07EB0
H_VEHICLE = 0x6EEEB50
H_AIMING = 0x707DB30
H_AIM_WRITE = 0x6F1EC60
H_KNOCKDOWN = 0x70374D0
H_KNOCK_FORCE = 0x6F55D00
H_CAMERA = 0x6F1B410
H_PROJECTILE = 0x6FC89D0
H_RAY_START = 0x70D06F0
H_RAY_GET = 0x70CF0A0
H_HELD_HASH = 0x717D7E0
F_SECOND_PED = 0x707C390
F_FROM_HANDLE = 0xACCC70
F_TO_HANDLE = 0xC962F0
F_PED_SETTINGS = 0x73A3C0
F_PED_CLASS = 0x4226D0
F_PED_CLASS2 = 0x897140
F_WEAPON_LOOKUP = 0x1ED7BE0
F_COMPONENT_CLASS = 0xAC6080
F_COMPONENT_OCC = 0x411560
F_COMPONENT_MODEL = 0x82DE50

WEAPON_HASH = 0xABCD123
WEAPON_ID = 0x42
AIM_WEAPONS = [0x588D49F4, 0x9B40CFEC, 0xB1466F77, 0xE9008DDD, 0x25E81695, 0xD6187DF6,
               0xEC4B1C5E, 0x82065DDF, 0xE1233CF9, 0x9C63898A, 0xD4C691CB]


def f32(x):
    return struct.unpack("f", struct.pack("f", x))[0]


def fbits(x):
    return struct.unpack("I", struct.pack("f", f32(x)))[0]


def xy_slot(v):
    return struct.unpack("<Q", struct.pack("<ff", v[0], v[1]))[0]


def lane_float(slot):
    return struct.unpack("f", struct.pack("I", slot & 0xFFFFFFFF))[0]


def heading_of(a, b):
    """0x15b90e.c: the heading of (-a, b), the polynomial of .rodata 0xd3620..0xd3938.
    Every step is a binary32 op, exactly as the -O0 build of the module computes it."""
    y = f32(-a)
    x = f32(b)
    ay = abs(y)
    ax = abs(x)
    steep = ay > ax
    hi = ay if steep else ax
    if not hi > 0.0:
        return 0.0
    t = f32((ax if steep else ay) / hi)
    s = f32(t * t)
    v = f32(f32(f32(-0.0117212003) * s) + f32(0.0526533201))
    v = f32(f32(v * s) - f32(0.116432868))
    v = f32(f32(v * s) + f32(0.193543464))
    v = f32(f32(v * s) - f32(0.332623482))
    v = f32(f32(v * s) + f32(0.999977231))
    r = f32(t * v)
    if steep:
        r = f32(f32(1.57079637) - r)
    if x < 0.0:
        r = f32(f32(3.14159274) - r)
    if r == 0.0:
        return 0.0
    return f32(-r) if y < 0.0 else r


STUB = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "fx.h"
#include "weapon_menu.h"
#include "weapon_effects.h"
#include "weapon_aimbot2.h"

#define PED0 0x1111ull
#define PED1 0x2222ull
#define AIM_W3 0xE9008DDDu
static uint32_t c_fbits(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }

WeaponMenuState g_weapon;
#define WH 0xABCD123u
#define WH_ID 0x42u
#define WH_FLAGS 0u
#define WH_SLOT 0x2a
const WeaponListEntry kWeaponList[WEAPON_LIST_COUNT] = {
    [WH_SLOT] = {WH, 0, WH_ID, 0, 0, 0, 0, 0, WH_FLAGS, 0},
};

/* ---- memory window: the fixed game data addresses map to offsets, objects are bump-allocated ---- */
#define MEMBASE 0x10000000ull
static uint8_t mem[1 << 18];
static uint64_t bump = 0x1000;
#define OFF_STATES 0x10     /* 0xb4f6398: pointer to the state bytes */
#define OFF_EXCL 0x18       /* 0xb570508: pointer to the exclusion table */
#define OFF_EXCLCAP 0x20    /* 0xb570510: cap u32 */
#define OFF_REGROOT 0x28    /* 0xc986260: registry root pointer */
#define OFF_CAMFWD 0x30     /* 0xdc26980: 3 floats */
#define OFF_LOCAL 0x40      /* 0xe0dbcb0: local ped pointer */
#define OFF_POOL 0x48       /* 0xe0ece80: pool pointer */

static uint8_t* xp(uint64_t a, int len)
{
    if (a == 0xb4f6398ull) return mem + OFF_STATES;
    if (a == 0xb570508ull) return mem + OFF_EXCL;
    if (a == 0xb570510ull) return mem + OFF_EXCLCAP;
    if (a == 0xc986260ull) return mem + OFF_REGROOT;
    if (a == 0xdc26980ull) return mem + OFF_CAMFWD;
    if (a == 0xe0dbcb0ull) return mem + OFF_LOCAL;
    if (a == 0xe0ece80ull) return mem + OFF_POOL;
    if (a >= MEMBASE && a + (uint64_t)len <= MEMBASE + sizeof mem) return mem + (a - MEMBASE);
    return 0;
}
uint32_t fx_read32(uintptr_t a) { uint8_t* p = xp(a, 4); uint32_t v = 0; if (p) memcpy(&v, p, 4); return v; }
int g_writes;
void fx_write16(uintptr_t a, uint16_t v) { ++g_writes; memcpy(xp(a, 2), &v, 2); }
void fx_write32(uintptr_t a, uint32_t v) { ++g_writes; memcpy(xp(a, 4), &v, 4); }
uint64_t fx_read64(uintptr_t a) { uint8_t* p = xp(a, 8); uint64_t v = 0; if (p) memcpy(&v, p, 8); return v; }

static uint64_t arena(uint32_t size)
{
    uint64_t a = MEMBASE + bump;
    bump = (bump + size + 15u) & ~15ull;
    return a;
}
static void p32(uint64_t at, uint32_t v) { memcpy(xp(at, 4), &v, 4); }
static void p64(uint64_t at, uint64_t v) { memcpy(xp(at, 8), &v, 8); }
static void pf(uint64_t at, float v) { p32(at, c_fbits(v)); }

int fx_player(FxEntity* out) { out->slot[0] = PED0; out->slot[1] = PED1; return 1; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; out->x = 100.0f; out->y = 200.0f; out->z = 30.0f; return 1; }
uint64_t fx_float(float v) { return c_fbits(v); }
uint64_t fx_xy(float x, float y) { float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }
FxVec3 fx_vec3(const uint64_t out[4]) { float f[4]; memcpy(f, out, 16); return (FxVec3){f[0], f[1], f[2]}; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }

/* ---- scripted world ---- */
static FxVec3 s_cam = {90.0f, 200.0f, 30.0f};
static FxVec3 s_fwd = {1.0f, 0.0f, 0.0f};
static int s_player_enabled = 1;
static uint32_t s_held_hash;
static int s_ray_blocked;
static int s_knock_down;      /* the 0x70374d0 result bit */
static int s_aiming;          /* the 0x707db30 result bit */
static uint64_t s_vehicle[2]; /* the 0x6eeeb50 result */
static uint32_t s_class;      /* the 0xac6080 object +0xc4 */
static uint64_t s_occ;        /* the 0x411560 object, 0 = none */
static uint64_t s_model;      /* the 0x82de50 object, 0 = none */

/* handle <-> object tables (game 0xaccc70 / 0xc962f0) */
#define MAXOBJ 8
static struct { uint64_t obj, h0, h1; } s_objs[MAXOBJ];
static int s_nobjs;
static void reg_obj(uint64_t obj, uint64_t h0, uint64_t h1)
{
    s_objs[s_nobjs].obj = obj; s_objs[s_nobjs].h0 = h0; s_objs[s_nobjs].h1 = h1; ++s_nobjs;
}

/* a ped object with an identity matrix at (x, y, z) */
static uint64_t make_ped(float x, float y, float z, uint32_t id, uint64_t archetype)
{
    uint64_t p = arena(0x300);
    p32(p + 0x30, 3);
    p32(p + 0x9c, id);
    p64(p + 0x20, archetype);
    p32(p + 0xe8, 0);
    pf(p + 0x40, 1.0f); pf(p + 0x44, 0); pf(p + 0x48, 0);
    pf(p + 0x50, 0); pf(p + 0x54, 1.0f); pf(p + 0x58, 0);
    pf(p + 0x60, 0); pf(p + 0x64, 0); pf(p + 0x68, 1.0f);
    pf(p + 0x70, x); pf(p + 0x74, y); pf(p + 0x78, z);
    p32(p + 0x5c, 0); p32(p + 0x6c, 0);
    p32(p + 0x7c, 0);
    p64(p + 0x38, 0x100800);        /* pointer-ok for FUN_0015c049 */
    return p;
}

/* weapon settings S with the field map of FUN_001685b5 and the saved u16 at +0x30 */
static uint64_t first_field, registry_value;
static uint64_t make_settings(void)
{
    uint64_t s = arena(0x100);
    uint32_t saved = 0x1234;
    memcpy(xp(s + 0x30, 4), &saved, 2);
    p32(s + 0x5c, 0); p32(s + 0x6c, 0);   /* scales 1.0 */
    uint64_t n0 = arena(0x40);            /* name[0] node: 8 fields at +0x10 */
    first_field = n0 + 0x10;
    p64(n0, 0xa78d3b8ull);
    for (int i = 0; i < 8; ++i) p32(n0 + 0x10 + 4u * (uint32_t)i, 100u + (uint32_t)i);
    uint64_t n1 = arena(0x40);            /* name[1] node: 6 fields at +0x08 */
    p64(n1, 0xa78d418ull);
    for (int i = 0; i < 6; ++i) p32(n1 + 0x08 + 4u * (uint32_t)i, 200u + (uint32_t)i);
    uint64_t n2 = arena(0x80);            /* name[2] node: 1 + 4 + 1 + 4 fields */
    p64(n2, 0xa78d4d8ull);
    p32(n2 + 0x18, 300);
    for (int i = 0; i < 4; ++i) p32(n2 + 0x20 + 4u * (uint32_t)i, 301u + (uint32_t)i);
    p32(n2 + 0x48, 305);
    for (int i = 0; i < 4; ++i) p32(n2 + 0x50 + 4u * (uint32_t)i, 306u + (uint32_t)i);
    uint64_t subs = arena(0x40);
    uint64_t nodes = arena(0x20);
    p64(nodes, n0);
    p64(nodes + 8, n1);
    p64(nodes + 16, n2);
    p64(subs + 8, nodes);                 /* j = 0: the 0x18-stride slot pointer */
    p32(subs + 0x10, 3);                  /* its u16 node count */
    uint64_t entry = arena(0x40);
    p64(entry + 8, n0);                   /* the inline node */
    p64(entry + 0x30, subs);
    uint64_t arr = arena(0x10);
    p64(arr, entry);
    uint64_t map = arena(0x40);
    p32(map, 0xa518270u);
    p64(map + 0x20, arr);
    p32(map + 0x28, 1);
    uint64_t root = arena(0x10);
    p64(root + 0x10, map);
    p64(s + 0x70, root);
    return s;
}

static void setup_registry_one(uint32_t hash, uint16_t saved)
{
    /* FUN_001688d1: root -> list -> entry -> hash table with one bucket chain */
    uint64_t value = arena(0x40);
    p32(value + 8, hash);
    uint16_t sv = saved;
    memcpy(xp(value + 0x30, 4), &sv, 2);
    uint64_t node = arena(0x20);
    p32(node, hash);
    p64(node + 8, value);
    uint64_t ht = arena(0x40);
    p64(ht + (uint64_t)(hash % 8u) * 8u, node);
    uint64_t entry = arena(0x30);
    p64(entry + 0x18, ht);
    p32(entry + 0x20, 8);
    uint64_t list = arena(0x10);
    p64(list, entry);
    uint64_t root = arena(0x10);
    p32(root + 4, 1);
    p64(root + 8, list);
    registry_value = value + 0x30;
    p64(0xc986260ull, root);
}

static uint64_t g_lookup_obj;  /* the 0x1ed7be0 result */
static uint64_t g_settings;    /* its +0x28 */

static uint64_t g_arch;    /* the shared human archetype, rebuilt by reset_world */

static void reset_world(void)
{
    memset(mem, 0, sizeof mem);
    bump = 0x1000;
    if (!g_arch) g_arch = arena(0x300);
    p32(g_arch + 0x264, 0xf6a70676u);             /* human */
    p64(g_arch + 0x60, 0x1234);
    s_cam = (FxVec3){90.0f, 200.0f, 30.0f};
    s_fwd = (FxVec3){1.0f, 0.0f, 0.0f};
    s_player_enabled = 1;
    s_held_hash = 0;
    s_ray_blocked = 0;
    s_knock_down = 0;
    s_aiming = 0;
    s_vehicle[0] = s_vehicle[1] = 0;
    s_class = 7;
    s_occ = 0;
    s_model = 0;
    s_nobjs = 0;
    g_lookup_obj = 0;
    g_settings = 0;
    memset(&g_weapon, 0, sizeof g_weapon);
    weapon_aimbot2_reset();
    float fwd[3] = {s_fwd.x, s_fwd.y, s_fwd.z};
    memcpy(xp(0xdc26980ull, 12), fwd, 12);
    /* the state-byte array behind 0xb4f6398: index 0x1111 & 0x1ffff = 0x1111 */
    uint64_t states = arena(0x20000);
    p64(0xb4f6398ull, states);
    /* the ped pool at 0xe0ece80: filled per scenario */
    /* the local ped pointer at 0xe0dbcb0: set per scenario */
    weapon_aimbot2_reset();
}

static uint64_t setup_pool(uint64_t* peds, int n)
{
    uint64_t pool = arena(0x30);
    uint64_t slots = arena(0x20);
    for (int i = 0; i < n; ++i) p32(slots + 4u * (uint32_t)i, 0x1ffffu);
    p64(pool, peds[0]);                   /* pool base = the strided entity array */
    p32(pool + 8, 0x300);
    p32(pool + 0xc, (uint32_t)n);
    p64(pool + 0x20, slots);
    p64(0xe0ece80ull, pool);
    return pool;
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    printf("CALLF 0x%lx %d", (unsigned long)fn, n);
    for (int i = 0; i < n; ++i) printf(" %llu", (unsigned long long)args[i]);
    printf("\n");
    uint64_t r = 0;
    switch ((uint32_t)fn) {
    case 0xaccc70u: { /* Entity -> object */
        const FxEntity* e = (const FxEntity*)(uintptr_t)args[0];
        for (int i = 0; i < s_nobjs; ++i)
            if (s_objs[i].h0 == e->slot[0] && s_objs[i].h1 == e->slot[1]) r = s_objs[i].obj;
        break;
    }
    case 0xc962f0u: { /* object -> Entity */
        FxEntity* e = (FxEntity*)(uintptr_t)args[1];
        for (int i = 0; i < s_nobjs; ++i)
            if (s_objs[i].obj == args[0]) { e->slot[0] = s_objs[i].h0; e->slot[1] = s_objs[i].h1; }
        r = 1;
        break;
    }
    case 0x73a3c0u: r = 0; break;         /* no settings object -> plain ped candidate */
    case 0x4226d0u: r = 0x51; break;
    case 0x897140u: r = 0x52; break;
    case 0x1ed7be0u: r = (args[0] == WH_ID) ? g_lookup_obj : 0; break;
    case 0xac6080u: {                     /* the player class-info object */
        uint64_t c = arena(0x100);
        p32(c + 0xc4, s_class);
        r = c;
        break;
    }
    case 0x411560u: r = s_occ; break;
    case 0x82de50u: r = s_model; break;
    default: break;
    }
    printf("RET 0x%lx %llu\n", (unsigned long)fn, (unsigned long long)r);
    return r;
}

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    printf("CALL 0x%lx %d", (unsigned long)handler, slots);
    for (int i = 0; i < slots; ++i) printf(" %llu", (unsigned long long)args[i]);
    printf("\n");
    if (out) memset(out, 0, 4 * sizeof(uint64_t));
    switch ((uint32_t)handler) {
    case 0x707c390u: /* second ped: none */
        break;
    case 0x6eeeb50u: /* GET_VEHICLE_PED_IS_IN of the player */
        if (out) { out[0] = s_vehicle[0]; out[1] = s_vehicle[1]; }
        break;
    case 0x707db30u: /* aiming */
        if (out) out[0] = (uint64_t)(s_aiming & 1);
        break;
    case 0x6f1b410u: /* camera origin */
        if (out) {
            float v[4] = {s_cam.x, s_cam.y, s_cam.z, 0.0f};
            memcpy(out, v, 16);
        }
        break;
    case 0x70d06f0u: /* ray start */
        if (out) out[0] = 0x5a5a;
        break;
    case 0x70cf0a0u: { /* ray result */
        if (!out) break;
        int32_t* flag = (int32_t*)(uintptr_t)args[1];
        *flag = s_ray_blocked;
        float zero[3] = {0, 0, 0};
        memcpy((void*)(uintptr_t)args[2], zero, sizeof zero);
        out[0] = s_ray_blocked ? 2 : 0;
        break;
    }
    case 0x70374d0u: /* knockdown: bit 0 = already down */
        if (out) out[0] = (uint64_t)(s_knock_down & 1);
        break;
    case 0x717d7e0u: /* held weapon hash */
        if (slots >= 3) memcpy((void*)(uintptr_t)args[2], &s_held_hash, 4);
        break;
    default:
        break;
    }
}

int main(void)
{
    printf("SCENARIO pre\n");                     /* nothing enabled: the tick is silent */
    reset_world();
    weapon_aimbot2_tick(100, 0, 0, 0);

    printf("SCENARIO release\n");                 /* row 1: the L2 release behavior */
    reset_world();
    s_player_enabled = 0;
    weapon_aimbot2_tick(0, 5, 0, 0);              /* key 5 goes down */
    weapon_aimbot2_tick(29, 5, 0, 0);             /* still under the 30-frame window */
    weapon_aimbot2_tick(30, 5, 0, 0);             /* fires the release call and clears */
    weapon_aimbot2_tick(31, 5, 0, 0);             /* re-arms, no second call */

    printf("SCENARIO registry\n");                /* rows 8/9: register, save, zero, restore */
    reset_world();
    g_weapon.noRecoil = 1;
    s_held_hash = WH;
    uint64_t s = make_settings();
    uint64_t lk = arena(0x40);
    p64(lk + 0x28, s);
    uint64_t chk = arena(0x10);
    p32(chk + 8, WH_ID);
    p64(s + 0x10, chk);
    g_lookup_obj = lk;
    g_settings = s;
    setup_registry_one(AIM_W3, 0x4321);           /* value u16 0x4321 at +0x30 */
    weapon_handling_tick();                       /* register + field-map save */
    weapon_handling_tick();                       /* same weapon: zero */
    assert(!fx_read32(first_field) && !fx_read32(registry_value));
    g_weapon.noRecoil = 0;
    weapon_handling_tick();                       /* restore */
    assert(fx_read32(first_field) == 100 && fx_read32(registry_value) == 0x4321);
    printf("REGCOUNT %d\n", weapon_aimbot2_registry_count());
    printf("FIELDWRITES %d\n", weapon_aimbot2_field_writes());
    printf("FIELDCOUNT %d\n", weapon_aimbot2_field_count());

    printf("SCENARIO sway\n");
    reset_world();
    setup_registry_one(0xd4c691cbu, 0x3456);
    p32(registry_value, 0xabcd3456);
    g_weapon.noSway = 1;
    weapon_handling_tick();
    assert(fx_read32(registry_value) == 0xabcd0000);
    g_weapon.noSway = 0;
    weapon_handling_tick();
    assert(fx_read32(registry_value) == 0xabcd3456);
    g_weapon.noSway = 1;
    weapon_handling_tick();
    setup_registry_one(0xd4c691cbu, 0x7fff); /* same hash, different allocation */
    g_weapon.noSway = 0;
    weapon_handling_tick();
    assert(fx_read32(registry_value) == 0x7fff);
    printf("SWAY RESTORED\n");

    printf("SCENARIO happy\n");                   /* rows 1/2/4: aim write, then projectile */
    reset_world();
    g_weapon.aimbotHold = 1;
    g_weapon.silentAim = 1;
    g_weapon.silentAimMode = 0;
    s_held_hash = WH;
    uint64_t ped = make_ped(110.0f, 200.0f, 30.0f, 0x1111, g_arch);
    reg_obj(ped, 0x77, 0x88);
    uint64_t local = make_ped(100.0f, 200.0f, 30.0f, 0x999, g_arch);
    reg_obj(local, PED0, PED1);
    p64(0xe0dbcb0ull, local);
    uint64_t peds[1] = {ped};
    setup_pool(peds, 1);
    weapon_aimbot2_tick(100, 0, 0, 0x100);        /* even frame: search + aim write */
    s_class = 8;
    weapon_aimbot2_tick(101, 0, 0, 0x100);        /* slot50 via the class change: projectile */

    printf("SCENARIO knock\n");                   /* row 3: camera lock + knockdown jets */
    reset_world();
    g_weapon.aimbotHold = 1;
    g_weapon.silentAim = 1;
    g_weapon.silentAimMode = 2;
    s_held_hash = WH;
    s_class = 7;                                  /* the class keeps changing: slot50 every tick */
    ped = make_ped(110.0f, 200.0f, 30.0f, 0x1111, g_arch);
    reg_obj(ped, 0x77, 0x88);
    local = make_ped(100.0f, 200.0f, 30.0f, 0x999, g_arch);
    reg_obj(local, PED0, PED1);
    p64(0xe0dbcb0ull, local);
    setup_pool(peds, 1);
    weapon_aimbot2_tick(100, 0, 0, 0x100);        /* search + aim write, slot50 stays 0 */
    s_class = 8;
    weapon_aimbot2_tick(102, 0, 0, 0x100);        /* slot50 (102-0): lock + first jet */
    s_class = 9;
    weapon_aimbot2_tick(103, 0, 0, 0x100);        /* inside the 10-frame jet cadence: silent */
    s_class = 10;
    weapon_aimbot2_tick(113, 0, 0, 0x100);        /* 113-102 >= 10: the second jet */

    printf("SCENARIO aimat\n");                   /* row 4: the 0.65 fraction */
    reset_world();
    g_weapon.aimbotHold = 1;
    g_weapon.silentAim = 1;
    s_held_hash = WH;
    ped = make_ped(110.0f, 200.0f, 30.0f, 0x1111, g_arch);
    reg_obj(ped, 0x77, 0x88);
    local = make_ped(100.0f, 200.0f, 30.0f, 0x999, g_arch);
    reg_obj(local, PED0, PED1);
    p64(0xe0dbcb0ull, local);
    setup_pool(peds, 1);
    g_weapon.aimAt = 1;
    weapon_aimbot2_tick(100, 0, 0, 0x100);

    printf("SCENARIO police\n");                  /* row 6: the two attach hashes */
    reset_world();
    g_weapon.aimbotHold = 1;
    s_held_hash = WH;
    ped = make_ped(110.0f, 200.0f, 30.0f, 0x1111, g_arch);
    reg_obj(ped, 0x77, 0x88);
    local = make_ped(100.0f, 200.0f, 30.0f, 0x999, g_arch);
    reg_obj(local, PED0, PED1);
    p64(0xe0dbcb0ull, local);
    setup_pool(peds, 1);
    uint64_t att = arena(0x200);
    p32(att + 0x10, 0xa49e591cu);
    p32(att + 0x14 + 5u, 9);                      /* cls 9: not 1/2, >= 4 */
    p32(att + 0x146, 3);
    uint64_t model = arena(0x80);
    p64(model + 0x50, att);
    s_model = model;
    uint64_t lst = arena(0x200);                  /* the game-side exclusion list object */
    p32(lst + 0x146, 5);                          /* the class-byte index into att + 0x14 */
    uint64_t tbl = arena(0x40);
    p64(tbl, 0x6f0783f5ull);
    p64(tbl + 8, lst);
    p64(0xb570508ull, tbl);
    p32(0xb570510ull, 4);
    uint64_t saved_class = s_class;
    weapon_aimbot2_tick(100, 0, 0, 0x100);        /* police off: the ped is skipped */
    g_weapon.targetPolice = 1;
    s_class = saved_class + 1;
    weapon_aimbot2_tick(102, 0, 0, 0x100);        /* police on: accepted (slot50 via class) */

    printf("SCENARIO occupants\n");               /* row 7: the seat bit */
    reset_world();
    g_weapon.aimbotHold = 1;
    s_held_hash = WH;
    ped = make_ped(110.0f, 200.0f, 30.0f, 0x1111, g_arch);
    reg_obj(ped, 0x77, 0x88);
    local = make_ped(100.0f, 200.0f, 30.0f, 0x999, g_arch);
    reg_obj(local, PED0, PED1);
    p64(0xe0dbcb0ull, local);
    setup_pool(peds, 1);
    uint64_t occ = arena(0x40);
    p32(occ + 0x10, 0x20u);
    s_occ = occ;
    weapon_aimbot2_tick(100, 0, 0, 0x100);        /* occupants off: skipped */
    g_weapon.targetVehicleOccupants = 1;
    weapon_aimbot2_tick(102, 0, 0, 0x100);        /* on: accepted (slot50 via class change) */

    printf("SCENARIO animals\n");                 /* row 5: the human archetype gate */
    reset_world();
    g_weapon.aimbotHold = 1;
    s_held_hash = WH;
    uint64_t beast = arena(0x300);
    p32(beast + 0x264, 0x51555441u);              /* not the human hash */
    ped = make_ped(110.0f, 200.0f, 30.0f, 0x1111, beast);
    reg_obj(ped, 0x77, 0x88);
    local = make_ped(100.0f, 200.0f, 30.0f, 0x999, g_arch);
    reg_obj(local, PED0, PED1);
    p64(0xe0dbcb0ull, local);
    uint64_t peds2[1] = {ped};
    setup_pool(peds2, 1);
    weapon_aimbot2_tick(100, 0, 0, 0x100);        /* animals off: no candidate */
    g_weapon.targetAnimals = 1;
    weapon_aimbot2_tick(102, 0, 0, 0x100);        /* on: accepted (even frame) */
    return 0;
}
"""


class Aimbot2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        exe = pathlib.Path(cls.tmp.name) / "weapon-aimbot2"
        subprocess.run(
            [os.getenv("CC", "cc"), "-std=c17", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
             "-DWEAPON_AIMBOT2_TEST", "-x", "c", "-", str(MODULE), "-lm", "-o", str(exe)],
            input=STUB, text=True, check=True, timeout=60)
        out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        if out.returncode:
            raise AssertionError(out.stderr or out.returncode)
        cls.out = out.stdout
        cls.source = MODULE.read_text()
        cls.scenarios = {}
        current = None
        for line in cls.out.splitlines():
            if line.startswith("SCENARIO "):
                current = line.split(None, 1)[1]
                cls.scenarios[current] = []
            elif line.startswith(("CALL ", "CALLF ")) and current:
                parts = line.split()
                fn = int(parts[1], 16)
                n = int(parts[2])
                args = [int(x) for x in parts[3:]]
                cls.scenarios[current].append((fn, n, args))
            elif current and line.split(":")[0] in ("REGCOUNT", "FIELDWRITES", "FIELDCOUNT"):
                k, v = line.split()
                cls.scenarios[current].append((k, 0, int(v)))
            elif current and any(line.startswith(k) for k in ("REGCOUNT", "FIELDWRITES", "FIELDCOUNT")):
                k, v = line.split()
                cls.scenarios[current].append((k, 0, int(v)))

    def calls(self, name, fn=None):
        return [c for c in self.scenarios[name] if c[0] == fn] if fn else self.scenarios[name]

    def test_scenarios_ran(self):
        for name in ("pre", "release", "registry", "happy", "knock", "aimat",
                     "police", "occupants", "animals"):
            self.assertIn(name, self.scenarios)

    def test_pre_tick_is_silent(self):
        self.assertEqual(self.scenarios["pre"], [])

    # ---- row 1: the L2 gate and release (0xae50..0xaea3) ----
    def test_release_behavior(self):
        calls = [c for c in self.calls("release") if c[0] == H_RELEASE]
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0][1], 1)                       # one pointer slot
        self.assertGreater(calls[0][2][0], 0x10000)            # the 0x4a0 probe buffer
        # nothing else runs in this scenario: the call is the first log line
        self.assertEqual(self.scenarios["release"].index(calls[0]), 0)

    def test_sway_restores_only_the_same_owner(self):
        self.assertIn("SWAY RESTORED", self.out)

    # ---- rows 8/9: registry, save map and rollback ----
    def test_registry_registers_the_recoil_hash_and_saves_the_field_map(self):
        reg = [c for c in self.scenarios["registry"] if isinstance(c[0], int) and c[0] == "REGCOUNT"]
        sc = {c[0]: c[2] for c in self.scenarios["registry"] if isinstance(c[0], str)}
        self.assertEqual(sc["REGCOUNT"], 0)   # restored and cleared on the third tick
        self.assertEqual(sc["FIELDCOUNT"], 32)  # 8 + 6 + (1 + 4 + 1 + 4) + inline 8 = 24? no: 8+8+6+10
        self.assertEqual(sc["FIELDWRITES"], 67)
        # the save pass ran once: one 0x1ed7be0 lookup pair per tick for the held weapon
        lookups = [c for c in self.calls("registry", F_WEAPON_LOOKUP)]
        self.assertEqual([c[2] for c in lookups], [[WEAPON_ID], [WEAPON_ID], [WEAPON_ID]])

    # ---- rows 1/2/4: the aim write and the shot override ----
    def test_aim_write_lanes(self):
        writes = [c for c in self.calls("happy") if c[0] == H_AIM_WRITE]
        self.assertEqual(len(writes), 2)
        self.assertEqual([c[1] for c in writes], [2, 2])
        aim_z = f32(f32(0.2) + 30.0)                   # mat_point (0, 0, 0.2) on the matrix
        dx = f32(110.0 - 90.0)
        dy = f32(200.0 - 200.0)
        dz = f32(aim_z - 30.0)
        d2d = f32((f32(dx * dx) + f32(dy * dy)) ** 0.5)  # 0xb53c..0xb545
        hdg = heading_of(dx, dy)                       # 0xb477
        hdg = f32(hdg - heading_of(0.0, 1.0))          # 0xb4a3: self = the local ped object
        pitch = heading_of(dz, d2d)                    # 0xb552
        for w in writes:
            self.assertEqual(lane_float(w[2][0]), hdg)              # slot 0 low: the heading
            self.assertEqual(lane_float(w[2][0] >> 32), 0.0)        # vinsertps zero lane
            self.assertEqual(lane_float(w[2][1]), pitch)            # slot 1 low: the pitch
            self.assertEqual(lane_float(w[2][1] >> 32), 0.0)

    def test_projectile_lanes(self):
        shots = [c for c in self.calls("happy") if c[0] == H_PROJECTILE]
        self.assertEqual(len(shots), 1)
        s = shots[0]
        self.assertEqual(s[1], 12)
        aim = (110.0, 200.0, f32(f32(0.2) + 30.0))
        dx = f32(aim[0] - 100.0)
        dy = f32(aim[1] - 200.0)
        dz = f32(f32(aim[2] - 30.0) - 0.6)              # 0xb60f then 0xd376c (0xb625)
        dist = f32((f32(f32(dx * dx) + f32(dy * dy)) + f32(dz * dz)) ** 0.5)  # 0xb644
        scale = f32(dist + 0.01)                        # 0xb667
        d = (f32(dx / scale), f32(dy / scale), f32(dz / scale))  # 0xb67a..0xb693
        start = (f32(aim[0] - f32(0.75 * d[0])), f32(aim[1] - f32(0.75 * d[1])),
                 f32(aim[2] - f32(0.75 * d[2])))        # 0xb741/0xb746
        end = (f32(aim[0] + f32(0.3 * d[0])), f32(aim[1] + f32(0.3 * d[1])),
               f32(aim[2] + f32(0.3 * d[2])))           # 0xb75c/0xb77b
        slots = s[2]
        self.assertEqual(slots[0], xy_slot(start[:2]))
        self.assertEqual(slots[1], fbits(start[2]))
        self.assertEqual(slots[2], xy_slot(end[:2]))
        self.assertEqual(slots[3], fbits(end[2]))
        self.assertEqual(slots[4], 50)                  # 0xb6fb
        self.assertEqual(slots[5], 1)                   # 0xb734
        self.assertEqual(slots[6], WEAPON_HASH)         # 0xb738: the held hash
        self.assertEqual(slots[7], PED0)
        self.assertEqual(slots[8], PED1)
        self.assertEqual(slots[9], 1)                   # 0xb750
        self.assertEqual(slots[10], 0xBF800000)         # 0xb73c: -1.0f
        self.assertEqual(slots[11], 1)                  # 0xb758

    def test_search_uses_one_flag_ray_and_honours_odd_frames(self):
        rays = [c for c in self.calls("happy") if c[0] == H_RAY_START]
        self.assertEqual(len(rays), 1)                  # the even-frame search only
        ray = rays[0]
        self.assertEqual(ray[1], 8)
        self.assertEqual(ray[2][4], 1)                  # the wrapper flags slot: 1 (0x6833c)
        self.assertEqual(ray[2][5:], [PED0, PED1, 0])   # the player ped is the ray origin owner
        start_z = lane_float(ray[2][1])
        self.assertAlmostEqual(start_z, 30.6, delta=1e-4)  # player z + 0.6 (0xd36ec)
        # tick 101 is odd... but the gate comes from the cache; only one search total
        vehicle = [c for c in self.calls("happy") if c[0] == H_VEHICLE]
        self.assertEqual(len(vehicle), 2)
        self.assertEqual([c[1] for c in vehicle], [3, 3])
        self.assertEqual([c[2] for c in vehicle], [[PED0, PED1, 0], [PED0, PED1, 0]])

    # ---- row 3: camera lock and the knockdown jets ----
    def test_knockdown_lock_and_force_lanes(self):
        knocks = [c for c in self.calls("knock") if c[0] == H_KNOCKDOWN]
        forces = [c for c in self.calls("knock") if c[0] == H_KNOCK_FORCE]
        self.assertEqual(len(knocks), 2)                # two jet attempts in the two ticks
        self.assertEqual([c[1] for c in knocks], [2, 2])
        self.assertEqual(knocks[0][2], [0x77, 0x88])    # the target handle
        self.assertEqual(len(forces), 2)
        f = forces[0]
        self.assertEqual(f[1], 8)
        # slot 0 = fx_xy(ix, iy): pos - 0.8*dir with dir = (10, 0)/10 (0xd3708)
        self.assertAlmostEqual(lane_float(f[2][0]), 109.2, delta=1e-3)
        self.assertAlmostEqual(lane_float(f[2][0] >> 32), 200.0, delta=1e-4)
        # slot 1 = fx_float(iz): pos z - 1.0 (0xd36fc)
        self.assertAlmostEqual(lane_float(f[2][1]), 29.0, delta=1e-4)
        self.assertEqual(f[2][2], 2)                    # the type lane, .rodata 0xd39d4 bits
        self.assertEqual(f[2][3:6], [0, 0, 0])          # 0x68a50 (vmovups zeroes the tail)
        self.assertEqual(f[2][6:], [1, 0])              # 0x68a55/0x68a5d
        # no projectile in the lock mode
        self.assertEqual([c for c in self.calls("knock") if c[0] == H_PROJECTILE], [])

    # ---- row 4: the two aim fractions ----
    def test_aim_at_fraction_switches_the_pitch(self):
        writes = [c for c in self.calls("aimat") if c[0] == H_AIM_WRITE]
        self.assertEqual(len(writes), 1)
        pitch = lane_float(writes[0][2][1])
        expected = heading_of(0.65, 20.0)               # aim z f32(0.65)+30 - cam, d2d 20
        self.assertAlmostEqual(pitch, expected, delta=1e-5)
        happy = [c for c in self.calls("happy") if c[0] == H_AIM_WRITE]
        self.assertNotEqual(pitch, lane_float(happy[0][2][1]))  # 0.2 vs 0.65

    # ---- row 6: the police hashes ----
    def test_police_gate(self):
        ticks = self.scenarios["police"]
        writes = [c for c in ticks if c[0] == H_AIM_WRITE]
        self.assertEqual(len(writes), 1)                # only the enabled tick writes

    # ---- row 7: the seat bit ----
    def test_occupant_gate(self):
        ticks = self.scenarios["occupants"]
        writes = [c for c in ticks if c[0] == H_AIM_WRITE]
        self.assertEqual(len(writes), 1)                # only the enabled tick writes

    # ---- row 5: the animal discriminator ----
    def test_animal_gate(self):
        ticks = self.scenarios["animals"]
        writes = [c for c in ticks if c[0] == H_AIM_WRITE]
        self.assertEqual(len(writes), 1)                # only with Target animals on

    # ---- source pins ----
    def test_source_pins_the_disassembly_values(self):
        pins = {
            "H_RELEASE_NOTIFY": "0x6f07eb0u",
            "H_VEHICLE_PED_IS_IN": "0x6eeeb50u",
            "H_AIMING": "0x707db30u",
            "H_AIM_WRITE": "0x6f1ec60u",
            "H_KNOCKDOWN": "0x70374d0u",
            "H_KNOCK_FORCE": "0x6f55d00u",
            "H_CAMERA_ORIGIN": "0x6f1b410u",
            "H_PROJECTILE": "0x6fc89d0u",
            "H_RAY_START": "0x70d06f0u",
            "H_RAY_GET": "0x70cf0a0u",
            "H_HELD_HASH": "0x717d7e0u",
            "A_PED_POOL": "0xe0ece80u",
            "A_LOCAL_PED": "0xe0dbcb0u",
            "A_ENTITY_STATES": "0xb4f6398u",
            "A_EXCL_TABLE": "0xb570508u",
            "A_EXCL_KEY": "0x6f0783f5u",
            "A_EXCL_CAP": "0xb570510u",
            "A_ENTITY_FROM_HANDLE": "0xaccc70u",
            "A_HANDLE_FROM_ENTITY": "0xc962f0u",
            "A_PED_SETTINGS": "0x73a3c0u",
            "A_PED_CLASS": "0x4226d0u",
            "A_PED_CLASS2": "0x897140u",
            "A_WEAPON_LOOKUP": "0x1ed7be0u",
            "A_COMPONENT_CLASS": "0xac6080u",
            "A_COMPONENT_OCC": "0x411560u",
            "A_COMPONENT_MODEL": "0x82de50u",
            "A_WEAPON_REGISTRY": "0xc986260u",
            "A_CAM_FORWARD": "0xdc26980u",
            "K_RELEASE_FRAMES": "30u",
            "K_LATCH_WINDOW": "4u",
            "K_AIM_FLAG_MASK": "0x13u",
            "K_FLAG_DEFAULT": "0x10u",
            "K_UNHASH_A": "0x5595784fu",
            "K_UNHASH_B": "0xa2719263u",
            "K_FIELD_CAP": "0x40u",
            "K_REGISTRY_CAP": "0x14u",
            "K_MAP_MAGIC": "0xa518270u",
            "K_STATE_BYTE": "5u",
            "K_KNOCK_RANGE": "4.0f",
            "K_KNOCK_PULL": "0.8f",
            "K_KNOCK_Z": "(-1.0f)",
            "K_JETS": "4",
            "K_JET_FRAMES": "10u",
            "K_LOCK_DELAY": "10u",
            "K_SEARCH_RADIUS": "150.0f",
            "K_MIN_PLAYER_DIST": "1.0f",
            "K_DIR_EPS": "0.01f",
            "K_SCORE_BIAS": "2.0f",
            "K_NEAR_SCORE_R": "40.0f",
            "K_AIM_Z": "0.3f",
            "K_CAM_Z": "0.6f",
            "K_SILENT_MAX": "10.0f",
            "K_SHOT_AIM_BACK": "0.75f",
            "K_SHOT_AIM_FWD": "0.3f",
            "K_SHOT_Z_DROP": "0.6f",
            "K_SHOT_DAMAGE": "50u",
            "K_SHOT_MINUS1": "0xbf800000u",
            "K_HUMAN_MODEL": "0xf6a70676u",
            "K_POLICE_HASH_A": "0xa49e591cu",
            "K_POLICE_HASH_B": "0xad7b8c13u",
            "K_TYPE_BITS": "0x380000u",
            "K_TYPE_SKIP": "0x180000u",
            "K_SEAT_BIT": "0x20u",
        }
        for name, value in pins.items():
            self.assertIn(f"#define {name} {value}", self.source)
        self.assertIn("{0.2f, 0.65f}", self.source)      # .rodata 0xd4af0, row 4
        self.assertIn("{0.76999998f, 0.97000003f}", self.source)  # .rodata 0xd4730
        for h in AIM_WEAPONS:
            self.assertIn("0x%xu" % h, self.source)      # .rodata 0xfb720
        self.assertIn("g_weapon.aimbotHold", self.source)
        self.assertIn("g_weapon.silentAim", self.source)
        self.assertIn("g_weapon.silentAimMode", self.source)
        self.assertIn("g_weapon.aimAt", self.source)
        self.assertIn("g_weapon.targetAnimals", self.source)
        self.assertIn("g_weapon.targetPolice", self.source)
        self.assertIn("g_weapon.targetVehicleOccupants", self.source)
        self.assertIn("g_weapon.noRecoil", self.source)
        self.assertIn("g_weapon.noSway", self.source)


if __name__ == "__main__":
    unittest.main()
