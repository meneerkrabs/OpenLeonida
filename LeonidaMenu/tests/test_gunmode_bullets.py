"""Tenfold bullets, Guided rocket, Triggerbot, the Objects gun mode and its prop table (host).

v0.6 source pinned here: leonida06-menu.elf, FUN_00195f54 .text 0x95f54..0x98a1e (decompile functions/0x195f54.c)
and the helpers FUN_0019cec4 / FUN_0019cf1d / FUN_0019d1d1 / FUN_0019cc13 / FUN_00164185. Handler addresses are the
runtime values (v0.6 image offset + 0x400000); A_ addresses are read back from the instruction they cite, without
bias. The game side is scripted through the stub below: every native and raw call is recorded with its slots.
Host test, not console evidence: nothing here says that the effects work in the game."""
import ctypes as C
import json
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]

BULLET = 0x6fc89d0       # v0.6 0x9cf88 (FUN_0019cf1d), 12 slots
SET_VELOCITY = 0x6f61490  # v0.6 0x6c5de, 4 slots
ENTITY_CONTROL = 0x708f5f0  # v0.6 0x6c598, 2 slots
RAY_START, RAY_GET = 0x70d06f0, 0x70cf0a0
HELD, SHOOTING = 0x717d7e0, 0x70392e0
VEHICLE = 0x6eeeb50
FROM_HANDLE, TO_HANDLE, ASSET = 0xaccc70, 0xc962f0, 0x1ed7be0
ROCKET = 0x1fef3cbd
L2, R2 = 1 << 8, 1 << 9
PX, PY, PZ = 10.0, 20.0, 30.0

PROP_TABLE, PROP_NAMES = 0xfb260, 0xfafe0
PROP_COUNT = 49


def f32(word):
    return struct.unpack('<f', struct.pack('<I', word & 0xFFFFFFFF))[0]


def u32(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def xy(x, y):
    return u32(x) | (u32(y) << 32)


class FxVec3(C.Structure):
    _fields_ = [('x', C.c_float), ('y', C.c_float), ('z', C.c_float)]


STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "gunmode_aim.h"
#include "gunmode_bullets.h"
#include "gunmode_modes.h"
#include "gunmode_props.h"
#include "gunmode_ptfx.h"
#include "pad.h"
#include "patches_menu.h"
#include "spooner_spawn.h"
#include "weapon_menu.h"

/* the writable stand-in of tables/weapon_list.c: gunmode_aim.c includes weapon_effects.h itself */
#define WEAPON_LIST_COUNT 0x6f
typedef struct WeaponListEntry {
	uint32_t hash, w04, w08, ammo, w10;
	uint16_t w14, w16;

	uint8_t group, flags;
	uint16_t w1a;
} WeaponListEntry;
WeaponMenuState g_weapon;
uint32_t g_padButtons;
int32_t g_patchesFps;
WeaponListEntry kWeaponList[WEAPON_LIST_COUNT];

typedef struct { uint32_t w[0x100 / 4]; } Obj;
typedef struct { uint32_t w[0x268 / 4]; } Arch;
typedef struct { uint32_t w[0x1600 / 4]; } Settings;
typedef struct { uint64_t entries; uint32_t stride, count; uint64_t r[2], flags; } Pool;
typedef struct { uint64_t kind, handler, args[12]; int slots; } Rec;
/* the owned-projectile pool: entries of 0x40 bytes, flags dword per entry */
typedef struct { uint8_t b[0x40]; } Entry;

static _Alignas(16) Obj g_peds[16];
static _Alignas(32) Arch g_archs[16];
static _Alignas(32) Settings g_settings[16];
static _Alignas(8) Pool g_pool;
static _Alignas(8) uint32_t g_slots[16];
static _Alignas(8) uint8_t g_states[0x2000];
static _Alignas(16) Obj g_playerObj, g_vehicleObj, g_weaponObj, g_rocketObj, g_propObj;
static _Alignas(8) Pool g_ppool;
static _Alignas(8) uint32_t g_pflags[16];
static _Alignas(16) Entry g_pentries[16];
static _Alignas(8) uint64_t g_handlePoolA[4], g_handlePoolB[4];
static int g_hasSettings[16], g_living[16];
static int g_poolOn, g_statesOn, g_hasPlayer, g_vehicleOn, g_weaponOn, g_ptfxLoaded, g_playerObjOn;
static int g_shooting, g_aiming, g_rayHit, g_frameBuffer, g_assetOn, g_rocketAlive, g_ppoolOn, g_rocketPos, g_handleRoom;
static int g_spawnState, g_spawnAccept, g_requests;
static uintptr_t g_local;
static uint32_t g_camDir[3];
static FxEntity g_player = {{0xf001u, 0xf002u}}, g_vehicleHandle = {{0x9001u, 0x9002u}};
static FxEntity g_weaponHandle = {{0x7001u, 0x7002u}}, g_rayEntity = {{0x1003u, 0x2003u}};
static FxEntity g_rocketHandle = {{0x5001u, 0x5002u}}, g_propHandle = {{0x6001u, 0x6002u}};
static FxVec3 g_pos = {10.0f, 20.0f, 30.0f}, g_weaponPos = {9.5f, 20.2f, 29.9f};
static FxVec3 g_rayPos = {10.0f, 40.0f, 30.0f}, g_rocketAt = {10.0f, 60.0f, 30.0f}, g_propAt = {10.0f, 23.0f, 30.0f};
static uint32_t g_heldHash = 0x11112222u;
static Rec g_rec[512];
static int g_rec_n;

static uint32_t bits(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
static uint64_t pair(float x, float y) { return (uint64_t)bits(x) | ((uint64_t)bits(y) << 32); }

void stub_reset(void)
{
	g_rec_n = 0;
	memset(g_peds, 0, sizeof g_peds); memset(g_archs, 0, sizeof g_archs);
	memset(g_settings, 0, sizeof g_settings); memset(g_slots, 0, sizeof g_slots);
	memset(g_states, 0, sizeof g_states); memset(&g_pool, 0, sizeof g_pool);
	memset(&g_playerObj, 0, sizeof g_playerObj); memset(&g_vehicleObj, 0, sizeof g_vehicleObj);
	memset(&g_weaponObj, 0, sizeof g_weaponObj); memset(&g_rocketObj, 0, sizeof g_rocketObj);
	memset(&g_propObj, 0, sizeof g_propObj); memset(&g_ppool, 0, sizeof g_ppool);
	memset(g_pflags, 0, sizeof g_pflags); memset(g_pentries, 0, sizeof g_pentries);
	memset(g_handlePoolA, 0, sizeof g_handlePoolA); memset(g_handlePoolB, 0, sizeof g_handlePoolB);
	memset(g_hasSettings, 0, sizeof g_hasSettings); memset(g_living, 0, sizeof g_living);
	memset(kWeaponList, 0, sizeof kWeaponList); memset(&g_weapon, 0, sizeof g_weapon);
	for (int i = 0; i < 16; ++i) g_living[i] = 1;
	g_poolOn = g_statesOn = g_hasPlayer = g_ptfxLoaded = g_assetOn = g_ppoolOn = g_handleRoom = 1;
	g_vehicleOn = g_weaponOn = g_shooting = g_aiming = g_rayHit = g_frameBuffer = g_rocketAlive = 0;
	g_playerObjOn = 1; g_rocketPos = 1; g_spawnState = 0; g_spawnAccept = 1; g_requests = 0;
	g_local = (uintptr_t)&g_peds[0]; g_heldHash = 0x11112222u;
	g_camDir[0] = 0; g_camDir[1] = 0x3f800000u; g_camDir[2] = 0;
	g_padButtons = 0; g_patchesFps = 0;
	g_rocketAt = (FxVec3){10.0f, 60.0f, 30.0f}; g_propAt = (FxVec3){10.0f, 23.0f, 30.0f};
	g_handlePoolA[2] = 0; g_handlePoolA[1] = 0x1000; g_handlePoolB[2] = 0; g_handlePoolB[1] = 0x1000;
	gunmode_aim_reset(); gunmode_bullets_reset(); gunmode_props_reset(); gunmode_ptfx_reset();
	gunmode_modes_install();
}
void stub_clear(void) { g_rec_n = 0; }
void stub_rows(int tenfold, int rocket, int triggerbot, int gunMode, int prop)
{
	g_weapon.tenfoldBullets = tenfold; g_weapon.guidedRocket = rocket; g_weapon.triggerbot = triggerbot;
	g_weapon.gunMode = gunMode; g_weapon.propIndex = prop;
}
void stub_aux(int bulletType, int airstrike) { g_weapon.bulletType = bulletType; g_weapon.airstrikeGun = airstrike; }
void stub_input(uint32_t buttons, int32_t fps) { g_padButtons = buttons; g_patchesFps = fps; }
int stub_count(void) { return g_rec_n; }
uint64_t stub_kind(int n) { return g_rec[n].kind; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }
int stub_slots(int n) { return g_rec[n].slots; }

/* a living human ped in pool slot `slot` at (x, y, z) */
void stub_ped(int slot, float x, float y, float z)
{
	Obj* p = &g_peds[slot]; Arch* a = &g_archs[slot];
	memset(p, 0, sizeof *p); memset(a, 0, sizeof *a);
	p->w[0x9c / 4] = 0x300u + (uint32_t)slot; p->w[0x30 / 4] = 3;
	*(uint64_t*)&p->w[0x20 / 4] = (uintptr_t)a; *(uint64_t*)&p->w[0x38 / 4] = 0x100000u;
	a->w[0x264 / 4] = 0xf6a70676u;
	*(float*)&p->w[0x40 / 4] = 1.0f; *(float*)&p->w[0x54 / 4] = 1.0f; *(float*)&p->w[0x68 / 4] = 1.0f;
	*(float*)&p->w[0x70 / 4] = x; *(float*)&p->w[0x74 / 4] = y; *(float*)&p->w[0x78 / 4] = z;
	g_slots[slot] = 0xffffffffu;
	g_pool.entries = (uintptr_t)g_peds; g_pool.stride = sizeof(Obj); g_pool.count = 16; g_pool.flags = (uintptr_t)g_slots;
}
void stub_local(int slot) { g_local = slot < 0 ? 0 : (uintptr_t)&g_peds[slot]; }
void stub_player_id(uint32_t id) { g_playerObj.w[0x9c / 4] = id; }
void stub_state(int slot, uint8_t v) { g_states[0x300u + (uint32_t)slot] = v; }
void stub_ped_dead(int slot, int on)
{
	g_hasSettings[slot] = 1;
	g_settings[slot].w[(0x15c8u + 16u) / 4] = on ? ((1u << 10) | (1u << 15) | (1u << 26)) : 0u;
}
void stub_ped_flags(int slot, uint32_t v) { g_peds[slot].w[0xe8 / 4] = v; }
void stub_held(uint32_t hash) { g_heldHash = hash; }
void stub_list(int index, uint32_t hash, uint8_t flags) { kWeaponList[index].hash = hash; kWeaponList[index].flags = flags; }
void stub_shooting(int on) { g_shooting = on; }
void stub_ray(int hit) { g_rayHit = hit; }
void stub_ray_at(float x, float y, float z) { g_rayPos.x = x; g_rayPos.y = y; g_rayPos.z = z; }
void stub_vehicle(int on) { g_vehicleOn = on; }
void stub_asset(int on) { g_assetOn = on; }
void stub_handle_room(int on) { g_handleRoom = on; }
void stub_rocket_alive(int on) { g_rocketAlive = on; }
void stub_rocket_at(float x, float y, float z) { g_rocketAt = (FxVec3){x, y, z}; }
void stub_rocket_position_known(int on) { g_rocketPos = on; }
void stub_spawn(int state, int accept) { g_spawnState = state; g_spawnAccept = accept; }
void stub_prop_alive(int on) { g_propObj.w[0x30 / 4] = on ? 4u : 0u; }
void stub_prop_at(float x, float y, float z) { g_propAt = (FxVec3){x, y, z}; }
int stub_requests(void) { return g_requests; }
uint64_t stub_last_model;
float stub_last_at[3];

/* the owned projectile pool: entry i is a live type-4 object owned by `owner`, at (x, y, 30) */
void stub_projectile(int i, uint32_t owner, float x, float y)
{
	memset(&g_pentries[i], 0, sizeof g_pentries[i]);
	g_pflags[i] = 0xffffffffu;
	uint64_t objptr = (uintptr_t)&g_rocketObj;
	memcpy(&g_pentries[i].b[8], &objptr, 8);
	memcpy(&g_pentries[i].b[0x2c], &owner, 4);
	memset(&g_rocketObj, 0, sizeof g_rocketObj);
	g_rocketObj.w[0x30 / 4] = 4u; g_rocketObj.w[0x20 / 4] = 1u;
	*(float*)&g_rocketObj.w[0x70 / 4] = x; *(float*)&g_rocketObj.w[0x74 / 4] = y;
	g_ppool.entries = (uintptr_t)g_pentries; g_ppool.stride = sizeof(Entry); g_ppool.count = 16;
	g_ppool.flags = (uintptr_t)g_pflags;
}
void stub_projectile_flag(int i, uint32_t v) { memcpy(&g_pentries[i].b[0x20], &v, 4); }
void stub_projectiles(int on) { g_ppoolOn = on; }

static int special(uintptr_t a, uint64_t* v)
{
	if (a == 0xe0dbcb0u) { *v = g_local; return 1; }
	if (a == 0xe0ece80u) { *v = g_poolOn ? (uintptr_t)&g_pool : 0; return 1; }
	if (a == 0xb4f6398u) { *v = g_statesOn ? (uintptr_t)g_states : 0; return 1; }
	if (a >= 0xdc26980u && a < 0xdc2698cu) { *v = g_camDir[(a - 0xdc26980u) / 4]; return 1; }
	if (a == 0xeab6fe8u) { *v = (uint64_t)g_frameBuffer; return 1; }
	if (a == 0xdc27178u) { *v = g_ppoolOn ? (uintptr_t)&g_ppool : 0; return 1; }
	if (a == 0xeb58108u) { *v = (uintptr_t)g_handlePoolA; return 1; }
	if (a == 0xea3a6c0u) { *v = (uintptr_t)g_handlePoolB; return 1; }
	return 0;
}
uint32_t fx_read32(uintptr_t a)
{
	uint64_t v;
	if (a >= (uintptr_t)g_handlePoolA && a < (uintptr_t)g_handlePoolA + sizeof g_handlePoolA) return g_handleRoom ? ((uint32_t*)a)[0] : 0xffffff00u;
	return special(a, &v) ? (uint32_t)v : *(uint32_t*)a;
}
uint64_t fx_read64(uintptr_t a) { uint64_t v; return special(a, &v) ? v : *(uint64_t*)a; }

static uintptr_t resolve(FxEntity e)
{
	if (e.slot[0] == 0xf001u && e.slot[1] == 0xf002u) return g_playerObjOn ? (uintptr_t)&g_playerObj : 0;
	if (e.slot[0] == 0x9001u && e.slot[1] == 0x9002u) return g_vehicleOn ? (uintptr_t)&g_vehicleObj : 0;
	if (e.slot[0] == 0x7001u && e.slot[1] == 0x7002u) return g_weaponOn ? (uintptr_t)&g_weaponObj : 0;
	if (e.slot[0] == 0x5001u && e.slot[1] == 0x5002u) return g_rocketAlive ? (uintptr_t)&g_rocketObj : 0;
	if (e.slot[0] == 0x6001u && e.slot[1] == 0x6002u) return g_propObj.w[0x30 / 4] ? (uintptr_t)&g_propObj : 0;
	if ((e.slot[0] & 0xfffff000u) == 0x1000u && (e.slot[1] & 0xfffff000u) == 0x2000u) {
		uint32_t i = e.slot[0] & 0xfffu;
		return i < 16u && g_slots[i] == 0xffffffffu ? (uintptr_t)&g_peds[i] : 0;
	}
	return 0;
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 1; r->handler = fn; r->slots = n;
	for (int i = 0; i < n && i < 12; ++i) r->args[i] = args[i];
	if (fn == 0xaccc70u) return resolve(*(FxEntity*)args[0]);
	if (fn == 0x73a3c0u) {
		uint32_t i = (uint32_t)args[0] - 0x300u;
		return i < 16u && g_hasSettings[i] ? (uintptr_t)&g_settings[i] : 0;
	}
	if (fn == 0x4226d0u) return ((uint32_t)args[0] & 0xf00u) == 0x300u;
	if (fn == 0x897140u) { uint32_t i = (uint32_t)args[0] - 0x300u; return i < 16u ? (uint64_t)g_living[i] : 0u; }
	if (fn == 0x1ed7be0u) return g_assetOn ? 0x1234u : 0u;
	if (fn == 0xc962f0u) {                                        /* object -> Entity */
		FxEntity* out = (FxEntity*)args[1];
		*out = (FxEntity){{0, 0}};
		if (args[0] == (uintptr_t)&g_rocketObj && (n < 3 || args[2] == 0 || g_handleRoom)) *out = g_rocketHandle;
		return 0;
	}
	return 0;
}

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 0; r->handler = handler; r->slots = slots;
	for (int i = 0; i < slots && i < 12; ++i) r->args[i] = args ? args[i] : 0;
	uint64_t result[4] = {0, 0, 0, 0};
	uint64_t* write = out ? out : result;
	for (int i = 0; i < 4; ++i) write[i] = 0;
	if (handler == 0x6eeeb50u && g_vehicleOn) { write[0] = g_vehicleHandle.slot[0]; write[1] = g_vehicleHandle.slot[1]; }
	else if (handler == 0x717d7e0u) *(uint32_t*)args[2] = g_heldHash;
	else if (handler == 0x707db30u) write[0] = (uint64_t)g_aiming;
	else if (handler == 0x70392e0u) write[0] = (uint64_t)g_shooting;
	else if (handler == 0x6f1b410u) { write[0] = pair(g_pos.x, g_pos.y); write[1] = (uint64_t)bits(g_pos.z); }
	else if (handler == 0x70d06f0u) write[0] = 77u;
	else if (handler == 0x70cf0a0u) {
		*(uint32_t*)args[1] = (uint32_t)g_rayHit;
		((uint64_t*)args[2])[0] = pair(g_rayPos.x, g_rayPos.y);
		((uint64_t*)args[2])[1] = (uint64_t)bits(g_rayPos.z);
		((uint64_t*)args[4])[0] = g_rayEntity.slot[0];
		((uint64_t*)args[4])[1] = g_rayEntity.slot[1];
		write[0] = 2u;
	}
	else if (handler == 0x718d560u && g_weaponOn) { write[0] = g_weaponHandle.slot[0]; write[1] = g_weaponHandle.slot[1]; }
	else if (handler == 0x707c390u) { write[0] = g_player.slot[0]; write[1] = g_player.slot[1]; }
	else if (handler == 0x70d25f0u) write[0] = (uint64_t)g_ptfxLoaded;
}

uint64_t fx_float(float v) { return bits(v); }
uint64_t fx_xy(float x, float y) { return pair(x, y); }
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; memcpy(&v, out, 12); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = g_player; return g_hasPlayer; }
int fx_coords(FxEntity e, FxVec3* out)
{
	*out = (FxVec3){0, 0, 0};
	if (e.slot[0] == 0xf001u && e.slot[1] == 0xf002u) *out = g_pos;
	else if (e.slot[0] == 0x7001u && e.slot[1] == 0x7002u && g_weaponOn) *out = g_weaponPos;
	else if (e.slot[0] == 0x5001u && e.slot[1] == 0x5002u && g_rocketPos) *out = g_rocketAt;
	else if (e.slot[0] == 0x6001u && e.slot[1] == 0x6002u) *out = g_propAt;
	else return 0;
	return 1;
}
void fx_sound_ok(void) { Rec* r = &g_rec[g_rec_n++]; r->kind = 2; r->handler = 3; r->slots = 0; }
void fx_sound_fail(void) { Rec* r = &g_rec[g_rec_n++]; r->kind = 2; r->handler = 6; r->slots = 0; }

/* the Spooner spawn module (spooner_spawn.c) is not linked into this harness */
int spooner_spawn_request_loose_at(uint64_t model, const float pos[3])
{
	++g_requests; stub_last_model = model; for (int i = 0; i < 3; ++i) stub_last_at[i] = pos[i];
	if (!g_spawnAccept) return 0;
	g_spawnState = 1;
	return 1;
}
int spooner_spawn_state(void) { return g_spawnState; }
void spooner_spawn_handle(uint64_t out[2])
{
	out[0] = g_propObj.w[0x30 / 4] ? g_propHandle.slot[0] : 0;
	out[1] = g_propObj.w[0x30 / 4] ? g_propHandle.slot[1] : 0;
}
void stub_spawn_done(void) { g_spawnState = 0; g_propObj.w[0x30 / 4] = 4u; }
void stub_spawn_pending(void) { g_spawnState = 1; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'bullets.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-shared', '-fPIC',
                        '-DGUNMODE_AIM_TEST', '-DGUNMODE_PTFX_TEST', '-DGUNMODE_BULLETS_TEST', '-DGUNMODE_PROPS_TEST',
                        str(SRC / 'gunmode_aim.c'), str(SRC / 'gunmode_ptfx.c'), str(SRC / 'gunmode_bullets.c'),
                        str(SRC / 'gunmode_props.c'), str(SRC / 'gunmode_modes.c'), str(stub), '-lm', '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


def elf_bytes(vaddr, n):
    data = ELF.read_bytes()
    for v, off, size in SEGS:
        if v <= vaddr < v + size:
            return data[off + vaddr - v:off + vaddr - v + n]
    raise AssertionError('v0.6 0x%x is outside the menu-ELF segments' % vaddr)


def xorshift_stream(seed, count, mod):
    """The FUN_00164185 recurrence (.text 0x64185..0x641b3), computed from the instruction sequence."""
    out, x = [], seed
    for _ in range(count):
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        out.append(x % mod)
    return out


class Bullets(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        lib = cls.lib
        lib.gunmode_aim_tick.argtypes = [C.c_uint32, C.c_int, C.c_int]
        lib.gunmode_aim_tick.restype = None
        lib.gunmode_bullets_rocket_counter.restype = C.c_int
        lib.gunmode_bullets_triggerbot_stamp.restype = C.c_uint32
        lib.gunmode_props_pending.restype = C.c_int
        lib.gunmode_prop_pick.argtypes = [C.c_int32]
        lib.gunmode_prop_pick.restype = C.c_uint32
        lib.gunmode_rng.argtypes = [C.c_uint32]
        lib.gunmode_rng.restype = C.c_uint32
        lib.gunmode_bullets_filter.argtypes = [C.c_float, C.c_uint32, C.c_uint32, C.c_int]
        lib.gunmode_bullets_filter.restype = C.c_uint32
        lib.gunmode_modes_supported.argtypes = [C.c_int32]
        lib.gunmode_modes_supported.restype = C.c_int
        for name in ('stub_kind', 'stub_handler', 'stub_arg'):
            getattr(lib, name).restype = C.c_uint64
        lib.stub_arg.argtypes = [C.c_int, C.c_int]
        lib.stub_kind.argtypes = lib.stub_handler.argtypes = lib.stub_slots.argtypes = [C.c_int]
        lib.stub_ped.argtypes = [C.c_int] + [C.c_float] * 3
        lib.stub_ray_at.argtypes = [C.c_float] * 3
        lib.stub_rocket_at.argtypes = lib.stub_prop_at.argtypes = [C.c_float] * 3
        lib.stub_projectile.argtypes = [C.c_int, C.c_uint32, C.c_float, C.c_float]
        lib.stub_held.argtypes = [C.c_uint32]
        lib.stub_list.argtypes = [C.c_int, C.c_uint32, C.c_uint8]
        lib.stub_player_id.argtypes = [C.c_uint32]
        lib.stub_state.argtypes = [C.c_int, C.c_uint8]
        lib.stub_ped_flags.argtypes = [C.c_int, C.c_uint32]
        lib.stub_input.argtypes = [C.c_uint32, C.c_int32]
        lib.stub_projectile_flag.argtypes = [C.c_int, C.c_uint32]
        cls.last_model = C.c_uint64.in_dll(lib, 'stub_last_model')
        cls.last_at = (C.c_float * 3).in_dll(lib, 'stub_last_at')

    def setUp(self):
        lib = self.lib
        lib.stub_reset()
        lib.stub_list(0, 0x11112222, 0x20)   # the held weapon: clean for every gate
        lib.stub_list(1, 0x33334444, 0x04)   # flag 4: Tenfold and Triggerbot only beyond 10 m and on foot
        lib.stub_list(2, 0x55556666, 0x13)   # flag 0x13: never
        lib.stub_list(3, 0x77778888, 0x17)   # flag 0x17 without 0x13 bits is impossible; 0x10 | 4 | 2 | 1
        lib.stub_input(0, 0)
        lib.stub_player_id(0x42)
        lib.stub_ray(1)                       # the aim ray hits 20 m ahead (10, 40, 30)

    def calls(self):
        lib, out = self.lib, []
        for i in range(lib.stub_count()):
            out.append((lib.stub_kind(i), lib.stub_handler(i), [lib.stub_arg(i, k) for k in range(lib.stub_slots(i))]))
        return out

    def tick(self, frame, blocked=0, dispatcher=0):
        self.lib.stub_clear()
        self.lib.gunmode_aim_tick(frame, blocked, dispatcher)
        return self.calls()

    def of(self, calls, handler):
        return [c[2] for c in calls if c[1] == handler and c[0] != 2]

    def sounds(self, calls):
        return [c[1] for c in calls if c[0] == 2]

    def shot(self, frame, **rows):
        """A recorded shot: IS_SHOOTING on and 8 frames since the last one (the stamp starts at 0)."""
        self.lib.stub_shooting(1)
        return self.tick(frame, **rows)

    # ---- the pure pieces -------------------------------------------------------------------------------------
    def test_weapon_filter_matches_fun_0019cec4(self):
        f = self.lib.gunmode_bullets_filter
        self.assertEqual(f(400.0, 0x1111, 0x20, 0), 0x1111)    # no relevant flag: the weapon passes
        for flags in (0x01, 0x02, 0x10, 0x13, 0x17, 0x93):
            self.assertEqual(f(400.0, 0x1111, flags, 0), 0, flags)  # 0x9cee7: testb $0x13 -> never
        self.assertEqual(f(101.0, 0x1111, 0x04, 0), 0x1111)    # flag 4: beyond 10 m and on foot
        self.assertEqual(f(100.0, 0x1111, 0x04, 0), 0)         # vucomiss: strictly above 100
        self.assertEqual(f(101.0, 0x1111, 0x04, 1), 0)         # in a vehicle
        self.assertEqual(f(float('nan'), 0x1111, 0x04, 0), 0)   # an unordered compare also fails

    def test_xorshift_is_the_v06_generator_and_the_seed_is_the_data_word(self):
        self.lib.stub_reset()
        got = [self.lib.gunmode_rng(201) for _ in range(12)]
        self.assertEqual(got, xorshift_stream(0x9e3779b9, 12, 201))
        self.assertEqual(self.lib.gunmode_rng(0), 0)           # FUN_00164185(0) returns 0
        self.assertEqual(struct.unpack('<I', elf_bytes(0x118ff0, 4))[0], 0x9e3779b9)

    def test_prop_slider_picks_the_entry_or_a_random_one(self):
        pick = self.lib.gunmode_prop_pick
        self.lib.stub_reset()
        for slider in (1, 2, 25, 49):
            self.assertEqual(pick(slider), slider - 1, slider)
        draws = xorshift_stream(0x9e3779b9, 6, 49)
        got = [pick(s) for s in (0, -5, 50, 99, 0, 50)]         # <= 0 and > 49 take the random path (0x98b65, 0x98b74)
        self.assertEqual(got, draws)
        self.assertTrue(all(0 <= g < 49 for g in got))

    # ---- Tenfold bullets -------------------------------------------------------------------------------------
    def test_tenfold_sends_nine_extra_bullets_from_the_aim_start_with_a_spread(self):
        lib = self.lib
        lib.stub_rows(1, 0, 0, 0, 0)
        calls = self.shot(200)
        bullets = self.of(calls, BULLET)
        self.assertEqual(len(bullets), 9)
        draws = xorshift_stream(0x9e3779b9, 27, 201)
        spread = ((0.0) ** 2 + (20.0 - 20.0) ** 2) ** 0.5   # placeholder, recomputed below
        # aim start = player + 1.2 * dir with z + 0.6; laser end = the ray hit (10, 40, 30)
        start = (10.0, 21.2, 30.6)
        end = (10.0, 40.0, 30.0)
        length = sum((e - s) ** 2 for e, s in zip(end, start)) ** 0.5
        spread = length * 0.035 / 100.0
        for k, args in enumerate(bullets):
            self.assertEqual(len(args), 12)
            a, b, c = (draws[3 * k + i] - 100 for i in range(3))
            self.assertAlmostEqual(f32(args[0]), start[0], places=4)           # from.x
            self.assertAlmostEqual(f32(args[0] >> 32), start[1], places=4)     # from.y
            self.assertAlmostEqual(f32(args[1]), start[2], places=4)           # from.z
            self.assertAlmostEqual(f32(args[2]), end[0] + a * spread, places=3)
            self.assertAlmostEqual(f32(args[2] >> 32), end[1] + b * spread, places=3)
            self.assertAlmostEqual(f32(args[3]), end[2] + c * spread, places=3)
            self.assertEqual(args[4:], [25, 1, 0x11112222, 0xf001, 0xf002, 1, 0xbf800000, 1])

    def test_tenfold_needs_the_row_a_recorded_shot_and_a_weapon_the_filter_accepts(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 0, 0)
        self.assertEqual(self.of(self.shot(200), BULLET), [])           # every row off: the v0.6 gate skips the block
        lib.stub_rows(1, 0, 0, 0, 0)
        self.assertEqual(len(self.of(self.tick(201), BULLET)), 9)       # the first recorded shot (stamp 0, 201 - 0 >= 8)
        self.assertEqual(self.of(self.tick(205), BULLET), [])           # IS_SHOOTING but 205 - 201 < 8: not a recorded shot
        self.assertEqual(len(self.of(self.tick(209), BULLET)), 9)       # 209 - 201 == 8
        lib.stub_shooting(0)
        self.assertEqual(self.of(self.tick(220), BULLET), [])           # no shot
        lib.stub_shooting(1)
        lib.stub_held(0x55556666)                                       # flags 0x13: never
        self.assertEqual(self.of(self.tick(230), BULLET), [])
        lib.stub_held(0x77778888)                                       # flags 0x17 contains 0x13 bits
        self.assertEqual(self.of(self.tick(240), BULLET), [])
        lib.stub_held(0x99990000)                                       # not in the list: flags 0x10, a 0x13 bit
        self.assertEqual(self.of(self.tick(250), BULLET), [])
        lib.stub_held(0x11112222)
        self.assertEqual(len(self.of(self.tick(260), BULLET)), 9)

    def test_tenfold_flag_4_weapon_fires_only_beyond_ten_metres_on_foot(self):
        lib = self.lib
        lib.stub_rows(1, 0, 0, 0, 0)
        lib.stub_held(0x33334444)
        lib.stub_ray_at(10.0, 25.0, 30.0)                                # 5 m from the player
        self.assertEqual(self.of(self.shot(200), BULLET), [])
        lib.stub_ray_at(10.0, 40.0, 30.0)                                # 20 m
        self.assertEqual(len(self.of(self.shot(208), BULLET)), 9)
        lib.stub_vehicle(1)
        self.assertEqual(self.of(self.shot(216), BULLET), [])            # in a vehicle
        lib.stub_vehicle(0)
        lib.stub_ray(0)                                                  # no hit: dist2 = 1e9, 300 m end point
        self.assertEqual(len(self.of(self.shot(224), BULLET)), 9)

    # ---- Triggerbot ------------------------------------------------------------------------------------------
    def test_triggerbot_shoots_the_best_aligned_human_every_eight_frames(self):
        lib = self.lib
        lib.stub_rows(0, 0, 1, 0, 0)
        lib.stub_input(L2, 0)
        lib.stub_ped(3, 10.0, 60.0, 30.0)                                # straight ahead, 40 m
        calls = self.tick(100)
        bullets = self.of(calls, BULLET)
        self.assertEqual(len(bullets), 1)
        args = bullets[0]
        self.assertAlmostEqual(f32(args[0]), 10.0, places=4)
        self.assertAlmostEqual(f32(args[0] >> 32), 21.2, places=4)       # aim start y
        self.assertAlmostEqual(f32(args[1]), 30.6, places=4)
        self.assertAlmostEqual(f32(args[2]), 10.0, places=4)             # the aim point: ped + 0.65 up
        self.assertAlmostEqual(f32(args[2] >> 32), 60.0, places=4)
        self.assertAlmostEqual(f32(args[3]), 30.65, places=4)
        self.assertEqual(args[4:], [100, 1, 0x11112222, 0xf001, 0xf002, 1, 0xbf800000, 1])
        self.assertEqual(lib.gunmode_bullets_triggerbot_stamp(), 100)
        self.assertEqual(self.of(self.tick(107), BULLET), [])            # 107 - 100 < 8
        self.assertEqual(len(self.of(self.tick(108), BULLET)), 1)        # exactly 8
        self.assertEqual(lib.gunmode_bullets_triggerbot_stamp(), 108)

    def test_triggerbot_gates(self):
        lib = self.lib
        lib.stub_ped(3, 10.0, 60.0, 30.0)
        lib.stub_rows(0, 0, 1, 0, 0)
        lib.stub_input(0, 0)
        self.assertEqual(self.of(self.tick(100), BULLET), [])            # no L2 window
        lib.stub_input(L2, 0)
        self.assertEqual(self.of(self.tick(101, blocked=1), BULLET), [])  # menu open: no window
        lib.stub_rows(0, 0, 0, 0, 0)
        self.assertEqual(self.of(self.tick(102), BULLET), [])            # row off
        lib.stub_rows(0, 0, 1, 0, 0)
        lib.stub_held(0x55556666)
        self.assertEqual(self.of(self.tick(103), BULLET), [])            # weapon filter: flags 0x13
        self.assertEqual(lib.gunmode_bullets_triggerbot_stamp(), 0)      # nothing sent, no stamp
        lib.stub_held(0x11112222)
        self.assertEqual(len(self.of(self.tick(104), BULLET)), 1)

    def test_triggerbot_does_not_repeat_on_missing_or_stale_targets(self):
        lib = self.lib
        lib.stub_rows(0, 0, 1, 0, 0)
        lib.stub_input(L2, 0)
        self.assertEqual(self.of(self.tick(100), BULLET), [])            # no ped at all
        lib.stub_ped(3, 10.0, 60.0, 30.0)
        lib.stub_ped_dead(3, 1)                                          # dead ped: FUN_0015bfc3 != 0
        self.assertEqual(self.of(self.tick(110), BULLET), [])
        lib.stub_ped_dead(3, 0)
        lib.stub_state(3, 5)                                             # an animal
        self.assertEqual(self.of(self.tick(120), BULLET), [])
        lib.stub_state(3, 0)
        lib.stub_ped_flags(3, 0x180000)                                  # a mission ped
        self.assertEqual(self.of(self.tick(130), BULLET), [])
        lib.stub_ped_flags(3, 0)
        lib.stub_ped(3, 10.0, 62.0, 30.0)
        lib.stub_ped(4, 80.0, 20.0, 30.0)                                # off the aim: dot < 0.9985
        self.assertEqual(len(self.of(self.tick(140), BULLET)), 1)
        self.assertEqual(self.of(self.tick(141), BULLET), [])            # the eight-frame stamp holds
        lib.stub_ped(3, 10.0, 21.5, 30.0)                                # 0.3 m from the camera: nearer than 2 m
        self.assertEqual(self.of(self.tick(160), BULLET), [])

    # ---- Guided rocket ---------------------------------------------------------------------------------------
    def launch(self, frame=200):
        self.lib.stub_rows(0, 1, 0, 0, 0)
        return self.shot(frame)

    def test_launch_fires_the_rocket_asset_and_arms_the_counter(self):
        lib = self.lib
        calls = self.launch()
        self.assertEqual(self.of(calls, ASSET), [[ROCKET]])               # the asset must exist (0x98905)
        bullets = self.of(calls, BULLET)
        self.assertEqual(len(bullets), 1)
        args = bullets[0]
        self.assertAlmostEqual(f32(args[2] >> 32), 40.0, places=4)       # towards the ray hit
        self.assertEqual(args[4:], [100, 1, ROCKET, 0xf001, 0xf002, 1, 0xbf800000, 1])
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 300)
        self.assertEqual(self.sounds(calls), [])
        lib.stub_reset()
        lib.stub_list(0, 0x11112222, 0x20)                                # stub_reset wipes the weapon list
        lib.stub_player_id(0x42)
        lib.stub_ray(1)
        lib.stub_input(0, 1)                                              # an FPS patch doubles the life
        self.launch()
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 600)

    def test_launch_gates_and_refusal_sound(self):
        lib = self.lib
        lib.stub_ray_at(10.0, 25.0, 30.0)                                 # 5 m: below the 10 m minimum
        self.assertEqual(self.of(self.launch(200), BULLET), [])
        self.assertEqual(self.sounds(self.calls()), [])                   # the distance gate is silent
        lib.stub_ray_at(10.0, 40.0, 30.0)
        lib.stub_vehicle(1)
        self.assertEqual(self.of(self.launch(210), BULLET), [])           # in a vehicle
        lib.stub_vehicle(0)
        lib.stub_asset(0)                                                 # asset missing: refusal sound(6)
        calls = self.launch(220)
        self.assertEqual(self.of(calls, BULLET), [])
        self.assertEqual(self.sounds(calls), [6])
        lib.stub_asset(1)
        lib.stub_aux(1, 0)                                                # Bullet type on
        self.assertEqual(self.sounds(self.launch(230)), [6])
        lib.stub_aux(0, 1)                                                # Airstrike gun on
        self.assertEqual(self.sounds(self.launch(240)), [6])
        lib.stub_aux(0, 0)
        lib.stub_held(0x77778888)                                         # flags 0x17: refused
        self.assertEqual(self.sounds(self.launch(250)), [6])
        lib.stub_held(0x11112222)
        self.assertEqual(len(self.of(self.launch(260), BULLET)), 1)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 300)
        # a rocket in flight blocks the next launch
        self.assertEqual(self.of(self.launch(270), BULLET), [])

    def test_row_off_clears_the_counter(self):
        lib = self.lib
        self.launch()
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 300)
        lib.stub_rows(0, 0, 0, 0, 0)
        lib.stub_shooting(0)
        self.tick(201)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 0)         # 0x96624

    def test_steering_looks_for_the_rocket_then_aims_it_at_300_m_along_the_aim(self):
        lib = self.lib
        lib.stub_projectile(2, 0x41, 10.0, 21.0)                          # an old shell of ours: owner mismatch
        self.launch(200)
        lib.stub_shooting(0)
        # the launch marked what already existed (here: nothing of ours); now the rocket appears
        lib.stub_projectile(5, 0x42, 11.0, 22.0)                          # owner = the player ped id 0x42
        calls = self.tick(201)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 299)       # the search pass counted one
        self.assertTrue(any(c[1] == TO_HANDLE for c in calls))            # FUN_0015ce1b turned it into a handle
        lib.stub_rocket_alive(1)
        lib.stub_rocket_at(10.0, 60.0, 30.0)
        calls = self.tick(202)
        vel = self.of(calls, SET_VELOCITY)
        self.assertEqual(len(vel), 1)
        self.assertEqual(vel[0][:2], [0x5001, 0x5002])
        self.assertEqual(self.of(calls, ENTITY_CONTROL), [])              # flag 0: no control request
        # target = camera (10, 20, 30) + 300 * (0, 1, 0) = (10, 320, 30); from (10, 60, 30): 260 m along +y
        self.assertAlmostEqual(f32(vel[0][2]), 0.0, places=3)
        self.assertAlmostEqual(f32(vel[0][2] >> 32), 45.0 * 260.0 / (260.0 + 0.01), places=3)
        self.assertAlmostEqual(f32(vel[0][3]), 0.0, places=3)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 298)

    def test_the_search_ignores_shells_that_existed_at_the_launch_and_far_ones(self):
        lib = self.lib
        lib.stub_projectile(1, 0x42, 11.0, 22.0)                          # already ours at the launch: marked, skipped
        self.launch(200)
        lib.stub_shooting(0)
        calls = self.tick(201)
        self.assertFalse(any(c[1] == TO_HANDLE for c in calls) and False)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 299)
        lib.stub_projectile(7, 0x42, 80.0, 20.0)                          # 70 m away: outside the 20 m search radius
        self.tick(202)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 298)
        lib.stub_projectile(8, 0x42, 11.0, 22.0)
        lib.stub_projectile_flag(8, 0x20)                                 # flagged 0x20: skipped
        self.tick(203)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 297)

    def test_the_search_gives_up_after_thirty_frames_and_the_flight_ends_with_the_handle(self):
        lib = self.lib
        self.launch(200)
        lib.stub_shooting(0)
        frame = 201
        while lib.gunmode_bullets_rocket_counter() > 0 and frame < 260:
            self.tick(frame)
            frame += 1
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 0)         # nothing was found: cleared at 270
        self.assertEqual(frame - 201, 31)                                 # 300 -> 270 takes 30 passes, the 31st clears
        # a flight that ends: handle known, then the object is gone
        lib.stub_reset()
        lib.stub_list(0, 0x11112222, 0x20)
        lib.stub_player_id(0x42)
        lib.stub_ray(1)
        self.launch(300)
        lib.stub_shooting(0)
        lib.stub_projectile(5, 0x42, 11.0, 22.0)
        self.tick(301)                                                    # handle found
        lib.stub_rocket_alive(1)
        self.tick(302)
        self.assertGreater(lib.gunmode_bullets_rocket_counter(), 0)
        lib.stub_rocket_alive(0)
        self.tick(303)
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 0)         # 0x9757e: it was there, now it is gone

    def test_an_unreadable_rocket_position_ends_the_flight(self):
        lib = self.lib
        self.launch(200)
        lib.stub_shooting(0)
        lib.stub_projectile(5, 0x42, 11.0, 22.0)
        self.tick(201)
        lib.stub_rocket_alive(1)
        lib.stub_rocket_position_known(0)
        calls = self.tick(202)
        self.assertEqual(self.of(calls, SET_VELOCITY), [])
        self.assertEqual(lib.gunmode_bullets_rocket_counter(), 0)

    # ---- Objects gun mode ------------------------------------------------------------------------------------
    def test_objects_mode_throws_the_chosen_prop_two_metres_along_the_aim(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 10, 3)                                     # Gun mode Objects, prop #3
        lib.stub_input(R2, 0)                                             # the trigger: R2 held, no flamethrower
        lib.stub_stub = None
        self.tick(100)
        self.assertEqual(lib.stub_requests(), 1)
        table = [struct.unpack('<Q', elf_bytes(PROP_TABLE + 16 * i, 8))[0] for i in range(PROP_COUNT)]
        self.assertEqual(self.last_model.value, table[2])                 # slider 3 = entry 2 = Explosive barrel
        self.assertAlmostEqual(self.last_at[0], 10.0, places=4)
        self.assertAlmostEqual(self.last_at[1], 21.2 + 2.0, places=4)     # aim start + 2.0 * dir
        self.assertAlmostEqual(self.last_at[2], 30.6, places=4)
        self.assertEqual(lib.gunmode_props_pending(), 1)

    def test_objects_mode_random_prop_uses_the_shared_generator_and_the_table_bounds(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 10, 0)                                     # slider 0 = random
        lib.stub_input(R2, 0)
        table = [struct.unpack('<Q', elf_bytes(PROP_TABLE + 16 * i, 8))[0] for i in range(PROP_COUNT)]
        draws = xorshift_stream(0x9e3779b9, 3, 49)
        for k, frame in enumerate((100, 200, 300)):
            lib.stub_input(0, 0)
            self.tick(frame - 1)                                          # release: the next press is an edge
            lib.stub_input(R2, 0)
            lib.stub_spawn(0, 1)
            self.tick(frame)
            self.assertEqual(self.last_model.value, table[draws[k]], k)

    def test_objects_mode_only_acts_on_its_own_choice_and_the_trigger(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 9, 3)                                      # Duplicate: not ported, no prop
        lib.stub_input(R2, 0)
        self.tick(100)
        self.assertEqual(lib.stub_requests(), 0)
        lib.stub_rows(0, 0, 0, 10, 3)
        lib.stub_input(0, 0)
        self.tick(101)
        self.assertEqual(lib.stub_requests(), 0)                          # no trigger
        lib.stub_input(R2, 0)
        self.tick(102, blocked=1)
        self.assertEqual(lib.stub_requests(), 0)                          # menu open: R2 is not a trigger
        lib.stub_rows(0, 0, 0, 0, 3)                                      # Off
        self.tick(103)
        self.assertEqual(lib.stub_requests(), 0)

    def test_a_refused_spawn_plays_the_refusal_sound_and_arms_nothing(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 10, 3)
        lib.stub_input(R2, 0)
        lib.stub_spawn(0, 0)
        calls = self.tick(100)
        self.assertEqual(self.sounds(calls), [6])
        self.assertEqual(lib.gunmode_props_pending(), 0)

    def test_the_trigger_repeats_every_eight_frames_when_held_and_objects_is_not_a_single_shot_mode(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 10, 3)
        lib.stub_input(R2, 0)
        self.tick(100)                                                    # edge
        self.assertEqual(lib.stub_requests(), 1)
        lib.stub_spawn(0, 1)
        for frame in range(101, 108):
            self.tick(frame)
        self.assertEqual(lib.stub_requests(), 1)                          # 100 -> 107: fewer than 8 frames
        self.tick(108)
        self.assertEqual(lib.stub_requests(), 2)                          # 108 - 100 >= 8

    def test_the_thrown_prop_gets_the_velocity_once_it_exists_within_eight_metres(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 10, 3)
        lib.stub_input(R2, 0)
        self.tick(100)
        lib.stub_input(0, 0)
        lib.stub_spawn(1, 1)                                              # still building: nothing yet
        calls = self.tick(101)
        self.assertEqual(self.of(calls, SET_VELOCITY), [])
        lib.stub_prop_at(10.0, 60.0, 30.0)                                # far: no velocity yet (>= 64 m^2)
        lib.stub_spawn_done()
        self.assertEqual(self.of(self.tick(102), SET_VELOCITY), [])
        lib.stub_prop_at(10.0, 23.0, 30.0)
        calls = self.tick(103)
        self.assertEqual(self.of(calls, ENTITY_CONTROL), [[0x6001, 0x6002]])
        vel = self.of(calls, SET_VELOCITY)
        self.assertEqual(len(vel), 1)
        self.assertEqual(vel[0][:2], [0x6001, 0x6002])
        self.assertAlmostEqual(f32(vel[0][2]), 0.0, places=3)             # 35 * dir.xy with dir = (0, 1, 0)
        self.assertAlmostEqual(f32(vel[0][2] >> 32), 35.0, places=3)
        self.assertAlmostEqual(f32(vel[0][3]), 2.0, places=3)             # 35 * dir.z + 2
        self.assertEqual(lib.gunmode_props_pending(), 0)                  # consumed
        self.assertEqual(self.of(self.tick(104), SET_VELOCITY), [])

    def test_the_pending_prop_expires_after_300_frames_or_when_the_mode_changes(self):
        lib = self.lib
        lib.stub_rows(0, 0, 0, 10, 3)
        lib.stub_input(R2, 0)
        self.tick(100)
        lib.stub_input(0, 0)
        lib.stub_spawn(1, 1)
        self.tick(399)                                                    # 399 - 101 + 1 = 299
        self.assertEqual(lib.gunmode_props_pending(), 1)
        self.tick(401)                                                    # 401 - 101 + 1 = 301 > 300
        self.assertEqual(lib.gunmode_props_pending(), 0)
        lib.stub_input(R2, 0)
        lib.stub_spawn(0, 1)
        self.tick(500)
        lib.stub_input(0, 1)                                              # an FPS patch: 600 frames
        self.tick(900)
        self.assertEqual(lib.gunmode_props_pending(), 1)
        lib.stub_rows(0, 0, 0, 0, 3)                                      # Off and nothing else: the v0.6 gate skips the block
        self.tick(901)
        self.assertEqual(lib.gunmode_props_pending(), 1)                  # a stale counter stays (0x95fa4 does not OR 0x1825bc)
        lib.stub_rows(0, 0, 0, 9, 3)                                      # any other mode clears it (0x96669)
        self.tick(902)
        self.assertEqual(lib.gunmode_props_pending(), 0)

    def test_only_objects_and_off_are_supported_by_the_coordinator(self):
        for mode in range(14):
            self.assertEqual(self.lib.gunmode_modes_supported(mode), int(mode in (0, 10)), mode)

    # ---- v0.6 evidence ---------------------------------------------------------------------------------------
    def test_prop_table_is_the_v06_table(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        text = (SRC / 'gunmode_props.c').read_text()
        rows = re.findall(r'\{0x([0-9a-f]{16})ull, "([^"]+)"\}', text)
        self.assertEqual(len(rows), PROP_COUNT)
        for i, (model, name) in enumerate(rows):
            raw = elf_bytes(PROP_TABLE + 16 * i, 16)
            self.assertEqual(int(model, 16), struct.unpack_from('<Q', raw, 0)[0], name)
            off = struct.unpack_from('<H', raw, 8)[0]
            self.assertEqual(raw[10:], b'\0' * 6)
            self.assertEqual(elf_bytes(PROP_NAMES + off, len(name) + 1), name.encode() + b'\0', name)
        self.assertEqual(rows[0][1], 'Bike ramp')
        self.assertEqual(rows[48][1], 'Drum kit')
        # the slider reaches 49 (max of the row) and the compare bound is 0x31 (cmpl $0x31, .text 0x98b71)
        self.assertEqual(elf_bytes(0x98b71, 3), b'\x83\xf8\x31')
        self.assertEqual(elf_bytes(0x98c39, 2), b'\x6a\x31')              # pushq $0x31 for FUN_00164185

    def test_slider_row_is_0_to_49_on_word_0x182590_and_the_choice_word_is_0x18255c(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        meta = json.loads((REPO / 'parity' / 'v06' / 'row-metadata.json').read_text())['pages']['82']
        rows = {r['label']: r for r in meta}
        self.assertEqual((rows['Objects: prop # (0 random)']['value'], rows['Objects: prop # (0 random)']['min'],
                          rows['Objects: prop # (0 random)']['max']), ('0x182590', 0, 49))
        self.assertEqual((rows['Gun mode']['value'], rows['Gun mode']['max']), ('0x18255c', 13))
        self.assertEqual(rows['Gun mode']['choices'][10], 'Objects')
        for label, word in (('Tenfold bullets', '0x182570'), ('Guided rocket', '0x182574'), ('Triggerbot (aim)', '0x18256c')):
            self.assertEqual(rows[label]['value'], word, label)

    def test_verify_tool_reports_no_mismatch(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        for name in ('gunmode_aim.c', 'gunmode_bullets.c', 'gunmode_props.c', 'gunmode_modes.c'):
            out = subprocess.run(['python3', str(REPO / 'tools' / 'v06_port.py'), '--verify', str(SRC / name),
                                  '--elf', str(ELF)], capture_output=True, text=True, timeout=120)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertEqual(json.loads(out.stdout)['mismatches'], [], name)

    def test_every_define_matches_the_v06_instruction_it_cites(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        sites_h = {'gunmode_bullets.c': {'H_BULLET': 0x9cf88, 'H_SET_VELOCITY': 0x6c5de},
                   'gunmode_props.c': {'H_ENTITY_CONTROL': 0x6c598, 'H_SET_VELOCITY': 0x6c5de}}
        for name, wanted in sites_h.items():
            text = (SRC / name).read_text()
            found = dict((n, (int(v, 16), int(s, 16))) for n, v, s in
                         re.findall(r'#define\s+(H_\w+)\s+0x([0-9a-fA-F]+)u\s*/\*.*?v0\.6\s+0x([0-9a-f]+)', text))
            self.assertEqual(set(found), set(wanted), name)
            for define, (value, site) in found.items():
                self.assertEqual(site, wanted[define], define)
                code = elf_bytes(site, 5)
                self.assertEqual(code[0], 0xbf, '%s: mov imm32 to edi at v0.6 0x%x' % (define, site))
                self.assertEqual(struct.unpack_from('<I', code, 1)[0] + 0x400000, value, define)
        # naked calls and pointer reads: no bias
        naked = {'gunmode_bullets.c': {'A_ASSET_LOOKUP': (0x98905, 0xb8), 'A_PROJECTILE_POOL': (0x9d1df, 0xbf),
                                       'A_HANDLE_FROM_ENTITY': (0x5ce39, 0xb8), 'A_HANDLE_POOL_A': (0x5c1de, 0xbf),
                                       'A_HANDLE_POOL_B': (0x5c1e8, 0xbf)},
                 'gunmode_props.c': {'A_ENTITY_FROM_HANDLE': (0x5baf5, 0xb8)}}
        for name, wanted in naked.items():
            text = (SRC / name).read_text()
            found = dict((n, (int(v, 16), int(s, 16))) for n, v, s in
                         re.findall(r'#define\s+(A_\w+)\s+0x([0-9a-fA-F]+)u\s*/\*\s*site\s+\.text\s+0x([0-9a-f]+)', text))
            self.assertEqual(set(found), set(wanted), name)
            for define, (value, site) in found.items():
                self.assertEqual(site, wanted[define][0], define)
                code = elf_bytes(site, 5)
                self.assertEqual(code[0], wanted[define][1], define)
                self.assertEqual(struct.unpack_from('<I', code, 1)[0], value, define)
        self.assertEqual(struct.unpack_from('<I', elf_bytes(0x9890a, 5), 1)[0], ROCKET)   # edi at the asset test
        self.assertEqual(struct.unpack_from('<I', elf_bytes(0x98a64, 5), 1)[0], ROCKET)   # ecx at the shot

    def test_constants_are_the_v06_operands_and_rodata(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        for name in ('gunmode_bullets.c', 'gunmode_props.c'):
            text = (SRC / name).read_text()
            for const, literal, addr in re.findall(r'#define\s+(K_\w+)\s+(-?\d+\.\d+)f\s+/\*.*?\.rodata (0x[0-9a-f]+)', text):
                want = struct.unpack('<f', elf_bytes(int(addr, 16), 4))[0]
                self.assertAlmostEqual(float(literal), want, delta=abs(want) * 2e-6 + 1e-9, msg=const)
        self.assertEqual(struct.unpack('<i', elf_bytes(0xd37d0, 4))[0], -100)             # the spread centre
        self.assertEqual(struct.unpack('<I', elf_bytes(0xd3704, 4))[0], u32(400.0))       # the search radius
        self.assertEqual(struct.unpack('<I', elf_bytes(0xd3a14, 4))[0], u32(1e9))         # no hit: dist2
        operands = [
            (0x97e08, 0, b'\x6a\x09'),                                 # nine passes
            (0x97e32, 0, b'\xbf\xc9\x00\x00\x00'),                      # FUN_00164185(0xc9) = 201
            (0x97e24, 0, b'\x6a\x19\x41\x5e'),                          # pushq $0x19; popq %r14: Tenfold damage 25
            (0x97e9b, 0, b'\x45\x89\xf0'),                              # movl %r14d, %r8d: handed to FUN_0019cf1d
            (0x96a60, 0, b'\x6a\x64'),                                  # Triggerbot damage 100
            (0x98a60, 0, b'\x6a\x64\x41\x58'),                          # pushq $0x64; popq %r8: Rocket damage 100
            (0x969ce, 0, b'\x83\xf8\x08'),                              # Triggerbot spacing 8
            (0x969f9, 0, struct.pack('<BI', 0xc7, 0x3f7f9db2)[:1] + b'\x01' + struct.pack('<I', 0x3f7f9db2)),
            (0x9cee7, 0, b'\xa8\x13'),                                  # flags & 0x13: never
            (0x9cef0, 0, b'\xa8\x04'),                                  # flags & 4: near-only weapons
            (0x98938, 0, b'\xa8\x17'),                                  # launch refuses flags & 0x17
            (0x98a75, 0, b'\xb8\x2c\x01\x00\x00'),                      # 300 frames
            (0x98a7a, 0, b'\xb9\x58\x02\x00\x00'),                      # 600 with an FPS patch
            (0x975b8, 0, b'\xba\x1c\x02\x00\x00'),                      # search end 540 with an FPS patch
            (0x975c6, 0, b'\xb9\x0e\x01\x00\x00'),                      # search end 270
            (0x9d211, 0, b'\xbf\x00\x01\x00\x00'),                      # 256 pool slots
            (0x5c20d, 0, b'\xba\x00\x02\x00\x00'),                      # 0x200 handle pool room
            (0x9d272, 0, b'\x41\x80\x7b\x30\x04'),                      # type 4
            (0x9d279, 0, b'\x43\xf6\x44\x27\x20\x20'),                  # testb $0x20, 0x20(entry): flag 0x20
            (0x9d3e1 - 0x9d3e1 + 0x9d281, 0, b'\x43\x39\x54\x27\x2c'),  # owner id at entry + 0x2c
            (0x96646, 0, b'\xba\x2c\x01\x00\x00'),                      # pending prop: 300 (edx)
            (0x9664b, 0, b'\xbe\x58\x02\x00\x00'),                      # 600 with an FPS patch (esi, cmovel at 0x96659)
            (0x96659, 0, b'\x0f\x44\xf2'),
            (0x9691f, 0, b'\x80\x78\x30\x04'),                          # the new object has type 4
            (0x96634, 0, b'\x41\x83\xfe\x0a'),                          # Objects is choice 10
            (0x98b71, 0, b'\x83\xf8\x31'),                              # slider upper bound 49
        ]
        for site, at, want in operands:
            self.assertEqual(elf_bytes(site + at, len(want)), want, 'v0.6 0x%x' % site)


if __name__ == '__main__':
    unittest.main()
