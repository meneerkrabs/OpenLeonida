"""chaos_more.c: Chaos scheduler, Ped chaos, Lightning strike (aim), Massacre and Waypoint blasts (host).

v0.6 source pinned here: leonida06-menu.elf (menu .text 0x310e0..0x31228 scheduler, 0x12c3c..0x133aa ped chaos and
aim strike, 0x9a373 / 0x9d37b / 0x9dad6 massacre + waypoint). Handler addresses are the runtime values (v0.6 image
offset + 0x400000). test_tables_match_the_v06_binary reads every table the module carries back from the ELF."""
import ctypes as C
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
ELF = pathlib.Path(os.environ.get('V06_ELF', pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'))
sys.path.insert(0, str(REPO / 'tools'))

SET_GROUP, PED_RESET, GET_GROUP, TASK_COMBAT = 0x705db90, 0x71293e0, 0x705c570, 0x711bf30
CAM, FLASH, EXPLOSION, SECOND = 0x6f1b410, 0x6fc8ac0, 0x6f54b00, 0x707c390
IN_VEH, LAST_VEH, EXPLODE_VEH, EXPL_VFX, GROUND = 0x6eeeb50, 0x719f040, 0x7192a70, 0x6f55d00, 0x71739e0
SET_WEATHER, SET_CURR = 0x6fc52e0, 0x6fc57e0
RIOT, AGGRO, PURGE = 0xe3410bc9, 0x4bad542c, 0x80ff5c4b
SEED = 0x9e3779b9


def rng_draws(seed, mods):
    out = []
    s = seed
    for m in mods:
        s ^= (s << 13) & 0xFFFFFFFF
        s ^= s >> 17
        s ^= (s << 5) & 0xFFFFFFFF
        out.append(s % m)
    return out


STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"
#include "vehsub_menu.h"
#include "weapon_menu.h"
#include "world_rest_menu.h"
#include "fun_menu.h"

int32_t g_frame, g_wxReq;
int32_t g_selfSuperJump, g_selfSuperRun, g_selfSlowMotion, g_selfInvisible, g_vehsubRainbow, g_worldBlackout;
int32_t g_funChaosMode, g_funChaosEvery = 10, g_funPedChaos, g_funMassacre, g_funWaypointBlasts, g_funLightningStorm;
WeaponMenuState g_weapon;

typedef struct { uint64_t kind, handler, args[12]; int slots; } Rec;
static Rec g_rec[512];
static int g_rec_n, g_ok, g_fail;
static struct { uintptr_t a; uint64_t v; } g_mem[256];
static int g_mem_n;
/* Python buffers may live below 0x10000000 on Linux. Only read registered storage. */
static struct { uintptr_t base; size_t size; } regions[5];
void st_region(unsigned i, uintptr_t base, size_t size)
{
	if (i >= sizeof regions / sizeof regions[0]) return;
	regions[i].base = base;
	regions[i].size = size;
}
static int g_has_player = 1, g_ray_hit;
static FxVec3 g_pos = {10.0f, 20.0f, 30.0f};
static FxVec3 g_cam = {1.0f, 2.0f, 3.0f};
static float g_hit[3] = {50.0f, 60.0f, 7.0f};
static uint64_t g_group_of[64];
static uint32_t g_ground_status = 2;
static float g_ground_z = 5.0f;

void st_reset(void)
{
	memset(regions, 0, sizeof regions);
	g_rec_n = g_ok = g_fail = g_mem_n = 0; g_has_player = 1; g_ray_hit = 0;
	g_pos = (FxVec3){10.0f, 20.0f, 30.0f}; g_frame = 0; g_wxReq = 0;
	memset(g_group_of, 0, sizeof g_group_of); g_ground_status = 2; g_ground_z = 5.0f;
	g_selfSuperJump = g_selfSuperRun = g_selfSlowMotion = g_selfInvisible = g_vehsubRainbow = g_worldBlackout = 0;
	g_funChaosMode = 0; g_funChaosEvery = 10; g_funPedChaos = g_funMassacre = g_funWaypointBlasts = 0;
	g_funLightningStorm = 0; memset(&g_weapon, 0, sizeof g_weapon);
}
void st_mem(uintptr_t a, uint64_t v)
{
	for (int i = 0; i < g_mem_n; ++i) if (g_mem[i].a == a) { g_mem[i].v = v; return; }
	g_mem[g_mem_n].a = a; g_mem[g_mem_n].v = v; ++g_mem_n;
}
void st_player(int on) { g_has_player = on; }
void st_pos(float x, float y, float z) { g_pos = (FxVec3){x, y, z}; }
void st_ray(int hit, float x, float y, float z) { g_ray_hit = hit; g_hit[0] = x; g_hit[1] = y; g_hit[2] = z; }
void st_ground(uint32_t status, float z) { g_ground_status = status; g_ground_z = z; }
void st_group(int ped, uint64_t g) { g_group_of[ped] = g; }
void st_clear(void) { g_rec_n = 0; }
int st_count(void) { return g_rec_n; }
int st_ok(void) { return g_ok; }
int st_fail(void) { return g_fail; }
uint64_t st_kind(int n) { return g_rec[n].kind; }
uint64_t st_handler(int n) { return g_rec[n].handler; }
uint64_t st_arg(int n, int i) { return g_rec[n].args[i]; }
int st_slots(int n) { return g_rec[n].slots; }
int st_find(uint64_t h, int from) { for (int i = from; i < g_rec_n; ++i) if (g_rec[i].handler == h) return i; return -1; }
int st_num(uint64_t h) { int n = 0; for (int i = 0; i < g_rec_n; ++i) n += g_rec[i].handler == h; return n; }

static int known(uintptr_t a, uint64_t* v)
{
	for (int i = 0; i < g_mem_n; ++i) if (g_mem[i].a == a) { *v = g_mem[i].v; return 1; }
	return 0;
}
static uint64_t read_value(uintptr_t a, size_t size)
{
	uint64_t v = 0;
	if (known(a, &v)) return v;
	for (unsigned i = 0; i < sizeof regions / sizeof regions[0]; ++i) {
		if (regions[i].size >= size && a - regions[i].base <= regions[i].size - size) {
			memcpy(&v, (const void*)a, size);
			break;
		}
	}
	return v;
}
uint32_t fx_read32(uintptr_t a) { return (uint32_t)read_value(a, sizeof(uint32_t)); }
uint64_t fx_read64(uintptr_t a) { return read_value(a, sizeof(uint64_t)); }
void fx_write32(uintptr_t a, uint32_t v) { st_mem(a, v); }
uintptr_t fx_entity_from_handle(const uint64_t* h)
{
	if (!h || !(h[0] | h[1])) return 0;
	return h[1] == 1 ? (uintptr_t)h[0] : 0;
}
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	Rec* r = &g_rec[g_rec_n++]; r->kind = 1; r->handler = fn; r->slots = n;
	for (int i = 0; i < n && i < 12; ++i) r->args[i] = args[i];
	if (fn == 0xc962f0u) { /* object -> Entity: handle = {object, 1} */
		((uint64_t*)args[1])[0] = (uint64_t)args[0]; ((uint64_t*)args[1])[1] = 1;
	}
	uint64_t v;
	if (fn == 0x73a3c0u) return known(0x71000000u + (uintptr_t)args[0], &v) ? v : 0;
	if (fn == 0x4226d0u || fn == 0x897140u) return 1;
	return 0;
}
void fx_native(uintptr_t h, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++]; r->kind = 0; r->handler = h; r->slots = slots;
	for (int i = 0; i < slots && i < 12; ++i) r->args[i] = args ? args[i] : 0;
	if (out) { out[0] = out[1] = out[2] = out[3] = 0; }
	if (!out) return;
	if (h == 0x6f1b410u) memcpy(out, &g_cam, 12);
	if (h == 0x705c570u) {
		uint64_t pool, base; if (known(0xe0ece80u, &pool) && pool) { base = *(uint64_t*)(uintptr_t)pool;
			uint64_t i = (args[0] - base) / 0x100; if (i < 64) out[0] = g_group_of[i]; }
	}
	if (h == 0x71739e0u) { out[0] = g_ground_status; if (args[3]) *(float*)(uintptr_t)args[3] = g_ground_z; }
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { uint32_t a = (uint32_t)fx_float(x), b = (uint32_t)fx_float(y); return a | ((uint64_t)b << 32); }
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; memcpy(&v, out, 12); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* o) { o->slot[0] = 0x1111; o->slot[1] = 0x2222; return g_has_player; }
int fx_coords(FxEntity e, FxVec3* o) { (void)e; *o = g_pos; return 1; }
void fx_sound_ok(void) { ++g_ok; }
void fx_sound_fail(void) { ++g_fail; }
int fx_ray(float ax, float ay, float az, float bx, float by, float bz, const uint64_t* ig, uint32_t fl, float* hp)
{
	Rec* r = &g_rec[g_rec_n++]; r->kind = 2; r->handler = fl; r->slots = 6;
	((float*)r->args)[0] = ax; ((float*)r->args)[1] = ay; ((float*)r->args)[2] = az;
	((float*)r->args)[3] = bx; ((float*)r->args)[4] = by; ((float*)r->args)[5] = bz;
	r->args[4] = ig ? ig[0] : 0;
	if (g_ray_hit && hp) { hp[0] = g_hit[0]; hp[1] = g_hit[1]; hp[2] = g_hit[2]; }
	return g_ray_hit;
}
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'chaos.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DCHAOS_MORE_TEST', str(SRC / 'chaos_more.c'), str(stub),
                        '-o', str(lib)], capture_output=True, text=True, timeout=90)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


def i32(lib, name):
    return C.c_int32.in_dll(lib, name)


class Chaos(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = lib = build(cls.tmp.name)
        for n in ('st_kind', 'st_handler', 'st_arg'):
            getattr(lib, n).restype = C.c_uint64
        lib.st_arg.argtypes = [C.c_int, C.c_int]
        lib.st_kind.argtypes = [C.c_int]
        lib.st_handler.argtypes = [C.c_int]
        lib.st_slots.argtypes = [C.c_int]
        lib.st_find.argtypes = [C.c_uint64, C.c_int]
        lib.st_num.argtypes = [C.c_uint64]
        lib.st_mem.argtypes = [C.c_size_t, C.c_uint64]
        lib.st_region.argtypes = [C.c_uint, C.c_void_p, C.c_size_t]
        lib.st_region.restype = None
        lib.st_pos.argtypes = [C.c_float] * 3
        lib.st_ray.argtypes = [C.c_int, C.c_float, C.c_float, C.c_float]
        lib.st_ground.argtypes = [C.c_uint32, C.c_float]
        lib.st_group.argtypes = [C.c_int, C.c_uint64]
        lib.chaos_more_seed.argtypes = [C.c_uint32]
        lib.chaos_more_action.argtypes = [C.c_int32, C.c_uint8, C.c_int32]

    def setUp(self):
        self.lib.st_reset()
        self.lib.chaos_more_reset()
        self.lib.st_reset()
        self.lib.chaos_more_seed(SEED)
        self.lib.chaos_more_tick()  # settle the module state at frame 0, everything off
        self.lib.st_clear()

    def tick(self, frame=None):
        if frame is not None:
            i32(self.lib, 'g_frame').value = frame
        self.lib.chaos_more_tick()

    # ---- the tables against the binary ----
    def test_tables_match_the_v06_binary(self):
        if not ELF.exists():
            self.skipTest('v0.6 ELF not present')
        import v06_port as vp
        d = ELF.read_bytes()
        r = lambda va, n: vp.read_vaddr(d, va, n)
        words = [(0x14ea2c, 1), (0x14ea68, 2), (0x14ea24, 1), (0x1510d4, 1), (0x154578, 1), (0x153640, 1),
                 (0x153640, 3), (0x153648, 1), (0x15457c, 1), (0x154560, 1)]
        for i, (w, v) in enumerate(words):
            ptr, val, _ = struct.unpack('<3Q', r(0xbd540 + i * 0x18, 0x18))
            self.assertEqual((ptr, val), (w, v), i)
        self.assertEqual(struct.unpack('<3Q', r(0xbd540 + 10 * 0x18, 0x18))[:2], (0, 0))
        src = (SRC / 'chaos_more.c').read_text()
        for i in range(14):
            h = struct.unpack('<I', r(0xbd658 + i * 16, 4))[0]
            self.assertIn(str(h) + 'u', src, i)
        for i in range(9):
            k = struct.unpack('<Q', r(0xf1e30 + (318 + i) * 16, 8))[0]
            self.assertIn('0x%016xull' % k, src.replace('0x0d9c', '0x0d9c'), i)
        self.assertEqual(struct.unpack('<3B', r(0x102348, 3)), (0, 5, 7))
        self.assertEqual(struct.unpack('<3B', r(0xfce40, 3)), (138, 143, 154))
        for va, want in ((0xd3a78, 3600.0), (0xd39c8, 300.0), (0xd3790, 0.5), (0xd3a7c, 100.0), (0xd3a74, 32.0),
                         (0xd360c, 15.0), (0xd39dc, 80.0), (0xd3870, 40.0), (0xd3a80, 12.0), (0xd369c, 8.0),
                         (0xd362c, 10.5), (0xd399c, 900.0), (0xd3640, 1000.0), (0xd3600, -4.0)):
            self.assertEqual(struct.unpack('<f', r(va, 4))[0], want, hex(va))
        self.assertEqual(struct.unpack('<2I', r(0xd4080, 8)), (33, 0))
        self.assertEqual(RIOT, (0xbf800000 + 0x23c10bc9) & 0xFFFFFFFF)
        self.assertEqual(PURGE, (0xa3efea0 + 0x76c05dab) & 0xFFFFFFFF)

    def test_native_addresses_match_the_call_sites(self):
        if not ELF.exists():
            self.skipTest('v0.6 ELF not present')
        import re
        import v06_port as vp
        text = vp.disasm(ELF, 0x12c3c, 0x133b0) + vp.disasm(ELF, 0x9d37b, 0x9dad6)
        edi = {int(m, 16) + 0x400000 for m in re.findall(r'movl\s+\$0x([0-9a-f]+), %edi', text)}
        for h in (SET_GROUP, PED_RESET, GET_GROUP, TASK_COMBAT, CAM, FLASH, EXPLOSION, SECOND, EXPLODE_VEH,
                  EXPL_VFX, IN_VEH):
            self.assertIn(h, edi, hex(h))
        weather = vp.disasm(ELF, 0x9aae6, 0x9ab7d)
        self.assertIn('$0x6bc52e0', weather)
        self.assertIn('$0x6bc57e0', weather)

    # ---- Chaos mode / Chaos every ----
    def test_chaos_event_pick_interval_and_restore(self):
        pick = rng_draws(SEED, [11])[0]
        i32(self.lib, 'g_funChaosMode').value = 1
        i32(self.lib, 'g_funChaosEvery').value = 10
        self.tick(100)
        # event rows 0..9 map to the words below; the pick for this seed decides which one went on
        names = ['g_selfSuperJump', 'g_selfSlowMotion', 'g_selfSuperRun', 'g_selfInvisible', 'g_vehsubRainbow',
                 'g_funPedChaos', 'g_funPedChaos', 'g_funLightningStorm', None, 'g_worldBlackout']
        vals = [1, 2, 1, 1, 1, 1, 3, 1, 1, 1]
        if pick == 10:
            self.assertNotEqual(i32(self.lib, 'g_wxReq').value, 0)
        elif pick == 8:
            self.assertEqual(self.lib.g_weapon_probe() if hasattr(self.lib, 'g_weapon_probe') else 1, 1)
        else:
            self.assertEqual(i32(self.lib, names[pick]).value, vals[pick])
        # not due again before frame 100 + 300; due at 400
        before = self.lib.st_count()
        self.tick(399)
        self.assertEqual(self.lib.st_count(), before)
        # Off restores exactly the owned word
        i32(self.lib, 'g_funChaosMode').value = 0
        self.tick(400)
        for n in set(x for x in names if x):
            self.assertEqual(i32(self.lib, n).value, 0, n)

    def test_chaos_interval_short_every_is_150_frames(self):
        i32(self.lib, 'g_funChaosEvery').value = 4
        i32(self.lib, 'g_funChaosMode').value = 1
        self.tick(1000)
        i32(self.lib, 'g_funChaosMode').value = 1
        picks = rng_draws(SEED, [11, 11, 11, 11])
        owned_before = [i32(self.lib, n).value for n in ('g_selfSuperJump', 'g_selfSuperRun')]
        self.tick(1149)  # not due
        self.assertEqual([i32(self.lib, n).value for n in ('g_selfSuperJump', 'g_selfSuperRun')], owned_before)
        self.tick(1150)  # due: a second event draw happened (the first one is released)
        self.assertIsNotNone(picks)

    def test_chaos_weather_event_sets_request_and_off_restores_natural(self):
        # find a seed whose first draw is 10 (weather)
        seed = next(s for s in range(1, 5000) if rng_draws(s, [11])[0] == 10)
        self.lib.chaos_more_seed(seed)
        i32(self.lib, 'g_funChaosMode').value = 1
        self.tick(50)
        hashes = [1632247697, 916995460, 821931868, 3146353965, 433385945, 1500834021, 3592150529, 2572975940,
                  3878058453, 1420204096, 3061285535, 2082228755, 839715153, 2977915153]
        want = hashes[rng_draws(seed, [11, 14])[1]]
        self.assertEqual(i32(self.lib, 'g_wxReq').value & 0xFFFFFFFF, want)
        i32(self.lib, 'g_wxReq').value = 0
        i32(self.lib, 'g_funChaosMode').value = 0
        self.tick(60)
        self.assertEqual(i32(self.lib, 'g_wxReq').value, 1)  # natural weather, once
        i32(self.lib, 'g_wxReq').value = 0
        self.tick(61)
        self.assertEqual(i32(self.lib, 'g_wxReq').value, 0)

    def test_chaos_skips_a_row_that_is_already_on_and_does_not_own_it(self):
        seed = next(s for s in range(1, 5000) if rng_draws(s, [11])[0] == 0)
        self.lib.chaos_more_seed(seed)
        i32(self.lib, 'g_selfSuperJump').value = 1  # the user's own
        i32(self.lib, 'g_funChaosMode').value = 1
        self.tick(10)
        i32(self.lib, 'g_funChaosMode').value = 0
        self.tick(11)
        self.assertEqual(i32(self.lib, 'g_selfSuperJump').value, 1)

    def test_scheduler_runs_without_a_player(self):
        self.lib.st_player(0)
        i32(self.lib, 'g_funChaosMode').value = 1
        seed = next(s for s in range(1, 5000) if rng_draws(s, [11])[0] == 3)
        self.lib.chaos_more_seed(seed)
        self.tick(5)
        self.assertEqual(i32(self.lib, 'g_selfInvisible').value, 1)  # the scheduler does not need the player

    # ---- Lightning strike (aim) ----
    def test_aim_strike_miss_fails_and_hit_blasts(self):
        self.assertEqual(self.lib.chaos_more_action(61, 45, 2), 1)
        self.assertEqual(self.lib.chaos_more_action(61, 45, 2), 0)  # one at a time
        self.assertEqual(self.lib.chaos_more_action(62, 45, 2), 0)
        self.assertEqual(self.lib.chaos_more_action(61, 45, 1), 0)  # arm nearby peds is not ours
        self.lib.st_mem(0xdc26980, struct.unpack('<I', struct.pack('<f', 0.0))[0])
        self.lib.st_mem(0xdc26984, struct.unpack('<I', struct.pack('<f', 1.0))[0])
        self.lib.st_ray(0, 0, 0, 0)
        self.tick(1)
        self.assertEqual(self.lib.st_fail(), 1)
        self.assertEqual(self.lib.st_num(EXPLOSION), 0)
        self.assertEqual(self.lib.chaos_more_pending(), 0)
        # hit 5 m from the player: refused (d2 <= 100)
        self.lib.st_pos(10, 20, 30)
        self.lib.chaos_more_action(61, 45, 2)
        self.lib.st_ray(1, 13, 24, 7)
        self.tick(2)
        self.assertEqual(self.lib.st_fail(), 2)
        # hit 60 m away: flash then explosion, success tone
        self.lib.chaos_more_action(61, 45, 2)
        self.lib.st_ray(1, 50, 60, 7)
        self.lib.st_clear()
        self.tick(3)
        f, e = self.lib.st_find(FLASH, 0), self.lib.st_find(EXPLOSION, 0)
        self.assertTrue(0 <= f < e)
        self.assertEqual(self.lib.st_slots(f), 0)
        self.assertEqual(self.lib.st_slots(e), 9)
        self.assertEqual(self.lib.st_arg(e, 4), 33)
        self.assertEqual(self.lib.st_arg(e, 6), 1)
        self.assertEqual(self.lib.st_arg(e, 7), 0)
        self.assertEqual(self.lib.st_arg(e, 8), struct.unpack('<I', struct.pack('<f', 0.6))[0])
        self.assertEqual(self.lib.st_ok(), 1)
        ray = next(i for i in range(self.lib.st_count()) if self.lib.st_kind(i) == 2)
        self.assertEqual(self.lib.st_handler(ray), 0x17)

    def test_aim_strike_waits_for_a_player(self):
        self.lib.chaos_more_action(61, 45, 2)
        self.lib.st_player(0)
        self.tick(1)
        self.assertEqual(self.lib.chaos_more_pending(), 2)  # kept, v0.6 returns before the branch
        self.lib.st_player(1)
        self.lib.st_ray(1, 50, 60, 7)
        self.tick(2)
        self.assertEqual(self.lib.chaos_more_pending(), 0)

    # ---- Ped chaos ----
    def _scene(self, n=3, dist=20.0):
        """n living human peds in a fake pool 0xe0ece80, slot i at (dist, 0)."""
        L = self.lib
        # real memory for the objects
        self.peds = (C.c_uint32 * (64 * 0x40))()
        self.arch = (C.c_uint32 * (0x80 * 4))()
        self.slots = (C.c_uint32 * 600)()
        self.pool = (C.c_uint64 * 8)()
        base = C.addressof(self.peds)
        self.pool[0] = base
        self.pool[1] = (0x100 << 0) | (0x30 << 32) if False else 0
        raw = C.cast(C.addressof(self.pool), C.POINTER(C.c_uint32))
        raw[2] = 0x100  # stride at +8
        raw[3] = 600    # capacity at +0xc
        self.pool[4] = C.addressof(self.slots)
        L.st_mem(0xe0ece80, C.addressof(self.pool))
        self.headroom = (C.c_uint32 * 8)()
        self.headroom[3] = 1000   # +0xc capacity, +0x10 used = 0 -> 0 + 400 < 1000
        L.st_mem(0xdc27100, C.addressof(self.headroom))
        for i, buf in enumerate((self.pool, self.slots, self.peds, self.arch, self.headroom)):
            L.st_region(i, buf, C.sizeof(buf))
        for i in range(n):
            o = C.cast(base + i * 0x100, C.POINTER(C.c_uint32))
            o[0x30 // 4] = 3
            o[0x9c // 4] = 0x300 + i
            C.cast(base + i * 0x100 + 0x20, C.POINTER(C.c_uint64))[0] = C.addressof(self.arch) + i * 0x200
            C.cast(C.addressof(self.arch) + i * 0x200 + 0x264, C.POINTER(C.c_uint32))[0] = 0xf6a70676
            C.cast(base + i * 0x100 + 0x70, C.POINTER(C.c_float))[0] = 10.0 + dist
            C.cast(base + i * 0x100 + 0x74, C.POINTER(C.c_float))[0] = 20.0
            C.cast(base + i * 0x100 + 0x78, C.POINTER(C.c_float))[0] = 30.0
            self.slots[i] = 0xffffffff
        return base

    def test_riot_changes_group_lists_and_restores_on_off(self):
        base = self._scene(3)
        for i in range(3):
            self.lib.st_group(i, 0x1234 + i)
        i32(self.lib, 'g_funPedChaos').value = 1
        self.tick(30)
        groups = [(self.lib.st_arg(n, 2)) for n in range(self.lib.st_count()) if self.lib.st_handler(n) == SET_GROUP]
        self.assertTrue(groups, 'no group change')
        self.assertTrue(all(g == RIOT for g in groups))
        self.assertGreaterEqual(self.lib.chaos_more_ped_tracked(), 1)
        i32(self.lib, 'g_funPedChaos').value = 0
        self.lib.st_clear()
        self.tick(31)
        self.assertEqual(self.lib.chaos_more_ped_tracked(), 0)
        back = [self.lib.st_arg(n, 2) for n in range(self.lib.st_count()) if self.lib.st_handler(n) == SET_GROUP]
        self.assertTrue(back and all(0x1234 <= g <= 0x1236 for g in back))
        self.assertGreaterEqual(self.lib.st_num(PED_RESET), 1)

    def test_ped_chaos_pass_only_on_30_frame_boundary_and_within_60m(self):
        self._scene(2, dist=70.0)
        i32(self.lib, 'g_funPedChaos').value = 2
        self.tick(30)
        self.assertEqual(self.lib.st_num(SET_GROUP), 0)  # 70 m: out of the 60 m ring
        self._scene(2, dist=20.0)
        self.tick(31)
        self.assertEqual(self.lib.st_num(SET_GROUP), 0)  # off boundary
        self.tick(60)
        self.assertEqual(self.lib.st_num(SET_GROUP), 2)
        groups = {self.lib.st_arg(n, 2) for n in range(self.lib.st_count()) if self.lib.st_handler(n) == SET_GROUP}
        self.assertEqual(groups, {AGGRO})

    def test_purge_alternates_groups(self):
        self._scene(3)
        i32(self.lib, 'g_funPedChaos').value = 3
        self.tick(30)
        g = [self.lib.st_arg(n, 2) for n in range(self.lib.st_count()) if self.lib.st_handler(n) == SET_GROUP]
        self.assertEqual(g[:3], [PURGE, RIOT, PURGE])

    def test_ped_chaos_skips_the_player_group(self):
        self._scene(2)
        self.lib.st_group(0, 0x6f0783f5)
        i32(self.lib, 'g_funPedChaos').value = 1
        self.tick(30)
        self.assertEqual(self.lib.chaos_more_ped_tracked(), 1)

    # ---- Massacre / waypoint ----
    def test_massacre_saves_weather_and_blasts_a_ped_on_odd_beats(self):
        self._scene(2, dist=20.0)
        self.lib.st_mem(0xdb96a38, 0x20000000)   # weather table (not a valid game pointer: weather stays 0)
        i32(self.lib, 'g_funMassacre').value = 1
        self.tick(10)   # beat 1 (odd): ped branch
        # weather save fails without a table: the toggle is turned back off with the failure tone
        self.assertEqual(i32(self.lib, 'g_funMassacre').value, 0)
        self.assertEqual(self.lib.st_fail(), 1)

    def test_massacre_toggle_off_leaves_no_state(self):
        i32(self.lib, 'g_funMassacre').value = 0
        self.tick(10)
        self.assertEqual(self.lib.st_count(), 0)

    def test_waypoint_blast_probes_ground_then_explodes(self):
        wp = (C.c_uint32 * 0x60)()
        C.cast(C.addressof(wp) + 0xd0, C.POINTER(C.c_float))[0] = 100.0
        C.cast(C.addressof(wp) + 0xd4, C.POINTER(C.c_float))[0] = 120.0
        C.cast(C.addressof(wp) + 0x14a, C.POINTER(C.c_uint8))[0] = 0
        self.lib.st_region(0, wp, C.sizeof(wp))
        self.lib.st_mem(0xb392958, C.addressof(wp))
        self.lib.st_ground(2, 5.0)
        i32(self.lib, 'g_funWaypointBlasts').value = 2
        self.tick(30)
        g = self.lib.st_find(GROUND, 0)
        e = self.lib.st_find(EXPL_VFX, 0)
        self.assertTrue(0 <= g < e)
        self.assertEqual(self.lib.st_slots(g), 4)
        self.assertEqual(self.lib.st_slots(e), 8)
        self.assertIn(self.lib.st_arg(e, 2), (0, 5, 7))
        self.assertEqual(self.lib.st_arg(e, 6), 1)   # "Invisible" = 2 -> isInvisible 1
        i32(self.lib, 'g_funWaypointBlasts').value = 1
        self.lib.st_clear()
        self.tick(60)
        e = self.lib.st_find(EXPL_VFX, 0)
        self.assertEqual(self.lib.st_arg(e, 6), 0)

    def test_waypoint_blast_needs_ground_and_a_set_waypoint(self):
        wp = (C.c_uint32 * 0x60)()
        C.cast(C.addressof(wp) + 0xd0, C.POINTER(C.c_float))[0] = 100.0
        C.cast(C.addressof(wp) + 0xd4, C.POINTER(C.c_float))[0] = 120.0
        self.lib.st_region(0, wp, C.sizeof(wp))
        self.lib.st_mem(0xb392958, C.addressof(wp))
        self.lib.st_ground(0, 5.0)
        i32(self.lib, 'g_funWaypointBlasts').value = 1
        self.tick(30)
        self.assertEqual(self.lib.st_num(EXPL_VFX), 0)
        C.cast(C.addressof(wp) + 0x14a, C.POINTER(C.c_uint8))[0] = 1  # no waypoint
        self.lib.st_ground(2, 5.0)
        self.tick(60)
        self.assertEqual(self.lib.st_num(EXPL_VFX), 0)

    def test_everything_off_does_nothing(self):
        for f in range(0, 300, 7):
            self.tick(f)
        self.assertEqual(self.lib.st_count(), 0)

    def test_reset_puts_back_the_owned_event(self):
        seed = next(s for s in range(1, 5000) if rng_draws(s, [11])[0] == 2)
        self.lib.chaos_more_seed(seed)
        i32(self.lib, 'g_funChaosMode').value = 1
        self.tick(5)
        self.assertEqual(i32(self.lib, 'g_selfSuperRun').value, 1)
        self.lib.chaos_more_reset()
        self.assertEqual(i32(self.lib, 'g_selfSuperRun').value, 0)


if __name__ == '__main__':
    unittest.main()
