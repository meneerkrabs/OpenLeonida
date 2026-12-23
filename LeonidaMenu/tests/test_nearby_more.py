"""nearby_more.c: 9 rows (kFunNearby 8-10, kVehsubFunny 0-2, kVehsubSpawnOptions 1/3/4). Host-compiled against the fx
stub; tables and constants are re-read from leonida06-menu.elf when present."""
import ctypes as C
import pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000
NATIVES = [('NM_N_GET_PED_VEHICLE', 0x43dc2, 0x6aeeb50), ('NM_N_CHECK', 0x43e21, 0x6b5e3a0),
           ('NM_N_CAR_FLAG', 0x440fc, 0x6b60110), ('NM_N_DETACH', 0x9ee12, 0x6b5b310),
           ('NM_N_ATTACH_PREP', 0x9ee2b, 0x6b62a10), ('NM_N_ATTACH', 0x9ee40, 0x6b63bb0),
           ('NM_N_STRIP_STEP', 0x265b, 0x6c5c570)]
FLOATS = {0xd39e4: -0.9, 0xd3638: -6.0, 0xd3a7c: 100.0, 0xd3704: 400.0}

STUB = r'''
#include <stdio.h>
#include <string.h>
#include "nearby_more.h"
extern FxHostCall_dummy;
'''
HOST = r'''
#include <stdio.h>
#include <string.h>
#include "nearby_more.h"
typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256]; extern int fx_host_count; extern void fx_host_reset(void);
static int n_enq, n_att, n_rel, n_note, found_ok, valid_ok = 1, enq_ok = 1;
static int e_valid(void* c, const uint64_t p[2]) { (void)c; (void)p; return valid_ok; }
static int e_find(void* c, uint64_t h, const float p[3], uint64_t o[2]) { (void)c; (void)h; (void)p; o[0] = 0x77; o[1] = 0x78; return found_ok; }
static int e_enq(void* c, uint64_t h, const float p[3], const char* n) { (void)c; (void)p; n_enq++; if (n_enq < 3) printf("enq %llx %s\n", (unsigned long long)h, n); return enq_ok; }
static int e_att(void* c, const uint64_t p[2], const uint64_t car[2], int h) { (void)c; (void)p; (void)car; n_att++; printf("att %d\n", h); return 1; }
static void e_rel(void* c) { (void)c; n_rel++; }
static void e_note(void* c, int s) { (void)c; n_note++; printf("note %d\n", s); }
static uint32_t gid(FxEntity e) { return (uint32_t)e.slot[0]; }
extern FxEntity fx_host_peds[32]; extern int fx_host_ped_count;
int main(void) {
	NmFunnyOps o = {e_find, e_valid, e_enq, e_att, e_rel, e_note, 0};
	NmFunny f; memset(&f, 0, sizeof f);
	uint64_t car[2] = {5, 6}, none[2] = {0, 0};
	float base[3] = {1, 2, 3};
	printf("hash %llx %llx %s %u\n", (unsigned long long)nm_funny_hash(0), (unsigned long long)nm_funny_hash(11), nm_funny_name(2), nm_funny_table_index(11));
	printf("hash12 %llx\n", (unsigned long long)nm_funny_hash(12));
	nm_funny_tick(&f, &o, none, 1, 0, 0, 100, base, 0);
	printf("noveh toggle %d note %d\n", f.toggle, n_note);
	memset(&f, 0, sizeof f); n_note = 0;
	nm_funny_tick(&f, &o, car, 1, 3, 50, 100, base, 0);
	printf("t1 state %d enq %d car %llu\n", f.state, n_enq, (unsigned long long)f.car[0]);
	found_ok = 1;
	nm_funny_tick(&f, &o, car, 1, 3, 50, 101, base, 0);
	printf("t2 state %d att %d prop %llx cache %d\n", f.state, n_att, (unsigned long long)f.prop[0], f.height_cached);
	nm_funny_tick(&f, &o, car, 1, 3, 80, 102, base, 0);
	printf("t3 att %d cache %d\n", n_att, f.height_cached);
	uint64_t car2[2] = {9, 9};
	nm_funny_tick(&f, &o, car2, 1, 3, 80, 103, base, 0);
	printf("t4 rel %d prop %llx toggle %d\n", n_rel, (unsigned long long)f.prop[0], f.toggle);
	memset(&f, 0, sizeof f); n_rel = 0; found_ok = 0; enq_ok = 0;
	n_enq = 0; for (int i = 0; i < 302 && f.state == 0 && (i == 0 || f.toggle); i++) nm_funny_tick(&f, &o, car, 1, 0, 0, 200 + i, base, 0);
	printf("qfull toggle %d rel %d\n", f.toggle, n_rel);
	float a[3] = {10, 20, 30}, b[3] = {1, 0, 0}, out[3];
	nm_funny_spawn_pos(a, b, out); printf("pos %g %g %g\n", out[0], out[1], out[2]);
	uint64_t args[14]; nm_funny_attach_args(car, car2, 150, args);
	printf("args %llu %llu %llu %llu %lld %llu %x %llu\n", (unsigned long long)args[0], (unsigned long long)args[1], (unsigned long long)args[2], (unsigned long long)args[3], (long long)args[4], (unsigned long long)args[5], (unsigned)args[6], (unsigned long long)args[13]);
	fx_host_reset();
	printf("game %d ", nm_funny_attach_game(car, car, 0)); printf("%d calls %d", nm_funny_attach_game(car, car2, 0), fx_host_count);
	printf(" %x %x %x\n", (unsigned)fx_host_calls[0].handler, (unsigned)fx_host_calls[1].handler, (unsigned)fx_host_calls[2].handler);
	NmStrip s; memset(&s, 0, sizeof s);
	s.oneshot = 1;
	printf("gate %d %d %d\n", nm_strip_gate(&s, 3, 0, 0, 0, 0), nm_strip_gate(&s, 4, 0, 0, 0, 0), nm_strip_gate(&s, 9, 0, 1, 0, 0));
	s.oneshot = 0; printf("gateoff %d\n", nm_strip_gate(&s, 9, 0, 0, 0, 0)); s.loop = 1; printf("gateloop %d\n", nm_strip_gate(&s, 9, 0, 0, 0, 0));
	printf("fresh %d ", nm_strip_fresh(&s, 7)); nm_strip_push(&s, 7); printf("%d cur %u\n", nm_strip_fresh(&s, 7), s.cursor);
	for (int i = 0; i < 257; i++) nm_strip_push(&s, 1000 + i);
	printf("wrap %d %d\n", nm_strip_fresh(&s, 7), nm_strip_fresh(&s, 1256));
	printf("apply %d %d %d %d\n", nm_strip_apply(0x6f0783f5u, 0), nm_strip_apply(1, 1), nm_strip_apply(1, 2), nm_strip_apply(1, 3));
	printf("model %d %d\n", nm_strip_model_ok(0xf6a70676u), nm_strip_model_ok(1));
	fx_host_reset(); fx_host_ped_count = 3; fx_host_peds[0].slot[0] = 1; fx_host_peds[1].slot[0] = 1256; fx_host_peds[2].slot[0] = 3;
	FxEntity col[8]; printf("collect %d\n", nm_strip_collect(&s, 30.0f, gid, col, 8));
	float po[3]; NmAirReq r; float pos[3] = {1, 2, 3};
	nm_air_request(spawn_nearby_aircraft_hash(0), 1, 0, 0, pos, po, &r); printf("air %g %d\n", po[2], r.apply);
	nm_air_request(1234, 1, 0, 0, pos, po, &r); printf("air2 %g %d\n", po[2], r.apply);
	uint64_t sa[2][3]; printf("style %d ", nm_style_calls(5, 5, 1, 2, sa)); printf("%d %llx\n", nm_style_calls(6, 5, 1, 2, sa), (unsigned long long)sa[1][2]);
	for (int i = 0; i < NM_ROWS; i++) if (!nearby_more_blocker(i)) { printf("noblocker %d\n", i); return 1; }
	return 0;
}
'''
STUB = HOST.replace('uint32_t gid', 'uint32_t gid')


def rd(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]


class NearbyMore(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        t = pathlib.Path(cls.tmp.name)
        (t / 'm.c').write_text(HOST.replace('#include "nearby_more.h"', '#include "nearby_more.h"\n#include "spawn_nearby.h"'))
        # nearby_more_stub.c resolves the game side of the Disguise my car glue (nearby_more_funny_tick);
        # the Funny class below drives that glue against a scripted object pool of its own.
        cmd = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I', str(SRC), str(t / 'm.c'),
               str(SRC / 'nearby_more.c'), str(SRC / 'spawn_nearby.c'), str(HERE / 'fx_host_stub.c'),
               str(HERE / 'nearby_more_stub.c'), '-o', str(t / 'm')]
        b = subprocess.run(cmd, capture_output=True, text=True)
        assert b.returncode == 0, b.stderr
        r = subprocess.run([t / 'm'], capture_output=True, text=True)
        cls.rc, cls.out = r.returncode, r.stdout

    def test_host_run(self):
        self.assertEqual(self.rc, 0, self.out)

    def test_funny_tables(self):
        self.assertIn('hash 54fb846b4b7d7821 b76fdf33b290c7ea Shipping container 12', self.out)
        self.assertIn('hash12 0', self.out)

    def test_funny_tables_in_elf(self):
        if not ELF.exists():
            self.skipTest('v0.6 ELF not present')
        data = ELF.read_bytes()
        idx = list(rd(data, 0x1024bc, 12))
        src = (SRC / 'nearby_more.c').read_text()
        m = re.search(r'kFunnyIndex\[NM_FUNNY_COUNT\] = \{([^}]*)\}', src)
        self.assertEqual([int(x) for x in m.group(1).split(',')], idx)
        hashes = [struct.unpack('<Q', rd(data, 0xfb260 + 16 * i, 8))[0] for i in idx]
        got = [int(x, 16) for x in re.findall(r'0x([0-9a-f]{16})ull', src)]
        self.assertEqual(got, hashes)
        names = []
        for i in idx:
            off = struct.unpack('<H', rd(data, 0xfb260 + 16 * i + 8, 2))[0]
            names.append(rd(data, 0xfafe0 + off, 40).split(b'\0')[0].decode())
        self.assertEqual(re.findall(r'"([^"]+)"', re.search(r'kFunnyName\[NM_FUNNY_COUNT\] = \{(.*?)\};', src, re.S).group(1)), names)

    def test_funny_machine(self):
        for line in ('noveh toggle 0 note 1', 't1 state 4 enq 1 car 5', 't2 state 0 att 1 prop 77 cache 50',
                     't3 att 2 cache 80', 't4 rel 1 prop 0 toggle 0', 'qfull toggle 0 rel 1',
                     'enq eb20ccf9e20a45e8 Giant tyre'):
            self.assertIn(line, self.out)

    def test_funny_math(self):
        self.assertIn('pos 4 20 29.1', self.out)
        self.assertIn('args 5 6 9 9 -1 0 3fc00000 2', self.out)  # 150 cm -> 1.5
        self.assertIn('game 0 1 calls 3', self.out.replace('\ngame', '\ngame'))

    def test_funny_native_order(self):
        self.assertIn('6f5b310 6f62a10 6f63bb0', self.out)

    def test_strip(self):
        self.assertIn('gate 0 1 0', self.out)
        self.assertIn('gateoff 0', self.out)
        self.assertIn('gateloop 1', self.out)
        self.assertIn('fresh 1 0 cur 1', self.out)
        self.assertIn('wrap 1 0', self.out)
        self.assertIn('apply 0 0 0 1', self.out)
        self.assertIn('model 1 0', self.out)
        self.assertIn('collect 2', self.out)

    def test_air_style(self):
        self.assertIn('air 403 1', self.out)
        self.assertIn('air2 3 0', self.out)
        self.assertIn('style 1 2 6', self.out)

    def test_defines_match_source_text(self):
        src = (SRC / 'nearby_more.h').read_text()
        for name, site, const in NATIVES:
            m = re.search(r'#define %s 0x([0-9a-f]+)u\s*/\* v0\.6 0x([0-9a-f]+)' % name, src)
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16), const + BIAS, name)
            self.assertEqual(int(m.group(2), 16), site, name)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_natives_and_floats_in_elf(self):
        for name, site, const in NATIVES:
            d = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(site)}',
                                f'--stop-address={hex(site + 8)}', str(ELF)], capture_output=True, text=True).stdout
            self.assertIn('$0x%x, %%edi' % const, d, name)
        data = ELF.read_bytes()
        for va, val in FLOATS.items():
            self.assertAlmostEqual(struct.unpack('<f', rd(data, va, 4))[0], val, places=5, msg=hex(va))

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_verifier(self):
        r = subprocess.run(['python3', str(HERE.parents[1] / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                            str(SRC / 'nearby_more.h')], capture_output=True, text=True)
        self.assertIn('"mismatches": []', r.stdout, r.stdout + r.stderr)


# ---- Disguise my car: the live row of kVehsubFunny through nm_funny_tick with the port's blocks ----
FUNNY_STUB = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "offsets.h"
#include "nearby_more.h"
#include "spawn_nearby.h"
#include "spooner_spawn.h"

/* the three kVehsubFunny words live in vehsub_menu.c; the glue only reads them */
int32_t g_vehsubDisguise, g_vehsubHeight = 50, g_vehsubDisguiseOn;
int32_t g_frame = 100;
enum { OBJ_LOCAL = 0, OBJ_CAR, OBJ_CAR2, OBJ_PROP, N_OBJ };
typedef union { uint64_t q[0x80 / 8]; uint8_t b[0x80]; } Obj;
typedef union { uint64_t q[0x68 / 8]; uint8_t b[0x68]; } Info;
static _Alignas(32) Obj g_obj[N_OBJ];
static _Alignas(32) Info g_info[N_OBJ];
static uint64_t g_h[N_OBJ][2];
static int g_alive[N_OBJ];
static uint64_t g_model[N_OBJ];
static FxEntity g_player = {{0x1111, 0x2222}};
static int g_has_player = 1, g_car = -1 /* the pool slot the player sits in, -1 on foot */, g_visible = 1;
static float g_carpos[3] = {10.0f, 20.0f, 5.0f}, g_fwd[2] = {0.0f, 1.0f};
static int g_coords_ok = 1, g_local_ped_ok = 1;
static int g_spo_state = SPOONER_SPAWN_IDLE, g_spo_busy, g_spo_deliver = -1 /* slot delivered, -1 none */;
static uint32_t g_spo_id = 0x5000u;
static uint64_t g_spo_h[2];

typedef struct { uint64_t handler; int slots; uint64_t args[16]; } Rec;
static Rec g_rec[512];
static int g_rec_n, g_fails;

void stub_reset(void)
{
	memset(g_obj, 0, sizeof g_obj); memset(g_info, 0, sizeof g_info); memset(g_rec, 0, sizeof g_rec);
	g_rec_n = 0; g_fails = 0; g_has_player = 1; g_car = OBJ_CAR; g_visible = 1; g_coords_ok = 1; g_local_ped_ok = 1;
	g_carpos[0] = 10.0f; g_carpos[1] = 20.0f; g_carpos[2] = 5.0f; g_fwd[0] = 0.0f; g_fwd[1] = 1.0f;
	g_spo_state = SPOONER_SPAWN_IDLE; g_spo_busy = 0; g_spo_deliver = -1; g_spo_id = 0x5000u; g_spo_h[0] = g_spo_h[1] = 0;
	g_frame = 100; g_vehsubDisguise = 0; g_vehsubHeight = 50; g_vehsubDisguiseOn = 0;
	for (int i = 0; i < N_OBJ; ++i) {
		g_alive[i] = 1; g_h[i][0] = 0x1000u + (uint32_t)i; g_h[i][1] = 0x2000u + (uint32_t)i;
		g_model[i] = 0x7777000u + (uint32_t)i;
		*(uintptr_t*)&g_obj[i].b[0x20] = (uintptr_t)&g_info[i];
		*(uint64_t*)&g_info[i].b[0x60] = g_model[i];
	}
	/* local ped +0x50: the seated player's forward (float[2]) */
	memcpy(g_obj[OBJ_LOCAL].b + 0x50, g_fwd, 8);
}
void stub_foot(int slot) { g_car = slot; }
void stub_visible(int v) { g_visible = v; }
void stub_player(int on) { g_has_player = on; }
void stub_coords(int ok) { g_coords_ok = ok; }
void stub_local_ped(int ok) { g_local_ped_ok = ok; }
void stub_forward(float x, float y) { g_fwd[0] = x; g_fwd[1] = y; memcpy(g_obj[OBJ_LOCAL].b + 0x50, g_fwd, 8); }
void stub_kill(int slot) { g_alive[slot] = 0; }
void stub_deliver(int slot, uint64_t model) /* the Spooner request ends: a new object id and `slot` as the object */
{
	g_spo_state = SPOONER_SPAWN_IDLE;
	g_spo_deliver = slot;
	++g_spo_id;
	if (slot >= 0) { g_spo_h[0] = g_h[slot][0]; g_spo_h[1] = g_h[slot][1]; if (model) g_model[slot] = model, *(uint64_t*)&g_info[slot].b[0x60] = model; }
}
void stub_abort(void) { g_spo_state = SPOONER_SPAWN_IDLE; g_spo_deliver = -1; } /* no new object, same id */
int stub_count(void) { return g_rec_n; }
void stub_clear(void) { g_rec_n = 0; }
int stub_fails(void) { return g_fails; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
int stub_slots(int n) { return g_rec[n].slots; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }

static uintptr_t obj_of(uint64_t a, uint64_t b)
{
	for (int i = 0; i < N_OBJ; ++i) if (g_alive[i] && a == g_h[i][0] && b == g_h[i][1]) return (uintptr_t)&g_obj[i];
	return 0;
}
uint32_t fx_read32(uintptr_t a) { uint32_t v; memcpy(&v, (void*)a, 4); return v; }
uint64_t fx_read64(uintptr_t a)
{
	if (a == GAME_LOCAL_PED_POINTER) return g_local_ped_ok ? (uintptr_t)&g_obj[OBJ_LOCAL] : 0;
	uint64_t v; memcpy(&v, (void*)a, 8); return v;
}
uintptr_t fx_entity_from_handle(const uint64_t* handle) { return obj_of(handle[0], handle[1]); }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = g_player; return g_has_player; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; if (!g_coords_ok) return 0; out->x = g_carpos[0]; out->y = g_carpos[1]; out->z = g_carpos[2]; return 1; }
int fx_nearby_peds(float radius, FxEntity* out, int max) { (void)radius; (void)out; (void)max; return 0; }
int fx_nearby_vehicles(float radius, FxEntity* out, int max) { (void)radius; (void)out; (void)max; return 0; }
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { uint64_t a = fx_float(x), b = fx_float(y); return a | (b << 32); }
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; memcpy(&v, out, 12); return v; }
void fx_sound_ok(void) { }
void fx_sound_fail(void) { ++g_fails; }
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++]; r->handler = handler; r->slots = slots;
	for (int i = 0; i < slots && i < 16; ++i) r->args[i] = args[i];
	if (out) for (int i = 0; i < 4; ++i) out[i] = 0;
	if (!out) return;
	if (handler == 0x6eeeb50u && g_car >= 0) { out[0] = g_h[g_car][0]; out[1] = g_h[g_car][1]; }
	if (handler == 0x6f5e3a0u) out[0] = (uint64_t)g_visible;
}
/* spooner_spawn.c */
int spooner_spawn_request_loose_at(uint64_t model_hash, const float pos[3])
{
	Rec* r = &g_rec[g_rec_n++]; r->handler = 0x1fd8210u; r->slots = 4; r->args[0] = model_hash;
	for (int i = 0; i < 3; ++i) r->args[1 + i] = fx_float(pos[i]);
	if (g_spo_busy || g_spo_state != SPOONER_SPAWN_IDLE) return 0;
	g_spo_state = SPOONER_SPAWN_WAIT_OBJECT;
	return 1;
}
int spooner_spawn_state(void) { return g_spo_state; }
int spooner_spawn_last_status(void) { return 0; }
uint32_t spooner_spawn_object_id(void) { return g_spo_id; }
void spooner_spawn_handle(uint64_t out[2]) { out[0] = g_spo_h[0]; out[1] = g_spo_h[1]; }
"""

VEHICLE_OF_PED, IS_VISIBLE, SET_VISIBLE = 0x6eeeb50, 0x6f5e3a0, 0x6f60110
DETACH, ATTACH_PREP, ATTACH = 0x6f5b310, 0x6f62a10, 0x6f63bb0
CREATE = 0x1fd8210  # the Spooner creator behind spooner_spawn_request_loose_at
PIANO = 0xcf1460d522d05a67  # kFunnyHash[10]


class Funny(unittest.TestCase):
    """nearby_more_funny_tick: the v0.6 Funny car machine (nm_funny_tick) on the port's own blocks."""
    VEHICLE_OF_PED, IS_VISIBLE, SET_VISIBLE, DETACH, ATTACH_PREP, ATTACH, CREATE, PIANO = (
        VEHICLE_OF_PED, IS_VISIBLE, SET_VISIBLE, DETACH, ATTACH_PREP, ATTACH, CREATE, PIANO)

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        t = pathlib.Path(cls.tmp.name)
        (t / 's.c').write_text(FUNNY_STUB)
        lib = t / 'funny.so'
        p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-DNEARBY_MORE_TEST',
                            '-I', str(SRC), '-shared', '-fPIC', str(SRC / 'nearby_more.c'), str(SRC / 'spawn_nearby.c'),
                            str(t / 's.c'), '-o', str(lib)], capture_output=True, text=True)
        assert p.returncode == 0, p.stderr
        cls.lib = C.CDLL(str(lib))
        for name in ('nearby_more_funny_tick', 'nearby_more_funny_reset', 'stub_reset', 'stub_foot', 'stub_visible',
                     'stub_player', 'stub_coords', 'stub_local_ped', 'stub_forward', 'stub_kill', 'stub_deliver',
                     'stub_abort', 'stub_count', 'stub_clear', 'stub_fails', 'stub_handler', 'stub_slots', 'stub_arg',
                     'nearby_more_funny_hidden'):
            getattr(cls.lib, name).restype = None if name.endswith('tick') or name in ('nearby_more_funny_reset', 'stub_reset', 'stub_clear') else C.c_int
        for name in ('stub_foot', 'stub_visible', 'stub_player', 'stub_coords', 'stub_local_ped', 'stub_forward',
                     'stub_kill', 'stub_deliver', 'stub_abort'):
            getattr(cls.lib, name).argtypes = ([] if name == 'stub_abort' else [C.c_float, C.c_float] if name == 'stub_forward'
                                              else [C.c_int, C.c_uint64] if name == 'stub_deliver' else [C.c_int])
        cls.lib.stub_handler.restype, cls.lib.stub_handler.argtypes = C.c_uint64, [C.c_int]
        cls.lib.stub_arg.restype, cls.lib.stub_arg.argtypes = C.c_uint64, [C.c_int, C.c_int]
        cls.lib.stub_slots.restype, cls.lib.stub_slots.argtypes = C.c_int, [C.c_int]

    def setUp(self):
        self.lib.nearby_more_funny_reset()
        self.lib.stub_reset()

    def g(self, name):
        return C.c_int32.in_dll(self.lib, name)

    def tick(self):
        """One script tick; the recording starts empty, the fail counter and the world keep running."""
        self.lib.stub_clear()
        self.lib.nearby_more_funny_tick()

    def calls(self):
        return [(self.lib.stub_handler(i), self.lib.stub_slots(i), [self.lib.stub_arg(i, k) for k in range(self.lib.stub_slots(i))])
                for i in range(self.lib.stub_count())]

    def handlers(self):
        return [c[0] for c in self.calls()]

    def floats(self, call, base=1):
        return [struct.unpack('<f', struct.pack('<I', v & 0xffffffff))[0] for v in call[2][base:base + 3]]

    def test_off_and_on_foot_touch_nothing_and_refuse_once(self):
        lib = self.lib
        self.tick()
        self.assertEqual(self.calls(), [])                         # off, nothing owned: no game call
        self.g('g_vehsubDisguiseOn').value = 1
        lib.stub_foot(-1)
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED])   # 0x43dc2: the car query only
        self.assertEqual(lib.stub_fails(), 1)                      # 0x5c645(6) "Get in a vehicle", once per period
        self.tick()
        self.assertEqual(lib.stub_fails(), 1)                      # not every tick
        self.assertFalse(lib.nearby_more_funny_hidden())
        lib.stub_foot(2)                                           # OBJ_CAR2
        lib.stub_visible(0)
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.IS_VISIBLE])  # 0x43e21: invisible -> refuse
        self.assertEqual(lib.stub_fails(), 2)
        self.assertFalse(lib.nearby_more_funny_hidden())
        self.tick()
        self.assertEqual(lib.stub_fails(), 2)                      # one refusal per car
        self.g('g_vehsubDisguiseOn').value = 0
        self.tick()
        self.g('g_vehsubDisguiseOn').value = 1
        self.tick()
        self.assertEqual(lib.stub_fails(), 3)                      # off and on again: a fresh refusal

    def test_hide_spawn_attach_reheight_and_release(self):
        lib = self.lib
        self.g('g_vehsubDisguiseOn').value = 1
        self.g('g_vehsubDisguise').value = 10                      # Piano
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.IS_VISIBLE, self.SET_VISIBLE, self.CREATE])
        self.assertEqual(self.calls()[1][2], [0x1001, 0x2001])             # IS_ENTITY_VISIBLE(car), 2 slots
        self.assertEqual(self.calls()[2][1], 3)
        self.assertEqual(self.calls()[2][2], [0x1001, 0x2001, 0])             # hidden: SET_ENTITY_VISIBLE(car, 0)
        self.assertTrue(lib.nearby_more_funny_hidden())
        create = self.calls()[3]
        self.assertEqual(create[2][0], self.PIANO)
        # base = car position + forward * -6, z - 0.9 (v0.6 0x44ef2..0x44f30), forward (0, 1) of the seated ped
        self.assertEqual([round(v, 3) for v in self.floats(create)], [10.0, 14.0, 4.1])
        lib.stub_forward(1.0, 0.0)
        self.tick()                               # still waiting: no second request, no probe
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED])
        lib.stub_deliver(3, self.PIANO)                            # the Spooner request ends with the piano
        self.g('g_vehsubHeight').value = 150
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.DETACH, self.ATTACH_PREP, self.ATTACH])
        self.assertEqual(self.calls()[1][1], 4)
        self.assertEqual(self.calls()[1][2], [0x1003, 0x2003, 1, 1])          # DETACH(prop, 1, 1)
        self.assertEqual(self.calls()[2][1], 5)
        self.assertEqual(self.calls()[2][2], [0x1003, 0x2003, 0, 1, 0])       # SET_ENTITY_COLLISION(prop, 0, 1, 0)
        attach = self.calls()[3]
        self.assertEqual(attach[1], 14)
        self.assertEqual(attach[2][:4], [0x1003, 0x2003, 0x1001, 0x2001])    # {prop, car}
        self.assertEqual(struct.unpack('<i', struct.pack('<I', attach[2][4] & 0xffffffff))[0], -1)  # 0x9edb1
        self.assertEqual(struct.unpack('<f', struct.pack('<I', attach[2][6] & 0xffffffff))[0], 1.5)  # 150 cm
        self.assertEqual(attach[2][13], 2)                                   # 0x9ee03
        self.g('g_vehsubHeight').value = 80
        self.tick()                               # 0x43f01..0x43f39: the height alone reattaches
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.DETACH, self.ATTACH_PREP, self.ATTACH])
        self.assertAlmostEqual(struct.unpack('<f', struct.pack('<I', self.calls()[3][2][6] & 0xffffffff))[0], 0.8, places=6)
        self.tick()                               # same height: nothing
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED])
        self.g('g_vehsubDisguiseOn').value = 0
        self.tick()                               # off: detach, show the car, forget
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.DETACH, self.SET_VISIBLE])
        self.assertEqual(self.calls()[2][2], [0x1001, 0x2001, 1])
        self.assertFalse(lib.nearby_more_funny_hidden())
        self.tick()
        self.assertEqual(self.calls(), [])

    def test_other_car_leaving_the_car_and_a_dead_prop(self):
        lib = self.lib
        self.g('g_vehsubDisguiseOn').value = 1
        self.g('g_vehsubDisguise').value = 10                      # Piano, the model the request delivers
        self.tick()
        lib.stub_deliver(3, self.PIANO)
        self.tick()                               # attached to OBJ_CAR
        self.assertEqual(self.handlers()[-1], self.ATTACH)
        lib.stub_foot(-1)                                          # the player left the car
        self.tick()                               # 0x43ecf: no car -> the height path only
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED])
        lib.stub_foot(2)                                           # another car: release on the old one, hide the new one
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.DETACH, self.SET_VISIBLE])
        self.assertEqual(self.calls()[1][2][:2], [0x1003, 0x2003])            # the prop leaves the old car
        self.assertEqual(self.calls()[2][2][:2], [0x1001, 0x2001])            # the old car is shown
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.IS_VISIBLE, self.SET_VISIBLE, self.CREATE])
        self.assertEqual(self.calls()[2][2][:2], [0x1002, 0x2002])            # the new car is hidden
        lib.stub_deliver(3, self.PIANO)
        self.tick()
        self.assertEqual(self.handlers()[-1], self.ATTACH)
        self.assertEqual(self.calls()[-1][2][2:4], [0x1002, 0x2002])          # attached to the new car
        lib.stub_kill(3)                                           # the prop is deleted (Spooner remove row)
        self.tick()                               # port guard: dropped, a fresh request at once
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.CREATE])
        self.assertTrue(lib.nearby_more_funny_hidden())            # the row is still on: the car stays hidden
        self.g('g_vehsubDisguiseOn').value = 0
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.SET_VISIBLE])

    def test_busy_spooner_waits_and_gives_up_once_per_period(self):
        lib = self.lib
        self.g('g_vehsubDisguiseOn').value = 1
        self.tick()
        self.assertEqual(self.handlers()[-1], self.CREATE)
        lib.stub_abort()                                           # the request ends without a new object
        self.assertEqual(self.handlers()[-1], self.CREATE)
        for i in range(901):
            self.tick()
            if lib.stub_fails():
                break
        self.assertEqual(i, 900)                                   # 0x4416a..0x4418e: 900 frames of owned-prop life
        self.assertEqual(lib.stub_fails(), 1)
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED])   # the give-up release owns nothing to detach
        self.assertTrue(lib.nearby_more_funny_hidden())            # the row stays on: hidden, asking again
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.CREATE])  # and asks again at once
        self.g('g_vehsubDisguiseOn').value = 0
        self.tick()
        self.assertEqual(self.handlers(), [self.VEHICLE_OF_PED, self.SET_VISIBLE])


if __name__ == '__main__':
    unittest.main()
