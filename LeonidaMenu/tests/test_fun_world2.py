"""Fun world (p212) and Funny car (p177): addresses, slots and constants of fun_world2.c pinned to the v0.6 ELF.

Handler addresses are the dispatcher constant + 0x400000. Every immediate and rodata value is re-read from
leonida06-menu.elf when it is present; the rest is pinned literally."""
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
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000

# (define, dispatcher .text site, v0.6 constant, slots)
NATIVES = [
    ('FW2_N_SET_ENTITY_VELOCITY', 0x3817d, 0x6b61490, 4),
    ('FW2_N_DETACH', 0x9ee12, 0x6b5b310, 4),
    ('FW2_N_ATTACH_PREP', 0x9ee2b, 0x6b62a10, 5),
    ('FW2_N_ATTACH', 0x9ee40, 0x6b63bb0, 14),
    ('FW2_N_GET_PED_VEHICLE', 0x43dc2, 0x6aeeb50, 3),
]
FLOATS = {0xd36e8: -5.0, 0xd3a80: 12.0, 0xd3a7c: 100.0, 0xd3a74: 32.0}
DISGUISE_PROPS = [0x54fb846b4b7d7821, 0x5bf44c7b7cc9fe4f, 0x37dc370ee2ede8fc, 0xeb20ccf9e20a45e8,
                  0x94a3f84147ae8483, 0x562d22a2b2a59d6a, 0x2c89e0d0dc2be180, 0xe59f5e488a5ed79f,
                  0xf58da3b9f8cc282e, 0xbfbe1f3f93a833ce, 0xcf1460d522d05a67, 0xb76fdf33b290c7ea]
DISGUISE_INDEX_MAP = [0, 1, 45, 39, 21, 19, 31, 25, 17, 35, 20, 12]  # .rodata 0x1024bc
# row globals (menu .data/.bss, no bias)
GLOBALS = {'No gravity': 0x1559c0, 'Meteor shower': 0x155bd0, 'Fireworks': 0x1559dc, 'Money rain': 0x1559e0,
           'Black hole': 0x1585f8, 'Black hole strength': 0x119404, 'Black hole follows aim': 0x1591a8,
           'Disguise': 0x1848e0, 'Height (m)': 0x11a07c, 'Disguise my car': 0x182dc0}


def rd(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]


def dis(va, n=8):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(va)}',
                           f'--stop-address={hex(va + n)}', str(ELF)], capture_output=True, text=True).stdout


STUB = r"""
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "fun_world2.h"
typedef struct { uintptr_t h; int slots; uint64_t a[14]; } Call;
Call calls[16]; int ncalls;
void fx_native(uintptr_t h, const uint64_t* a, int s, uint64_t o[4]) { Call* c = &calls[ncalls++]; c->h = h; c->slots = s; for (int i = 0; i < s; i++) c->a[i] = a[i]; if (o) memset(o, 0, 32); }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
uint64_t fx_float(float v) { return 0; } uint64_t fx_xy(float x, float y) { return 0; }
FxVec3 fx_vec3(const uint64_t o[4]) { FxVec3 v = {0}; return v; }
int fx_player(FxEntity* o) { return 0; } int fx_coords(FxEntity e, FxVec3* o) { return 0; }
int fx_nearby_peds(float r, FxEntity* o, int m) { return 0; } int fx_nearby_vehicles(float r, FxEntity* o, int m) { return 0; }
void fx_sound_ok(void) {} void fx_sound_fail(void) {}
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) { return 0; }
uint64_t fx_read64(uintptr_t a) { return 0; } uint32_t fx_read32(uintptr_t a) { return 0; }
static uint32_t f32(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
int main(void) {
	float o[3] = {10, 20, 30}; Fw2Request r;
	if (fun_world2_money_request(44, o, 1, 2, 5, &r)) return 1;
	if (!fun_world2_money_request(90, o, 3, 7, 0, &r)) return 2;
	printf("money %llx %g %g %g %g %g %g %d %s\n", (unsigned long long)r.model, r.pos[0], r.pos[1], r.pos[2], r.vel[0], r.vel[1], r.vel[2], r.cash, r.name);
	fun_world2_money_request(0, o, 0, 0, 2500, &r); printf("cash %d\n", r.cash);
	FxEntity p = {{0xaa, 0xbb}}, c = {{0xcc, 0xdd}}, z = {{0, 0}};
	if (fun_world2_height_attach(z, c, 50) || fun_world2_height_attach(p, z, 50) || fun_world2_height_attach(p, p, 50) || ncalls) return 3;
	if (!fun_world2_height_attach(p, c, -100)) return 4;
	for (int i = 0; i < ncalls; i++) { printf("call %llx %d", (unsigned long long)calls[i].h, calls[i].slots); for (int k = 0; k < calls[i].slots; k++) printf(" %llx", (unsigned long long)calls[i].a[k]); printf("\n"); }
	printf("z %x\n", f32(-1.0f));
	for (int i = 0; i < FW2_ROWS; i++) if (!fun_world2_blocker(i)) return 5;
	return 0;
}
"""


class FunWorld2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        t = pathlib.Path(cls.tmp.name)
        (t / 'm.c').write_text(STUB)
        exe = t / 'm'
        obj = t / 'fw2.o'
        w = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC), '-c',
                            str(SRC / 'fun_world2.c'), '-o', str(obj)], capture_output=True, text=True)
        assert w.returncode == 0, w.stderr
        b = subprocess.run(['cc', '-std=gnu17', '-w', '-I', str(SRC), str(t / 'm.c'), str(obj), '-o', str(exe)],
                           capture_output=True, text=True)
        assert b.returncode == 0, b.stderr
        r = subprocess.run([exe], capture_output=True, text=True)
        cls.rc, cls.out = r.returncode, r.stdout

    def test_host_run(self):
        self.assertEqual(self.rc, 0, self.out)

    def test_money_request(self):
        self.assertIn('money cc8b2ec5037e818d 8 22 42 0 0 -1 1000 Money rain', self.out)
        self.assertIn('cash 2500', self.out)

    def test_attach_lanes(self):
        lines = [l for l in self.out.splitlines() if l.startswith('call ')]
        self.assertEqual(lines[0], 'call 6f5b310 4 aa bb 1 1')
        self.assertEqual(lines[1], 'call 6f62a10 5 aa bb 0 1 0')
        # prop, car, bone -1, xy 0, z = -100 / 100 = -1.0f, rest 0, slot 13 = 2
        want = ['aa', 'bb', 'cc', 'dd', 'ffffffffffffffff', '0', 'bf800000'] + ['0'] * 6 + ['2']
        self.assertEqual(lines[2], 'call 6f63bb0 14 ' + ' '.join(want))

    def test_defines_match_source_text(self):
        src = (SRC / 'fun_world2.h').read_text()
        for name, site, const, slots in NATIVES:
            m = re.search(r'#define %s 0x([0-9a-f]+)u\s*/\* v0\.6 0x([0-9a-f]+), (\d+) slots' % name, src)
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16), const + BIAS, name)
            self.assertEqual(int(m.group(2), 16), site, name)
            self.assertEqual(int(m.group(3)), slots, name)
        self.assertIn('0xcc8b2ec5037e818dull', src)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_natives_in_elf(self):
        for name, site, const, slots in NATIVES:
            self.assertIn('$0x%x, %%edi' % const, dis(site), name)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_constants_in_elf(self):
        data = ELF.read_bytes()
        for va, val in FLOATS.items():
            self.assertEqual(struct.unpack('<f', rd(data, va, 4))[0], val, hex(va))
        self.assertIn('-0x3374d13afc817e73', dis(0x340c0, 12))
        self.assertEqual(struct.unpack('<q', struct.pack('<Q', 0xcc8b2ec5037e818d))[0], -0x3374d13afc817e73)
        self.assertEqual(struct.unpack('<i', rd(data, 0x11a07c, 4))[0], 50)       # Height default
        self.assertEqual(struct.unpack('<i', rd(data, 0x11902c, 4))[0], 10000)    # money slider default
        self.assertEqual(list(rd(data, 0x1024bc, 12)), DISGUISE_INDEX_MAP)
        got = [struct.unpack('<Q', rd(data, 0xfb260 + 16 * i, 8))[0] for i in DISGUISE_INDEX_MAP]
        self.assertEqual(got, DISGUISE_PROPS)
        # cadence 45, draws 11, cash fallback 1000, request 4-slot queue, divide by 100
        self.assertIn('$0x2d', dis(0x3401e, 3))
        self.assertIn('$0xb', dis(0x3402d, 3))
        self.assertIn('$0x3e8', dis(0x340af, 6))
        self.assertIn('$0x4', dis(0x9ee0b, 2))

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_row_globals_in_elf(self):
        data = ELF.read_bytes()
        want = {0xcebc0 + 0x40 * i: a for i, a in enumerate(
            [0x1559c0, 0x155bd0, 0x1559dc, 0x1559e0, 0, 0x1585f8, 0x119404, 0x1591a8])}
        want.update({0xcca30: 0x1848e0, 0xcca70: 0x11a07c, 0xccab0: 0x182dc0})
        for rec, addr in want.items():
            self.assertEqual(struct.unpack('<Q', rd(data, rec + 0x10, 8))[0], addr, hex(rec))
        self.assertEqual(sorted(a for a in GLOBALS.values()), sorted(a for a in want.values() if a))

    def test_verifier_clean(self):
        r = subprocess.run(['python3', str(REPO / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                            str(SRC / 'fun_world2.h')], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('"mismatches": []', r.stdout)


if __name__ == '__main__':
    unittest.main()
