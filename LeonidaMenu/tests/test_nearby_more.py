"""nearby_more.c: 9 rows (kFunNearby 8-10, kVehsubFunny 0-2, kVehsubSpawnOptions 1/3/4). Host-compiled against the fx
stub; tables and constants are re-read from leonida06-menu.elf when present."""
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
        cmd = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-I', str(SRC), str(t / 'm.c'), str(SRC / 'nearby_more.c'),
               str(SRC / 'spawn_nearby.c'), str(HERE / 'fx_host_stub.c'), '-o', str(t / 'm')]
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

    def test_verifier(self):
        r = subprocess.run(['python3', str(HERE.parents[1] / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                            str(SRC / 'nearby_more.h')], capture_output=True, text=True)
        self.assertIn('"mismatches": []', r.stdout, r.stdout + r.stderr)


if __name__ == '__main__':
    unittest.main()
