"""Lightning storm: the exact gate, cadence, candidate filter, placement and native lanes of fun_storm.c (host).

v0.6 source pinned here: leonida06-menu.elf, the reader of menu global 0x153648 in the big per-frame function,
.text 0x12d23 (gate), 0x12f6e (cadence) and 0x12fd0..0x133be (strike pass). Handler addresses are the runtime
values (v0.6 image offset + 0x400000); data addresses and raw functions carry no bias. Every address the module
defines is read back from the v0.6 binary in test_every_game_address_matches_the_v06_binary."""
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
# al op sys.path zette (alleen gedraaid: ModuleNotFoundError in test_every_game_address_matches_the_v06_binary)
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

SECOND_PED = 0x707c390   # hash DA47D31E9BE29968, v0.6 0x12d66, () -> Entity
FLASH = 0x6fc8ac0        # hash AEF05F7FC9624A4D (FORCE_LIGHTNING_FLASH), v0.6 0x13135, 0 slots
EXPLOSION = 0x6f54b00    # tsv ADD_OWNED_EXPLOSION, v0.6 0x13181, 9 slots
FROM_HANDLE = 0xaccc70   # game Entity -> object, v0.6 0x12d84
TO_HANDLE = 0xc962f0     # game object -> Entity, v0.6 0x5ce39
SETTINGS = 0x73a3c0      # game ped id -> settings object, v0.6 0x5bfd6
HUMAN = 0xf6a70676

PX, PY, PZ = 10.0, 20.0, 30.0
PED_Z = 7.0


def f32(word):
    return struct.unpack('<f', struct.pack('<I', word & 0xFFFFFFFF))[0]


def u32(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def xy(x, y):
    return u32(x) | (u32(y) << 32)


def due_frame(slot, last=0):
    """First frame >= last + 91 whose (frame + slot) % 7 == 0 (v0.6 0x13103)."""
    frame = last + 91
    return frame + (-(frame + slot)) % 7


STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "fun_menu.h"
#include "fun_storm.h"

int32_t g_frame;
int32_t g_funLightningStorm;

typedef struct { uint32_t w[0x100 / 4]; } Ped;
typedef struct { uint32_t w[0x268 / 4]; } Arch;
typedef struct { uint32_t w[0x1600 / 4]; } Settings;
typedef struct { uint64_t entries; uint32_t stride, count; uint64_t r[2], flags; } Pool;

static _Alignas(32) Ped g_peds[16];
static _Alignas(32) Arch g_archs[16];
static _Alignas(32) Settings g_settings[16];
static _Alignas(8) Pool g_pool;
static _Alignas(8) uint32_t g_slots[600];
static _Alignas(8) uint8_t g_states[0x2000];
static int g_has_settings[16], g_has_player, g_pool_on, g_states_on;
static uintptr_t g_local;
static FxEntity g_player = {{0x1111, 0x2222}};
static FxVec3 g_pos = {10.0f, 20.0f, 30.0f};
static uint64_t g_second[2];

typedef struct { uint64_t kind, handler, args[12]; int slots; } Rec;
static Rec g_rec[256];
static int g_rec_n;

void stub_reset(void)
{
	g_has_player = g_pool_on = g_states_on = 0;
	memset(g_peds, 0, sizeof g_peds); memset(g_archs, 0, sizeof g_archs);
	memset(g_settings, 0, sizeof g_settings); memset(g_slots, 0, sizeof g_slots);
	memset(g_states, 0, sizeof g_states); memset(g_has_settings, 0, sizeof g_has_settings);
	memset(&g_pool, 0, sizeof g_pool); g_local = 0; g_second[0] = g_second[1] = 0;
	g_rec_n = 0; g_has_player = 1; g_pool_on = 1; g_pos.x = 10.0f; g_pos.y = 20.0f; g_pos.z = 30.0f;
}
void stub_clear(void) { g_rec_n = 0; }
int stub_count(void) { return g_rec_n; }
uint64_t stub_kind(int n) { return g_rec[n].kind; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }
int stub_slots(int n) { return g_rec[n].slots; }

/* The three game globals the module reads by address are scripted; everything else is real memory. */
static int special(uintptr_t a, uint64_t* v)
{
	if (a == 0xe0ece80u) { *v = g_pool_on ? (uintptr_t)&g_pool : 0; return 1; }
	if (a == 0xe0dbcb0u) { *v = g_local; return 1; }
	if (a == 0xb4f6398u) { *v = g_states_on ? (uintptr_t)g_states : 0; return 1; }
	return 0;
}
uint32_t fx_read32(uintptr_t a) { uint64_t v; return special(a, &v) ? (uint32_t)v : *(uint32_t*)a; }
uint64_t fx_read64(uintptr_t a) { uint64_t v; return special(a, &v) ? v : *(uint64_t*)a; }

/* a living human ped in pool slot `slot`, (dx, dy) metres from the player, sector term 0. The pool maps
 * slot -> base + stride * slot, so the test arrays are indexed by slot. */
void stub_ped(int slot, float dx, float dy)
{
	Ped* p = &g_peds[slot];
	Arch* a = &g_archs[slot];
	memset(p, 0, sizeof *p); memset(a, 0, sizeof *a);
	*(uint64_t*)&p->w[0] = ((uint64_t)0x2000u + (uint32_t)slot) << 32 | (0x1000u + (uint32_t)slot); /* handle key */
	p->w[0x9c / 4] = 0x300u + (uint32_t)slot; /* ped id */
	p->w[0x30 / 4] = 3;                      /* ped */
	*(uint64_t*)&p->w[0x20 / 4] = (uintptr_t)a;
	a->w[0x264 / 4] = 0xf6a70676u;           /* human */
	*(float*)&p->w[0x70 / 4] = g_pos.x + dx;
	*(float*)&p->w[0x74 / 4] = g_pos.y + dy;
	*(float*)&p->w[0x78 / 4] = 7.0f;
	g_slots[slot] = 0xffffffffu;             /* live */
	g_pool.entries = (uintptr_t)g_peds;
	g_pool.stride = sizeof(Ped);
	g_pool.count = 600;
	g_pool.flags = (uintptr_t)g_slots;
}
void stub_ped_type(int i, uint32_t t) { g_peds[i].w[0x30 / 4] = t; }
void stub_ped_arch(int i, int on) { *(uint64_t*)&g_peds[i].w[0x20 / 4] = on ? (uintptr_t)&g_archs[i] : 0; }
void stub_ped_human(int i, int on) { g_archs[i].w[0x264 / 4] = on ? 0xf6a70676u : 1u; }
void stub_ped_e8(int i, uint32_t v) { g_peds[i].w[0xe8 / 4] = v; }
void stub_ped_cells(int i, int cx, int cy)
{
	((int16_t*)&g_peds[i].w[0x7c / 4])[0] = (int16_t)cx;   /* +0x7c */
	((int16_t*)&g_peds[i].w[0x7c / 4])[1] = (int16_t)cy;   /* +0x7e */
}
/* the state byte of ped i: 5 and 6 are the dead states the ESP hides */
void stub_state(int i, uint8_t v) { g_states_on = 1; g_states[0x300u + (uint32_t)i] = v; }
/* FUN_0015bfc3: all three config flags (138, 143, 154) sit in the word at settings + 0x15c8 + 16 */
void stub_settings(int i, uint32_t word4) { g_has_settings[i] = 1; g_settings[i].w[(0x15c8u + 16u) / 4] = word4; }
void stub_local(int i) { g_local = i < 0 ? 0 : (uintptr_t)&g_peds[i]; }
void stub_second(int i) { g_second[0] = i < 0 ? 0 : g_peds[i].w[0]; g_second[1] = i < 0 ? 0 : g_peds[i].w[1]; }
void stub_player(int on) { g_has_player = on; }
void stub_pool(int on) { g_pool_on = on; }

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 1; r->handler = fn; r->slots = n;
	for (int i = 0; i < n && i < 12; ++i) r->args[i] = args[i];
	if (fn == 0xaccc70u) {
		FxEntity e = *(FxEntity*)args[0];
		for (int i = 0; i < 16; ++i)
			if (e.slot[0] == 0x1000u + (uint32_t)i && e.slot[1] == 0x2000u + (uint32_t)i) return (uintptr_t)&g_peds[i];
		return 0;
	}
	if (fn == 0xc962f0u) {
		Ped* p = (Ped*)args[0];
		((uint64_t*)args[1])[0] = p->w[0];
		((uint64_t*)args[1])[1] = p->w[1];
	}
	if (fn == 0x73a3c0u) {
		uint32_t i = (uint32_t)args[0] - 0x300u;
		return i < 16u && g_has_settings[i] ? (uintptr_t)&g_settings[i] : 0;
	}
	return 0;
}
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++];
	r->kind = 0; r->handler = handler; r->slots = slots;
	for (int i = 0; i < slots && i < 12; ++i) r->args[i] = args ? args[i] : 0;
	for (int i = 0; i < 4; ++i) out[i] = 0;
	if (handler == 0x707c390u) { out[0] = g_second[0]; out[1] = g_second[1]; }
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
    lib = pathlib.Path(tmp) / 'storm.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DFUN_STORM_TEST',
                        str(SRC / 'fun_storm.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Storm(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.lib.fun_storm_tick.restype = None
        cls.lib.stub_ped.argtypes = [C.c_int, C.c_float, C.c_float]
        for name in ('stub_kind', 'stub_handler', 'stub_arg'):
            getattr(cls.lib, name).restype = C.c_uint64
        cls.lib.stub_arg.argtypes = [C.c_int, C.c_int]
        cls.lib.stub_kind.argtypes = [C.c_int]
        cls.lib.stub_handler.argtypes = [C.c_int]
        cls.lib.stub_count.restype = C.c_int
        cls.lib.stub_slots.restype = C.c_int
        cls.lib.stub_slots.argtypes = [C.c_int]
        cls.lib.fun_storm_strikes.restype = C.c_int32

    def setUp(self):
        lib = self.lib
        lib.stub_reset()
        lib.fun_storm_reset()
        C.c_int.in_dll(lib, 'g_frame').value = 0
        C.c_int.in_dll(lib, 'g_funLightningStorm').value = 1

    def tick(self, frame):
        self.lib.stub_clear()
        C.c_int.in_dll(self.lib, 'g_frame').value = frame
        self.lib.fun_storm_tick()

    def calls(self):
        lib = self.lib
        n = lib.stub_count()
        out = []
        for i in range(n):
            slots = lib.stub_slots(i)
            args = [lib.stub_arg(i, k) for k in range(slots)]
            out.append(('native' if lib.stub_kind(i) == 0 else 'call', lib.stub_handler(i), args))
        return out

    def strikes(self):
        return [c for c in self.calls() if c[1] == EXPLOSION]

    def test_off_and_a_missing_player_make_no_calls(self):
        C.c_int.in_dll(self.lib, 'g_funLightningStorm').value = 0
        self.lib.stub_ped(3, 20.0, 0.0)
        self.tick(5000)                                   # 0x12d23: the toggle gates the whole block
        self.assertEqual(self.calls(), [])
        C.c_int.in_dll(self.lib, 'g_funLightningStorm').value = 1
        self.lib.stub_player(0)
        self.tick(5000)                                   # 0x12d48: FUN_0015c598 == 0 skips it
        self.assertEqual(self.calls(), [])

    def test_absent_pool_makes_no_calls(self):
        self.lib.stub_ped(3, 20.0, 0.0)
        self.lib.stub_pool(0)
        self.tick(due_frame(3))
        self.assertEqual(self.calls(), [])

    def test_cadence_is_91_frames(self):
        self.lib.stub_ped(3, 20.0, 0.0)
        self.tick(90)                                     # 0x12f83: (frame - last) < 0x5b -> no pass at all
        self.assertEqual(self.calls(), [])
        first = due_frame(3)
        self.assertLess(first, 90 + 7)                    # the pass runs as soon as the cadence allows
        self.tick(first)
        self.assertEqual(len(self.strikes()), 1)
        self.tick(first + 90)                             # 90 frames after the strike: still inside the cadence
        self.assertEqual(self.calls(), [])
        self.assertEqual(self.lib.fun_storm_strikes(), 1)
        second = due_frame(3, first)
        self.assertTrue(91 <= second - first <= 97)       # 0x131a5 wrote lastStrike at the first strike
        self.assertEqual((second + 3) % 7, 0)
        self.tick(second)
        self.assertEqual(len(self.strikes()), 1)
        self.assertEqual(self.lib.fun_storm_strikes(), 2)

    def test_strike_lane_shape(self):
        self.lib.stub_ped(3, 20.0, 5.0)
        frame = due_frame(3)
        self.tick(frame)
        calls = self.calls()
        self.assertEqual([(c[0], c[1]) for c in calls], [
            ('native', SECOND_PED), ('call', SETTINGS), ('call', TO_HANDLE),
            ('native', FLASH), ('native', EXPLOSION)])
        self.assertEqual(calls[0][2], [])                 # 0x6c7c390 () -> Entity; nobody -> no object lookup
        self.assertEqual(calls[1][2], [0x303])            # FUN_0015bfc3: game 0x73a3c0(ped id)
        flash, blast = calls[3], calls[4]
        self.assertEqual(flash[2], [])                    # FORCE_LIGHTNING_FLASH, rsi = rdx = 0
        self.assertEqual(blast[2], [
            0x1003, 0x2003,                               # owner: the ped in slot 3 (0x130c3 FUN_0015ce1b)
            xy(PX + 20.0, PY + 5.0), u32(PED_Z),          # its position, sector term included
            33, u32(1.0), 1, 0, u32(0.6)])                # .rodata 0xd4080 + the 0.6 shake (0x1315b)
        self.assertEqual(self.lib.fun_storm_strikes(), 1)

    def test_sector_term_of_the_position(self):
        self.lib.stub_ped(4, -20.0, 0.0)
        self.lib.stub_ped_cells(4, 2, -1)                 # +32 per cell on x and y (0x1305f..0x13086)
        frame = due_frame(4)
        self.tick(frame)
        blast = self.strikes()[0]
        self.assertEqual(blast[2][2], xy(PX - 20.0 + 64.0, PY - 32.0))
        self.assertEqual(f32(blast[2][3]), PED_Z)         # z has no sector term (0x13167)

    def test_distance_band_is_exclusive_15_to_80_metres_horizontal(self):
        for dx, dy, hit in ((15.0, 0.0, False), (14.9, 0.0, False), (15.6, 0.0, True),
                            (80.0, 0.0, False), (79.5, 0.0, True), (48.0, 48.0, True), (60.0, 60.0, False)):
            self.lib.stub_reset()
            self.lib.fun_storm_reset()
            self.lib.stub_ped(2, dx, dy)
            self.tick(due_frame(2))
            self.assertEqual(len(self.strikes()), 1 if hit else 0, (dx, dy))

    def test_phase_follows_the_pool_slot_index(self):
        self.lib.stub_ped(5, 30.0, 0.0)
        frame = due_frame(5)
        other = frame - 1 if frame - 1 >= 91 else frame + 1  # due, but (frame + 5) % 7 != 0 (0x13103)
        self.tick(other)
        self.assertEqual(self.strikes(), [])
        self.assertEqual([c[1] for c in self.calls() if c[0] == 'native'], [SECOND_PED])
        self.tick(frame)
        self.assertEqual(len(self.strikes()), 1)

    def test_one_strike_per_pass_on_the_lowest_qualifying_slot(self):
        self.lib.stub_ped(10, 30.0, 0.0)
        self.lib.stub_ped(3, 30.0, 0.0)
        frame = due_frame(3)
        self.assertEqual((frame + 10) % 7, 0)             # both qualify in the same pass
        self.tick(frame)
        self.assertEqual(len(self.strikes()), 1)          # r14 = 1 after the first (0x131ad)
        self.assertEqual(self.strikes()[0][2][:2], [0x1003, 0x2003])  # the ped in pool slot 3

    def test_candidate_filter(self):
        """FUN_0016c24c: each exclusion on its own ped, then the same ped with the exclusion lifted."""
        all3 = (1 << 10) | (1 << 15) | (1 << 26)          # config flags 138, 143 and 154 (.rodata 0xfce40)
        plan = [
            (1, lambda s: self.lib.stub_ped_type(s, 2)),   # +0x30 != 3: not a ped
            (2, lambda s: self.lib.stub_ped_arch(s, 0)),   # no archetype at +0x20
            (3, lambda s: self.lib.stub_ped_human(s, 0)),  # archetype + 0x264 != 0xf6a70676: an animal
            (4, lambda s: self.lib.stub_state(s, 5)),      # state byte 5: dead
            (5, lambda s: self.lib.stub_state(s, 6)),      # state byte 6: dead
            (6, lambda s: self.lib.stub_ped_e8(s, 0x180000)),            # [obj+0xe8] & 0x380000 == 0x180000
            (7, lambda s: self.lib.stub_settings(s, all3)),              # FUN_0015bfc3 != 0
        ]
        for slot, apply in plan:
            self.lib.stub_ped(slot, 30.0, 0.0)
            apply(slot)
        for slot, _ in plan:
            self.tick(due_frame(slot))
        self.assertEqual(self.strikes(), [])
        lifted = [
            lambda: self.lib.stub_ped_type(1, 3),
            lambda: self.lib.stub_ped_arch(2, 1),
            lambda: self.lib.stub_ped_human(3, 1),
            lambda: self.lib.stub_state(4, 4),             # a live state byte
            lambda: self.lib.stub_state(5, 7),
            lambda: self.lib.stub_ped_e8(6, 0x280000),     # 0x280000 & 0x380000 != 0x180000
            lambda: self.lib.stub_settings(7, (1 << 10) | (1 << 15)),  # two of the three: plain
        ]
        for lift in lifted:
            lift()
        for slot, _ in plan:
            self.lib.fun_storm_reset()
            self.tick(due_frame(slot))
            self.assertEqual(len(self.strikes()), 1, slot)
        # a ped without a settings object is "plain" there and stays a candidate (0x5bfe1..0x5c040)
        self.lib.stub_reset()
        self.lib.fun_storm_reset()
        self.lib.stub_ped(0, 30.0, 0.0)
        self.tick(due_frame(0))
        self.assertEqual(len(self.strikes()), 1)

    def test_local_and_second_ped_are_spared(self):
        self.lib.stub_ped(1, 30.0, 0.0)
        self.lib.stub_local(1)                            # the player's own ped object (0x12d50)
        self.tick(due_frame(1))
        self.assertEqual(self.strikes(), [])
        self.lib.stub_local(-1)
        self.lib.stub_second(1)                           # the second playable character (0x12d66)
        self.lib.fun_storm_reset()
        self.tick(due_frame(1))
        self.assertEqual(self.strikes(), [])
        self.assertEqual([(c[0], c[1]) for c in self.calls()][:2],
                         [('native', SECOND_PED), ('call', FROM_HANDLE)])  # 0x12d84: its object
        self.lib.stub_second(-1)
        self.lib.fun_storm_reset()
        self.tick(due_frame(1))
        self.assertEqual(len(self.strikes()), 1)

    def test_verify_tool_reports_no_mismatch(self):
        tool = REPO / 'tools' / 'v06_port.py'
        elf = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
        if not tool.exists() or not elf.exists():
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--verify', str(SRC / 'fun_storm.c'),
                              '--elf', str(elf)], capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(__import__('json').loads(out.stdout)['mismatches'], [])

    def test_every_game_address_matches_the_v06_binary(self):
        import v06_evidence as ev
        if not ev.ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        checked = ev.check_module(self, SRC / 'fun_storm.c', ev.ELF.read_bytes())
        # 3 natives through the dispatcher (bias) and 6 data/raw addresses without it
        self.assertEqual(checked, 9)


if __name__ == '__main__':
    unittest.main()
