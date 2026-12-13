"""Blood & gore: the mode switch, the four game fields, the tracked table, the clear pass and the ped scan of
fun_bloodgore.c (host).

v0.6 source pinned here: leonida06-menu.elf, .text 0x34924..0x35110 inside FUN_00130dca (the only reader of menu
global 0x155cb4) plus the helpers it calls: FUN_0015c049, FUN_0015c0bb, FUN_0015c1d8, FUN_0016cac7 and FUN_0016cb0b.
Handler addresses are the runtime values (v0.6 image offset + 0x400000); game fields, pointer reads and naked calls
carry no bias. Every address the module defines is read back from the v0.6 binary in the last two tests."""
import ctypes as C
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
# v06_evidence.py staat naast dit bestand; zonder deze regel loopt de test alleen groen als een andere test de map
# al op sys.path zette.
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

GET_FLAG = 0x703d8f0     # tsv GET_PED_CONFIG_FLAG, v0.6 0x350c8, 3 slots {ped, flag}
SET_FLAG = 0x703ee80     # tsv SET_PED_CONFIG_FLAG, v0.6 0x6cb7f, 4 slots {ped, flag, BOOL}
CLEAR = 0x7043c40        # hash _0x5A5BA7E8701DD98A, v0.6 0x34b87, 2 slots {ped}
SET = 0x7055e90          # hash _0x1033B5D5ADC38651, v0.6 0x34bca, 4 slots {ped, 0x11, 0.0}
GORE = 0x6f4f920         # hash _0x0C1416C020317316, v0.6 0x3505c, 2 slots {ped}
FROM_HANDLE = 0xaccc70   # game Entity -> object, v0.6 0x5bae8
TO_HANDLE = 0xc962f0     # game object -> Entity, v0.6 0x5c0ef / 0x5c14c
PED_BY_ID = 0x4226d0     # game ped id -> object, v0.6 0x5c065
PED_LIVE = 0x897140      # game ped id -> object, v0.6 0x5c09c
CONFIG_FLAGS = (39, 245, 246)   # .rodata 0xfbcf4
REJECTED_WORD = (1 << 47) - (1 << 16)   # 0x5c086: the first word the wrap test of FUN_0015c049 rejects

PX, PY, PZ = 10.0, 20.0, 30.0
LOCAL = 16              # the player's own ped object lives beside the pool


def f32(word):
    return struct.unpack('<f', struct.pack('<I', word & 0xFFFFFFFF))[0]


def u32(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


NO_BLOOD = f32(0x3c23d70a)      # .rodata 0xd47dc: the No blood target, 0.01f


STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "fun_menu.h"
#include "fun_bloodgore.h"

int32_t g_frame;
int32_t g_funBloodGore;

#define N 17
typedef struct { uint32_t w[0x100 / 4]; } Ped;
typedef struct { uint64_t entries; uint32_t stride, count; uint64_t r[2]; uint64_t flags; } Pool;

static _Alignas(32) Ped g_peds[N];
static _Alignas(8) Pool g_pool;
static _Alignas(8) uint32_t g_slots[600];
static _Alignas(8) uint8_t g_states[0x2000];
static _Alignas(8) Pool g_room_a, g_room_b;
static int g_has_player, g_pool_on, g_local_on, g_states_on, g_room_on;
static uintptr_t g_local_ptr;
static FxEntity g_player = {{0x1111, 0x2222}};
static FxVec3 g_pos = {10.0f, 20.0f, 30.0f};
static int g_live[N], g_known[N], g_has_handle[N], g_create_fail[N];
static uint32_t g_flagbits[N];   /* scripted GET_PED_CONFIG_FLAG answers: bit t answers flag index t */
/* the four game fields */
static float g_f0, g_f1;
static uint8_t g_b0, g_b1;
static int g_w16, g_w32;

typedef struct { uint64_t kind, handler, args[12]; int slots; } Rec;
static Rec g_rec[512];
static int g_rec_n;

void stub_reset(void)
{
	g_has_player = g_pool_on = g_states_on = g_room_on = g_local_on = 0;
	memset(g_peds, 0, sizeof g_peds); memset(g_slots, 0, sizeof g_slots); memset(g_states, 0, sizeof g_states);
	memset(&g_pool, 0, sizeof g_pool); memset(&g_room_a, 0, sizeof g_room_a); memset(&g_room_b, 0, sizeof g_room_b);
	memset(g_live, 0, sizeof g_live); memset(g_known, 0, sizeof g_known); memset(g_create_fail, 0, sizeof g_create_fail);
	memset(g_has_handle, 0, sizeof g_has_handle); memset(g_flagbits, 0, sizeof g_flagbits);
	g_local_ptr = 0; g_rec_n = 0; g_has_player = 1; g_pool_on = 1;
	g_pos.x = 10.0f; g_pos.y = 20.0f; g_pos.z = 30.0f;
	g_f0 = 0.75f; g_f1 = 1.5f; g_b0 = 0; g_b1 = 1; g_w16 = g_w32 = 0;
}
void stub_clear(void) { g_rec_n = 0; }
int stub_count(void) { return g_rec_n; }
uint64_t stub_kind(int n) { return g_rec[n].kind; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }
int stub_slots(int n) { return g_rec[n].slots; }

/* the game globals and fields the module reads by address are scripted; everything else is real memory */
static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static int special(uintptr_t a, uint64_t* v)
{
	if (a == 0xe0dbcb0u) { *v = g_local_on ? g_local_ptr : 0; return 1; }
	if (a == 0xb4f6398u) { *v = g_states_on ? (uintptr_t)g_states : 0; return 1; }
	if (a == 0xe0ece80u) { *v = g_pool_on ? (uintptr_t)&g_pool : 0; return 1; }
	if (a == 0xeb58108u) { *v = g_room_on ? (uintptr_t)&g_room_a : 0; return 1; }
	if (a == 0xea3a6c0u) { *v = g_room_on ? (uintptr_t)&g_room_b : 0; return 1; }
	return 0;
}
uint32_t fx_read32(uintptr_t a)
{
	uint64_t v;
	if (special(a, &v)) return (uint32_t)v;
	if (a == 0xdb733f4u) return bits(g_f0);
	if (a == 0xd1c6644u) return bits(g_f1);
	if (a == 0xdb733f8u) return (uint32_t)g_b0 | ((uint32_t)g_b1 << 8);
	if (a == 0xdb733f9u) return (uint32_t)g_b1;   /* the dword that starts at the second byte field */
	return *(uint32_t*)a;
}
uint64_t fx_read64(uintptr_t a) { uint64_t v; return special(a, &v) ? v : *(uint64_t*)a; }
void fx_write16(uintptr_t a, uint16_t value)
{
	++g_w16;
	if (a == 0xdb733f8u) { g_b0 = (uint8_t)value; g_b1 = (uint8_t)(value >> 8); }
}
void fx_write32(uintptr_t a, uint32_t value)
{
	++g_w32;
	if (a == 0xdb733f4u) memcpy(&g_f0, &value, 4);
	if (a == 0xd1c6644u) memcpy(&g_f1, &value, 4);
}
float stub_f0(void) { return g_f0; }
float stub_f1(void) { return g_f1; }
int stub_b0(void) { return g_b0; }
int stub_b1(void) { return g_b1; }
void stub_set_fields(float f0, float f1, int b0, int b1) { g_f0 = f0; g_f1 = f1; g_b0 = (uint8_t)b0; g_b1 = (uint8_t)b1; }
int stub_writes16(void) { return g_w16; }
int stub_writes32(void) { return g_w32; }

static int idx_of(uintptr_t p)
{
	for (int i = 0; i < N - 1; ++i)
		if (p == (uintptr_t)&g_peds[i]) return i;
	return p == (uintptr_t)&g_peds[N - 1] ? N - 1 : -1;
}

/* a living ped in pool slot `slot` (the player's own object when slot == 16), `d` metres from the player */
void stub_ped(int slot, float dx, float dy, float dz)
{
	Ped* p = &g_peds[slot];
	memset(p, 0, sizeof *p);
	p->w[0x9c / 4] = 0x300u + (uint32_t)slot;    /* ped id */
	p->w[0x30 / 4] = 3;                          /* a ped */
	*(uint64_t*)&p->w[0x20 / 4] = 0x20000u;      /* archetype pointer */
	*(uint64_t*)&p->w[0x38 / 4] = 0x20000u;      /* the pointer-like word of FUN_0015c049 */
	*(float*)&p->w[0x70 / 4] = g_pos.x + dx;
	*(float*)&p->w[0x74 / 4] = g_pos.y + dy;
	*(float*)&p->w[0x78 / 4] = g_pos.z + dz;
	g_live[slot] = g_known[slot] = g_has_handle[slot] = 1;
	if (slot != N - 1) {
		g_slots[slot] = 0xffffffffu;             /* live in the pool */
		g_pool.entries = (uintptr_t)g_peds;
		g_pool.stride = sizeof(Ped);
		g_pool.count = 600;
		g_pool.flags = (uintptr_t)g_slots;
	}
}
void stub_local(int on) { g_local_on = on; g_local_ptr = on ? (uintptr_t)&g_peds[N - 1] : 0; }
void stub_type(int slot, uint32_t t) { g_peds[slot].w[0x30 / 4] = t; }
void stub_live(int slot, int on) { g_live[slot] = on; }
void stub_known(int slot, int on) { g_known[slot] = on; }
void stub_handle(int slot, int on) { g_has_handle[slot] = on; }
void stub_create_fail(int slot, int on) { g_create_fail[slot] = on; }   /* creation (flag 1) gives no handle */
/* the pool object of slot 599, the last one the scan visits, is ped object `who` */
void stub_far_ped(int who)
{
	g_slots[599] = 0xffffffffu;
	g_pool.entries = (uintptr_t)&g_peds[who] - (uintptr_t)sizeof(Ped) * 599u;
	g_pool.stride = sizeof(Ped); g_pool.count = 600; g_pool.flags = (uintptr_t)g_slots;
}
void stub_ptr38(int slot, uint64_t v) { *(uint64_t*)&g_peds[slot].w[0x38 / 4] = v; }
void stub_flagbits(int slot, uint32_t bits) { g_flagbits[slot] = bits; }
void stub_archetype(int slot, int on) { *(uint64_t*)&g_peds[slot].w[0x20 / 4] = on ? 0x20000u : 0u; }
/* the state byte of the ped in slot `slot`: 5 and 6 are dead or dying */
void stub_state(int slot, uint8_t v) { g_states_on = 1; g_states[0x300u + (uint32_t)slot] = v; }
void stub_player(int on) { g_has_player = on; }
void stub_pool(int on) { g_pool_on = on; }
void stub_states(int on) { g_states_on = on; }
/* FUN_0015c1d8: 0x200 + used < count in both pools */
void stub_room(int on, uint32_t usedA, uint32_t countA, uint32_t usedB, uint32_t countB)
{
	g_room_on = on;
	g_room_a.count = countA; g_room_a.r[0] = usedA;   /* +0x10 */
	g_room_b.count = countB; g_room_b.r[0] = usedB;
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 1; r->handler = fn; r->slots = n;
	for (int i = 0; i < n && i < 12; ++i) r->args[i] = args[i];
	if (fn == 0xc962f0u) {                         /* object -> Entity: (object, out, flag) */
		int i = idx_of((uintptr_t)args[0]);
		uint64_t* out = (uint64_t*)args[1];
		out[0] = out[1] = 0;
		if (i >= 0 && (args[2] != 0 || g_has_handle[i]) && !(args[2] != 0 && g_create_fail[i])) {
			g_has_handle[i] = 1;
			out[0] = 0x1000u + (uint32_t)i; out[1] = 0x2000u + (uint32_t)i;
		}
		return 0;
	}
	if (fn == 0xaccc70u) {                         /* Entity -> object */
		FxEntity e = *(FxEntity*)args[0];
		for (int i = 0; i < N; ++i)
			if (e.slot[0] == 0x1000u + (uint32_t)i && e.slot[1] == 0x2000u + (uint32_t)i)
				return g_has_handle[i] ? (uintptr_t)&g_peds[i] : 0;
		return 0;
	}
	if (fn == 0x4226d0u || fn == 0x897140u) {      /* ped id -> object */
		uint32_t i = (uint32_t)args[0] - 0x300u;
		int ok = fn == 0x4226d0u ? (i < N && g_known[i]) : (i < N && g_live[i]);
		return ok ? (uintptr_t)&g_peds[i] : 0;
	}
	return 0;
}
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 0; r->handler = handler; r->slots = slots;
	for (int i = 0; i < slots && i < 12; ++i) r->args[i] = args ? args[i] : 0;
	if (out) for (int i = 0; i < 4; ++i) out[i] = 0;   /* most calls of this row pass no result buffer */
	if (handler == 0x703d8f0u) {                   /* GET_PED_CONFIG_FLAG: the scripted answer of that flag */
		uint32_t i = (uint32_t)args[0] - 0x1000u;
		int t = -1;
		for (int k = 0; k < 3; ++k) if (args[2] == (uint64_t)(uint32_t[3]){39u, 245u, 246u}[k]) t = k;
		if (out) out[0] = (i < N && t >= 0) ? (g_flagbits[i] >> t) & 1u : 0;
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
    lib = pathlib.Path(tmp) / 'bloodgore.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DFUN_BLOODGORE_TEST',
                        str(SRC / 'fun_bloodgore.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class BloodGore(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        lib = cls.lib
        lib.fun_bloodgore_tick.restype = None
        lib.stub_ped.argtypes = [C.c_int, C.c_float, C.c_float, C.c_float]
        for name in ('stub_kind', 'stub_handler', 'stub_arg'):
            getattr(lib, name).restype = C.c_uint64
        lib.stub_arg.argtypes = [C.c_int, C.c_int]
        lib.stub_kind.argtypes = [C.c_int]
        lib.stub_handler.argtypes = [C.c_int]
        lib.stub_count.restype = C.c_int
        lib.stub_slots.restype = C.c_int
        lib.stub_slots.argtypes = [C.c_int]
        lib.stub_f0.restype = C.c_float
        lib.stub_f1.restype = C.c_float
        lib.stub_b0.restype = C.c_int
        lib.stub_b1.restype = C.c_int
        lib.stub_set_fields.argtypes = [C.c_float, C.c_float, C.c_int, C.c_int]
        lib.stub_writes16.restype = C.c_int
        lib.stub_writes32.restype = C.c_int
        lib.stub_ptr38.argtypes = [C.c_int, C.c_uint64]
        lib.fun_bloodgore_applied.restype = C.c_int32
        lib.fun_bloodgore_tracked.restype = C.c_int32

    def setUp(self):
        lib = self.lib
        lib.stub_reset()
        lib.fun_bloodgore_reset()
        C.c_int.in_dll(lib, 'g_frame').value = 0
        C.c_int.in_dll(lib, 'g_funBloodGore').value = 0

    def choose(self, mode):
        C.c_int.in_dll(self.lib, 'g_funBloodGore').value = mode

    def tick(self, frame):
        self.lib.stub_clear()
        C.c_int.in_dll(self.lib, 'g_frame').value = frame
        self.lib.fun_bloodgore_tick()

    def calls(self):
        lib = self.lib
        out = []
        for i in range(lib.stub_count()):
            slots = lib.stub_slots(i)
            args = [lib.stub_arg(i, k) for k in range(slots)]
            out.append(('native' if lib.stub_kind(i) == 0 else 'call', lib.stub_handler(i), args))
        return out

    def natives(self):
        return [c for c in self.calls() if c[0] == 'native']

    def fields(self):
        return (self.lib.stub_f0(), self.lib.stub_f1(), self.lib.stub_b0(), self.lib.stub_b1())

    def test_game_makes_no_calls_and_no_writes(self):
        self.lib.stub_ped(3, 20.0, 0.0, 0.0)
        self.lib.stub_local(1)
        self.tick(4000)                                   # 0x349cd: mode 0 ends before any field or ped work
        self.tick(4004)
        self.assertEqual(self.calls(), [])
        self.assertEqual((self.lib.stub_writes16(), self.lib.stub_writes32()), (0, 0))
        self.assertEqual(self.fields(), (0.75, 1.5, 0, 1))

    def test_no_blood_sets_the_four_fields_once_and_saves_the_old_ones(self):
        self.choose(1)
        self.tick(1)                                      # not a scan frame: only the field block runs
        self.assertEqual(self.fields(), (NO_BLOOD, NO_BLOOD, 1, 1))  # .rodata 0xd47d8: 0.01f, bytes = 1
        self.assertEqual((self.lib.stub_writes32(), self.lib.stub_writes16()), (2, 1))
        self.assertEqual(self.calls(), [])
        self.tick(2)                                      # equal now (0x349f1..0x34a25): no second write
        self.assertEqual((self.lib.stub_writes32(), self.lib.stub_writes16()), (2, 1))
        self.assertEqual(self.lib.fun_bloodgore_applied(), 1)

    def test_extra_gore_sets_the_four_fields_to_two_and_zero(self):
        self.choose(2)
        self.tick(1)
        self.assertEqual(self.fields(), (2.0, 2.0, 0, 0))
        self.assertEqual((self.lib.stub_writes32(), self.lib.stub_writes16()), (2, 1))

    def test_a_field_drift_is_corrected_and_overwrites_the_saved_copy(self):
        self.choose(1)
        self.tick(1)
        self.lib.stub_set_fields(NO_BLOOD, 5.0, 1, 1)         # one float drifted
        self.tick(2)
        self.assertEqual(self.fields(), (NO_BLOOD, NO_BLOOD, 1, 1))
        self.lib.stub_set_fields(NO_BLOOD, NO_BLOOD, 1, 0)        # 0x34a1c: the two bytes must also match each other
        self.tick(3)
        self.assertEqual(self.fields(), (NO_BLOOD, NO_BLOOD, 1, 1))
        self.assertEqual(self.lib.stub_writes32(), 6)

    def test_back_to_game_restores_the_saved_fields(self):
        self.choose(2)
        self.tick(1)
        self.choose(0)
        self.tick(2)                                      # 0x3494f..0x34986
        self.assertEqual(self.fields(), (0.75, 1.5, 0, 1))
        self.assertEqual(self.calls(), [])

    def test_the_scan_runs_every_fourth_frame_only(self):
        self.choose(1)
        self.lib.stub_ped(LOCAL, 0.0, 0.0, 0.0)
        self.lib.stub_local(1)
        self.tick(1)
        self.assertEqual(self.natives(), [])              # frame 1: table work only, nothing tracked yet
        self.tick(2)
        self.assertEqual(self.natives(), [])
        self.tick(4)                                      # frame & 3 == 0 (0x34bdc)
        self.assertNotEqual(self.natives(), [])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)

    def test_scan_entry_0_is_the_player_and_it_is_tracked_with_its_flags(self):
        self.choose(1)
        self.lib.stub_ped(LOCAL, 0.0, 0.0, 0.0)
        self.lib.stub_local(1)
        self.lib.stub_flagbits(LOCAL, 0b101)              # flag 39 set, 245 clear, 246 set
        self.tick(4)
        calls = self.calls()
        # 0x35084..0x35107: three GET_PED_CONFIG_FLAG, then FUN_0016cb0b(slot, 1): three SET with 1
        kinds = [(c[0], c[1]) for c in calls if c[0] == 'native']
        self.assertEqual(kinds, [('native', GET_FLAG)] * 3 + [('native', SET_FLAG)] * 3)
        gets = [c for c in calls if c[1] == GET_FLAG]
        sets = [c for c in calls if c[1] == SET_FLAG]
        self.assertEqual([c[2][2] for c in gets], list(CONFIG_FLAGS))
        self.assertEqual([c[2][2] for c in sets], list(CONFIG_FLAGS))
        self.assertEqual([c[2][3] for c in sets], [1, 1, 1])
        self.assertEqual(gets[0][2][:2], [0x1000 + LOCAL, 0x2000 + LOCAL])
        # every call carries the player's handle, and FUN_0015c0bb looked it up with flag 0
        self.assertEqual([c[2][2] for c in calls if c[1] == TO_HANDLE], [0])

    def test_the_same_flags_come_back_when_the_mode_leaves(self):
        self.choose(1)
        self.lib.stub_ped(LOCAL, 0.0, 0.0, 0.0)
        self.lib.stub_local(1)
        self.lib.stub_flagbits(LOCAL, 0b101)
        self.tick(4)
        self.choose(0)
        self.tick(5)                                      # 0x34996..0x349c1: FUN_0016cb0b(i, 0)
        self.assertEqual([(c[1], c[2][2], c[2][3]) for c in self.natives()],
                         [(SET_FLAG, 39, 1), (SET_FLAG, 245, 0), (SET_FLAG, 246, 1)])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)
        self.assertEqual(self.fields(), (0.75, 1.5, 0, 1))

    def test_nearby_peds_are_tracked_one_per_scan_within_30_metres(self):
        self.choose(1)
        self.lib.stub_ped(2, 10.0, 10.0, 10.0)            # 17.3 m: inside
        self.lib.stub_ped(3, 30.0, 0.0, 0.0)              # exactly 30 m: inside (ja skips only above)
        self.lib.stub_ped(4, 30.05, 0.0, 0.0)             # just outside
        self.lib.stub_ped(5, 0.0, 20.0, 23.0)             # 30.48 m in 3D: outside
        self.assertEqual(self.lib.stub_count(), 0)
        self.tick(4)                                      # one handle per scan (0x34be8)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)
        self.tick(8)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 2)
        self.tick(12)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 2)   # slots 4 and 5 stay out
        self.assertEqual(self.lib.stub_writes32(), 2)

    def test_scan_skips_non_peds_the_dead_and_only_tracks_the_player_once(self):
        self.choose(1)
        self.lib.stub_ped(1, 5.0, 0.0, 0.0)
        self.lib.stub_type(1, 2)                          # +0x30 != 3 (0x34ce5)
        self.lib.stub_ped(2, 5.0, 0.0, 0.0)
        self.lib.stub_live(2, 0)                          # FUN_0015c049: game 0x897140 answers 0
        self.lib.stub_ped(3, 5.0, 0.0, 0.0)
        self.lib.stub_known(3, 0)                         # FUN_0015c049: game 0x4226d0 answers 0
        self.lib.stub_ped(4, 5.0, 0.0, 0.0)
        self.lib.stub_ptr38(4, 0x20004)                   # FUN_0015c049: word +0x38 not 8-byte aligned
        self.lib.stub_ped(5, 5.0, 0.0, 0.0)
        self.lib.stub_ptr38(5, REJECTED_WORD)             # FUN_0015c049: (word + bias) wraps below the bias
        self.lib.stub_ped(7, 5.0, 0.0, 0.0)
        self.lib.stub_local(1)                            # the player's own ped object is pool slot 7
        self.tick(4)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)   # index 0: the player itself (0x34cba)
        gets = [c for c in self.natives() if c[1] == GET_FLAG]
        self.assertEqual([c[2][:2] for c in gets], [[0x1007, 0x2007]] * 3)
        self.tick(8)                                      # index 8 is the same object: skipped (0x34cef)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)
        self.assertEqual(len([c for c in self.natives() if c[1] == GET_FLAG]), 0)

    def test_a_zero_word_at_0x38_passes_the_live_test(self):
        """0x5c074..0x5c098 is a wrap test with no lower bound: only alignment and the top of the lower half."""
        self.choose(1)
        self.lib.stub_ped(2, 5.0, 0.0, 0.0)
        self.lib.stub_ptr38(2, 0)
        self.lib.stub_ped(3, 5.0, 0.0, 0.0)
        self.lib.stub_ptr38(3, REJECTED_WORD - 8)           # one step below the rejected region
        self.tick(4)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)
        self.tick(8)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 2)

    def test_clear_pass_clears_a_tracked_ped_in_reach(self):
        self.choose(1)
        self.lib.stub_ped(LOCAL, 0.0, 0.0, 0.0)
        self.lib.stub_local(1)
        self.tick(4)
        self.tick(5)                                      # 0x34b87, 0x34bca
        self.assertEqual(self.natives(), [
            ('native', CLEAR, [0x1000 + LOCAL, 0x2000 + LOCAL]),
            ('native', SET, [0x1000 + LOCAL, 0x2000 + LOCAL, 0x11, u32(0.0)]),
        ])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)
        self.assertEqual(self.calls()[0][0], 'call')      # FUN_0016cac7 first: Entity -> object

    def test_clear_pass_drops_a_ped_beyond_45_metres_with_its_flags_restored(self):
        self.choose(1)
        self.lib.stub_ped(2, 0.0, 0.0, 0.0)
        self.lib.stub_flagbits(2, 0b011)
        self.tick(4)
        self.lib.stub_ped(2, 45.0, 0.0, 0.0)              # exactly 45 m horizontal: still cleared (jbe)
        self.tick(5)
        self.assertEqual([c[1] for c in self.natives()], [CLEAR, SET])
        self.lib.stub_ped(2, 45.5, 0.0, 0.0)
        self.tick(6)                                      # 0x34b63..0x34b6f: give back, then drop
        self.assertEqual([(c[1], c[2][2], c[2][3]) for c in self.natives()],
                         [(SET_FLAG, 39, 1), (SET_FLAG, 245, 1), (SET_FLAG, 246, 0)])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)
        self.assertEqual(self.lib.stub_writes32(), 2)     # the fields were not touched again

    def test_clear_pass_drops_a_vanished_ped_without_any_call(self):
        self.choose(1)
        self.lib.stub_ped(2, 0.0, 0.0, 0.0)
        self.tick(4)
        self.lib.stub_live(2, 0)                          # the object is still there: FUN_0016cac7 says valid
        self.tick(5)
        self.assertEqual([c[1] for c in self.natives()], [CLEAR, SET])
        self.lib.stub_handle(2, 0)                        # the handle no longer resolves: FUN_0015bae8 answers 0
        self.tick(6)                                      # 0x34b1e -> 0x34b6f
        self.assertEqual(self.natives(), [])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)

    def test_clear_pass_budget_is_four_per_tick(self):
        self.choose(1)
        for slot in range(1, 6):
            self.lib.stub_ped(slot, float(slot), 0.0, 0.0)
        for frame in (4, 8, 12, 16, 20):                  # five scans: five tracked peds
            self.tick(frame)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 5)
        self.tick(21)
        first = [c[2][0] for c in self.natives() if c[1] == CLEAR]   # the pass also ran on the scan frames
        self.assertEqual(len(first), 4)
        self.assertEqual(sorted(first), sorted(set(first)))
        left = [h for h in range(0x1001, 0x1006) if h not in first]
        self.assertEqual(len(left), 1)
        self.tick(22)                                     # the cursor continues with the one left over, then wraps
        second = [c[2][0] for c in self.natives() if c[1] == CLEAR]
        self.assertEqual((len(second), second[0]), (4, left[0]))
        for slot in range(6, 12):                         # eleven peds in reach: still only four per tick
            self.lib.stub_ped(slot, float(slot), 0.0, 0.0)
        for frame in range(24, 24 + 4 * 6, 4):
            self.tick(frame)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 11)
        self.tick(52)
        self.assertEqual(len([c for c in self.natives() if c[1] == CLEAR]), 4)   # 0x34ac5: budget 4

    def test_a_tracked_ped_is_not_registered_twice(self):
        self.choose(1)
        self.lib.stub_ped(2, 5.0, 0.0, 0.0)
        self.lib.stub_ped(3, 5.0, 0.0, 0.0)
        self.tick(4)
        self.tick(8)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 2)
        self.tick(12)                                     # 0x34dab..: both ids are in the table
        self.tick(16)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 2)

    def test_a_ped_without_a_handle_gets_one_while_there_is_budget_and_room(self):
        self.choose(1)
        self.lib.stub_ped(2, 5.0, 0.0, 0.0)
        self.lib.stub_handle(2, 0)
        self.lib.stub_room(1, 100, 0x1000, 100, 0x1000)   # 0x200 + 100 < 0x1000 twice
        self.tick(4)                                      # lookup with 0, then creation with 1 (0x5c138..0x5c14c)
        self.assertEqual([c[2][2] for c in self.calls() if c[1] == TO_HANDLE], [0, 1])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)

    def test_no_handle_creation_without_room_or_budget_or_for_an_unknown_ped(self):
        self.choose(1)
        self.lib.stub_ped(2, 5.0, 0.0, 0.0)
        self.lib.stub_handle(2, 0)
        self.lib.stub_room(1, 0xE00, 0x1000, 100, 0x1000)  # 0x200 + 0xe00 == count: full
        self.tick(4)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)
        self.assertEqual([c[2][2] for c in self.calls() if c[1] == TO_HANDLE], [0])
        self.lib.stub_room(1, 100, 0x1000, 100, 0x1000)
        self.lib.stub_known(2, 0)                         # 0x5c11e..0x5c136: game 0x4226d0 says not a ped
        self.tick(8)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)
        self.lib.stub_known(2, 1)
        self.lib.stub_ped(3, 5.0, 0.0, 0.0)
        self.lib.stub_handle(3, 0)
        self.tick(12)                                     # budget 1: the first creation uses it (0x34e0f)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)
        self.tick(16)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 2)

    def test_keep_radius_is_45_metres_sharp(self):
        self.choose(1)
        self.lib.stub_ped(2, 0.0, 0.0, 0.0)
        self.tick(4)
        self.lib.stub_ped(2, 45.01, 0.0, 0.0)             # squared 2025.9: between .rodata 0xd3688 and 2026
        self.tick(5)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)   # out of reach: given back and dropped
        self.assertEqual([c[1] for c in self.natives() if c[1] == CLEAR], [])

    def test_scan_radius_is_30_metres_sharp(self):
        self.choose(1)
        self.lib.stub_ped(2, 30.01, 0.0, 0.0)             # squared 900.6: between 900 (.rodata 0xd4d9c) and 901
        self.tick(4)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)
        self.lib.stub_ped(3, 39.95, 0.0, 0.0)             # squared 1596: inside the Extra gore radius
        self.choose(2)
        self.lib.stub_state(3, 6)
        self.lib.stub_state(2, 5)
        self.tick(8)                                      # both dead peds are inside the 40 m radius (1600)
        self.assertEqual([c[2][:2] for c in self.natives() if c[1] == GORE], [[0x1002, 0x2002]])
        self.tick(12)
        self.assertEqual([c[2][:2] for c in self.natives() if c[1] == GORE], [[0x1003, 0x2003]])

    def test_a_creation_that_gives_no_handle_ends_the_scan(self):
        self.choose(1)
        self.lib.stub_ped(2, 5.0, 0.0, 0.0)
        self.lib.stub_handle(2, 0)
        self.lib.stub_create_fail(2, 1)
        self.lib.stub_ped(3, 5.0, 0.0, 0.0)
        self.lib.stub_room(1, 100, 0x1000, 100, 0x1000)
        self.tick(4)                                      # 0x5c14e..0x5c15b: the new handle is still empty
        self.assertEqual([c[2][2] for c in self.calls() if c[1] == TO_HANDLE], [0, 1])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)   # not registered with an empty handle

    def test_the_last_pool_slot_is_visited(self):
        self.choose(1)
        self.lib.stub_ped(4, 5.0, 0.0, 0.0)
        self.lib.stub_far_ped(4)                          # slot 599 = scan index 0x258, the last of 0x259 iterations
        self.tick(4)
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 1)
        self.assertEqual([c[2][:2] for c in self.natives() if c[1] == GET_FLAG], [[0x1004, 0x2004]] * 3)

    def test_no_room_pools_means_no_creation(self):
        self.choose(1)
        self.lib.stub_ped(2, 5.0, 0.0, 0.0)
        self.lib.stub_handle(2, 0)
        self.tick(4)                                      # FUN_0015c1d8: a missing pool answers 0
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)

    def test_extra_gore_calls_blood_once_per_dead_ped_within_40_metres(self):
        self.choose(2)
        self.lib.stub_ped(1, 30.0, 0.0, 0.0)
        self.lib.stub_state(1, 5)                         # dead
        self.lib.stub_ped(2, 30.0, 0.0, 0.0)
        self.lib.stub_state(2, 6)                         # dying
        self.lib.stub_ped(3, 30.0, 0.0, 0.0)
        self.lib.stub_state(3, 4)                         # alive: not a candidate
        self.lib.stub_ped(4, 40.0, 0.0, 0.0)
        self.lib.stub_state(4, 5)                         # exactly 40 m: inside
        self.lib.stub_ped(5, 41.0, 0.0, 0.0)
        self.lib.stub_state(5, 5)                         # outside
        self.tick(4)
        self.assertEqual(self.natives(), [('native', GORE, [0x1001, 0x2001])])
        self.tick(8)
        self.assertEqual(self.natives(), [('native', GORE, [0x1002, 0x2002])])
        self.tick(12)
        self.assertEqual(self.natives(), [('native', GORE, [0x1004, 0x2004])])
        self.tick(16)                                     # 0x34dc4..: all three are in the 64-ring
        self.assertEqual(self.natives(), [])
        self.assertEqual(self.lib.fun_bloodgore_tracked(), 0)

    def test_extra_gore_needs_the_state_table(self):
        self.choose(2)
        self.lib.stub_ped(1, 5.0, 0.0, 0.0)
        self.lib.stub_states(0)                           # 0x34d6c: no table -> no candidate
        self.tick(4)
        self.assertEqual(self.natives(), [])

    def test_unknown_choices_read_as_game(self):
        for mode in (3, -1):
            self.lib.stub_reset()
            self.lib.fun_bloodgore_reset()
            self.choose(mode)                             # 0x34927..0x3493b
            self.tick(4)
            self.assertEqual(self.calls(), [])
            self.assertEqual(self.lib.fun_bloodgore_applied(), 0)

    def test_no_player_means_no_ped_work(self):
        self.choose(1)
        self.lib.stub_ped(LOCAL, 0.0, 0.0, 0.0)
        self.lib.stub_local(1)
        self.lib.stub_player(0)
        self.tick(4)                                      # 0x31239: the ticker ends
        self.assertEqual(self.calls(), [])
        self.assertEqual(self.fields(), (NO_BLOOD, NO_BLOOD, 1, 1))

    def test_verify_tool_reports_no_mismatch(self):
        tool = REPO / 'tools' / 'v06_port.py'
        elf = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
        if not tool.exists() or not elf.exists():
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--verify', str(SRC / 'fun_bloodgore.c'),
                              '--elf', str(elf)], capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(__import__('json').loads(out.stdout)['mismatches'], [])

    def test_every_game_address_matches_the_v06_binary(self):
        import v06_evidence as ev
        if not ev.ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        data = ev.ELF.read_bytes()
        text = (SRC / 'fun_bloodgore.c').read_text()
        # 5 natives through the dispatcher (bias) and 5 pointer reads / naked calls of the shared site table
        self.assertEqual(ev.check_module(self, SRC / 'fun_bloodgore.c', data), 10)
        # naked calls of this row: the imm32 of `mov $addr, %reg` at the cited instruction (no bias)
        for name, value, site, form in (
                ('A_PED_BY_ID', 0x4226d0, 0x5c065, 'eax'), ('A_PED_LIVE', 0x897140, 0x5c09c, 'eax'),
                ('A_ROOM_A', 0xeb58108, 0x5c1de, 'edi'), ('A_ROOM_B', 0xea3a6c0, 0x5c1e8, 'edi')):
            self.assertRegex(text, r'#define\s+%s\s+0x%xu\b' % (name, value))
            self.assertEqual(ev.immediate(data, site, form), value, '%s: v0.6 .text 0x%x' % (name, site))
        # the four game fields: absolute disp32 operands (SIB 0x25, no base) at the cited instructions
        for name, value, sites in (
                ('A_FIELD_F0', 0xdb733f4, (0x34959, 0x34a27, 0x34a70)),
                ('A_FIELD_F1', 0xd1c6644, (0x3496a, 0x34a3c, 0x34a67)),
                ('A_FIELD_B0', 0xdb733f8, (0x34979, 0x34a0a, 0x34a81)),
                ('A_FIELD_B1', 0xdb733f9, (0x34986, 0x34a1c, 0x34a79))):
            self.assertRegex(text, r'#define\s+%s\s+0x%xu\b' % (name, value))
            for site in sites:
                self.assertIn(struct.pack('<I', value), ev.elf_bytes(data, site, 12),
                              '%s: disp32 %#x in the instruction at 0x%x' % (name, value, site))
        # .rodata constants
        self.assertEqual([ev.f32(0xd47d8 + 4 * i) if hasattr(ev, 'f32') else struct.unpack(
            '<f', ev.elf_bytes(data, 0xd47d8 + 4 * i, 4))[0] for i in range(2)], [2.0, f32(0x3c23d70a)])
        self.assertEqual([struct.unpack('<f', ev.elf_bytes(data, 0xd4d98 + 4 * i, 4))[0] for i in range(2)], [1600.0, 900.0])
        self.assertEqual(struct.unpack('<f', ev.elf_bytes(data, 0xd3688, 4))[0], 2025.0)
        self.assertEqual(struct.unpack('<f', ev.elf_bytes(data, 0xd3a74, 4))[0], 32.0)
        self.assertEqual(list(ev.elf_bytes(data, 0xfbcf4, 3)), list(CONFIG_FLAGS))
        # 0x34b97: the qword 0x11 of the second clear call; 0x34ac5 and 0x34be8: the two budgets
        self.assertIn(struct.pack('<I', 0x11), ev.elf_bytes(data, 0x34b97, 12))   # movq $0x11, -0x120(%rbp)
        self.assertEqual(ev.elf_bytes(data, 0x34ac5, 2), b'\x6a\x04')     # pushq $0x4
        self.assertEqual(ev.elf_bytes(data, 0x34be8, 7), bytes.fromhex('c78540ffffff01000000')[:7])
        self.assertEqual(ev.elf_bytes(data, 0x34bdc, 10), bytes.fromhex('f70562570e0003000000'))   # testl $0x3, frame(%rip)


if __name__ == '__main__':
    unittest.main()
