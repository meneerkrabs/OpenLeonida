"""Fly UFO: the five states, the attach vector, the roster and the teardown of fun_ufo.c (host).

v0.6 source pinned here: leonida06-menu.elf, the reader of toggle 0x1465d4 in the big per-frame function,
.text 0x597f..0x6ab2, plus FUN_00164827, FUN_00164925, FUN_0016395b, FUN_00163926, FUN_00164aa7, FUN_00164b04,
FUN_00164b40, FUN_00164c93, FUN_0015e85c and FUN_0015c645. Handler addresses are the runtime values (v0.6 image offset + 0x400000);
pointer reads and naked calls carry no bias. Every address and constant the module defines is read back from the v0.6
binary in the last three tests."""
import ctypes as C
import json
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def bits(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


def from_bits(x):
    """binary32 from its bits (ctypes hands the high half of a slot back as a plain integer)"""
    return struct.unpack('<f', struct.pack('<I', x & 0xffffffff))[0]


MODEL_VALID = 0x70d1c90     # db IS_MODEL_VALID, v0.6 0x5a7c, 2 slots {model, 0}
IN_VEHICLE = 0x6eeeb50      # tsv GET_VEHICLE_PED_IS_IN, v0.6 0x5a1b / 0x63995, 3 slots {ped, 0}
SHOW_PED = 0x6f60110        # tsv hash 0x37B27ED0E86B4B03, db SET_ENTITY_VISIBLE, v0.6 0x64940, 3 slots
FREEZE = 0x6f641e0          # db FREEZE_ENTITY_POSITION, v0.6 0x5ef0, 3 slots
ATTACH = 0x6f63bb0          # tsv ATTACH_ENTITY_TO_ENTITY, v0.6 0x5f08, 14 slots
COLLISION = 0x6f62a10       # db SET_ENTITY_COLLISION, v0.6 0x5f1f, 5 slots
DETACH = 0x6f5b310          # db DETACH_ENTITY, v0.6 0x6486e, 4 slots
FROM_HANDLE = 0xaccc70      # game Entity -> object, v0.6 0x5baf5
VEHICLE_DELETE = 0x2cca6b0  # game delete of a vacated vehicle, v0.6 0x639c3
OBJECT_DELETE = 0x20748c0   # game delete behind FUN_0015e85c, v0.6 0x5e882
LOCAL_PED = 0xe0dbcb0       # local ped object pointer, v0.6 0x64b91
LOCK, LOCK_OBJECT, UNLOCK = 0x401050, 0xeab6f10, 0x401000   # v0.6 0x64954 / 0x64959 / 0x649a1
DRIVER = 0x8493b0           # game vehicle id -> driver record, v0.6 0x6497f
SHOW_EXTRA = 0xc24f40       # game, v0.6 0x64991
HIDE, SHOW = 0, 1           # the two flags of FUN_00164925: v0.6 0x5b91 (xorl %edx,%edx) and 0x648a8 (pushq $1)
HELI_INDEX = 218            # v0.6 0x5aad
HELI_MODEL = 0x964e35f77d2e6f77   # v0.6 0x5ac7, kVeh[218] at .rodata 0xf2bd0
UFO_PROP = 0x0fe0916fd0a26a71     # v0.6 0x5a72 / 0x5bcc / 0x5e15
WAIT, RESEAT_DELAY, RESEAT_TIMEOUT = 0x385, 10, 0x12d   # v0.6 0x5b0a / 0x62be / 0x6a78
ATTACH_WORDS = [0xc02ccccd00000000, 0x00000000bfa66666, 0, 0]   # .rodata 0xd4060: (0, -2.7), (-1.3, 0), 0, 0
MINUS1 = (1 << 64) - 1
LOCAL, HELI, PROP, CAR, PED = 0, 1, 2, 3, 4
# the helicopter at local (5.5, -2.25) in sector (-3, 7), 14 m up: sector * 32 + local (0x5b6c..0x5bab)
HELI_X, HELI_Y, HELI_Z = f32(f32(-3 * 32) + 5.5), f32(f32(7 * 32) + f32(-2.25)), 14.0
PED_HANDLE = [0x1111, 0x2222]

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "fun_menu.h"
#include "globals.h"
#include "spooner_spawn.h"
#include "fun_ufo.h"

enum { LOCAL = 0, HELI = 1, PROP = 2, CAR = 3, PED = 4, N_OBJ = 5, N_ALIAS = 40 };
typedef union { uint64_t q[0x100 / 8]; uint8_t b[0x100]; } Obj;
typedef union { uint64_t q[0x68 / 8]; uint8_t b[0x68]; } Info;

static _Alignas(32) Obj g_obj[N_OBJ];
static _Alignas(32) Info g_info[N_OBJ];
static _Alignas(32) uint64_t g_vtable[0x1f0 / 8];
static _Alignas(32) uint8_t g_driver[0x58];
static uint64_t g_h[N_OBJ][2];
static struct { uint64_t a, b; int slot; } g_alias[N_ALIAS];
static int g_alive[N_OBJ];
static uint64_t g_local_ped_word;

int32_t g_frame, g_funFlyUfo, g_vsIdx = -1;
uintptr_t g_vsReq;
uint64_t g_vsLast[2];
uint64_t g_vsOld[2];
WarpState g_warp;
TeleportState g_tp;

static int g_has_player, g_driver_on;
static uint64_t g_model_valid = 1;
static FxEntity g_player = {{0x1111, 0x2222}};
static FxEntity g_player_veh = {{0, 0}};
static int g_spo_busy, g_spo_state = SPOONER_SPAWN_IDLE;
static uint32_t g_spo_id = 0x5000u;
static uint64_t g_spo_h[2];

typedef struct { uint64_t kind, handler, args[16]; int slots; } Rec;
static Rec g_rec[4096];
static int g_rec_n, g_vt_calls;

/* the virtual function the module finds in vtable slot 0x1e8 */
static uintptr_t g_vt_fn;
uint64_t stub_vt_show(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
	(void)a; (void)b; (void)c; (void)d;
	++g_vt_calls;
	return 0;
}
/* Same function with one, two and three extra instructions, so that on a compiler that aligns code to four bytes
 * (arm64) one of the four starts on a four-byte boundary inside an eight-byte one. */
#define VT_VARIANT(name, body) uint64_t name(uint64_t a, uint64_t b, uint64_t c, uint64_t d) \
{ (void)a; (void)b; (void)c; (void)d; body ++g_vt_calls; return 0; }
VT_VARIANT(stub_vt_show1, __asm__ volatile("nop");)
VT_VARIANT(stub_vt_show2, __asm__ volatile("nop"); __asm__ volatile("nop");)
VT_VARIANT(stub_vt_show3, __asm__ volatile("nop"); __asm__ volatile("nop"); __asm__ volatile("nop");)

void stub_reset(void)
{
	memset(g_obj, 0, sizeof g_obj); memset(g_info, 0, sizeof g_info);
	memset(g_vtable, 0, sizeof g_vtable); memset(g_driver, 0, sizeof g_driver);
	memset(g_alias, 0, sizeof g_alias);
	memset(g_rec, 0, sizeof g_rec);
	g_rec_n = 0; g_vt_calls = 0;
	g_has_player = 1; g_driver_on = 1; g_model_valid = 1;
	g_player_veh.slot[0] = g_player_veh.slot[1] = 0;
	g_frame = 100; g_funFlyUfo = 1; g_vsIdx = -1; g_vsLast[0] = g_vsLast[1] = 0; g_vsOld[0] = g_vsOld[1] = 0;
	memset(&g_warp, 0, sizeof g_warp); memset(&g_tp, 0, sizeof g_tp);
	g_spo_busy = 0; g_spo_state = SPOONER_SPAWN_IDLE; g_spo_id = 0x5000u; g_spo_h[0] = g_spo_h[1] = 0;
	for (int i = 0; i < N_OBJ; ++i) {
		const uint8_t type = i == HELI || i == CAR ? 2 : i == PROP ? 4 : 3;
		const uint32_t id = 0x2ffu + (uint32_t)i;
		const uint64_t model = 0x7777000u + (uint32_t)i;
		g_alive[i] = 1;
		g_h[i][0] = 0x1000u + (uint32_t)i; g_h[i][1] = 0x2000u + (uint32_t)i;
		*(uintptr_t*)&g_obj[i].b[0x00] = 0;  /* written through memcpy below */
		memcpy(g_obj[i].b + 0x00, &(uintptr_t){(uintptr_t)g_vtable}, 8);
		memcpy(g_obj[i].b + 0x20, &(uintptr_t){(uintptr_t)&g_info[i]}, 8);
		memcpy(g_obj[i].b + 0x30, &type, 1);
		memcpy(g_obj[i].b + 0x9c, &id, 4);
		memcpy(g_info[i].b + 0x60, &model, 8);
	}
	const uint64_t heli_model = 0x964e35f77d2e6f77ull, prop_model = 0x0fe0916fd0a26a71ull;
	memcpy(g_info[HELI].b + 0x60, &heli_model, 8);
	memcpy(g_info[PROP].b + 0x60, &prop_model, 8);
	/* the helicopter at local (5.5, -2.25) in sector (-3, 7), 14 m up */
	const float x = 5.5f, y = -2.25f, z = 14.0f;
	const int16_t sx = -3, sy = 7;
	memcpy(g_obj[HELI].b + 0x70, &x, 4); memcpy(g_obj[HELI].b + 0x74, &y, 4); memcpy(g_obj[HELI].b + 0x78, &z, 4);
	memcpy(g_obj[HELI].b + 0x7c, &sx, 2); memcpy(g_obj[HELI].b + 0x7e, &sy, 2);
	g_vt_fn = (uintptr_t)stub_vt_show;
	g_vtable[0x1e8 / 8] = g_vt_fn;
	g_local_ped_word = (uintptr_t)&g_obj[LOCAL];
}
void stub_vtable_fn(uint64_t fn) { g_vt_fn = (uintptr_t)fn; g_vtable[0x1e8 / 8] = g_vt_fn; }
void stub_clear(void) { g_rec_n = 0; }
int stub_count(void) { return g_rec_n; }
uint64_t stub_kind(int n) { return g_rec[n].kind; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }
int stub_slots(int n) { return g_rec[n].slots; }
int stub_vt_calls(void) { return g_vt_calls; }
uint64_t stub_vt_show_addr(void) { return g_vt_fn; }
/* the first of the four variants that does not start on an 8-byte boundary, 0 when the host aligns code to 8 */
uint64_t stub_vt_show_misaligned(void)
{
	const uintptr_t c[4] = {(uintptr_t)stub_vt_show, (uintptr_t)stub_vt_show1, (uintptr_t)stub_vt_show2,
	                       (uintptr_t)stub_vt_show3};
	for (int i = 0; i < 4; ++i)
		if (c[i] & 7u) return c[i];
	return 0;
}
uint64_t stub_obj(int slot) { return (uintptr_t)&g_obj[slot]; }
int stub_alive(int slot) { return g_alive[slot]; }
int stub_spooner_running(void) { return g_spo_state != SPOONER_SPAWN_IDLE; }

void stub_player(int on) { g_has_player = on; }
void stub_model_valid(uint64_t word) { g_model_valid = word; }
void stub_player_veh(int slot)            /* the player sits in pool object `slot` (-1: on foot) */
{
	g_player_veh.slot[0] = slot < 0 ? 0 : g_h[slot][0];
	g_player_veh.slot[1] = slot < 0 ? 0 : g_h[slot][1];
}
void stub_kill(int slot) { g_alive[slot] = 0; }
void stub_type(int slot, uint8_t t) { memcpy(g_obj[slot].b + 0x30, &t, 1); }
void stub_model(int slot, uint64_t model) { memcpy(g_info[slot].b + 0x60, &model, 8); }
void stub_driver(int on, int flag)
{
	g_driver_on = on;
	const int32_t v = flag;
	memcpy(g_driver + 0x54, &v, 4);
}
void stub_warp(int active) { g_warp.active = active; }
void stub_teleport(int active) { g_tp.active = (uint8_t)active; }
void stub_local_points(int slot) { g_local_ped_word = (uintptr_t)&g_obj[slot]; }
void stub_last(int slot)                    /* the spawner's tracked vehicle g_vsLast (-1: none) */
{
	g_vsLast[0] = slot < 0 ? 0 : g_h[slot][0];
	g_vsLast[1] = slot < 0 ? 0 : g_h[slot][1];
}
void stub_old(int slot)                     /* the spawner's waiting vehicle g_vsOld (-1: none) */
{
	g_vsOld[0] = slot < 0 ? 0 : g_h[slot][0];
	g_vsOld[1] = slot < 0 ? 0 : g_h[slot][1];
}
void stub_alias(int n, int slot)            /* a second handle (0x9000 + n, 0xa000 + n) for a pool object */
{
	g_alias[n].a = 0x9000u + (uint32_t)n; g_alias[n].b = 0xa000u + (uint32_t)n; g_alias[n].slot = slot;
}
void stub_spooner_busy(int busy) { g_spo_busy = busy; }
/* the UFO request ends: ok -> a new object id and `slot` as the adopted object with `model`; else nothing new */
void stub_spooner_deliver(int ok, uint64_t model, int slot)
{
	g_spo_state = SPOONER_SPAWN_IDLE;
	if (!ok) { g_spo_h[0] = g_spo_h[1] = 0; return; }
	++g_spo_id;
	g_spo_h[0] = g_h[slot][0]; g_spo_h[1] = g_h[slot][1];
	stub_model(slot, model);
}
void stub_spooner_stale(int slot)          /* an object adopted before the request */
{
	g_spo_h[0] = g_h[slot][0]; g_spo_h[1] = g_h[slot][1];
}
/* the request ends without a new object while the previous result is still published: same id, same handle */
void stub_spooner_abort(void) { g_spo_state = SPOONER_SPAWN_IDLE; }

static uintptr_t obj_of(uint64_t a, uint64_t b)
{
	for (int i = 0; i < N_OBJ; ++i)
		if (g_alive[i] && a == g_h[i][0] && b == g_h[i][1]) return (uintptr_t)&g_obj[i];
	for (int i = 0; i < N_ALIAS; ++i)
		if ((g_alias[i].a | g_alias[i].b) && g_alive[g_alias[i].slot] && a == g_alias[i].a && b == g_alias[i].b)
			return (uintptr_t)&g_obj[g_alias[i].slot];
	return 0;
}

uint32_t fx_read32(uintptr_t a) { uint32_t v; memcpy(&v, (void*)a, 4); return v; }
uint64_t fx_read64(uintptr_t a)
{
	if (a == 0xe0dbcb0u) return g_local_ped_word;
	uint64_t v; memcpy(&v, (void*)a, 8); return v;
}
void fx_sound_fail(void)
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 4; r->handler = 0; r->slots = 0;
}
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
void fx_write32(uintptr_t a, uint32_t v) { (void)a; (void)v; }

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 1; r->handler = fn; r->slots = n;
	for (int i = 0; i < n && i < 16; ++i) r->args[i] = args[i];
	if (fn == 0xaccc70u) return obj_of(((const uint64_t*)args[0])[0], ((const uint64_t*)args[0])[1]);
	if (fn == 0x2cca6b0u || fn == 0x20748c0u) {
		for (int i = 0; i < N_OBJ; ++i) if ((uintptr_t)&g_obj[i] == (uintptr_t)args[0]) g_alive[i] = 0;
		return 0;
	}
	if (fn == 0x8493b0u) return g_driver_on ? (uintptr_t)g_driver : 0;
	if (fn == g_vt_fn) return stub_vt_show(args[0], args[1], args[2], args[3]);
	return 0;
}

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 0; r->handler = handler; r->slots = slots;
	for (int i = 0; i < slots && i < 16; ++i) r->args[i] = args ? args[i] : 0;
	if (out) for (int i = 0; i < 4; ++i) out[i] = 0;
	if (!out) return;
	if (handler == 0x70d1c90u) out[0] = g_model_valid;
	if (handler == 0x6eeeb50u) { out[0] = g_player_veh.slot[0]; out[1] = g_player_veh.slot[1]; }
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { uint32_t a = (uint32_t)fx_float(x), b = (uint32_t)fx_float(y); return a | ((uint64_t)b << 32); }
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; memcpy(&v, out, 12); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = g_player; return g_has_player; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; (void)out; return 0; }

/* runtime.c warp_seat (FUN_0015c99e) */
void warp_seat(float x, float y, uint64_t* ped, intptr_t vehicle, int seat)
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 2; r->handler = 0; r->slots = 6;
	r->args[0] = fx_float(x); r->args[1] = fx_float(y);
	r->args[2] = ped[0]; r->args[3] = ped[1];
	r->args[4] = (uint64_t)vehicle; r->args[5] = (uint64_t)(int64_t)seat;
}

/* spooner_spawn.c */
int spooner_spawn_request_loose_at(uint64_t model_hash, const float pos[3])
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 3; r->handler = model_hash; r->slots = 3;
	for (int i = 0; i < 3; ++i) r->args[i] = fx_float(pos[i]);
	if (g_spo_busy || g_spo_state != SPOONER_SPAWN_IDLE) return 0;
	g_spo_state = SPOONER_SPAWN_WAIT_OBJECT;
	return 1;
}
int spooner_spawn_state(void) { return g_spo_state; }
int spooner_spawn_last_status(void) { return 0; }
uint32_t spooner_spawn_object_id(void) { return g_spo_id; }
void spooner_spawn_handle(uint64_t out[2]) { out[0] = g_spo_h[0]; out[1] = g_spo_h[1]; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'ufo.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DFUN_UFO_TEST',
                        str(SRC / 'fun_ufo.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


def h(slot):
    return [0x1000 + slot, 0x2000 + slot]


def alias(n):
    return [0x9000 + n, 0xa000 + n]


class FlyUfo(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        lib = cls.lib
        lib.fun_ufo_tick.restype = None
        lib.fun_ufo_flight.restype = C.c_int32
        lib.fun_ufo_owns.argtypes = [C.POINTER(C.c_uint64)]
        lib.fun_ufo_owns.restype = C.c_int
        for name in ('fun_ufo_state', 'fun_ufo_flight_word', 'fun_ufo_stamp', 'fun_ufo_reseat',
                     'fun_ufo_test_code_ok'):
            getattr(lib, name).restype = C.c_int32
        lib.fun_ufo_test_code_ok.argtypes = [C.c_uint64]
        for name in ('fun_ufo_heli', 'fun_ufo_ufo', 'fun_ufo_old', 'fun_ufo_test_add'):
            getattr(lib, name).argtypes = [C.POINTER(C.c_uint64)]
        for name in ('stub_kind', 'stub_handler', 'stub_arg', 'stub_vt_show_addr', 'stub_obj',
                     'stub_vt_show_misaligned'):
            getattr(lib, name).restype = C.c_uint64
        lib.stub_vtable_fn.argtypes = [C.c_uint64]
        for name in ('stub_vt_show_misaligned', 'stub_vtable_fn'):
            if name == 'stub_vt_show_misaligned':
                getattr(lib, name).argtypes = []
        lib.stub_count.restype = C.c_int
        lib.stub_vt_calls.restype = C.c_int
        lib.stub_alive.restype = C.c_int
        lib.stub_slots.restype = C.c_int
        lib.stub_slots.argtypes = [C.c_int]
        lib.stub_spooner_running.restype = C.c_int
        for name in ('stub_kind', 'stub_handler', 'stub_obj'):
            getattr(lib, name).argtypes = [C.c_int]
        for name in ('stub_vt_show_addr', 'stub_count', 'stub_vt_calls', 'stub_spooner_running'):
            getattr(lib, name).argtypes = []
        lib.stub_arg.argtypes = [C.c_int, C.c_int]
        i32, u64, u8 = C.c_int, C.c_uint64, C.c_uint8
        lib.stub_model_valid.argtypes = [u64]
        lib.stub_type.argtypes = [i32, u8]
        lib.stub_model.argtypes = [i32, u64]
        lib.stub_alias.argtypes = [i32, i32]
        lib.stub_spooner_deliver.argtypes = [i32, u64, i32]
        for name in ('stub_player', 'stub_player_veh', 'stub_kill', 'stub_warp', 'stub_teleport', 'stub_local_points',
                     'stub_last', 'stub_old', 'stub_spooner_busy', 'stub_spooner_stale', 'stub_alive'):
            getattr(lib, name).argtypes = [i32]
        lib.stub_spooner_abort.argtypes = []
        lib.stub_driver.argtypes = [i32, i32]

    def setUp(self):
        self.lib.stub_reset()
        self.lib.fun_ufo_reset()

    # ---- plumbing ---------------------------------------------------------------------------------------------
    def tick(self, frame):
        lib = self.lib
        lib.stub_clear()
        C.c_int32.in_dll(lib, 'g_frame').value = frame
        lib.fun_ufo_tick()

    def calls(self):
        """(kind, handler, slots) of one tick: kind 0 native, 1 game call, 2 warp_seat, 3 Spooner request, 4 sound"""
        lib = self.lib
        out = []
        for i in range(lib.stub_count()):
            kind = ('native', 'call', 'warp', 'spooner', 'sound')[lib.stub_kind(i)]
            slots = [lib.stub_arg(i, k) for k in range(lib.stub_slots(i))]
            out.append((kind, lib.stub_handler(i), slots))
        return out

    def events(self):
        """the calls of one tick without the Entity -> object lookups (game 0xaccc70)"""
        return [c for c in self.calls() if not (c[0] == 'call' and c[1] == FROM_HANDLE)]

    def lookups(self):
        """how many Entity -> object lookups (FUN_0015bae8) the tick made"""
        return len([c for c in self.calls() if c[0] == 'call' and c[1] == FROM_HANDLE])

    def natives(self, handler):
        return [c[2] for c in self.events() if c[0] == 'native' and c[1] == handler]

    def warps(self):
        return [c for c in self.events() if c[0] == 'warp']

    def deletes(self):
        """the delete calls of the last tick: (handler, object)"""
        return [(c[1], c[2][0]) for c in self.events() if c[1] in (VEHICLE_DELETE, OBJECT_DELETE)]

    def set(self, name, value):
        C.c_int32.in_dll(self.lib, name).value = value

    def get(self, name):
        return C.c_int32.in_dll(self.lib, name).value

    def last(self):
        arr = (C.c_uint64 * 2).in_dll(self.lib, 'g_vsLast')
        return [arr[0], arr[1]]

    def old(self):
        arr = (C.c_uint64 * 2).in_dll(self.lib, 'g_vsOld')
        return [arr[0], arr[1]]

    def sounds(self):
        """the refusal sounds (fx_sound_fail, v0.6 FUN_0015c645(6)) of one tick"""
        return [c for c in self.events() if c[0] == 'sound']

    def handle(self, fn):
        out = (C.c_uint64 * 2)()
        fn(out)
        return [out[0], out[1]]

    def owns(self, handle):
        return self.lib.fun_ufo_owns((C.c_uint64 * 2)(*handle))

    def off(self):
        """state 0, toggle and flight word cleared, every handle and counter empty"""
        lib = self.lib
        self.assertEqual(lib.fun_ufo_state(), 0)
        self.assertEqual(self.get('g_funFlyUfo'), 0)
        self.assertEqual(lib.fun_ufo_flight(), 0)
        self.assertEqual(lib.fun_ufo_flight_word(), 0)
        for fn in (lib.fun_ufo_heli, lib.fun_ufo_ufo, lib.fun_ufo_old):
            self.assertEqual(self.handle(fn), [0, 0])
        self.assertEqual(lib.fun_ufo_stamp(), 0)
        self.assertEqual(lib.fun_ufo_reseat(), 0)

    def request(self, frame=100):
        """state 0 -> 1: the spawner is asked for row 218"""
        self.tick(frame)
        self.assertEqual(self.lib.fun_ufo_state(), 1)

    def deliver(self, frame=101, seated=HELI):
        """the spawner hands over the helicopter: state 1 -> 2; `seated` is where the player is (HELI or -1)"""
        lib = self.lib
        lib.stub_last(HELI)
        lib.stub_player_veh(seated)
        self.tick(frame)
        self.assertEqual(lib.fun_ufo_state(), 2)
        self.assertEqual(self.handle(lib.fun_ufo_heli), h(HELI))
        self.assertEqual(lib.fun_ufo_stamp(), frame)

    def start(self, frame=102):
        """state 2 -> 3: the player sits in the helicopter, the prop is queued, the heli is hidden"""
        lib = self.lib
        lib.stub_player_veh(HELI)
        self.tick(frame)
        self.assertEqual(lib.fun_ufo_state(), 3)
        self.assertEqual(lib.fun_ufo_stamp(), frame)
        self.assertEqual(lib.fun_ufo_flight(), 1)
        self.assertEqual(lib.fun_ufo_flight_word(), 1)

    def attach(self, frame=103):
        """state 3 -> 4: the Spooner delivers the prop"""
        lib = self.lib
        lib.stub_spooner_deliver(1, UFO_PROP, PROP)
        self.tick(frame)
        self.assertEqual(lib.fun_ufo_state(), 4)
        self.assertEqual(self.handle(lib.fun_ufo_ufo), h(PROP))

    def fly(self):
        self.request()
        self.deliver()
        self.start()
        self.attach()

    def show_calls(self):
        """the FUN_00164925 call list for a vehicle"""
        lib = self.lib
        vt = lib.stub_vt_show_addr()
        return [c for c in self.events() if c[1] in (LOCK, LOCK_OBJECT, vt, DRIVER, SHOW_EXTRA, UNLOCK)]

    def vehicle_visible(self, heli=HELI, flag=SHOW):
        """that list as it must look: lock, slot 0x1e8 (object, 2, flag, 0), driver record, unlock"""
        lib = self.lib
        vt = lib.stub_vt_show_addr()
        return [('call', LOCK, [LOCK_OBJECT]), ('call', vt, [lib.stub_obj(heli), 2, flag, 0]),
                ('call', DRIVER, [0x2ff + heli]), ('call', UNLOCK, [LOCK_OBJECT])]

    # ---- gate and state 0 -------------------------------------------------------------------------------------
    def test_off_and_idle_makes_no_call(self):
        self.set('g_funFlyUfo', 0)
        self.tick(100)
        self.assertEqual(self.events(), [])

    def test_a_running_teleport_switches_the_toggle_off(self):
        lib = self.lib
        lib.stub_teleport(1)                          # v0.6 word 0x11a398, 0x5996..0x599f
        self.tick(100)
        self.assertEqual(self.get('g_funFlyUfo'), 0)
        self.assertEqual(self.events(), [])
        self.assertEqual(lib.fun_ufo_state(), 0)

    def test_without_a_player_nothing_happens(self):
        lib = self.lib
        lib.stub_player(0)
        self.tick(100)                                # 0x59c9..0x59e3
        self.assertEqual(self.events(), [])
        self.assertEqual(lib.fun_ufo_state(), 0)
        self.assertEqual(self.get('g_funFlyUfo'), 1)  # not off: the machine never started
        lib.stub_player(1)
        self.fly()
        lib.stub_player(0)                            # on, flying, no player this frame: everything stays
        self.tick(200)
        self.assertEqual(self.events(), [])
        self.assertEqual(lib.fun_ufo_state(), 4)
        lib.stub_teleport(1)
        self.tick(201)                                # the teleport word is read before the player test
        self.assertEqual(self.get('g_funFlyUfo'), 0)
        self.assertEqual(lib.fun_ufo_state(), 4)      # ... and the teardown waits for the player
        self.assertEqual(self.events(), [])

    def test_busy_vehicle_request_is_preserved(self):
        C.c_int32.in_dll(self.lib, 'g_vsIdx').value = 7
        self.tick(100)
        self.assertEqual(self.get('g_vsIdx'), 7)
        self.assertEqual(self.lib.fun_ufo_state(), 0)
        self.assertEqual(self.get('g_funFlyUfo'), 0)

    def test_state_0_asks_the_spawner_for_row_218(self):
        lib = self.lib
        lib.stub_last(CAR)
        self.tick(100)                                # 0x5a6a..0x5c92
        self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0]),
                                        ('native', MODEL_VALID, [UFO_PROP, 0])])
        self.assertEqual(self.get('g_vsIdx'), HELI_INDEX)
        self.assertEqual(lib.fun_ufo_state(), 1)
        self.assertEqual(lib.fun_ufo_stamp(), 100)
        self.assertEqual(self.handle(lib.fun_ufo_old), h(CAR))
        self.assertEqual(self.get('g_funFlyUfo'), 1)
        self.assertEqual(lib.fun_ufo_flight(), 0)

    def test_an_unknown_prop_model_switches_the_toggle_off(self):
        lib = self.lib
        lib.stub_model_valid(0)                       # 0x5a90: je -> 0x5b1f
        self.tick(100)
        self.off()
        self.assertEqual(self.get('g_vsIdx'), -1)     # the spawner was not asked
        # the player's vehicle, IS_MODEL_VALID, message row 6 (0x5b1f), then FUN_0016395b's lookup of the empty heli
        self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0]),
                                        ('native', MODEL_VALID, [UFO_PROP, 0]),
                                        ('sound', 0, []),
                                        ('native', IN_VEHICLE, PED_HANDLE + [0])])

    def test_the_model_answer_is_bit_0_of_the_first_slot(self):
        # FUN_0015d01a returns (byte) result[0] & 1; 0x5a90 tests the whole register
        lib = self.lib
        lib.stub_model_valid(2)                       # set, bit 0 clear
        self.tick(100)
        self.assertEqual(lib.fun_ufo_state(), 0)
        self.assertEqual(self.get('g_funFlyUfo'), 0)
        self.set('g_funFlyUfo', 1)
        lib.stub_model_valid(3)
        self.tick(101)
        self.assertEqual(lib.fun_ufo_state(), 1)
        self.assertEqual(self.get('g_vsIdx'), HELI_INDEX)

    # ---- state 1 ----------------------------------------------------------------------------------------------
    def test_state_1_waits_for_the_heli_model_on_a_new_handle(self):
        lib = self.lib
        lib.stub_last(CAR)
        self.request()
        self.tick(101)                                # still the car: 0x5ad1, another model
        self.assertEqual(lib.fun_ufo_state(), 1)
        lib.stub_model(CAR, HELI_MODEL)
        self.tick(102)                                # the heli model on the handle noted at the request: 0x5ae4
        self.assertEqual(lib.fun_ufo_state(), 1)
        self.assertEqual(lib.fun_ufo_stamp(), 100)    # no new stamp while waiting
        self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0])])   # the model is a memory read
        lib.stub_last(HELI)
        self.deliver(103, -1)                         # on foot: state 2 does not need the player yet

    def test_state_1_waits_quietly_and_leaves_the_request_word_alone(self):
        lib = self.lib
        self.request()
        for f in (101, 150):
            self.tick(f)
            self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0])])
            self.assertEqual(lib.fun_ufo_state(), 1)
            self.assertEqual(self.get('g_vsIdx'), HELI_INDEX)   # nothing here writes the word a second time

    def test_state_1_gives_up_after_901_frames(self):
        self.request()
        self.tick(100 + WAIT - 1)                     # 0x5b0a: jb -> keep waiting
        self.assertEqual(self.lib.fun_ufo_state(), 1)
        self.tick(100 + WAIT)                         # at 0x385 the UFO is switched off
        self.off()
        self.assertEqual(self.deletes(), [])

    def test_the_wait_is_frame_arithmetic_and_survives_the_frame_counter_wrapping(self):
        lib = self.lib
        self.request(0x7ffffff0)
        self.tick(0x7ffffff0 + WAIT - 1)
        self.assertEqual(lib.fun_ufo_state(), 1)
        self.tick(0x7ffffff0 + WAIT)                  # (uint32) (frame - stamp)
        self.off()

    # ---- state 2 ----------------------------------------------------------------------------------------------
    def test_state_2_warps_the_player_back_once_after_ten_frames(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_player_veh(-1)                       # the player fell out
        self.tick(101 + RESEAT_DELAY - 1)             # 0x62be: jb
        self.assertEqual(self.warps(), [])
        self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0])])
        self.tick(101 + RESEAT_DELAY)
        # 0x6317..0x631d: FUN_0015c99e(ped, heli, seat -1) with the heli's world x/y
        self.assertEqual(self.warps(), [('warp', 0, [bits(HELI_X), bits(HELI_Y), 0x1111, 0x2222,
                                                      lib.stub_obj(HELI), MINUS1])])
        self.assertEqual(lib.fun_ufo_reseat(), 1)
        self.tick(101 + RESEAT_DELAY + 1)             # 0x62d4: done once
        self.assertEqual(self.warps(), [])
        self.assertEqual(lib.fun_ufo_state(), 2)

    def test_a_pending_warp_postpones_the_reseat(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_player_veh(-1)
        lib.stub_warp(1)                              # v0.6 word 0x1287a0
        self.tick(111)
        self.tick(112)
        self.assertEqual(self.warps(), [])
        self.assertEqual(lib.fun_ufo_reseat(), 0)
        lib.stub_warp(0)
        self.tick(115)
        self.assertEqual(len(self.warps()), 1)
        self.assertEqual(lib.fun_ufo_reseat(), 1)

    def test_a_warp_pending_past_the_timeout_ends_state_2(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_player_veh(-1)
        lib.stub_warp(1)
        self.tick(101 + RESEAT_TIMEOUT - 1)           # 0x62c7 -> 0x6a70 -> 0x5b0f: jb
        self.assertEqual(lib.fun_ufo_state(), 2)
        self.tick(101 + RESEAT_TIMEOUT)
        self.off()
        self.assertEqual(self.warps(), [])

    def test_state_2_gives_up_after_301_frames_without_the_player(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_player_veh(-1)
        self.tick(111)                                # the warp is asked once (0x62e1)
        self.assertEqual(len(self.warps()), 1)
        self.tick(101 + RESEAT_TIMEOUT - 1)           # 0x62d4 -> 0x6a70: not yet
        self.assertEqual(lib.fun_ufo_state(), 2)
        self.tick(101 + RESEAT_TIMEOUT)
        self.off()
        self.assertEqual(self.deletes(), [(VEHICLE_DELETE, lib.stub_obj(HELI))])
        self.assertEqual(self.warps(), [])
        self.assertEqual(lib.stub_vt_calls(), 1)      # only the teardown shows it: the flight did not start

    def test_a_gone_helicopter_ends_state_2(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_kill(HELI)                           # 0x5b3c: setne -> 0x6aa5
        self.tick(102)
        self.off()
        self.assertEqual(self.deletes(), [])
        self.assertEqual(lib.stub_vt_calls(), 0)
        self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0]),
                                        ('native', IN_VEHICLE, PED_HANDLE + [0])])
        self.assertEqual(self.lookups(), 3)            # the tick, the heli in the teardown, the heli in FUN_0016395b

    def test_sitting_in_the_heli_queues_the_prop_and_hides_the_heli(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        self.start(130)                               # 0x5b64..0x5c03
        spooner = [c for c in self.events() if c[0] == 'spooner']
        self.assertEqual(spooner, [('spooner', UFO_PROP, [bits(HELI_X), bits(HELI_Y), bits(HELI_Z)])])
        self.assertEqual(lib.fun_ufo_reseat(), 0)
        # 0x5b91 zeroes edx before the call at 0x5bb1: the helicopter is made invisible, not visible
        self.assertEqual(self.show_calls(), self.vehicle_visible(HELI, HIDE))
        vt = lib.stub_vt_show_addr()
        self.assertEqual([c for c in self.events() if c[1] == vt], [('call', vt, [lib.stub_obj(HELI), 2, HIDE, 0])])
        self.assertEqual(self.sounds(), [])           # a flight that starts is not announced
        self.assertEqual(self.old(), [0, 0])          # nothing is parked while the flight runs
        self.assertEqual([c[1] for c in self.events() if c[0] == 'native'], [IN_VEHICLE])
        self.assertEqual(lib.stub_vt_calls(), 1)      # the virtual function itself ran once
        self.assertEqual(self.owns(h(PROP)), 0)      # the roster is filled at the attach, not here
        self.assertEqual(lib.stub_spooner_running(), 1)

    def test_the_hide_call_also_runs_the_extra_call_for_a_flagged_driver(self):
        lib = self.lib
        lib.stub_driver(1, 1)                         # 0x6498b: driver record +0x54 non-zero
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        vt = lib.stub_vt_show_addr()
        self.assertEqual(self.show_calls(), [
            ('call', LOCK, [LOCK_OBJECT]), ('call', vt, [lib.stub_obj(HELI), 2, HIDE, 0]),
            ('call', DRIVER, [0x2ff + HELI]), ('call', SHOW_EXTRA, [lib.stub_obj(HELI), 0, 0, 0]),
            ('call', UNLOCK, [LOCK_OBJECT])])
        lib.stub_driver(0, 1)                         # no driver record at all: no extra call
        self.set('g_funFlyUfo', 0)
        self.tick(103)
        self.assertNotIn(SHOW_EXTRA, [c[1] for c in self.events()])
        self.assertIn(DRIVER, [c[1] for c in self.events()])   # 0x6497f is asked; the game answers 0
        # the teardown passes the other flag: 0x648a8 pushq $1 before the call at 0x648ae
        self.assertEqual([c for c in self.events() if c[1] == vt], [('call', vt, [lib.stub_obj(HELI), 2, SHOW, 0])])

    def test_a_ped_gets_set_entity_visible_instead_of_the_virtual_call(self):
        # FUN_00164925 for type byte 3 (0x6492c..0x6494c): the "helicopter" is a ped object here
        lib = self.lib
        lib.stub_type(HELI, 3)
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        self.assertEqual(self.natives(SHOW_PED), [h(HELI) + [HIDE]])   # 3 slots {entity, flag, 0}: hidden
        self.assertEqual(self.show_calls(), [])
        self.assertEqual(lib.stub_vt_calls(), 0)
        self.set('g_funFlyUfo', 0)                    # the teardown shows only type byte 2 (0x6489a)
        self.tick(103)
        self.off()
        self.assertEqual(self.natives(SHOW_PED), [])
        self.assertEqual(self.show_calls(), [])
        self.assertEqual(self.sounds(), [('sound', 0, [])])
        self.assertEqual(self.deletes(), [])          # FUN_0016395b deletes vehicles only
        self.assertEqual(lib.stub_alive(HELI), 1)

    def test_a_busy_spooner_is_retried_and_the_heli_is_hidden_once(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_spooner_busy(1)
        self.tick(102)
        self.tick(103)
        self.assertEqual(len([c for c in self.events() if c[0] == 'spooner']), 1)   # asked again
        self.assertEqual(lib.fun_ufo_state(), 2)
        self.assertEqual(lib.fun_ufo_flight(), 0)
        self.assertEqual(self.show_calls(), [])        # v0.6 hides the heli first; here it follows the request
        self.assertEqual(lib.stub_vt_calls(), 0)
        lib.stub_spooner_busy(0)
        self.tick(104)
        self.assertEqual(lib.fun_ufo_state(), 3)
        self.assertEqual(lib.stub_vt_calls(), 1)
        self.assertEqual(lib.stub_spooner_running(), 1)

    def test_a_spooner_that_never_frees_ends_the_flight(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_spooner_busy(1)
        for f in range(102, 102 + WAIT - 1):
            self.tick(f)
        self.assertEqual(lib.fun_ufo_state(), 2)      # WAIT - 1 refusals: still waiting
        self.tick(102 + WAIT - 1)
        self.off()
        self.assertEqual(self.deletes(), [])          # the player still sits in it: the heli is handed back
        self.assertEqual(self.last(), h(HELI))
        self.assertEqual(self.old(), h(HELI))         # parked in the waiting slot, like v0.6 0x648dd
        self.assertEqual(lib.stub_alive(HELI), 1)
        self.assertEqual(lib.stub_vt_calls(), 1)      # shown once, in the teardown
        self.assertEqual(len(self.sounds()), 1)       # v0.6 0x5be7 -> 0x6a9d announces a full queue

    # ---- state 3 ----------------------------------------------------------------------------------------------
    def test_state_3_waits_for_a_new_object_with_the_prop_model(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        self.tick(103)                                # the Spooner is still running: nothing to take
        self.assertEqual(self.handle(lib.fun_ufo_ufo), [0, 0])
        lib.stub_spooner_deliver(1, 0x1234, PROP)     # a new object with another model: 0x5e46 refuses it
        self.tick(104)
        self.assertEqual(lib.fun_ufo_state(), 3)
        self.assertEqual(self.handle(lib.fun_ufo_ufo), [0, 0])
        self.assertEqual(self.natives(ATTACH), [])
        self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0])])
        lib.stub_model(PROP, UFO_PROP)
        self.tick(105)                                # the model test passes on the next frame
        self.assertEqual(lib.fun_ufo_state(), 4)
        self.assertEqual(self.handle(lib.fun_ufo_ufo), h(PROP))

    def test_a_stale_spooner_result_is_not_taken(self):
        # v0.6 walks the ring from the index noted at the request (0x5bed): older objects are not looked at
        lib = self.lib
        lib.stub_spooner_stale(PROP)                  # adopted before the request, id 0x5000
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        lib.stub_spooner_abort()                      # the request ended: same id, the old handle is still there
        self.tick(103)
        self.assertEqual(lib.stub_spooner_running(), 0)
        self.assertEqual(lib.fun_ufo_state(), 3)
        self.assertEqual(self.handle(lib.fun_ufo_ufo), [0, 0])
        self.assertEqual(self.natives(ATTACH), [])
        self.tick(102 + WAIT - 1)
        self.assertEqual(lib.fun_ufo_state(), 3)
        self.tick(102 + WAIT)                         # 0x5e7f -> 0x5afe: 901 frames
        self.off()
        self.assertEqual(self.natives(DETACH), [])

    def test_leaving_the_heli_in_state_3_switches_off(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        lib.stub_player_veh(-1)                       # 0x5b42..0x5b4c: from state 3 the player must sit in it
        self.tick(103)
        self.off()
        self.assertEqual(self.deletes(), [(VEHICLE_DELETE, lib.stub_obj(HELI))])
        self.assertEqual(lib.stub_alive(HELI), 0)
        self.assertEqual(lib.stub_vt_calls(), 2)      # shown at the flight start and in the teardown

    def test_switching_off_in_state_3_before_the_prop(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        self.set('g_funFlyUfo', 0)
        self.tick(103)
        self.off()
        self.assertNotIn(DETACH, [c[1] for c in self.events()])
        self.assertEqual(self.deletes(), [])
        self.assertEqual(self.last(), h(HELI))        # still inside: the spawner keeps tracking the heli

    def test_the_attach_argument_vector(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        self.tick(103)
        self.attach(104)
        # 0x5e85..0x5ee5: {prop, heli, bone -1, offset (0, -2.7), z -1.3, rotation 0, four flags 0, tail 2}
        self.assertEqual(self.natives(ATTACH), [h(PROP) + h(HELI) + [MINUS1] + ATTACH_WORDS + [0, 0, 0, 0, 2]])
        self.assertEqual([from_bits(ATTACH_WORDS[0]), from_bits(ATTACH_WORDS[0] >> 32)], [0.0, f32(-2.7)])
        self.assertEqual(from_bits(ATTACH_WORDS[1]), f32(-1.3))
        self.assertEqual(ATTACH_WORDS[1] >> 32, 0)      # the high half is the zero rotation z
        self.assertEqual(self.natives(ATTACH)[0][9:], [0, 0, 0, 0, 2])   # slots 9..12 are the four flags
        self.assertEqual(self.natives(ATTACH)[0][:5], h(PROP) + h(HELI) + [MINUS1])
        self.assertEqual(len(self.natives(ATTACH)[0]), 14)
        self.assertEqual(self.natives(FREEZE), [h(PROP) + [0]])           # 3 slots, before the attach
        self.assertEqual(self.natives(COLLISION), [h(PROP) + [0, 1, 0]])  # 5 slots, after it
        self.assertEqual([c[1] for c in self.events()], [IN_VEHICLE, FREEZE, ATTACH, COLLISION])
        self.assertEqual(lib.fun_ufo_flight(), 1)
        self.assertEqual(self.owns(h(PROP)), 1)       # FUN_00164aa7
        self.assertEqual(self.get('g_funFlyUfo'), 1)
        self.assertEqual(self.get('g_vsIdx'), HELI_INDEX)   # nothing here consumes the request word

    # ---- state 4 and the teardown -----------------------------------------------------------------------------
    def test_state_4_is_quiet_while_everything_stays(self):
        self.fly()
        self.tick(200)
        self.assertEqual(self.events(), [('native', IN_VEHICLE, PED_HANDLE + [0])])
        self.assertEqual(self.lib.fun_ufo_state(), 4)

    def test_leaving_the_heli_tears_the_ufo_down(self):
        lib = self.lib
        self.fly()
        lib.stub_player_veh(-1)
        self.tick(200)                                # 0x5b49 -> 0x6aa5 -> FUN_00164827
        self.off()
        expected = [('native', IN_VEHICLE, PED_HANDLE + [0]),
                    ('native', DETACH, h(PROP) + [1, 1]),                   # 4 slots {prop, 1, 1}
                    ('call', OBJECT_DELETE, [lib.stub_obj(PROP)]),           # FUN_00164b40(prop, 4)
                    ] + self.vehicle_visible() + [
                    ('native', IN_VEHICLE, PED_HANDLE + [0]),               # FUN_0016395b
                    ('call', VEHICLE_DELETE, [lib.stub_obj(HELI)])]          # the player left it
        self.assertEqual(self.events(), expected)
        self.assertEqual(lib.stub_alive(PROP), 0)
        self.assertEqual(lib.stub_alive(HELI), 0)
        self.assertEqual(self.owns(h(PROP)), 0)      # FUN_00164b04
        self.assertEqual(self.last(), h(HELI))       # not handed back: the spawner's words are not touched
        self.assertEqual(self.old(), [0, 0])
        self.assertEqual(self.sounds(), [])          # 0x5b4c -> 0x6aa5 tears down without a message

    def test_a_gone_prop_ends_the_flight_without_a_second_delete(self):
        lib = self.lib
        self.fly()
        lib.stub_kill(PROP)                                              # 0x5f61..0x5f6e
        self.tick(200)
        self.off()
        handlers = [c[1] for c in self.events()]
        self.assertNotIn(DETACH, handlers)
        self.assertNotIn(OBJECT_DELETE, handlers)
        self.assertEqual(self.deletes(), [])          # the player still sits in the heli: it is handed back
        self.assertEqual(lib.stub_alive(HELI), 1)
        self.assertEqual(self.last(), h(HELI))
        self.assertEqual(self.old(), h(HELI))
        self.assertEqual(self.owns(h(PROP)), 0)        # the roster entry still goes
        self.assertEqual(self.sounds(), [])          # 0x5f6e -> 0x5b27 tears down without a message

    def test_the_toggle_off_keeps_a_helicopter_the_player_sits_in(self):
        lib = self.lib
        lib.stub_last(CAR)
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        self.attach(103)
        lib.stub_last(CAR)                            # another car was spawned meanwhile; the player flew on
        self.set('g_funFlyUfo', 0)
        self.tick(200)
        self.off()
        # FUN_0016395b answers 0 (the player is inside): the waiting slot is retired (empty here) and gets the heli;
        # the tracked car (v0.6 0x141060) is not touched and stays alive
        self.assertEqual(self.deletes(), [(OBJECT_DELETE, lib.stub_obj(PROP))])
        self.assertEqual(lib.stub_alive(HELI), 1)
        self.assertEqual(lib.stub_alive(CAR), 1)
        self.assertEqual(self.last(), h(CAR))
        self.assertEqual(self.old(), h(HELI))
        # the toggle test (0x59e9) comes before the tick's own GET_VEHICLE_PED_IS_IN (0x59f6): only the two of FUN_0016395b
        self.assertEqual(len(self.natives(IN_VEHICLE)), 2)
        self.assertNotIn(('native', IN_VEHICLE, PED_HANDLE + [0]), self.events()[:3])
        self.assertEqual(len(self.sounds()), 1)

    def test_the_hand_back_needs_no_delete_when_the_heli_is_the_tracked_vehicle(self):
        lib = self.lib
        self.fly()
        self.set('g_funFlyUfo', 0)
        self.tick(200)
        self.off()
        self.assertEqual(self.deletes(), [(OBJECT_DELETE, lib.stub_obj(PROP))])
        self.assertEqual(lib.stub_alive(HELI), 1)
        self.assertEqual(self.last(), h(HELI))
        self.assertEqual(self.old(), h(HELI))         # parked in the waiting slot next to the tracked slot
        self.assertEqual(lib.stub_vt_calls(), 2)

    def test_the_hand_back_retires_the_waiting_vehicle_and_leaves_the_tracked_one_alone(self):
        # 0x648c6..0x648dd: FUN_0016395b(0x141040, player) runs before the heli is parked there
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        self.attach(103)
        lib.stub_old(CAR)                             # a car from an earlier spawn waits in the slot
        self.set('g_funFlyUfo', 0)
        self.tick(200)
        self.off()
        self.assertEqual(self.deletes(), [(OBJECT_DELETE, lib.stub_obj(PROP)), (VEHICLE_DELETE, lib.stub_obj(CAR))])
        self.assertEqual(lib.stub_alive(CAR), 0)
        self.assertEqual(lib.stub_alive(HELI), 1)
        self.assertEqual(self.old(), h(HELI))
        self.assertEqual(self.last(), h(HELI))        # the tracked vehicle is not rewritten

    def test_a_waiting_vehicle_the_player_sits_in_is_kept(self):
        # the same FUN_0016395b: a waiting vehicle that is the player's current vehicle is not deleted
        lib = self.lib
        self.fly()
        lib.stub_old(HELI)                            # the spawner parked the heli itself earlier
        self.set('g_funFlyUfo', 0)
        self.tick(200)
        self.off()
        self.assertEqual(self.deletes(), [(OBJECT_DELETE, lib.stub_obj(PROP))])
        self.assertEqual(lib.stub_alive(HELI), 1)
        self.assertEqual(self.old(), h(HELI))

    def test_the_tracked_vehicle_is_read_only_for_the_machine(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_last(CAR)                            # tracked: a car; flown: the heli
        self.start(102)
        self.tick(103)
        self.assertEqual(self.last(), h(CAR))
        lib.stub_spooner_deliver(1, UFO_PROP, PROP)
        self.tick(104)
        self.assertEqual(lib.fun_ufo_state(), 4)
        self.set('g_funFlyUfo', 0)
        self.tick(200)
        self.assertEqual(self.last(), h(CAR))         # never written by the machine
        self.assertEqual(lib.stub_alive(CAR), 1)

    def test_switching_off_in_state_1_and_2(self):
        lib = self.lib
        self.request()
        self.set('g_funFlyUfo', 0)
        self.tick(101)                                # 0x59e9 -> 0x5b1f -> 0x5b27
        self.off()
        self.assertEqual(self.deletes(), [])
        self.assertEqual(self.events(), [('sound', 0, []),                             # FUN_0015c645(6)
                                        ('native', IN_VEHICLE, PED_HANDLE + [0])])   # only FUN_0016395b's
        self.assertEqual(self.lookups(), 0)             # both handles are empty: FUN_0015bae8 is not called
        self.set('g_vsIdx', -1)                       # veh_spawn_tick consumed the first request
        self.set('g_funFlyUfo', 1)
        self.tick(102)                                # on again: a fresh request
        self.assertEqual(lib.fun_ufo_state(), 1)
        self.deliver(103, HELI)
        lib.stub_player_veh(-1)                       # on foot when the toggle goes off: the heli is deleted
        self.set('g_funFlyUfo', 0)
        self.tick(104)
        self.off()
        self.assertEqual(self.events()[-1], ('call', VEHICLE_DELETE, [lib.stub_obj(HELI)]))
        self.assertEqual(lib.stub_vt_calls(), 1)      # only the teardown shows it

    def test_a_teleport_during_the_flight_tears_it_down(self):
        lib = self.lib
        self.fly()
        lib.stub_teleport(1)
        self.tick(200)
        self.off()
        self.assertEqual(self.deletes()[0], (OBJECT_DELETE, lib.stub_obj(PROP)))
        self.assertEqual(lib.stub_alive(HELI), 1)     # the player still sits in it
        self.assertEqual(self.last(), h(HELI))

    def test_the_prop_is_not_deleted_when_it_is_no_object_of_type_4(self):
        lib = self.lib
        self.fly()
        lib.stub_type(PROP, 2)                        # 0x64b88: the type byte must be 4
        self.set('g_funFlyUfo', 0)
        self.tick(200)
        self.off()
        self.assertNotIn(OBJECT_DELETE, [c[1] for c in self.events()])
        self.assertIn(DETACH, [c[1] for c in self.events()])   # the detach only needs a live object
        self.assertEqual(lib.stub_alive(PROP), 1)

    def test_the_local_ped_object_is_never_deleted(self):
        # 0x64b91..0x64ba3: FUN_00164b40 skips the delete when the object is the one the local ped word points at
        lib = self.lib
        self.fly()
        lib.stub_local_points(PROP)
        self.set('g_funFlyUfo', 0)
        self.tick(200)
        self.off()
        self.assertNotIn(OBJECT_DELETE, [c[1] for c in self.events()])
        self.assertEqual(lib.stub_alive(PROP), 1)

    # ---- the vtable entry is code ---------------------------------------------------------------------------------
    def test_the_vtable_entry_needs_no_eight_byte_alignment(self):
        # v0.6 0x64960..0x64973 reads the vtable and calls slot 0x1e8 without any test; the port refuses only
        # a null or out-of-range entry (code_ok), the alignment test of FUN_0015b09c is for data pointers
        ok = self.lib.fun_ufo_test_code_ok
        self.assertEqual([ok(p) for p in (0, 0xffff, 0x10000, 0x10004, (1 << 47) - 4, 1 << 47, MINUS1)],
                         [0, 0, 1, 1, 1, 0, 0])
        vt = self.lib.stub_vt_show_misaligned()
        if not vt:
            self.skipTest('the host compiler aligns every stub function to 8 bytes')
        self.assertEqual(vt & 7, 4)                   # arm64 code is 4-byte aligned
        self.lib.stub_vtable_fn(vt)
        self.fly()                                    # the hide at the flight start ran through this entry
        self.assertEqual(self.lib.stub_vt_calls(), 1)
        self.assertEqual(self.lib.fun_ufo_flight(), 1)
        self.set('g_funFlyUfo', 0)
        self.tick(200)                                # and the show in the teardown
        self.assertEqual(self.lib.stub_vt_calls(), 2)
        self.off()

    # ---- the message row FUN_0015c645(6): the port's refusal sound ---------------------------------------------
    def announced(self):
        self.assertEqual(self.sounds(), [('sound', 0, [])])
        self.off()

    def silent(self):
        self.assertEqual(self.sounds(), [])
        self.off()

    def test_the_refusal_sound_plays_when_the_toggle_goes_off(self):
        self.fly()
        self.tick(200)
        self.assertEqual(self.sounds(), [])          # flying: nothing
        self.set('g_funFlyUfo', 0)
        self.tick(201)                               # 0x59e9 -> 0x5b1f
        self.announced()

    def test_the_refusal_sound_plays_for_an_unknown_prop_model(self):
        lib = self.lib
        lib.stub_model_valid(0)                       # 0x5a92 -> 0x5b1f
        self.tick(100)
        self.announced()

    def test_the_refusal_sound_plays_when_the_heli_wait_runs_out(self):
        self.request(100)
        self.tick(100 + WAIT - 1)                     # 0x5b19: jb -> still waiting
        self.assertEqual(self.sounds(), [])
        self.assertEqual(self.lib.fun_ufo_state(), 1)
        self.tick(100 + WAIT)
        self.announced()

    def test_the_refusal_sound_plays_when_the_prop_wait_runs_out(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        self.start(102)
        lib.stub_spooner_deliver(0, 0, PROP)          # nothing ever arrives
        self.tick(102 + WAIT - 1)                     # 0x5e7f -> 0x5afe: jb
        self.assertEqual(self.sounds(), [])
        self.assertEqual(lib.fun_ufo_state(), 3)
        self.tick(102 + WAIT)
        self.announced()
        self.assertEqual(self.natives(DETACH), [])    # there was no prop to detach

    def test_the_refusal_sound_plays_when_the_reseat_wait_runs_out(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_player_veh(-1)
        self.tick(101 + RESEAT_TIMEOUT - 1)           # 0x6a78 -> 0x5b0f: jb
        self.assertEqual(self.sounds(), [])
        self.tick(101 + RESEAT_TIMEOUT)
        self.announced()

    def test_the_refusal_sound_plays_when_the_spooner_stays_busy(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_spooner_busy(1)
        for f in range(102, 102 + WAIT - 1):
            self.tick(f)
        self.assertEqual(self.sounds(), [])
        self.tick(102 + WAIT - 1)
        self.announced()

    def test_no_sound_when_the_heli_is_gone_or_left_or_the_prop_is_gone(self):
        lib = self.lib
        self.request()
        self.deliver(101, HELI)
        lib.stub_kill(HELI)                           # 0x5b4c -> 0x6aa5 in state 2
        self.tick(102)
        self.silent()
        lib.stub_reset()
        lib.fun_ufo_reset()
        self.fly()
        lib.stub_player_veh(-1)                       # 0x5b4c -> 0x6aa5 in state 4
        self.tick(200)
        self.silent()
        lib.stub_reset()
        lib.fun_ufo_reset()
        self.fly()
        lib.stub_kill(PROP)                           # 0x5f6e -> 0x5b27
        self.tick(200)
        self.silent()

    # ---- roster (FUN_00164aa7 / FUN_00164b04 / FUN_00164c93) --------------------------------------------------
    def test_the_roster_lists_a_handle_once_and_keeps_it_after_the_object_dies(self):
        lib = self.lib
        add = lambda handle: lib.fun_ufo_test_add((C.c_uint64 * 2)(*handle))
        self.assertEqual(self.owns([0, 0]), 0)         # FUN_00164c93: an empty handle is never listed
        self.assertEqual(lib.fun_ufo_owns(None), 0)
        add(h(HELI))
        add(h(HELI))
        self.assertEqual(self.owns(h(HELI)), 1)
        self.assertEqual(self.owns(h(CAR)), 0)
        lib.stub_kill(HELI)
        self.assertEqual(self.owns(h(HELI)), 1)        # lanes only: the game is not asked
        add(h(HELI))                                  # listed already, even with a dead object
        add([0, 0])                                   # FUN_00164aa7: an empty handle is refused
        self.assertEqual(self.owns(h(HELI)), 1)

    def test_the_roster_refuses_a_seventeenth_living_entry_and_reuses_a_dead_slot(self):
        # FUN_00164aa7: the first entry whose object is dead gets the handle; with all sixteen alive nothing happens
        lib = self.lib
        add = lambda handle: lib.fun_ufo_test_add((C.c_uint64 * 2)(*handle))
        for n in range(16):                           # sixteen handles of live objects
            lib.stub_alias(n, PED if n == 3 else HELI)
            add(alias(n))
        self.assertEqual([self.owns(alias(n)) for n in range(16)], [1] * 16)
        lib.stub_alias(16, HELI)
        add(alias(16))                                # 0x64ad0: every entry alive -> not taken
        self.assertEqual(self.owns(alias(16)), 0)
        add((0x7000, 0x8000))                         # a handle the game does not know is a dead entry too
        self.assertEqual(self.owns((0x7000, 0x8000)), 0)
        lib.stub_kill(PED)                            # only alias 3 dies with it
        self.assertEqual(self.owns(alias(3)), 1)      # the roster compares lanes; the game is not asked
        add(alias(16))
        self.assertEqual(self.owns(alias(16)), 1)     # into the dead slot
        self.assertEqual(self.owns(alias(3)), 0)      # whose old lanes are gone
        self.assertEqual([self.owns(alias(n)) for n in range(16) if n != 3], [1] * 15)
        add((0x7000, 0x8000))                         # unknown handle: no slot is free
        self.assertEqual(self.owns((0x7000, 0x8000)), 0)

    # ---- evidence ---------------------------------------------------------------------------------------------
    def test_verify_tool_reports_no_mismatch(self):
        tool = REPO / 'tools' / 'v06_port.py'
        elf = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
        if not tool.exists() or not elf.exists():
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--verify', str(SRC / 'fun_ufo.c'),
                              '--elf', str(elf)], capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)['mismatches'], [])

    def test_every_game_address_matches_the_v06_binary(self):
        import v06_evidence as ev
        if not ev.ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        data = ev.ELF.read_bytes()
        text = (SRC / 'fun_ufo.c').read_text()
        # 7 natives through the dispatcher (bias) and the shared Entity -> object site
        self.assertEqual(ev.check_module(self, SRC / 'fun_ufo.c', data), 8)
        for name, value, site, form in (
                ('A_VEHICLE_DELETE', VEHICLE_DELETE, 0x639c3, 'eax'), ('A_OBJECT_DELETE', OBJECT_DELETE, 0x5e882, 'eax'),
                ('A_LOCAL_PED', LOCAL_PED, 0x64b91, 'edi'), ('A_LOCK', LOCK, 0x64954, 'eax'),
                ('A_LOCK_OBJECT', LOCK_OBJECT, 0x64959, 'edi'), ('A_UNLOCK', UNLOCK, 0x649a1, 'eax'),
                ('A_VEHICLE_DRIVER', DRIVER, 0x6497f, 'eax'), ('A_SHOW_EXTRA', SHOW_EXTRA, 0x64991, 'eax')):
            self.assertRegex(text, r'#define\s+%s\s+0x%xu\b' % (name, value))
            self.assertEqual(ev.immediate(data, site, form), value, '%s: v0.6 .text 0x%x' % (name, site))
        self.assertEqual(ev.immediate(data, 0x63995, 'edi') + 0x400000, IN_VEHICLE)   # FUN_0016395b's lookup

    def test_every_constant_matches_the_v06_binary(self):
        import v06_evidence as ev
        if not ev.ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        data = ev.ELF.read_bytes()
        for site, hexbytes in (
                (0x5aad + 6, 'da000000'),          # movl $0xda into the spawner request word
                (0x5b0a, '3d85030000'),            # cmpl $0x385, %eax
                (0x62be, '83f90a'),                # cmpl $0xa, %ecx
                (0x6a78, '81f92d010000'),          # cmpl $0x12d, %ecx
                (0x5f05, '6a0e'), (0x5eed, '6a03'), (0x5f18, '6a05'), (0x5f1b, '6a01'),   # slot counts
                (0x64868, '6a04'), (0x6486b, '6a01'), (0x64873, '4989c8'),               # detach: 4 slots, (1, 1)
                (0x6493d, '6a03'), (0x6496b, '6a02'), (0x64973, 'ff90e8010000'),        # ped native, virtual call
                (0x5e98, '48838c24c0040000ff'), (0x5ee5, '49c7476802000000'),           # bone -1, tail 2
                (0x6489a, '41807e3002'), (0x639a7, '41807e3002'), (0x639bc, '41807e3002'),  # type byte 2
                (0x6492c, '807f3003'), (0x6488a, '6a04'), (0x6498b, '83785400'),       # ped, object 4, +0x54
                (0x64ad0, '4983ff0f'), (0x64cb1, '4981f800010000'),                    # 16 roster entries
                (0x5b3f, '83f903'), (0x5b42, '400f9cc6'),                              # cmpl $3, %ecx; setl
                (0x62c7, '833dd224120000'), (0x62d4, '833d2503140000'),                 # words 0x1287a0, 0x146600
                (0x5a72, '48be716aa2d06f91e00f'), (0x5ac7, '48b9776f2e7df7354e96'),    # prop model, heli model
                (0x5e15, '49bf716aa2d06f91e00f'), (0x5bcc, '48bf716aa2d06f91e00f'),
                (0x5b91, '31d2'), (0x648a8, '6a015a'),                                # edx := 0; pushq $1, popq %rdx
                (0x5bb1, 'e8'), (0x648ae, 'e8'),                                      # both calls of FUN_00164925
                (0x648bd, 'e8'), (0x648d0, 'e8'), (0x648dd, 'c5f829055b'),            # retire heli, retire 0x141040, park
                (0x6047, '833d8605140000'),                                          # the spawner reads the toggle
                (0x63934, 'e8'), (0x63945, 'c5f82905'), (0x6394d, 'c5f857c0'),    # FUN_00163926 = veh_retire_last
                (0x63951, 'c5f82905'), (0x5686, '488b05bbb91300'), (0x56d2, 'e8')):  # the 30-frame sweep of 0x141040
            self.assertEqual(ev.elf_bytes(data, site, len(hexbytes) // 2).hex(), hexbytes, 'v0.6 .text 0x%x' % site)
        self.assertEqual(ev.elf_bytes(data, 0x5b1f, 2).hex(), '6a06')   # pushq $6 before FUN_0015c645

        def call_target(site):
            """target of the near call (e8 rel32) at `site`"""
            rel = struct.unpack('<i', ev.elf_bytes(data, site + 1, 4))[0]
            return site + 5 + rel

        # FUN_0015c645(6) stands before the teardown on 0x5b1f and 0x6a9d; the silent ways out jump straight to it
        self.assertEqual((ev.elf_bytes(data, 0x5b1f, 3).hex(), call_target(0x5b22)), ('6a065f', 0x5c645))
        self.assertEqual((ev.elf_bytes(data, 0x6a9d, 3).hex(), call_target(0x6aa0)), ('6a065f', 0x5c645))
        self.assertEqual([call_target(s) for s in (0x5b2f, 0x6aad, 0x648bd, 0x648d0)],
                         [0x64827, 0x64827, 0x6395b, 0x6395b])

        def rip_target(site, insn_len):
            """absolute address of the disp32 of the rip-relative instruction at `site`"""
            disp = struct.unpack('<i', ev.elf_bytes(data, site + insn_len - 4, 4))[0]
            return site + insn_len + disp

        # the spawner's two slots: FUN_00163926 moves the tracked vehicle (0x141060) to the waiting slot (0x141040)
        # and clears the tracked one; the sweep retires the waiting slot every 30 frames
        self.assertEqual(call_target(0x63934), 0x6395b)
        self.assertEqual([rip_target(0x63945, 8), rip_target(0x63951, 8)], [0x141040, 0x141060])
        self.assertEqual(rip_target(0x5686, 7), 0x141048)                     # orq 0x141040, %rax at 0x568d
        self.assertEqual(rip_target(0x56c3, 7), 0x141040)
        self.assertEqual(call_target(0x56d2), 0x6395b)
        self.assertEqual(ev.elf_bytes(data, 0x569e, 2).hex(), '6a1e')         # pushq $0x1e: every 30 frames
        self.assertEqual(ev.elf_bytes(data, 0x5c663, 7).hex(), '488d3546c40900')   # leaq 0xf8ab0,%rsi: kMenuSound
        self.assertEqual(ev.elf_bytes(data, 0x648a1, 2).hex(), '488d')             # leaq 0x146608,%rsi before 0x648ae
        # the spawner's row test for the 400.0f spawn height: ecx = row - 241, "inside" when not below -23
        self.assertEqual(ev.elf_bytes(data, 0x6327, 5).hex(), 'b90fffffff')         # movl $0xffffff0f, %ecx
        self.assertEqual(ev.elf_bytes(data, 0x634c, 6).hex(), 'ffc14883c210')     # incl %ecx ; addq $0x10, %rdx
        self.assertEqual(ev.elf_bytes(data, 0x6a87, 6).hex(), '83f9e90f82c4')       # cmpl $-0x17, %ecx ; jb 0x6054
        self.assertEqual(struct.unpack('<f', ev.elf_bytes(data, 0xd3704, 4))[0], 400.0)
        self.assertEqual(ev.elf_bytes(data, 0x6054, 4).hex(), 'c5ea58d3')           # vaddss %xmm3,%xmm2,%xmm2
        self.assertEqual(ev.elf_bytes(data, 0x6034, 6).hex(), '8b0d96051400')       # movl 0x1465d0,%ecx: the inside toggle
        self.assertEqual(rip_target(0x6034, 6), 0x1465d0)
        disp = struct.unpack('<i', ev.elf_bytes(data, 0x603c, 4))[0]             # cmpl $0, disp32(%rip): an imm8 follows
        self.assertEqual(0x6041 + disp, 0x13ffa4)
        # kMenuSound[6], the row FUN_0015c645(6) queues, in v0.6 and in the port
        self.assertEqual(struct.unpack('<I', ev.elf_bytes(data, 0xf8ab0 + 6 * 4, 4))[0], 0xc9206cac)
        self.assertIn('0xc9206cacu,', (SRC / 'tables' / 'decoded.c').read_text())
        module = (SRC / 'fun_ufo.c').read_text()
        self.assertRegex(module, r'#define\s+K_HIDE\s+0\b')
        self.assertRegex(module, r'#define\s+K_SHOW\s+1\b')
        self.assertEqual([struct.unpack('<Q', ev.elf_bytes(data, a, 8))[0] for a in (0xd4060, 0xd4068, 0xd4070, 0xd4078)],
                         ATTACH_WORDS)               # .rodata 0xd4060: (0, -2.7, -1.3, 0, 0, 0, 0, 0)
        self.assertEqual(struct.unpack('<f', ev.elf_bytes(data, 0xd3a74, 4))[0], 32.0)
        self.assertEqual(struct.unpack('<Q', ev.elf_bytes(data, 0xf2bd0, 8))[0], HELI_MODEL)   # kVeh[218]
        decoded = (SRC / 'tables' / 'decoded.c').read_text()
        # the port's kVeh[218] is the same row as v0.6's table at .rodata 0xf1e30 (327 rows of 16 bytes)
        table = decoded[decoded.index('const VehicleRow kVeh[327]'):]
        rows = re.findall(r'\{[^{}]*\}', table[:table.index('\n};')])
        self.assertEqual(len(rows), 327)
        self.assertEqual(rows[HELI_INDEX], '{0x7d2e6f77u, 0x964e35f7u, 0x2f03547bu, 0x0000040eu, 0x00000000u}')
        base = 0xf1e30
        for k in range(327):                                                    # every row, so index 218 cannot drift
            raw = ev.elf_bytes(data, base + 16 * k, 16)
            words = struct.unpack_from('<IIIHH', raw)                           # the v0.6 row ends in two unused bytes
            self.assertEqual(rows[k], '{' + ', '.join('0x%08xu' % w for w in words) + '}', 'kVeh[%d]' % k)


if __name__ == '__main__':
    unittest.main()
