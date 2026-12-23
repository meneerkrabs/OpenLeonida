"""Pinball mode and the Forcefield Push mode: the gate, the held player state, the vehicle throw and the ped push
of fun_pinball.c (host).

v0.6 source pinned here: leonida06-menu.elf, the Forcefield machine .text 0xed0b..0x1002f entered with mode value 1
and table index 1 (Pinball) or 0 (Forcefield Push), plus FUN_00169a9d, FUN_00169adc, FUN_00169b45, FUN_00169b89,
FUN_00169c26 and FUN_00169c6a. Handler addresses are the runtime values (v0.6 image offset + 0x400000); pointer
reads and naked calls carry no bias. Every address the module defines is read back from the v0.6 binary in the
last two tests."""
import ctypes as C
import math
import os
import pathlib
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


def u32(v):
    return struct.unpack('<I', struct.pack('<f', v))[0]

STAT_SET = 0x70554a0     # hash _0x3E81CFC1C0233E07, v0.6 0x69bc4, 4 slots {ped, 7 | 8, float}
FLAG_SET = 0x703b800     # hash _0xEC4B37BE93C4B292, v0.6 0x69c09, 3 slots {ped, BOOL}
IN_VEHICLE = 0x6eeeb50   # tsv GET_VEHICLE_PED_IS_IN, v0.6 0xf755 / 0xfc19, 3 slots {ped, 0}
SECOND_PED = 0x707c390   # hash _0xDA47D31E9BE29968, v0.6 0xf765, () -> Entity
WAKE = 0x708f5f0         # hash _0x0F1DF8CF8EFCEE52, v0.6 0x69cc5, 2 slots {entity}
FLAGGED = 0x70374d0      # hash _0xA7E3A4AAB81B1688, v0.6 0xfd5f, 2 slots {ped} -> bit 0
VELOCITY = 0x6f61490     # tsv SET_ENTITY_VELOCITY, v0.6 0xfec3 / 0x69d0b, 4 slots
BLAST = 0x6f55d00        # v0.6 0xfde9, 8 slots
FROM_HANDLE = 0xaccc70   # game Entity -> object, v0.6 0x5baf5
TO_HANDLE = 0xc962f0     # game object -> Entity, v0.6 0x5ce39 / 0x5ce66
STAT_OBJECT = 0x48db50   # game ped id -> stat object, v0.6 0x69b51
FLAG_OBJECT = 0x8d3e50   # game ped id -> flag object, v0.6 0x69ae6
WEAPON_ROW = 0xc54ef60   # game byte that selects a row of six slots, v0.6 0x69b00
SKIP_MODELS = (0x9132b1fa6b156c7c, 0x53a3f4ae497e0c3b, 0xfc18ef4cce88602d, 0xc5dfeb180225a12a,
               0x98616824b640027a, 0xb6d4dcd1e5accbe0, 0xe2db600c92ac9f01, 0x4892be1f9e76de37,
               0x4a107770fe63d53a)   # .rodata 0xf1e30

PX, PY, PZ = 10.0, 20.0, 30.0


D5 = f32(5.0 + f32(0.01))


def blast_xy(px, py, dx, dy):
    """The x | y lanes of the stumble blast (0xfdd7..0xfe13): unit = diff / (horizontal distance + 0.01), then
    pos + (-0.8) * unit, in binary32 steps. The module may fuse the last multiply and subtract."""
    d = f32(math.sqrt(f32(f32(dx * dx) + f32(dy * dy))) + f32(0.01))
    return [f32(px - f32(f32(0.8) * f32(dx / d))), f32(py - f32(f32(0.8) * f32(dy / d)))]


def bits_close(got, want):
    """Two binary32 values within two steps of each other (the lanes arrive packed in a 64-bit slot)."""
    lo, hi = got & 0xFFFFFFFF, got >> 32
    wlo, whi = u32(want[0]), u32(want[1])
    return abs(lo - wlo) <= 2 and abs(hi - whi) <= 2
NP, NV = 16, 40          # pool peds 0..15, pool vehicles 0..39
LOCAL = NP               # the player's own ped object lives beside the pool




STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "fun_menu.h"
#include "self_menu.h"
#include "fun_pinball.h"

int32_t g_frame;
int32_t g_funPinballMode;
int32_t g_selfForcefield;

#define NP 16
#define NV 40
#define N (NP + 1)
#define LOCAL NP   /* handle index of the player's own ped object */
typedef struct { uint32_t w[0x100 / 4]; } Obj;
typedef struct { uint64_t entries; uint32_t stride, count; uint64_t r[2]; uint64_t flags; } Pool;
typedef struct { uint64_t q[0x90 / 8]; } Info;       /* +0x60: the model key */

static _Alignas(32) Obj g_peds[NP], g_vehs[NV], g_local;
static _Alignas(8) Info g_info[NV];
static _Alignas(8) Pool g_ppool, g_vpool;
static _Alignas(8) uint32_t g_pslots[600], g_vslots[700];
static _Alignas(8) uint8_t g_states[0x2000];
static _Alignas(8) Pool g_room_a, g_room_b;
static int g_has_player, g_ppool_on, g_vpool_on, g_local_on, g_states_on, g_room_on, g_stat_on;
static FxEntity g_player = {{0x1111, 0x2222}}, g_second = {{0, 0}}, g_player_veh = {{0, 0}};
static FxVec3 g_pos = {10.0f, 20.0f, 30.0f};
static int g_in_veh[N], g_flagged[N];
/* the player's own game data behind FUN_00169b45 / FUN_00169adc */
static _Alignas(8) uint64_t g_statobj[0x118 / 8], g_statblock[0x160 / 8];
static _Alignas(8) uint64_t g_flagobj[0x38 / 8], g_flagblock[0x600 / 8];
static uint8_t g_slots6[6], g_row;
static struct { uint8_t pad[0x5ac]; uint32_t bits; } g_entries[64];

typedef struct { uint64_t kind, handler, args[12]; int slots; } Rec;
static Rec g_rec[1024];
static int g_rec_n;

void stub_reset(void)
{
	g_has_player = g_ppool_on = g_vpool_on = g_states_on = g_room_on = g_local_on = 0;
	memset(g_peds, 0, sizeof g_peds); memset(g_vehs, 0, sizeof g_vehs); memset(&g_local, 0, sizeof g_local);
	memset(g_info, 0, sizeof g_info); memset(g_pslots, 0, sizeof g_pslots); memset(g_vslots, 0, sizeof g_vslots);
	memset(g_states, 0, sizeof g_states); memset(&g_ppool, 0, sizeof g_ppool); memset(&g_vpool, 0, sizeof g_vpool);
	memset(&g_room_a, 0, sizeof g_room_a); memset(&g_room_b, 0, sizeof g_room_b);
	memset(g_in_veh, 0, sizeof g_in_veh); memset(g_flagged, 0, sizeof g_flagged);
	memset(g_statobj, 0, sizeof g_statobj); memset(g_statblock, 0, sizeof g_statblock);
	memset(g_flagobj, 0, sizeof g_flagobj); memset(g_flagblock, 0, sizeof g_flagblock);
	for (int i = 0; i < 16; ++i) *(float*)((uint8_t*)g_statblock + 0xe4 + 12 * i) = 1.0f;
	*(float*)((uint8_t*)g_statblock + 0xe4 + 12 * 7) = 0.5f;   /* stat 7 */
	*(float*)((uint8_t*)g_statblock + 0xe4 + 12 * 8) = 1.25f;  /* stat 8 */
	memset(g_slots6, 0x1e, 6); g_slots6[2] = 9; g_row = 3; g_entries[9].bits = 0x6;   /* bit 1 set */
	g_rec_n = 0; g_has_player = 1; g_ppool_on = g_vpool_on = g_stat_on = 1;
	g_second.slot[0] = g_second.slot[1] = 0; g_player_veh.slot[0] = g_player_veh.slot[1] = 0;
	g_pos.x = 10.0f; g_pos.y = 20.0f; g_pos.z = 30.0f;
	g_statobj[0x110 / 8] = (uintptr_t)g_statblock;
	g_flagobj[0x30 / 8] = (uintptr_t)g_flagblock;
	for (int s = 0; s < 64; ++s) g_flagblock[(0xa0 + 8 * s) / 8] = (uintptr_t)&g_entries[s];
	memcpy((uint8_t*)g_flagblock + 0x18 + 6 * g_row, g_slots6, 6);
	g_ppool.entries = (uintptr_t)g_peds; g_ppool.stride = sizeof(Obj); g_ppool.count = 600; g_ppool.flags = (uintptr_t)g_pslots;
	g_vpool.entries = (uintptr_t)g_vehs; g_vpool.stride = sizeof(Obj); g_vpool.count = 700; g_vpool.flags = (uintptr_t)g_vslots;
}
void stub_clear(void) { g_rec_n = 0; }
int stub_count(void) { return g_rec_n; }
uint64_t stub_kind(int n) { return g_rec[n].kind; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }
int stub_slots(int n) { return g_rec[n].slots; }

static int special(uintptr_t a, uint64_t* v)
{
	if (a == 0xe0dbcb0u) { *v = g_local_on ? (uintptr_t)&g_local : 0; return 1; }
	if (a == 0xdc27180u) { *v = g_vpool_on ? (uintptr_t)&g_vpool : 0; return 1; }
	if (a == 0xe0ece80u) { *v = g_ppool_on ? (uintptr_t)&g_ppool : 0; return 1; }
	if (a == 0xb4f6398u) { *v = g_states_on ? (uintptr_t)g_states : 0; return 1; }
	if (a == 0xeb58108u) { *v = g_room_on ? (uintptr_t)&g_room_a : 0; return 1; }
	if (a == 0xea3a6c0u) { *v = g_room_on ? (uintptr_t)&g_room_b : 0; return 1; }
	if (a == 0xc54ef60u) { *v = g_row; return 1; }
	return 0;
}
uint32_t fx_read32(uintptr_t a) { uint64_t v; return special(a, &v) ? (uint32_t)v : *(uint32_t*)a; }
uint64_t fx_read64(uintptr_t a) { uint64_t v; return special(a, &v) ? v : *(uint64_t*)a; }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
void fx_write32(uintptr_t a, uint32_t v) { (void)a; (void)v; }
void stub_flag(int bit) { g_entries[9].bits = bit ? 2u : 0u; }
void stub_slot_row(int empty) { memset(g_slots6, empty ? 0x1e : 3, 6); memcpy((uint8_t*)g_flagblock + 0x18 + 6 * g_row, g_slots6, 6); }

/* a ped in pool slot `slot` (the player's own object when slot == 16), `d` metres from the player */
void stub_ped(int slot, float dx, float dy, float dz)
{
	Obj* p = slot == N - 1 ? &g_local : &g_peds[slot];
	memset(p, 0, sizeof *p);
	p->w[0x9c / 4] = slot == N - 1 ? 0x2ffu : 0x300u + (uint32_t)slot;
	p->w[0x30 / 4] = 3;
	*(uint64_t*)&p->w[0x20 / 4] = 0x20000u;
	*(float*)&p->w[0x70 / 4] = g_pos.x + dx;
	*(float*)&p->w[0x74 / 4] = g_pos.y + dy;
	*(float*)&p->w[0x78 / 4] = g_pos.z + dz;
	if (slot != N - 1) g_pslots[slot] = 0xffffffffu;
}
void stub_local(int on)                            /* the player's own ped object, id 0x2ff */
{
	g_local_on = on;
	memset(&g_local, 0, sizeof g_local);
	g_local.w[0x9c / 4] = 0x2ffu; g_local.w[0x30 / 4] = 3;
	*(uint64_t*)&g_local.w[0x20 / 4] = 0x20000u;
}
void stub_stat_object(int on) { g_stat_on = on; }
void stub_type(int slot, uint32_t t) { g_peds[slot].w[0x30 / 4] = t; }
/* a vehicle in pool slot `slot` with model key `model` */
void stub_vehicle(int slot, float dx, float dy, float dz, uint64_t model)
{
	Obj* v = &g_vehs[slot];
	memset(v, 0, sizeof *v);
	v->w[0x30 / 4] = 2;
	*(uint64_t*)&v->w[0x20 / 4] = (uintptr_t)&g_info[slot];
	g_info[slot].q[0x60 / 8] = model;
	*(float*)&v->w[0x70 / 4] = g_pos.x + dx;
	*(float*)&v->w[0x74 / 4] = g_pos.y + dy;
	*(float*)&v->w[0x78 / 4] = g_pos.z + dz;
	g_vslots[slot] = 0xffffffffu;
}
void stub_veh_type(int slot, uint32_t t) { g_vehs[slot].w[0x30 / 4] = t; }
void stub_veh_in_pool(int slot, int live) { g_vslots[slot] = live ? 0xffffffffu : 0; }
void stub_player_veh(int slot)            /* the player sits in pool vehicle `slot` (-1: on foot) */
{
	g_player_veh.slot[0] = slot < 0 ? 0 : 0x5000u + (uint32_t)slot;
	g_player_veh.slot[1] = slot < 0 ? 0 : 0x6000u + (uint32_t)slot;
}
void stub_second(int slot)                /* the second playable character is pool ped `slot` (-1: none) */
{
	g_second.slot[0] = slot < 0 ? 0 : 0x1000u + (uint32_t)slot;
	g_second.slot[1] = slot < 0 ? 0 : 0x2000u + (uint32_t)slot;
}
void stub_ped_in_veh(int slot, int on) { g_in_veh[slot] = on; }
void stub_ped_flagged(int slot, int on) { g_flagged[slot] = on; }
void stub_state(int slot, uint8_t v) { g_states_on = 1; g_states[0x300u + (uint32_t)slot] = v; }
void stub_player(int on) { g_has_player = on; }
void stub_pools(int peds, int vehicles) { g_ppool_on = peds; g_vpool_on = vehicles; }
void stub_room(int on, uint32_t usedA, uint32_t countA, uint32_t usedB, uint32_t countB)
{
	g_room_on = on;
	g_room_a.count = countA; g_room_a.r[0] = usedA;
	g_room_b.count = countB; g_room_b.r[0] = usedB;
}

static FxEntity handle_of_obj(uintptr_t p)
{
	FxEntity e = {{0, 0}};
	for (int i = 0; i < NP; ++i) if (p == (uintptr_t)&g_peds[i]) { e.slot[0] = 0x1000u + (uint32_t)i; e.slot[1] = 0x2000u + (uint32_t)i; }
	if (p == (uintptr_t)&g_local) { e.slot[0] = 0x1000u + (uint32_t)LOCAL; e.slot[1] = 0x2000u + (uint32_t)LOCAL; }
	for (int i = 0; i < NV; ++i) if (p == (uintptr_t)&g_vehs[i]) { e.slot[0] = 0x5000u + (uint32_t)i; e.slot[1] = 0x6000u + (uint32_t)i; }
	return e;
}
static uintptr_t obj_of_handle(uint64_t a, uint64_t b)
{
	for (int i = 0; i < NP; ++i) if (a == 0x1000u + (uint32_t)i && b == 0x2000u + (uint32_t)i) return (uintptr_t)&g_peds[i];
	if (a == 0x1000u + (uint32_t)LOCAL && b == 0x2000u + (uint32_t)LOCAL) return (uintptr_t)&g_local;
	if (a == 0x1111u && b == 0x2222u) return (uintptr_t)&g_local;   /* the player's handle */
	for (int i = 0; i < NV; ++i) if (a == 0x5000u + (uint32_t)i && b == 0x6000u + (uint32_t)i) return (uintptr_t)&g_vehs[i];
	return 0;
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 1; r->handler = fn; r->slots = n;
	for (int i = 0; i < n && i < 12; ++i) r->args[i] = args[i];
	if (fn == 0xc962f0u) {                          /* object -> Entity: (object, out, flag) */
		FxEntity e = handle_of_obj((uintptr_t)args[0]);
		((uint64_t*)args[1])[0] = e.slot[0];
		((uint64_t*)args[1])[1] = e.slot[1];
		return 0;
	}
	if (fn == 0xaccc70u) return obj_of_handle(((uint64_t*)args[0])[0], ((uint64_t*)args[0])[1]);
	if (fn == 0x48db50u) return (g_stat_on && args[0] == 0x2ffu) ? (uintptr_t)g_statobj : 0;
	if (fn == 0x8d3e50u) return args[0] == 0x2ffu ? (uintptr_t)g_flagobj : 0;
	return 0;
}
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 0; r->handler = handler; r->slots = slots;
	for (int i = 0; i < slots && i < 12; ++i) r->args[i] = args ? args[i] : 0;
	if (out) for (int i = 0; i < 4; ++i) out[i] = 0;
	if (!out) return;
	if (handler == 0x707c390u) { out[0] = g_second.slot[0]; out[1] = g_second.slot[1]; }
	if (handler == 0x6eeeb50u) {
		uintptr_t o = obj_of_handle(args[0], args[1]);
		if (o == (uintptr_t)&g_local) { out[0] = g_player_veh.slot[0]; out[1] = g_player_veh.slot[1]; }
		for (int i = 0; i < NP; ++i) if (o == (uintptr_t)&g_peds[i] && g_in_veh[i]) { out[0] = 0x5000u; out[1] = 0x6000u; }
	}
	if (handler == 0x70374d0u) {
		for (int i = 0; i < NP; ++i) if (args[0] == 0x1000u + (uint32_t)i) out[0] = (uint64_t)g_flagged[i];
	}
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { uint32_t a = (uint32_t)fx_float(x), b = (uint32_t)fx_float(y); return a | ((uint64_t)b << 32); }
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; memcpy(&v, out, 12); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = g_player; return g_has_player; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; *out = g_pos; return 1; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'pinball.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DFUN_PINBALL_TEST',
                        str(SRC / 'fun_pinball.c'), str(stub), '-lm', '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Pinball(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        lib = cls.lib
        lib.fun_pinball_tick.restype = None
        lib.fun_pinball_gate.argtypes = [C.c_int32, C.c_int32, C.POINTER(C.c_int32), C.POINTER(C.c_int32)]
        lib.fun_pinball_punch_restores.argtypes = [C.c_int32, C.c_int32]
        lib.fun_pinball_punch_restores.restype = C.c_int32
        for name in ('stub_ped',):
            getattr(lib, name).argtypes = [C.c_int, C.c_float, C.c_float, C.c_float]
        lib.stub_vehicle.argtypes = [C.c_int, C.c_float, C.c_float, C.c_float, C.c_uint64]
        for name in ('stub_kind', 'stub_handler', 'stub_arg'):
            getattr(lib, name).restype = C.c_uint64
        lib.stub_arg.argtypes = [C.c_int, C.c_int]
        lib.stub_kind.argtypes = [C.c_int]
        lib.stub_handler.argtypes = [C.c_int]
        lib.stub_count.restype = C.c_int
        lib.stub_slots.restype = C.c_int
        lib.stub_slots.argtypes = [C.c_int]
        lib.fun_pinball_state.restype = C.c_int32
        lib.fun_pinball_pushes.restype = C.c_uint32
        lib.fun_pinball_flagged.restype = C.c_uint32

    def setUp(self):
        self.lib.stub_reset()
        self.lib.fun_pinball_reset()
        C.c_int.in_dll(self.lib, 'g_frame').value = 1
        C.c_int.in_dll(self.lib, 'g_funPinballMode').value = 1
        C.c_int.in_dll(self.lib, 'g_selfForcefield').value = 0

    def tick(self, frame):
        self.lib.stub_clear()
        C.c_int.in_dll(self.lib, 'g_frame').value = frame
        self.lib.fun_pinball_tick()

    def calls(self):
        lib = self.lib
        out = []
        for i in range(lib.stub_count()):
            out.append(('native' if lib.stub_kind(i) == 0 else 'call', lib.stub_handler(i),
                        [lib.stub_arg(i, k) for k in range(lib.stub_slots(i))]))
        return out

    def natives(self, handler):
        return [c[2] for c in self.calls() if c[0] == 'native' and c[1] == handler]

    def test_gate_is_the_forcefield_first_then_pinball(self):
        lib = self.lib
        value, index = C.c_int32(), C.c_int32()
        for forcefield, pinball, want in ((0, 0, (0, 1)), (0, 1, (1, 1)), (1, 0, (1, 0)), (2, 0, (2, 0)),
                                          (3, 0, (3, 0)), (2, 1, (2, 0)), (1, 1, (1, 0))):
            lib.fun_pinball_gate(forcefield, pinball, C.byref(value), C.byref(index))   # 0xed0b..0xed34
            self.assertEqual((value.value, index.value), want, (forcefield, pinball))

    def test_punch_restore_bit_needs_both_modes_off(self):
        lib = self.lib
        self.assertEqual([lib.fun_pinball_punch_restores(f, p) for f, p in ((0, 0), (0, 1), (1, 0), (2, 1))],
                         [1, 0, 0, 0])                  # 0x6e9ac..0x6e9b7

    def test_off_and_the_destroy_modes_make_no_calls(self):
        C.c_int.in_dll(self.lib, 'g_funPinballMode').value = 0
        self.tick(30)
        self.assertEqual(self.calls(), [])
        C.c_int.in_dll(self.lib, 'g_funPinballMode').value = 1
        for forcefield in (2, 3):                    # Destroy and Push + Destroy (value >= 2): not ported
            C.c_int.in_dll(self.lib, 'g_selfForcefield').value = forcefield
            self.tick(31)
            self.assertEqual(self.calls(), [], forcefield)

    def test_forcefield_push_runs_the_walks_at_index_zero(self):
        # Self > Forcefield = Push enters the same machine with table index 0 (0xed2d; .rodata 0xd4780:
        # (9 m)^2, 0xd49a0: scale 1.0). The object walk and the tail are not ported for either row.
        lib = self.lib
        C.c_int.in_dll(lib, 'g_selfForcefield').value = 1
        C.c_int.in_dll(lib, 'g_funPinballMode').value = 0
        lib.stub_local(1)
        lib.stub_ped(3, 8.0, 0.0, 0.0)                 # dead ped at 8 m: inside 81, outside pinball's 36
        lib.stub_state(3, 5)
        lib.stub_ped(4, 9.05, 0.0, 0.0)                # 81.9: outside 81
        lib.stub_state(4, 5)
        lib.stub_ped(5, 7.0, 0.0, 0.0)                 # a living ped at 7 m: the stumble blast, budget 1
        lib.stub_vehicle(2, 0.0, 8.0, 0.0, 0x1234)     # inside 9 m; 1 + 2 is not due, 2 + 2 is
        lib.stub_vehicle(6, 0.0, 9.05, 0.0, 0x1234)    # outside 81
        self.tick(1)
        vel = self.natives(VELOCITY)
        self.assertEqual([v[:2] for v in vel], [[0x1003, 0x2003]])
        d = f32(8.0 + f32(0.01))
        self.assertEqual(vel[0][2], u32(f32(f32(8.0 / d) * 8.0)))    # x lane: unit * 8 * scale 1.0, y lane 0
        self.assertEqual(vel[0][3], u32(3.0))                        # z = 3 * scale (.rodata 0xd39c0)
        self.assertEqual(self.natives(WAKE), [])
        self.assertEqual(self.natives(BLAST), [])                    # 1 - 0 < 0x14: the living one rests
        self.assertEqual((lib.fun_pinball_pushes(), lib.fun_pinball_flagged()), (1, 0))
        self.assertEqual(lib.fun_pinball_state(), 1)
        self.tick(2)
        self.assertEqual(self.natives(WAKE), [[0x5002, 0x6002]])     # 2 + 2: due
        car = [v for v in self.natives(VELOCITY) if v[:2] == [0x5002, 0x6002]]
        self.assertEqual(len(car), 1)
        self.assertEqual(car[0][2] >> 32, u32(f32(f32(8.0 / d) * f32(f32(1.0) * 18.0))))   # unit_y * 18 * scale
        self.assertEqual(car[0][2] & 0xffffffff, u32(0.0))
        self.assertEqual(car[0][3], u32(f32(f32(1.0) * 4.0)))         # 4 * scale
        self.tick(20)                                                # 20 - 0: the living ped at 7 m is due
        blast = self.natives(BLAST)
        self.assertEqual(len(blast), 1)                              # 0xfadb: the budget is the mode value, 1
        self.assertTrue(bits_close(blast[0][0], blast_xy(17.0, 20.0, 7.0, 0.0)))
        self.assertEqual([v[:2] for v in self.natives(VELOCITY)], [[0x1003, 0x2003]])
        self.assertEqual((lib.fun_pinball_pushes(), lib.fun_pinball_flagged()), (4, 0))   # dead ped x3, one blast
        C.c_int.in_dll(lib, 'g_funPinballMode').value = 1
        self.tick(21)                                                # Forcefield wins (0xed0b..0xed27): still 9 m
        self.assertEqual([v[:2] for v in self.natives(VELOCITY)], [[0x1003, 0x2003]])
        C.c_int.in_dll(lib, 'g_selfForcefield').value = 2
        self.tick(22)                                                # Destroy after Push: restore once, no push
        self.assertEqual(self.natives(STAT_SET), [[0x1111, 0x2222, 7, u32(0.5)], [0x1111, 0x2222, 8, u32(1.25)]])
        self.assertEqual(self.natives(VELOCITY), [])
        self.assertEqual(self.natives(BLAST), [])
        self.assertEqual(lib.fun_pinball_state(), 0)
        C.c_int.in_dll(lib, 'g_selfForcefield').value = 1
        C.c_int.in_dll(lib, 'g_funPinballMode').value = 0
        self.tick(23)
        self.assertEqual(lib.fun_pinball_state(), 1)
        C.c_int.in_dll(lib, 'g_selfForcefield').value = 0             # Off: the held state is released once
        self.tick(24)
        self.assertEqual(self.natives(STAT_SET), [[0x1111, 0x2222, 7, u32(0.5)], [0x1111, 0x2222, 8, u32(1.25)]])
        self.assertEqual(lib.fun_pinball_state(), 0)
        self.tick(25)
        self.assertEqual(self.calls(), [])

    def test_first_tick_captures_then_zeroes_two_stats_and_the_flag(self):
        self.lib.stub_local(1)
        self.tick(1)
        self.assertEqual([(c[0], c[1]) for c in self.calls()], [
            ('call', STAT_OBJECT), ('call', FLAG_OBJECT), ('call', STAT_OBJECT),   # 0xf3ad, 0xf3cc, 0xf3df
            ('native', STAT_SET), ('native', STAT_SET), ('native', FLAG_SET),       # 0xf6ee -> FUN_00169b89
            ('native', IN_VEHICLE), ('native', SECOND_PED)])                       # 0xf755, 0xf765
        player = [0x1111, 0x2222]
        self.assertEqual(self.natives(STAT_SET), [
            player + [7, u32(0.0)],                     # 0x69bb0: stat 7 ...
            player + [8, u32(0.0)],                     # 0x69bea: ... stat 8, both 0.0 for value < 2 (0xf6ee)
        ])
        self.assertEqual(self.natives(FLAG_SET), [player + [0]])
        self.assertEqual(self.natives(IN_VEHICLE), [player + [0]])       # 0xf755: {ped, 0}, 3 slots
        self.assertEqual(self.natives(SECOND_PED), [[]])                # 0xf765: () -> Entity
        self.assertEqual(self.lib.fun_pinball_state(), 1)
        self.tick(2)                                     # 0xedee: not frame % 30, same player: no new write
        self.assertEqual(self.natives(STAT_SET), [])
        self.assertEqual([(c[0], c[1]) for c in self.calls()], [('native', IN_VEHICLE), ('native', SECOND_PED)])

    def test_the_stats_are_reapplied_every_30_frames_with_a_restore_first(self):
        self.lib.stub_local(1)
        self.tick(1)
        self.tick(29)
        self.assertEqual(self.natives(STAT_SET), [])
        self.tick(30)                                    # 0xede7: frame % 30 == 0
        self.assertEqual(self.natives(STAT_SET), [
            [0x1111, 0x2222, 7, u32(0.5)],               # FUN_00169a9d: back to the captured values
            [0x1111, 0x2222, 8, u32(1.25)],
            [0x1111, 0x2222, 7, u32(0.0)],               # then held again
            [0x1111, 0x2222, 8, u32(0.0)]])
        self.assertEqual(self.natives(FLAG_SET), [[0x1111, 0x2222, 0], [0x1111, 0x2222, 0]])  # c was 1: restore writes 0

    def test_off_restores_the_captured_state_once(self):
        self.lib.stub_local(1)
        self.tick(1)
        C.c_int.in_dll(self.lib, 'g_funPinballMode').value = 0
        self.tick(2)
        self.assertEqual(self.natives(STAT_SET), [[0x1111, 0x2222, 7, u32(0.5)], [0x1111, 0x2222, 8, u32(1.25)]])
        self.assertEqual(self.lib.fun_pinball_state(), 0)
        self.tick(3)
        self.assertEqual(self.calls(), [])

    def test_a_captured_clear_flag_is_restored_as_set(self):
        self.lib.stub_flag(0)                            # FUN_00169adc answers 0
        self.lib.stub_local(1)
        self.tick(1)
        self.assertEqual([c[2] for c in self.calls() if c[0] == 'call' and c[1] == FLAG_OBJECT], [[0x2ff]])
        C.c_int.in_dll(self.lib, 'g_funPinballMode').value = 0
        self.tick(2)                                     # 0x69aba..0x69aca: flag = (c == 0)
        self.assertEqual(self.natives(FLAG_SET), [[0x1111, 0x2222, 1]])

    def test_six_empty_slots_or_a_missing_flag_block_reads_the_flag_as_clear(self):
        self.lib.stub_local(1)
        self.lib.stub_slot_row(1)                        # every slot byte 0x1e (0x69b22)
        self.tick(1)
        C.c_int.in_dll(self.lib, 'g_funPinballMode').value = 0
        self.tick(2)
        self.assertEqual(self.natives(FLAG_SET), [[0x1111, 0x2222, 1]])

    def test_a_missing_stat_object_reads_the_default(self):
        self.lib.stub_local(1)
        self.lib.stub_stat_object(0)                    # FUN_00169b45: nothing to read -> .rodata 0xd3650
        self.tick(1)
        C.c_int.in_dll(self.lib, 'g_funPinballMode').value = 0
        self.tick(2)
        self.assertEqual([a[3] for a in self.natives(STAT_SET)], [u32(1.0), u32(1.0)])

    def test_no_player_or_no_manager(self):
        self.lib.stub_player(0)
        self.tick(1)                                     # 0xed56: like Off
        self.assertEqual(self.calls(), [])
        self.lib.stub_player(1)
        self.tick(2)                                     # 0xed75: no manager: skipped entirely
        self.assertEqual(self.calls(), [])
        self.assertEqual(self.lib.fun_pinball_state(), 0)

    def test_without_a_manager_a_held_state_is_left_alone(self):
        self.lib.stub_local(1)
        self.tick(1)
        self.lib.stub_local(0)
        self.tick(2)
        self.assertEqual(self.calls(), [])
        self.assertEqual(self.lib.fun_pinball_state(), 1)   # 0xed75 -> 0xee01 skips FUN_00169a9d

    def test_a_dead_ped_within_six_metres_is_thrown_away(self):
        self.lib.stub_local(1)
        self.lib.stub_ped(3, 6.0, 0.0, 0.0)
        self.lib.stub_state(3, 5)                        # dead
        self.tick(1)
        vel = self.natives(VELOCITY)
        self.assertEqual(len(vel), 1)
        self.assertEqual(vel[0][:2], [0x1003, 0x2003])
        d = f32(6.0 + 0.01)                              # sqrt(36) + 0.01 (0xfc82)
        want = f32(f32(f32(6.0 / d) * 8.0) * f32(1.7))   # (unit * 8) * scale, in binary32 steps
        self.assertEqual(vel[0][2], u32(want))              # the y lane is exactly zero
        self.assertEqual(vel[0][3], u32(f32(f32(1.7) * 3.0)))    # z = 3 * scale (.rodata 0xd39c0)
        self.assertEqual((self.lib.fun_pinball_pushes(), self.lib.fun_pinball_flagged()), (1, 0))

    def test_the_radius_is_six_metres_sharp(self):
        self.lib.stub_local(1)
        self.lib.stub_ped(3, 6.05, 0.0, 0.0)             # squared 36.6: above 36 (.rodata 0xd4784), below 37
        self.lib.stub_state(3, 5)
        self.tick(1)
        self.assertEqual(self.natives(VELOCITY), [])
        self.lib.stub_vehicle(2, 6.05, 0.0, 0.0, 0x1234)
        self.tick(2)                                     # 2 + 2: due
        self.assertEqual(self.natives(WAKE), [])

    def test_the_ninth_table_model_is_still_left_alone_and_the_tenth_is_thrown(self):
        self.lib.stub_local(1)
        self.lib.stub_vehicle(4, 6.0, 0.0, 0.0, SKIP_MODELS[8])            # table index 8 (0x69c63: below 9)
        self.lib.stub_vehicle(8, 6.0, 0.0, 0.0, 0xab50f48174204e80)       # table index 9: thrown like any unknown
        self.tick(8)                                     # 8 + 4 and 8 + 8 are both due
        self.assertEqual([w[:2] for w in self.natives(WAKE)], [[0x5008, 0x6008]])

    def test_a_flagged_ped_is_thrown_and_counted(self):
        self.lib.stub_local(1)
        self.lib.stub_ped(3, 0.0, 5.0, 0.0)
        self.lib.stub_ped_flagged(3, 1)                  # bit 0 of 0x70374d0 (0xfd85)
        self.tick(1)
        self.assertEqual(self.natives(FLAGGED), [[0x1003, 0x2003]])
        vel = self.natives(VELOCITY)
        self.assertEqual(len(vel), 1)
        self.assertEqual(vel[0][2] >> 32, u32(f32(f32(f32(5.0 / D5) * 8.0) * f32(1.7))))
        self.assertEqual((self.lib.fun_pinball_pushes(), self.lib.fun_pinball_flagged()), (1, 1))
        self.assertEqual(self.natives(BLAST), [])

    def test_a_living_ped_gets_a_blast_once_per_20_frames_and_the_recapture_clears_the_table(self):
        self.lib.stub_local(1)
        self.lib.stub_ped(3, 3.0, 4.0, 2.0)
        self.tick(1)                                     # capture: table 0x150550 cleared, keyed as frame 0
        self.assertEqual(self.natives(BLAST), [])        # 1 - 0 < 0x14
        self.tick(19)
        self.assertEqual(self.natives(BLAST), [])
        self.tick(20)                                    # 20 - 0: due
        blast = self.natives(BLAST)
        self.assertEqual(len(blast), 1)
        self.assertEqual(len(blast[0]), 8)
        d = f32(5.0 + 0.01)                              # horizontal distance + 0.01
        self.assertTrue(bits_close(blast[0][0], blast_xy(13.0, 24.0, 3.0, 4.0)))
        self.assertEqual(blast[0][1:], [
            u32(31.0),                                   # 1 m down (.rodata 0xd36fc)
            10 | (10 << 32), 10 | (10 << 32),           # .rodata 0xd39d4: the raw dword 10, twice per slot
            0, 0, 1, 0])
        order = [(c[0], c[1]) for c in self.calls() if c[1] in (IN_VEHICLE, FLAGGED, BLAST, VELOCITY)]
        self.assertEqual(order, [('native', IN_VEHICLE), ('native', IN_VEHICLE), ('native', FLAGGED),
                                 ('native', BLAST)])                 # player vehicle, then the ped's
        self.tick(29)
        self.assertEqual(self.natives(BLAST), [])        # keyed at 20: 9 frames later still resting
        self.tick(30)                                    # 0xede7: recapture clears the table, 30 - 0 is due
        self.assertEqual(len(self.natives(BLAST)), 1)
        self.tick(49)
        self.assertEqual(self.natives(BLAST), [])        # keyed at 30
        self.tick(50)
        self.assertEqual(len(self.natives(BLAST)), 1)
        self.assertEqual(self.lib.fun_pinball_pushes(), 3)
        self.assertEqual(self.natives(VELOCITY), [])     # a living, unflagged ped is never given a velocity

    def test_one_blast_per_tick(self):
        self.lib.stub_local(1)
        for slot in (1, 2, 3):
            self.lib.stub_ped(slot, float(slot), 0.0, 0.0)
        self.tick(1)
        self.tick(20)                                    # 0xfadb: the budget is the mode value, 1
        self.assertEqual(len(self.natives(BLAST)), 1)    # the lowest slot wins
        self.assertTrue(bits_close(self.natives(BLAST)[0][0], blast_xy(11.0, 20.0, 1.0, 0.0)))
        self.tick(21)                                    # the next ped: its slot still reads as keyed at 0
        self.assertEqual(len(self.natives(BLAST)), 1)
        self.assertTrue(bits_close(self.natives(BLAST)[0][0], blast_xy(12.0, 20.0, 2.0, 0.0)))
        self.assertEqual(self.lib.fun_pinball_pushes(), 2)

    def test_ped_filters(self):
        self.lib.stub_local(1)
        self.lib.stub_ped(0, 5.0, 0.0, 0.0)
        self.lib.stub_ped_in_veh(0, 1)                   # 0xfc3f: in a vehicle
        self.lib.stub_ped(1, 5.0, 0.0, 0.0)
        self.lib.stub_type(1, 2)                         # 0xfb18: not a ped
        self.lib.stub_ped(2, 6.0, 0.0, 0.0)              # exactly 6 m: inside (36, only ja skips)
        self.lib.stub_ped(3, 6.01, 0.0, 0.0)             # 36.12: outside
        self.lib.stub_ped(4, 5.0, 0.0, 0.0)
        self.lib.stub_second(4)                          # the second playable character (0xfb0f)
        self.tick(1)
        self.tick(20)
        self.assertEqual(len(self.natives(BLAST)), 1)
        self.assertTrue(bits_close(self.natives(BLAST)[0][0], blast_xy(16.0, 20.0, 6.0, 0.0)))
        self.assertEqual(self.natives(VELOCITY), [])

    def test_states_4_and_7_are_alive_and_only_5_and_6_are_thrown(self):
        self.lib.stub_local(1)
        self.lib.stub_ped(3, 6.0, 0.0, 0.0)
        self.lib.stub_state(3, 6)                        # dying
        self.lib.stub_ped(4, 5.0, 0.0, 0.0)
        self.lib.stub_state(4, 4)                        # alive
        self.lib.stub_ped(5, 5.0, 0.0, 0.0)
        self.lib.stub_state(5, 7)                        # alive
        self.tick(1)
        self.assertEqual([v[:2] for v in self.natives(VELOCITY)], [[0x1003, 0x2003]])
        self.assertEqual(len(self.natives(BLAST)), 0)    # 1 - 0 < 0x14: the two living ones still rest

    def test_vehicles_are_thrown_one_slot_in_four_with_a_budget_of_eight(self):
        self.lib.stub_local(1)
        self.lib.stub_vehicle(0, 6.0, 0.0, 0.0, 0x1234)  # frame 1 + slot 0: (1 & 3) != 0: not this frame
        self.lib.stub_vehicle(3, 0.0, 6.0, 0.0, 0x1234)  # 1 + 3 = 4: due
        self.lib.stub_vehicle(7, 6.0, 0.0, 0.0, SKIP_MODELS[4])   # a model FUN_00169c26 knows: left alone
        self.lib.stub_vehicle(4, 6.0, 0.0, 0.0, 0x1234)
        self.lib.stub_veh_type(4, 1)                     # not a vehicle
        self.lib.stub_vehicle(5, 7.0, 0.0, 0.0, 0x1234)  # outside 6 m
        self.tick(1)
        self.assertEqual(self.natives(WAKE), [[0x5003, 0x6003]])
        vel = self.natives(VELOCITY)
        self.assertEqual(len(vel), 1)
        self.assertEqual(vel[0][:2], [0x5003, 0x6003])
        d = f32(6.0 + f32(0.01))
        self.assertEqual(vel[0][2] >> 32, u32(f32(f32(6.0 / d) * f32(f32(1.7) * 18.0))))   # unit * 18 * scale
        self.assertEqual(vel[0][3], u32(f32(f32(1.7) * 4.0)))                             # 4 * scale
        self.assertEqual((self.lib.fun_pinball_pushes(), self.lib.fun_pinball_flagged()), (0, 0))
        self.tick(3)                                     # 3 + 1: slot 1 is empty, slot 7 known: nothing due
        self.assertEqual(self.natives(WAKE), [])
        self.tick(4)                                     # 4 + 0: slot 0 and (4 + 7) & 3: slot 7 is skipped
        self.assertEqual([w[:2] for w in self.natives(WAKE)], [[0x5000, 0x6000]])

    def test_vehicle_budget_is_eight_per_tick(self):
        self.lib.stub_local(1)
        for slot in range(36):                           # frame 12 + slot: slots 0, 4, .. 32 are due, nine of them
            self.lib.stub_vehicle(slot, 6.0, 0.0, 0.0, 0x1234)
        self.tick(12)
        self.assertEqual([w[0] for w in self.natives(WAKE)], [0x5000 + s for s in range(0, 29, 4)])   # 0x733d: 8
        self.tick(16)                                    # 16 + slot: slots 1, 5, .. 33, the last one skipped too
        self.assertEqual(len(self.natives(WAKE)), 8)

    def test_the_players_own_vehicle_and_a_missing_pool(self):
        self.lib.stub_local(1)
        self.lib.stub_vehicle(2, 6.0, 0.0, 0.0, 0x1234)
        self.lib.stub_player_veh(2)                      # GET_VEHICLE_PED_IS_IN at 0xf755
        self.tick(2)                                     # 2 + 2 = 4: due, but it is the player's
        self.assertEqual(self.natives(WAKE), [])
        self.assertEqual(self.natives(IN_VEHICLE)[0], [0x1111, 0x2222, 0])
        self.lib.stub_player_veh(-1)
        self.lib.stub_pools(1, 0)
        self.tick(6)
        self.assertEqual(self.natives(WAKE), [])         # 0xf7ab: no pool, count 0
        self.lib.stub_pools(0, 1)
        self.tick(7)                                     # 0xfa7b: no ped pool -> object walk (not ported)
        self.assertEqual([c[1] for c in self.calls() if c[1] == FLAGGED], [])

    def test_verify_tool_reports_no_mismatch(self):
        tool = REPO / 'tools' / 'v06_port.py'
        elf = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
        if not tool.exists() or not elf.exists():
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--verify', str(SRC / 'fun_pinball.c'),
                              '--elf', str(elf)], capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(__import__('json').loads(out.stdout)['mismatches'], [])

    def test_every_game_address_matches_the_v06_binary(self):
        import v06_evidence as ev
        if not ev.ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        data = ev.ELF.read_bytes()
        text = (SRC / 'fun_pinball.c').read_text()
        # 8 natives through the dispatcher (bias) and 5 pointer reads / naked calls of the shared site table
        self.assertEqual(ev.check_module(self, SRC / 'fun_pinball.c', data), 13)
        for name, value, site, form in (
                ('A_VEHICLE_POOL', 0xdc27180, 0xf790, 'edi'),
                ('A_ROOM_A', 0xeb58108, 0x5c1de, 'edi'), ('A_ROOM_B', 0xea3a6c0, 0x5c1e8, 'edi'),
                ('A_STAT_OBJECT', 0x48db50, 0x69b51, 'eax'), ('A_FLAG_OBJECT', 0x8d3e50, 0x69ae6, 'eax')):
            self.assertRegex(text, r'#define\s+%s\s+0x%xu\b' % (name, value))
            self.assertEqual(ev.immediate(data, site, form), value, '%s: v0.6 .text 0x%x' % (name, site))
        # 0x69b00: movzbl 0xc54ef60(%rip-less, SIB 0x25), %eax
        self.assertRegex(text, r'#define\s+A_WEAPON_ROW\s+0xc54ef60u\b')
        self.assertEqual(ev.elf_bytes(data, 0x69b00, 8), bytes.fromhex('0fb6042560ef540c'))
        self.assertEqual(ev.elf_bytes(data, 0x69b22, 4), bytes.fromhex('4883ff1e'))   # cmpq $0x1e, %rdi
        self.assertEqual(ev.elf_bytes(data, 0x69c63, 3), bytes.fromhex('83fa09'))  # cmpl $0x9
        self.assertEqual(ev.elf_bytes(data, 0x6ea04, 3), bytes.fromhex('83c02d'))     # addl $0x2d, %eax
        # constants of the two walks
        self.assertEqual([struct.unpack('<f', ev.elf_bytes(data, a, 4))[0] for a in (0xd4780, 0xd4784)], [81.0, 36.0])
        self.assertEqual([struct.unpack('<f', ev.elf_bytes(data, a, 4))[0] for a in (0xd49a0, 0xd49a4)], [1.0, f32(1.7)])
        self.assertEqual(ev.elf_bytes(data, 0xd39d4, 4), bytes.fromhex('0a000000'))   # the raw dword 10, not 10.0f
        for addr, want in ((0xd394c, 18.0), (0xd3824, 4.0), (0xd39c0, 3.0), (0xd369c, 8.0), (0xd3858, f32(0.01)),
                           (0xd36f0, f32(-0.8)), (0xd36fc, -1.0), (0xd3a74, 32.0), (0xd3650, 1.0)):
            self.assertEqual(struct.unpack('<f', ev.elf_bytes(data, addr, 4))[0], want, hex(addr))
        self.assertEqual([struct.unpack('<Q', ev.elf_bytes(data, 0xf1e30 + 16 * i, 8))[0] for i in range(9)],
                         list(SKIP_MODELS))
        self.assertEqual(ev.elf_bytes(data, 0xede7, 4), bytes.fromhex('6a1e59f7'))          # pushq $0x1e; popq %rcx; div
        self.assertEqual(ev.elf_bytes(data, 0xf7bc, 5), bytes.fromhex('ba bc020000'))       # movl $0x2bc
        self.assertEqual(ev.elf_bytes(data, 0xf9e5, 3), bytes.fromhex('f6c103'))            # testb $0x3
        self.assertEqual(ev.elf_bytes(data, 0xfdce, 6), bytes.fromhex('83f9140f8242'))      # cmpl $0x14; jb
        self.assertEqual(ev.elf_bytes(data, 0x7330, 2), b'\x6a\x08')                       # pushq $0x8 (to rsp+0x100)
        self.assertEqual(ev.elf_bytes(data, 0x733d, 7), bytes.fromhex('89842400010000'))    # movl %eax, 0x100(%rsp)


if __name__ == '__main__':
    unittest.main()
