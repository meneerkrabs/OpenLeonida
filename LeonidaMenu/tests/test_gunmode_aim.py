"""Gun modes and aim, batch 8: "Aim snap", "Laser sight (L2)", "Laser colour", "Flamethrower (R2)" and the call
site of "Impact FX" in gunmode_aim.c (host).

v0.6 source pinned here: leonida06-menu.elf, function .text 0x95f54..0x98a1e (decompile functions/0x195f54.c).
Handler addresses are the runtime values (v0.6 image offset + 0x400000); A_ addresses are read back from the v0.6
instruction each define cites, without bias. The game side is scripted through tests/fx.h: every native and raw
call is recorded with its slots."""
import ctypes as C
import json
import math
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

VEHICLE = 0x6eeeb50      # GET_VEHICLE_PED_IS_IN, v0.6 0x9686a
HELD = 0x717d7e0         # held weapon hash, v0.6 0x5c1c2
AIMING = 0x707db30       # v0.6 0x96032
SHOOTING = 0x70392e0     # v0.6 0x960a4
SIDE_QUERY = 0x707df70   # v0.6 0x9635e
CAM_ORIGIN = 0x6f1b410   # v0.6 0x67dac
CAM_WRITE = 0x6f1ec60    # v0.6 0x96c56
RAY_START = 0x70d06f0    # v0.6 0x5ec4d
RAY_GET = 0x70cf0a0      # v0.6 0x5ecbb
WEAPON_OBJECT = 0x718d560  # v0.6 0x96ebd
IGNITE = 0x6f54400       # v0.6 0x9711e
EXPLOSION = 0x6f54b00    # v0.6 0x9d1bb
ALT_PLAYER = 0x707c390   # v0.6 0x6b253
PTFX_LOADED, PTFX_USE, PTFX_START, PTFX_REQUEST = 0x70d25f0, 0x6f4f880, 0x6f4f730, 0x70d2140

FROM_HANDLE, SETTINGS, MODEL_INFO, LIVING, VEHICLE_INFO = 0xaccc70, 0x73a3c0, 0x4226d0, 0x897140, 0x422430

L2, R2 = 1 << 8, 1 << 9
PI, HALF_PI = 3.14159274, 1.57079637
PX, PY, PZ = 10.0, 20.0, 30.0          # player and camera position
FLAME_DICT, FLAME_PTFX = 0x48f634ad, 0xf9f1245b
IMPACT = [(0, 0), (0x4f527c3c, 0x52c2791f), (0x4f527c3c, 0x11326bbc), (0x4f527c3c, 0xd5929c8d),
          (0x48f634ad, 0xa0dba305), (0x48f634ad, 0xce43d22e), (0xb6383a18, 0xacc42462),
          (0xc27bfea1, 0x638405bf), (0xc0fe6b9a, 0x2a14da01), (0xc27bfea1, 0x186898dc),
          (0xc27bfea1, 0x4b3fe1c7), (0xc0fe6b9a, 0x03d2c5f7)]
RGB = [(255, 255, 255), (255, 50, 50), (60, 255, 90), (70, 130, 255), (255, 230, 60), (255, 90, 200),
       (70, 240, 255), (255, 150, 40)]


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
#include "gunmode_ptfx.h"
#include "pad.h"
#include "patches_menu.h"
#include "weapon_menu.h"

/* the writable stand-in of tables/weapon_list.c: the module includes weapon_effects.h itself */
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

static _Alignas(16) Obj g_peds[16];
static _Alignas(32) Arch g_archs[16];
static _Alignas(32) Settings g_settings[16];
static _Alignas(8) Pool g_pool;
static _Alignas(8) uint32_t g_slots[16];
static _Alignas(8) uint8_t g_states[0x2000];
static _Alignas(16) Obj g_playerObj, g_vehicleObj, g_weaponObj;
static int g_hasSettings[16], g_living[16];
static int g_poolOn, g_statesOn, g_hasPlayer, g_vehicleOn, g_weaponOn, g_ptfxLoaded, g_vehLiving, g_playerObjOn;
static int g_shooting, g_aiming, g_rayHit, g_frameBuffer, g_projectOn;
static uintptr_t g_local;
static uint32_t g_camDir[3];
static FxEntity g_player = {{0xf001u, 0xf002u}}, g_vehicleHandle = {{0x9001u, 0x9002u}};
static FxEntity g_weaponHandle = {{0x7001u, 0x7002u}}, g_rayEntity = {{0x1003u, 0x2003u}};
static FxVec3 g_pos = {10.0f, 20.0f, 30.0f}, g_weaponPos = {9.5f, 20.2f, 29.9f};
static FxVec3 g_rayPos = {10.0f, 40.0f, 30.0f};
static uint32_t g_heldHash = 0x11112222u;
static Rec g_rec[512];
static int g_rec_n;
static float g_lines[16][6];
static int g_line_n, g_project_n, g_head_n;

static uint32_t bits(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
static uint64_t pair(float x, float y) { return (uint64_t)bits(x) | ((uint64_t)bits(y) << 32); }

void stub_reset(void)
{
	g_rec_n = g_line_n = g_project_n = g_head_n = 0;
	memset(g_peds, 0, sizeof g_peds); memset(g_archs, 0, sizeof g_archs);
	memset(g_settings, 0, sizeof g_settings); memset(g_slots, 0, sizeof g_slots);
	memset(g_states, 0, sizeof g_states); memset(&g_pool, 0, sizeof g_pool);
	memset(&g_playerObj, 0, sizeof g_playerObj); memset(&g_vehicleObj, 0, sizeof g_vehicleObj);
	memset(&g_weaponObj, 0, sizeof g_weaponObj);
	memset(g_hasSettings, 0, sizeof g_hasSettings); memset(g_living, 0, sizeof g_living);
	memset(kWeaponList, 0, sizeof kWeaponList); memset(&g_weapon, 0, sizeof g_weapon);
	memset(g_lines, 0, sizeof g_lines);
	for (int i = 0; i < 16; ++i) g_living[i] = 1;
	g_poolOn = g_statesOn = g_hasPlayer = g_ptfxLoaded = g_projectOn = g_vehLiving = 1;
	g_vehicleOn = g_weaponOn = g_shooting = g_aiming = g_rayHit = g_frameBuffer = 0; g_playerObjOn = 1;
	g_local = (uintptr_t)&g_peds[0]; g_heldHash = 0x11112222u;
	g_camDir[0] = 0; g_camDir[1] = 0x3f800000u; g_camDir[2] = 0; /* the aim runs along +y */
	g_rayEntity.slot[0] = 0x1003u; g_rayEntity.slot[1] = 0x2003u; /* the ped in pool slot 3 */
	g_padButtons = 0; g_patchesFps = 0;
	gunmode_aim_reset();
}
void stub_clear(void) { g_rec_n = g_line_n = g_project_n = g_head_n = 0; }
void stub_rows(int aimSnap, int laserSight, int laserColour, int impactFx, int flamethrower, int shootAnywhere)
{
	g_weapon.aimSnap = aimSnap; g_weapon.laserSight = laserSight; g_weapon.laserColour = laserColour;
	g_weapon.impactFx = impactFx; g_weapon.flamethrower = flamethrower; g_weapon.shootAnywhere = shootAnywhere;
}
void stub_input(uint32_t buttons, int32_t fps) { g_padButtons = buttons; g_patchesFps = fps; }
int stub_count(void) { return g_rec_n; }
uint64_t stub_kind(int n) { return g_rec[n].kind; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }
int stub_slots(int n) { return g_rec[n].slots; }
int stub_lines(void) { return g_line_n; }
int stub_projects(void) { return g_project_n; }
int stub_heads(void) { return g_head_n; }
uint32_t stub_line(int n, int k) { float f = g_lines[n][k]; return bits(f); }

/* a living human ped in pool slot `slot` at (x, y, z): identity matrix, scale 1, no sector cells */
void stub_ped(int slot, float x, float y, float z)
{
	Obj* p = &g_peds[slot]; Arch* a = &g_archs[slot];
	memset(p, 0, sizeof *p); memset(a, 0, sizeof *a);
	p->w[0x9c / 4] = 0x300u + (uint32_t)slot;      /* ped id */
	p->w[0x30 / 4] = 3;                            /* a ped */
	*(uint64_t*)&p->w[0x20 / 4] = (uintptr_t)a;    /* archetype */
	*(uint64_t*)&p->w[0x38 / 4] = 0x100000u;       /* link: a user-space pointer */
	a->w[0x264 / 4] = 0xf6a70676u;                 /* human */
	*(float*)&p->w[0x40 / 4] = 1.0f; *(float*)&p->w[0x54 / 4] = 1.0f; *(float*)&p->w[0x68 / 4] = 1.0f;
	*(float*)&p->w[0x70 / 4] = x; *(float*)&p->w[0x74 / 4] = y; *(float*)&p->w[0x78 / 4] = z;
	g_slots[slot] = 0xffffffffu;                   /* live */
	g_pool.entries = (uintptr_t)g_peds; g_pool.stride = sizeof(Obj); g_pool.count = 16;
	g_pool.flags = (uintptr_t)g_slots;
}
void stub_ped_human(int slot, int on) { g_archs[slot].w[0x264 / 4] = on ? 0xf6a70676u : 1u; }
void stub_ped_flags(int slot, uint32_t v) { g_peds[slot].w[0xe8 / 4] = v; }
void stub_ped_skeleton(int slot, int on) { g_peds[slot].w[0xb0 / 4] = on ? 0x10u : 0u; }
/* FUN_0015bfc3: all three config flags (138, 143, 154) set in the word at settings + 0x15c8 + 16 */
void stub_ped_dead(int slot, int on)
{
	g_hasSettings[slot] = 1;
	g_settings[slot].w[(0x15c8u + 16u) / 4] = on ? ((1u << 10) | (1u << 15) | (1u << 26)) : 0u;
}
void stub_ped_living(int slot, int on) { g_living[slot] = on; } /* game 0x897140(model) */
void stub_state(int slot, uint8_t v) { g_states[0x300u + (uint32_t)slot] = v; }
void stub_local(int slot) { g_local = slot < 0 ? 0 : (uintptr_t)&g_peds[slot]; }
void stub_player(int on) { g_hasPlayer = on; }
void stub_player_object(int on) { g_playerObjOn = on; }
void stub_player_forward(float fx, float fy) { *(float*)&g_playerObj.w[0x50 / 4] = fx; *(float*)&g_playerObj.w[0x54 / 4] = fy; }
void stub_ray_at(float x, float y, float z) { g_rayPos.x = x; g_rayPos.y = y; g_rayPos.z = z; }
void stub_pool(int on) { g_poolOn = on; }
void stub_pool_count(uint32_t n) { g_pool.count = n; }
void stub_states(int on) { g_statesOn = on; }
void stub_vehicle(int on) { g_vehicleOn = on; }
void stub_weapon(int on) { g_weaponOn = on; }
void stub_shooting(int on) { g_shooting = on; }
void stub_aiming(int on) { g_aiming = on; }
void stub_ray(int hit) { g_rayHit = hit; }
void stub_frame_buffer(int v) { g_frameBuffer = v; }
void stub_project(int on) { g_projectOn = on; }
void stub_held(uint32_t hash) { g_heldHash = hash; }
void stub_list(int index, uint32_t hash, uint8_t flags) { kWeaponList[index].hash = hash; kWeaponList[index].flags = flags; }
void stub_ptfx(int loaded) { g_ptfxLoaded = loaded; }

static int special(uintptr_t a, uint64_t* v)
{
	if (a == 0xe0dbcb0u) { *v = g_local; return 1; }
	if (a == 0xe0ece80u) { *v = g_poolOn ? (uintptr_t)&g_pool : 0; return 1; }
	if (a == 0xb4f6398u) { *v = g_statesOn ? (uintptr_t)g_states : 0; return 1; }
	if (a >= 0xdc26980u && a < 0xdc2698cu) { *v = g_camDir[(a - 0xdc26980u) / 4]; return 1; }
	if (a == 0xeab6fe8u) { *v = (uint64_t)g_frameBuffer; return 1; }
	return 0;
}
uint32_t fx_read32(uintptr_t a) { uint64_t v; return special(a, &v) ? (uint32_t)v : *(uint32_t*)a; }
uint64_t fx_read64(uintptr_t a) { uint64_t v; return special(a, &v) ? v : *(uint64_t*)a; }

static uintptr_t resolve(FxEntity e)
{
	if (e.slot[0] == 0xf001u && e.slot[1] == 0xf002u) return g_playerObjOn ? (uintptr_t)&g_playerObj : 0;
	if (e.slot[0] == 0x9001u && e.slot[1] == 0x9002u) return g_vehicleOn ? (uintptr_t)&g_vehicleObj : 0;
	if (e.slot[0] == 0x7001u && e.slot[1] == 0x7002u) return g_weaponOn ? (uintptr_t)&g_weaponObj : 0;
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
	if (fn == 0x4226d0u) return ((uint32_t)args[0] & 0xf00u) == 0x300u; /* every ped model has model info */
	if (fn == 0x897140u) {
		uint32_t i = (uint32_t)args[0] - 0x300u;
		return i < 16u ? (uint64_t)g_living[i] : 0u;
	}
	if (fn == 0x422430u) return (uint64_t)g_vehLiving;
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
	else if (handler == 0x717d7e0u) *(uint32_t*)args[2] = g_heldHash;        /* hash out through slot 2 */
	else if (handler == 0x707db30u) write[0] = (uint64_t)g_aiming;
	else if (handler == 0x70392e0u) write[0] = (uint64_t)g_shooting;
	else if (handler == 0x6f1b410u) { write[0] = pair(g_pos.x, g_pos.y); write[1] = (uint64_t)bits(g_pos.z); }
	else if (handler == 0x70d06f0u) write[0] = 77u;                            /* the shape cast handle */
	else if (handler == 0x70cf0a0u) {                                        /* writes through the result pointers */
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
	else return 0;
	return 1;
}

/* the integrator's draw hooks: the screen point carries x and y of the world point so the test can read them */
static int project(FxVec3 w, float* x, float* y) { ++g_project_n; *x = w.x; *y = w.y; return g_projectOn; }
static void line(float x0, float y0, float x1, float y1, int colour, unsigned alpha)
{
	if (g_line_n < 16) {
		g_lines[g_line_n][0] = x0; g_lines[g_line_n][1] = y0; g_lines[g_line_n][2] = x1;
		g_lines[g_line_n][3] = y1; g_lines[g_line_n][4] = (float)colour; g_lines[g_line_n][5] = (float)alpha;
	}
	++g_line_n;
}
static int head(uintptr_t ped, FxVec3* point) { (void)ped; (void)point; ++g_head_n; return 0; }
void installed(void)
{
	GunmodeAimDraw draw = {project, line, head};
	gunmode_aim_set_draw(&draw);
}
void uninstalled(void) { gunmode_aim_set_draw(0); }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'aim.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-shared',
                        '-fPIC', '-DGUNMODE_AIM_TEST', '-DGUNMODE_PTFX_TEST', str(SRC / 'gunmode_aim.c'),
                        str(SRC / 'gunmode_ptfx.c'), str(stub), '-lm', '-o', str(lib)], capture_output=True, text=True,
                       timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


def elf_bytes(vaddr, n):
    data = ELF.read_bytes()
    for v, off, size in SEGS:
        if v <= vaddr < v + size:
            return data[off + vaddr - v:off + vaddr - v + n]
    raise AssertionError('v0.6 0x%x is outside the menu-ELF segments' % vaddr)


def window(frame, last_press, fps=0):
    """v0.6 0x96051..0x96093: latch = last L2 press frame | 1; on while frame - latch + 1 <= 8 (4 with an FPS patch)."""
    return last_press is not None and frame - (last_press | 1) + 1 <= (4 if fps else 8)


def angle(y, x):
    """FUN_0015b90e as the port spells it (host float32 is close enough for the deltas used below)."""
    ay, ax = abs(y), abs(x)
    if max(ay, ax) == 0:
        return 0.0
    steep = ay > ax
    t = (ax if steep else ay) / (ay if steep else ax)
    s = t * t
    a = t * (((((-0.0117212003 * s + 0.0526533201) * s - 0.116432868) * s + 0.193543464) * s - 0.332623482) * s
             + 0.999977231)
    if steep:
        a = 1.57079637 - a
    if x < 0:
        a = 3.14159274 - a
    return -a if y < 0 else a


def player_forward(lib, fx, fy):
    """the ped object's forward vector: +0x50 x, +0x54 y (read by the Aim snap block at .text 0x96b46)"""
    lib.stub_player_forward(fx, fy)


class Aim(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        lib = cls.lib
        lib.gunmode_aim_tick.argtypes = [C.c_uint32, C.c_int, C.c_int]
        lib.gunmode_aim_tick.restype = None
        lib.gunmode_aim_pad_mask.argtypes = [C.c_uint32, C.c_int]
        lib.gunmode_aim_pad_mask.restype = C.c_uint32
        lib.gunmode_aim_laser_colour.argtypes = [C.c_int32]
        lib.gunmode_aim_laser_colour.restype = C.c_int
        lib.gunmode_aim_laser_rgb.argtypes = [C.c_int, C.POINTER(C.c_uint8)]
        lib.gunmode_aim_laser_rgb.restype = None
        lib.gunmode_aim_last.restype = C.c_int
        lib.gunmode_aim_last_muzzle.restype = FxVec3
        lib.gunmode_aim_last_end.restype = FxVec3
        for name in ('stub_kind', 'stub_handler', 'stub_arg', 'stub_line'):
            getattr(lib, name).restype = C.c_uint64
        lib.stub_arg.argtypes = lib.stub_line.argtypes = [C.c_int, C.c_int]
        lib.stub_kind.argtypes = lib.stub_handler.argtypes = lib.stub_slots.argtypes = [C.c_int]
        lib.stub_ped.argtypes = [C.c_int] + [C.c_float] * 3
        lib.stub_ray_at.argtypes = [C.c_float] * 3
        lib.stub_player_forward.argtypes = [C.c_float] * 2
        lib.installed()

    def setUp(self):
        lib = self.lib
        lib.stub_reset()
        lib.stub_rows(0, 1, 0, 0, 0, 0)             # Laser sight on, everything else off
        lib.stub_list(0, 0x11112222, 0x20)         # the held weapon: clean for both gates
        lib.stub_list(1, 0x33334444, 0x11)         # bit 0 or 4 set: no L2 latch on foot
        lib.stub_list(2, 0x55556666, 0x13)         # bit 0, 1 or 4 set: R2 does not count as a shot
        lib.stub_input(L2, 0)
        lib.stub_ray(1)                             # the aim ray hits 10 m ahead
        player_forward(lib, 0.0, 1.0)              # the player looks along the aim

    def tick(self, frame, blocked=0, dispatcher=0):
        self.lib.stub_clear()
        self.lib.gunmode_aim_tick(frame, blocked, dispatcher)
        return self.calls()

    def calls(self):
        lib, out = self.lib, []
        for i in range(lib.stub_count()):
            out.append(('native' if lib.stub_kind(i) == 0 else 'call', lib.stub_handler(i),
                        [lib.stub_arg(i, k) for k in range(lib.stub_slots(i))]))
        return out

    def of(self, calls, handler):
        return [c[2] for c in calls if c[1] == handler]

    def has(self, calls, handler):
        return handler in [c[1] for c in calls]

    def line(self, n=0):
        return [f32(self.lib.stub_line(n, k)) for k in range(6)]

    def assertLine(self, want):
        for got, expected in zip(self.line(), want):
            self.assertAlmostEqual(got, expected, delta=1e-4)

    def assertVec(self, got, want):
        for a, b in zip((got.x, got.y, got.z), want):
            self.assertAlmostEqual(a, b, delta=1e-4)

    def snap(self, calls):
        return self.of(calls, CAM_WRITE)

    def flame(self, frame, blocked=0):
        self.lib.stub_rows(0, 0, 0, 0, 1, 0)
        self.lib.stub_input(R2, 0)
        return self.tick(frame, blocked=blocked)

    # ---- gates and the L2 window -----------------------------------------------------------------------------
    def test_no_row_set_makes_no_call(self):
        self.lib.stub_rows(0, 0, 0, 0, 0, 0)
        self.assertEqual(self.tick(500), [])        # .text 0x95fa4..0x95fbe: the block is skipped
        self.assertEqual(self.lib.gunmode_aim_pad_mask(500, 0), 0)

    def test_no_player_makes_no_call(self):
        self.lib.stub_player(0)
        self.assertEqual(self.tick(100), [])        # 0x95fd8..0x95fea: FUN_0015c598 failed

    def test_laser_ray_runs_only_inside_the_l2_window(self):
        self.lib.stub_input(0, 0)
        self.assertFalse(self.has(self.tick(98), RAY_START))
        self.lib.stub_input(L2, 0)
        pressed = None
        for frame in range(100, 114):
            if frame <= 103:
                pressed = frame                     # L2 held from frame 100 to 103
            else:
                self.lib.stub_input(0, 0)           # released
            calls = self.tick(frame)
            self.assertEqual(self.has(calls, RAY_START), window(frame, pressed), frame)
            self.assertEqual(len(self.of(calls, RAY_GET)), 1 if window(frame, pressed) else 0)
        self.assertFalse(self.has(self.tick(120), RAY_START))

    def test_fps_patch_shortens_the_window_to_four_frames(self):
        self.lib.stub_input(L2, 0)
        self.assertTrue(self.has(self.tick(100), RAY_START))
        self.lib.stub_input(0, 2)
        self.assertTrue(self.has(self.tick(103), RAY_START))    # 103 - 101 + 1 = 3 <= 4
        self.assertFalse(self.has(self.tick(105), RAY_START))   # 5 > 4 with the patch
        self.lib.stub_input(0, 0)
        self.assertTrue(self.has(self.tick(107), RAY_START))    # 7 <= 8 without it

    def test_blocked_or_masked_weapon_keeps_l2_from_arming_on_foot(self):
        calls = self.tick(100, blocked=1)
        self.assertFalse(self.has(calls, RAY_START) or self.has(calls, AIMING))
        self.lib.stub_held(0x33334444)              # flags 0x11, .text 0x9649c
        self.assertFalse(self.has(self.tick(101), RAY_START))
        self.assertFalse(self.has(self.tick(102), RAY_START))   # nothing latched at 101 either
        self.lib.stub_held(0x9999)                  # not in the list: flags 0x10 (FUN_0019cba9), bit 4 blocks too
        self.assertFalse(self.has(self.tick(103), RAY_START))
        self.lib.stub_list(5, 0x9999, 0x20)         # listed with a clean byte
        self.assertTrue(self.has(self.tick(104), RAY_START))

    def test_in_a_vehicle_the_aiming_native_arms_the_latch(self):
        self.lib.stub_input(0, 0)
        self.lib.stub_vehicle(1)
        self.lib.stub_aiming(0)
        calls = self.tick(200)
        self.assertEqual(self.of(calls, VEHICLE), [[0xf001, 0xf002, 0]])
        self.assertEqual(self.of(calls, AIMING), [[0, 0]])        # FUN_0015d01a passes {value, 0}
        self.assertFalse(self.has(calls, RAY_START))
        self.lib.stub_aiming(1)
        self.assertTrue(self.has(self.tick(201), RAY_START))

    def test_held_weapon_hash_comes_through_slot_two(self):
        args = self.of(self.tick(100), HELD)[0]
        self.assertEqual(args[:2], [0xf001, 0xf002])
        self.assertTrue(args[2])                    # &hash, the word FUN_0015c18a reads back
        self.assertEqual(args[3:], [0, 0])

    def test_r2_counts_as_a_trigger_only_without_the_flamethrower(self):
        self.lib.stub_rows(0, 1, 0, 0, 0, 0)       # laser on keeps the block alive, flamethrower off
        self.lib.stub_input(0, 0)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 0)
        self.lib.stub_input(R2, 0)
        self.tick(300)                             # .text 0x960da..0x960f6: R2 with a clean weapon = trigger
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 32)
        self.tick(301)                             # the edge lasts one frame
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 0)
        self.lib.stub_rows(0, 1, 0, 0, 1, 0)       # flamethrower on: R2 belongs to it, no trigger edge
        self.tick(302)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 0)
        self.lib.stub_rows(0, 1, 0, 0, 0, 0)
        self.tick(303)                             # off again: the state went to 0 at 302, 303 is a new edge
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 32)
        self.lib.stub_held(0x55556666)             # flags 0x13 (.text 0x96ba7): R2 is not a shot
        self.tick(304)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 0)
        self.tick(305)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 32)             # the flag means "the state was 0"
        self.lib.stub_held(0x11112222)
        self.tick(306)                             # clean again: a trigger, and the flag drops a frame later
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 32)
        self.tick(307)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 0)
        self.tick(308, blocked=1)                  # blocked: R2 no longer counts, the state falls to 0
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 0)
        self.tick(309, blocked=1)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 32)
        self.lib.stub_shooting(1)                  # a real shot is a trigger whatever the pad says
        self.tick(310, blocked=1)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 32)
        self.tick(311, blocked=1)
        self.assertEqual(self.lib.gunmode_aim_last() & 32, 0)

    # ---- laser ------------------------------------------------------------------------------------------------
    def test_ray_lanes(self):
        calls = self.tick(100)
        self.assertEqual(self.of(calls, RAY_START), [[xy(10.0, 20.5), u32(30.0),      # cam + 0.5 * dir
                                                      xy(10.0, 320.0), u32(30.0),     # cam + 300 * dir
                                                      0x1f, 0xf001, 0xf002, 0]])      # mask, the player ignored
        get = self.of(calls, RAY_GET)[0]
        self.assertEqual((get[0], get[5]), (77, 0)) # the handle of the first call, the last slot 0
        self.assertTrue(all(get[1:5]))              # hit flag, position, normal and entity pointers
        self.assertEqual(len(get), 6)

    def test_line_ends_at_the_hit_and_runs_to_300_m_without_one(self):
        self.lib.stub_ray(1)
        self.tick(100)
        self.assertEqual(self.lib.stub_lines(), 1)
        self.assertLine([10.0, 21.2, 10.0, 40.0, 1.0, 0xdc])   # aim start -> hit, Red, 0xdc
        self.assertEqual(self.lib.stub_projects(), 2)
        self.assertEqual(self.lib.gunmode_aim_last() & 7, 3 + 4)            # window, latch, hit
        end = self.lib.gunmode_aim_last_end()
        self.assertVec(end, (10.0, 40.0, 30.0))
        self.lib.stub_ray(0)
        self.tick(101)
        self.assertLine([10.0, 21.2, 10.0, 320.0, 1.0, 0xdc])
        self.assertEqual(self.lib.gunmode_aim_last() & 7, 3)
        end = self.lib.gunmode_aim_last_end()
        self.assertVec(end, (10.0, 320.0, 30.0))

    def test_no_laser_toggle_means_no_line_even_with_l2(self):
        self.lib.stub_rows(0, 0, 0, 0, 1, 0)       # flamethrower on, not firing (no R2)
        calls = self.tick(100)
        self.assertFalse(self.has(calls, RAY_START))
        self.assertEqual(self.lib.stub_lines(), 0)

    def test_muzzle_is_the_weapon_object_half_a_metre_along_the_aim(self):
        self.lib.stub_weapon(1)
        calls = self.tick(100)
        self.assertEqual(self.of(calls, WEAPON_OBJECT), [[0xf001, 0xf002, 0]])
        self.assertLine([9.5, 20.7, 10.0, 40.0, 1.0, 0xdc])     # (9.5, 20.2) + 0.5 * (0, 1, 0)
        self.assertEqual(len(self.of(self.tick(101), WEAPON_OBJECT)), 1)   # L2 held: asked again every frame
        muzzle = self.lib.gunmode_aim_last_muzzle()
        self.assertVec(muzzle, (9.5, 20.7, 29.9))
        self.lib.stub_rows(0, 0, 0, 0, 1, 0)       # the flamethrower firing without L2 keeps the object ...
        self.lib.stub_input(R2, 0)
        self.assertEqual(self.of(self.tick(110), WEAPON_OBJECT), [])   # ... outside the L2 window, 110 % 15 != 0
        self.assertEqual(len(self.of(self.tick(120), WEAPON_OBJECT)), 1)  # 120 % 15 == 0: asked again

    def test_missing_weapon_falls_back_to_the_aim_start(self):
        self.lib.stub_weapon(0)                    # .text 0x96ed3..0x96ed6: the object does not resolve
        self.tick(100)
        self.assertLine([10.0, 21.2, 10.0, 40.0, 1.0, 0xdc])     # player + 1.2 * dir, z + 0.6
        muzzle = self.lib.gunmode_aim_last_muzzle()
        self.assertVec(muzzle, (10.0, 21.2, 30.6))

    def test_both_points_in_front_and_a_valid_frame_buffer_are_required(self):
        self.lib.stub_project(0)
        self.tick(100)
        self.assertEqual(self.lib.stub_projects(), 1)          # FUN_0015b36e fails on the first point
        self.assertEqual(self.lib.stub_lines(), 0)
        self.lib.stub_project(1)
        for index, lines in ((0, 1), (1, 1), (2, 0), (5, 0)):   # FUN_0019cf9b: [0xeab6fe8] < 2
            self.lib.stub_frame_buffer(index)
            self.tick(101)
            self.assertEqual(self.lib.stub_lines(), lines, index)

    def test_colour_choices_follow_the_palette_and_clamp_above_seven(self):
        lib = self.lib
        self.assertEqual([lib.gunmode_aim_laser_colour(c) for c in range(8)], [1, 2, 3, 0, 4, 5, 6, 7])
        self.assertEqual([lib.gunmode_aim_laser_colour(c) for c in (8, 9, 99, -1)], [1, 1, 1, 1])  # entry 0: Red
        for choice, want in enumerate([1, 2, 3, 0, 4, 5, 6, 7]):
            lib.stub_rows(0, 1, choice, 0, 0, 0)
            self.tick(100 + choice)
            self.assertLine([10.0, 21.2, 10.0, 40.0, float(want), 0xdc])
            out = (C.c_uint8 * 3)()
            lib.gunmode_aim_laser_rgb(want, out)
            self.assertEqual(list(out), list(RGB[want]), choice)

    # ---- shot, laser latch and Impact FX ------------------------------------------------------------------------
    def test_a_real_shot_casts_the_ray_once_per_eight_frames(self):
        self.lib.stub_rows(0, 0, 0, 1, 0, 0)       # no laser: only a shot can light the latch
        self.lib.stub_input(0, 0)
        self.lib.stub_ray(0)
        self.lib.stub_shooting(1)
        self.assertTrue(self.has(self.tick(200), RAY_START))    # 200 - 0 >= 8
        self.assertFalse(self.has(self.tick(207), RAY_START))   # 207 - 200 < 8
        self.assertTrue(self.has(self.tick(208), RAY_START))    # 208 - 200 == 8
        self.lib.stub_shooting(0)
        self.assertFalse(self.has(self.tick(209), RAY_START))
        self.assertEqual(self.lib.stub_lines(), 0)

    def test_dispatcher_flag_lights_the_latch_without_a_shot(self):
        self.lib.stub_rows(0, 0, 0, 1, 0, 0)
        self.lib.stub_input(0, 0)
        self.lib.stub_ray(1)
        calls = self.tick(200, dispatcher=1)
        self.assertTrue(self.has(calls, RAY_START))            # gun-mode flag, bit 0
        self.assertFalse(self.has(calls, PTFX_START))          # ... but no recorded shot: no Impact FX
        self.assertFalse(self.has(self.tick(201, dispatcher=0), RAY_START))
        self.assertFalse(self.has(self.tick(202, dispatcher=2), RAY_START))   # bit 1 is not the flag

    def test_impact_fx_needs_a_recorded_shot_and_a_ray_hit(self):
        self.lib.stub_rows(0, 0, 0, 2, 0, 0)       # Impact FX = Flashbang, laser off
        self.lib.stub_input(0, 0)
        self.lib.stub_ray(0)
        self.lib.stub_shooting(1)
        self.assertFalse(self.has(self.tick(200), PTFX_START))  # the ray missed
        self.lib.stub_ray(1)
        self.assertFalse(self.has(self.tick(201), PTFX_START))  # 201 - 200 < 8: no recorded shot
        calls = self.tick(208)
        self.assertEqual([c[1] for c in calls if c[1] in (PTFX_LOADED, PTFX_USE, PTFX_START, PTFX_REQUEST)],
                         [PTFX_LOADED, PTFX_USE, PTFX_START])
        self.assertEqual(self.of(calls, PTFX_LOADED)[0], [IMPACT[2][0], 0])
        self.assertEqual(self.of(calls, PTFX_USE)[0], [IMPACT[2][0], 0])
        self.assertEqual(self.of(calls, PTFX_START)[0][:6],
                         [IMPACT[2][1], xy(10.0, 40.0), u32(30.0), 0, 0, u32(1.0)])  # at the ray hit point
        self.assertEqual(len(self.of(calls, PTFX_START)[0]), 11)

    def test_impact_fx_choice_bounds(self):
        self.lib.stub_input(0, 0)
        self.lib.stub_ray(1)
        self.lib.stub_shooting(1)
        for choice, started in ((0, 0), (1, 1), (11, 1), (12, 0), (99, 0)):
            self.lib.stub_rows(0, 0, 0, choice, 0, 0)
            calls = self.tick(200 + 9 * choice)
            self.assertEqual(self.has(calls, PTFX_START), bool(started), choice)
            if started:
                self.assertEqual(self.of(calls, PTFX_START)[0][0], IMPACT[choice][1])
                self.assertEqual(self.of(calls, PTFX_USE)[0][0], IMPACT[choice][0])
                self.assertEqual(len(self.of(calls, PTFX_START)[0]), 11)

    def test_laser_alone_never_starts_an_impact_effect(self):
        self.lib.stub_rows(0, 1, 0, 5, 0, 0)       # laser on with L2 and Impact FX set, but no shot
        self.lib.stub_ray(1)
        for frame in (300, 301, 302):
            self.assertTrue(self.has(self.tick(frame), RAY_START))
            self.assertFalse(self.has(self.tick(frame), PTFX_START))

    def test_impact_fx_requests_a_missing_dictionary_on_sixteenth_frames(self):
        self.lib.stub_rows(0, 0, 0, 1, 0, 0)
        self.lib.stub_input(0, 0)
        self.lib.stub_ray(1)
        self.lib.stub_shooting(1)
        self.lib.stub_ptfx(0)
        self.assertEqual(self.of(self.tick(208), PTFX_REQUEST), [[IMPACT[1][0], 0]])   # 208 % 16 == 0
        self.assertEqual(self.of(self.tick(216), PTFX_REQUEST), [])                     # a shot, no request
        self.assertEqual(self.of(self.tick(224), PTFX_REQUEST), [[IMPACT[1][0], 0]])
        self.assertFalse(self.has(self.tick(224), PTFX_START))

    # ---- aim snap ---------------------------------------------------------------------------------------------
    def test_aim_snap_turns_the_camera_to_the_best_aligned_ped(self):
        self.lib.stub_rows(1, 0, 0, 0, 0, 0)
        self.lib.stub_ped(1, 10.3, 30.0, 30.0)      # 0.3 m off the aim
        self.lib.stub_ped(2, 10.0, 30.0, 30.0)      # dead on it: the better alignment wins
        write = self.snap(self.tick(100))
        self.assertEqual(len(write), 1)
        self.assertEqual(write[0][0], 0)                       # turn 0: wanted and current heading agree
        self.assertAlmostEqual(f32(write[0][1]), math.atan2(0.65, 10.0), delta=2e-4)   # pitch to the chest point
        self.assertAlmostEqual(f32(write[0][1]), angle(0.65, 10.0), delta=1e-6)

    def test_aim_snap_turn_is_relative_to_the_player_forward_and_wraps(self):
        self.lib.stub_rows(1, 0, 0, 0, 0, 0)
        self.lib.stub_ped(2, 10.0, 30.0, 30.0)
        player_forward(self.lib, 1.0, 0.0)         # forward (1, 0): current = atan2(-1, 0) = -pi/2
        self.assertEqual(self.snap(self.tick(100))[0][0], u32(HALF_PI))          # turn = 0 - (-pi/2)
        player_forward(self.lib, -1.0, 0.0)        # forward (-1, 0): current = +pi/2
        self.assertEqual(self.snap(self.tick(101))[0][0], u32(-HALF_PI))
        self.lib.stub_ped(2, 12.0, 30.0, 30.0)      # 2 m to the right of the aim: wanted = -atan2(2, 10)
        player_forward(self.lib, 0.0, -1.0)         # forward (0, -1): current = +pi, the turn passes -pi
        self.assertAlmostEqual(f32(self.snap(self.tick(102))[0][0]), PI - math.atan2(2.0, 10.0), delta=2e-4)
        player_forward(self.lib, 0.0, 1.0)
        self.assertAlmostEqual(f32(self.snap(self.tick(103))[0][0]), -math.atan2(2.0, 10.0), delta=2e-4)

    def test_aim_snap_filters(self):
        self.lib.stub_rows(1, 0, 0, 0, 0, 0)
        self.lib.stub_ped(3, 10.0, 30.0, 30.0)      # the candidate, 10 m dead ahead
        self.lib.stub_local(0)
        plan = [
            (lambda: self.lib.stub_ped_human(3, 0), lambda: self.lib.stub_ped_human(3, 1)),      # archetype +0x264
            (lambda: self.lib.stub_ped_dead(3, 1), lambda: self.lib.stub_ped_dead(3, 0)),        # FUN_0015bfc3
            (lambda: self.lib.stub_state(3, 5), lambda: self.lib.stub_state(3, 4)),              # state byte >= 5
            (lambda: self.lib.stub_ped_flags(3, 0x180000), lambda: self.lib.stub_ped_flags(3, 0x280000)),
        ]
        frame = 100
        for block, lift in plan:
            block()
            self.assertEqual(self.snap(self.tick(frame)), [], block)
            frame += 1
            if lift:
                lift()
                self.assertEqual(len(self.snap(self.tick(frame))), 1, block)
                frame += 1
        self.lib.stub_states(1)
        self.lib.stub_pool_count(0x1000)           # .text 0x9cc77: 4096 slots or more -> no search at all
        self.assertEqual(self.snap(self.tick(frame)), [])
        self.lib.stub_pool_count(0xfff)
        self.assertEqual(len(self.snap(self.tick(frame))), 1)
        self.lib.stub_pool_count(16)
        self.lib.stub_local(3)                      # the local ped object is never a target (.text 0x9ccad)
        self.assertEqual(self.snap(self.tick(frame)), [])
        self.lib.stub_local(0)
        # distance band 2..120 m and the 0.9 cone (.text 0x9cd56..0x9cd8e)
        for x, y, chosen in ((10.0, 21.5, False), (10.0, 140.0, False), (60.0, 30.0, False), (10.0, 30.0, True)):
            self.lib.stub_ped(3, x, y, 30.0)
            self.assertEqual(len(self.snap(self.tick(frame))), 1 if chosen else 0, (x, y))
            frame += 1

    def test_aim_snap_needs_the_l2_window_the_toggle_and_the_player_object(self):
        self.lib.stub_ped(3, 10.0, 30.0, 30.0)
        self.lib.stub_rows(1, 0, 0, 0, 0, 0)
        self.lib.stub_input(0, 0)
        self.assertEqual(self.snap(self.tick(100)), [])
        self.lib.stub_input(L2, 0)
        self.lib.stub_player_object(0)
        self.assertEqual(self.snap(self.tick(101)), [])          # 0x96ac4: no player object, no write
        self.lib.stub_player_object(1)
        self.assertEqual(len(self.snap(self.tick(102))), 1)
        self.lib.stub_rows(0, 0, 0, 0, 0, 1)       # another row keeps the block alive, Aim snap off
        self.assertEqual(self.snap(self.tick(103)), [])

    def test_head_hook_runs_for_a_ped_with_a_skeleton_flag(self):
        self.lib.stub_rows(1, 0, 0, 0, 0, 0)
        self.lib.stub_ped(3, 10.0, 30.0, 30.0)
        self.snap(self.tick(100))
        self.assertEqual(self.lib.stub_heads(), 0)                # no flag 0x10 at +0xb0: chest point
        self.lib.stub_ped_skeleton(3, 1)
        self.snap(self.tick(101))
        self.assertEqual(self.lib.stub_heads(), 1)                # .text 0x9ce04..0x9cead

    # ---- flamethrower -------------------------------------------------------------------------------------------
    def test_flame_fires_on_foot_unblocked_and_asks_the_side_query(self):
        self.lib.stub_rows(0, 0, 0, 0, 1, 0)
        self.lib.stub_input(0, 0)
        self.assertEqual(self.of(self.tick(100), SIDE_QUERY), [])            # R2 not held
        self.lib.stub_input(R2, 0)
        self.assertEqual(self.of(self.tick(101), SIDE_QUERY), [[0, 0]])     # result unused in v0.6
        self.lib.stub_vehicle(1)
        self.assertEqual(self.of(self.tick(102), SIDE_QUERY), [])           # in a vehicle
        self.lib.stub_vehicle(0)
        self.assertEqual(self.of(self.tick(103, blocked=1), SIDE_QUERY), [])
        self.lib.stub_rows(0, 0, 0, 0, 1, 1)       # "Shoot anywhere": no side query
        self.assertEqual(self.of(self.tick(104), SIDE_QUERY), [])

    def test_pad_mask_lease_is_nine_frames_and_ends_with_the_flame(self):
        self.flame(200)
        self.assertEqual(self.lib.gunmode_aim_pad_mask(200, 0), 0)          # captured by the next tick
        self.flame(201)
        self.assertEqual([self.lib.gunmode_aim_pad_mask(f, 0) for f in (201, 209, 210, 211)],
                         [0x200, 0x200, 0x200, 0])                            # (frame - 201) <= 9
        self.assertEqual(self.lib.gunmode_aim_pad_mask(205, 1), 0)          # blocked: nothing hidden
        self.lib.stub_input(0, 0)
        self.tick(211)                                                       # R2 released, toggle still on
        self.assertEqual(self.lib.gunmode_aim_pad_mask(211, 0), 0x200)      # the mask of frame 210 is captured here
        self.tick(212)
        self.assertEqual(self.lib.gunmode_aim_pad_mask(212, 0), 0x200)      # 0x96326 precedes the R2 test
        self.lib.stub_rows(0, 0, 0, 0, 0, 0)                                 # the toggle off: the block is skipped
        self.tick(213)
        self.assertEqual(self.lib.gunmode_aim_pad_mask(213, 0), 0x200)      # ... and the last mask is still captured
        self.tick(214)
        self.assertEqual(self.lib.gunmode_aim_pad_mask(214, 0), 0)          # then the lease ends

    def test_muzzle_flame_on_even_frames_with_pitch_turned_by_minus_half_pi(self):
        self.lib.stub_weapon(1)
        calls = self.flame(100)
        self.assertEqual([c[1] for c in calls if c[1] in (PTFX_LOADED, PTFX_USE, PTFX_START)],
                         [PTFX_LOADED, PTFX_USE, PTFX_START])
        self.assertEqual(self.of(calls, PTFX_LOADED)[0], [FLAME_DICT, 0])
        self.assertEqual(self.of(calls, PTFX_USE)[0], [FLAME_DICT, 0])
        start = self.of(calls, PTFX_START)[0]
        self.assertEqual(start[:3], [FLAME_PTFX, xy(9.5, 20.7), u32(29.9)])
        self.assertEqual(start[3], 0xbfc90fda)                                # pitch 0 - pi/2 (.rodata 0xd3648)
        self.assertEqual(f32(start[4]), 0.0)                                 # heading of the aim (+y)
        self.assertEqual(f32(start[5]), 1.0)
        self.assertEqual(len(self.of(calls, PTFX_START)[0]), 11)
        self.assertEqual(self.of(self.flame(101), PTFX_START), [])           # odd frame: no flame
        self.assertEqual(len(self.of(self.flame(102), PTFX_START)), 1)

    def test_missing_flame_dictionary_is_requested_every_16th_frame(self):
        self.lib.stub_ptfx(0)
        self.assertEqual(self.of(self.flame(96), PTFX_REQUEST), [[FLAME_DICT, 0]])    # 96 % 16 == 0
        self.assertEqual(self.of(self.flame(98), PTFX_REQUEST), [])
        self.assertEqual(self.of(self.flame(112), PTFX_REQUEST), [[FLAME_DICT, 0]])

    def test_ignite_every_tenth_frame_on_a_valid_entity_only(self):
        self.lib.stub_ped(3, 10.0, 30.0, 30.0)
        self.lib.stub_ray(1)
        calls = self.flame(20)
        self.assertEqual([c[1] for c in calls if c[1] in (RAY_START, RAY_GET)], [RAY_START, RAY_GET])
        self.assertEqual(self.of(calls, RAY_START)[0][:5],
                         [xy(10.0, 21.2), u32(30.6), xy(10.0, 33.2), u32(30.6), 0x1f])   # 12 m from the aim start
        self.assertEqual(self.of(calls, IGNITE), [[xy(10.0, 40.0), u32(30.0), u32(1.0), 0, 0]])
        self.assertEqual(self.of(self.flame(25), IGNITE), [])                 # not a tenth frame
        self.lib.stub_ped_living(3, 0)                                        # FUN_0015c049 fails
        self.assertEqual(self.of(self.flame(30), IGNITE), [])
        self.lib.stub_ped_living(3, 1)
        self.lib.stub_ped_flags(3, 0x180000)                                  # FUN_0019d113: skip
        self.assertEqual(self.of(self.flame(40), IGNITE), [])
        self.lib.stub_ped_flags(3, 0)
        self.lib.stub_ped_dead(3, 1)                                          # the player's own ped is spared
        self.assertEqual(self.of(self.flame(50), IGNITE), [])
        self.lib.stub_ped_dead(3, 0)
        self.lib.stub_ray(0)                                                  # ground only
        self.assertEqual(self.of(self.flame(60), IGNITE), [])

    def test_ground_blast_is_type_2_past_four_metres_on_every_twentieth_frame(self):
        self.lib.stub_ray(0)
        self.assertEqual(self.of(self.flame(20), EXPLOSION), [])              # no hit at all
        self.lib.stub_ray(1)
        self.assertEqual(self.of(self.flame(20), EXPLOSION),
                         [[0xf001, 0xf002, xy(10.0, 40.0), u32(30.0), 2, u32(1.0), 1, 0, 0]])
        self.assertEqual(self.of(self.flame(30), EXPLOSION), [])              # a tenth frame only: no blast
        self.lib.stub_ray_at(10.0, 22.0, 30.0)                                # 2 m away: inside 4 m
        self.assertEqual(self.of(self.flame(40), EXPLOSION), [])
        self.lib.stub_ray_at(10.0, 40.0, 30.0)
        self.assertEqual(len(self.of(self.flame(40), EXPLOSION)), 1)
        self.assertEqual(len(self.of(self.flame(40), EXPLOSION)[0]), 9)

    # ---- evidence -----------------------------------------------------------------------------------------------
    def test_verify_tool_reports_no_mismatch(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        for name in ('gunmode_aim.c', 'gunmode_ptfx.c'):
            out = subprocess.run(['python3', str(REPO / 'tools' / 'v06_port.py'), '--verify', str(SRC / name),
                                  '--elf', str(ELF)], capture_output=True, text=True, timeout=120)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertEqual(json.loads(out.stdout)['mismatches'], [])

    def test_every_native_and_raw_address_matches_the_v06_binary(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        text = (SRC / 'gunmode_aim.c').read_text()
        natives = re.findall(r'#define\s+(H_\w+)\s+0x([0-9a-fA-F]+)u\s*/\*.*?v0\.6\s+0x([0-9a-f]+)', text)
        self.assertEqual(len(natives), 13)
        for name, value, site in natives:
            code = elf_bytes(int(site, 16), 5)
            self.assertEqual(code[0], 0xbf, name)                           # mov imm32 to edi
            self.assertEqual(struct.unpack_from('<I', code, 1)[0] + 0x400000, int(value, 16), name)
        forms = {0x5baf5: ('eax', 0), 0x9cc28: ('edi', 0), 0x9cc45: ('edi', 0), 0x9cc52: ('edi', 0),
                 0x5bfd6: ('eax', 0), 0x5c065: ('eax', 0), 0x5c09c: ('eax', 0), 0x65d08: ('eax', 0),
                 0x67de5: ('disp', 6), 0x9cfad: ('disp', 3)}
        sites = re.findall(r'#define\s+(A_\w+)\s+0x([0-9a-fA-F]+)u\s*/\* site \.text (0x[0-9a-f]+)', text)
        self.assertEqual(len(sites), len(forms))
        for name, value, site in sites:
            code = elf_bytes(int(site, 16), 12)
            form, at = forms[int(site, 16)]
            if form in ('eax', 'edi'):
                self.assertEqual(code[0], {'eax': 0xb8, 'edi': 0xbf}[form], name)
                self.assertEqual(struct.unpack_from('<I', code, 1)[0], int(value, 16), name)
            else:
                self.assertEqual(struct.unpack_from('<I', code, at)[0], int(value, 16), name)

    def test_constants_are_the_v06_operands_and_rodata(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        text = (SRC / 'gunmode_aim.c').read_text()
        floats = re.findall(r'#define\s+(K_\w+)\s+(-?\d+\.\d+)f\s+/\*.*?\.rodata (0x[0-9a-f]+)', text)
        self.assertGreaterEqual(len(floats), 24)
        for name, literal, addr in floats:
            want = struct.unpack('<f', elf_bytes(int(addr, 16), 4))[0]
            self.assertAlmostEqual(float(literal), want, delta=abs(want) * 2e-6 + 1e-9, msg=name)
        self.assertEqual(list(elf_bytes(0xd4708, 8)), [1, 2, 3, 0, 4, 5, 6, 7])     # the laser palette
        self.assertEqual([tuple(elf_bytes(0xea730 + 3 * i, 3)) for i in range(8)], RGB)
        self.assertEqual(list(elf_bytes(0xfce40, 3)), [138, 143, 154])
        self.assertEqual(struct.unpack('<4Q', elf_bytes(0xd3d20, 32)), (0x3f800000, 1, 0, 0))  # explosion tail
        operands = [
            (0x96499, 0, b'\xc1\xe8\x08'),            # shr eax, 8: L2 is bit 8 of the pad word
            (0x960ee, 7, b'\x09'), (0x96330, 7, b'\x09'),   # bt [pad], 9: R2
            (0x9649c, 0, b'\x41\xf6\xc5\x11'),        # test flags, 0x11
            (0x96ba7, 0, b'\x41\xf6\xc5\x13'),        # test flags, 0x13
            (0x96083, 0, b'\x8d\x04\x85\x04\x00\x00\x00'),  # lea eax, [4*rax + 4]: 4 or 8
            (0x966c1, 0, b'\x83\xf8\x08'),            # cmp eax, 8
            (0x96e86, 0, b'\x6a\x0f\x59'),            # push 0xf; pop rcx
            (0x96cde, 0, b'\x6a\x1f'), (0x97080, 0, b'\x6a\x1f'),   # trace mask
            (0x9cc77, 0, b'\x81\xfb\xff\x0f\x00\x00'),  # cmp ebx, 0xfff
            (0x9ccea, 0, b'\x41\x80\x3c\x0f\x05'),    # cmp byte [states + id], 5
            (0x9ccb6, 0, b'\x81\xb8\x64\x02\x00\x00\x76\x06\xa7\xf6'),  # human archetype 0xf6a70676
            (0x9cd97, 0, b'\xb9\x00\x00\x38\x00'), (0x9d144, 0, b'\xb8\x00\x00\x38\x00'),
            (0x9cd9e, 0, b'\x3d\x00\x00\x18\x00'), (0x9d150, 0, b'\x3d\x00\x00\x18\x00'),
            (0x96326, 6, struct.pack('<I', 0x200)),  # or [pad mask], 0x200
            (0x4956d, 0, b'\x83\xfe\x09'),            # cmp esi, 9: the lease
            (0x96ab3, 2, struct.pack('<I', 0x3f666666)),  # 0.9f, least alignment
            (0x9701b, 0, b'\x6a\x0a\x59'), (0x9716a, 0, b'\x6a\x14\x59'),   # every 10, every 20
            (0x9cba9, 0, b'\x6a\x10\x58'),            # flags 0x10 for an unlisted weapon
            (0x9cbd0, 0, struct.pack('<I', 0x5595784f)), (0x9cbe1, 0, struct.pack('<I', 0xa2719263)),
            (0x97d0a, 0, b'\x83\xf8\x0c'),           # cmp impact, 0xc
            (0x9717e, 0, b'\x6a\x02'),               # push 2: explosion type
            (0x96ff1, 0, b'\xbf' + struct.pack('<I', FLAME_DICT)),
            (0x96ff6, 0, b'\xbe' + struct.pack('<I', FLAME_PTFX)),
        ]
        for site, at, want in operands:
            self.assertEqual(elf_bytes(site + at, len(want)), want, 'v0.6 0x%x' % site)


if __name__ == '__main__':
    unittest.main()
