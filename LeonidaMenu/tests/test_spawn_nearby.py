"""Spawn Options Menu (rows 1/3/4) and kFunNearby (rows 8/9/10): addresses, slots and constants of spawn_nearby.c
pinned to the v0.6 ELF. Handler addresses are the dispatcher constant + 0x400000. Immediates and rodata are re-read
from leonida06-menu.elf when it is present."""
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

# (define, dispatcher .text site, v0.6 constant)
NATIVES = [
    ('SN_N_STYLE_PREP', 0x63bb1, 0x6da0790),
    ('SN_N_STYLE_APPLY', 0x63bd2, 0x6d93a60),
    ('SN_N_STRIP_STEP', 0x265b, 0x6c5c570),
    ('SN_N_STRIP_PLAYER', 0x2562, 0x6c7c390),
]
FLOATS = {0xd3704: 400.0, 0xd399c: 900.0, 0xd39c4: 22500.0}
# row -> v0.6 global (menu .bss/.data, no bias)
GLOBALS = {'Aircraft spawn in the air': 0x1465d0, 'Random style': 0x141210, 'Spawn customized': 0x141214,
           'Strip everyone (loop)': 0x13cf10}
DEFINES = {'SN_AIR_ZDELTA': '400.0f', 'SN_AIR_TABLE_ENTRIES': '327u', 'SN_AIR_FIRST_INDEX': '218u',
           'SN_AIR_COUNT': '109u', 'SN_STYLE_DELAY_RANDOM': '5u', 'SN_STYLE_DELAY_CUSTOM': '5u',
           'SN_STYLE_DELAY_CUSTOM_RANDOM': '0x5au', 'SN_STYLE_CATEGORIES': '117u', 'SN_STYLE_CACHE_BYTES': '0x3b0u',
           'SN_STRIP_NEAREST_RADIUS_SQ': '900.0f', 'SN_STRIP_RADIUS_DEFAULT': '40', 'SN_STRIP_RADIUS_CAP': '150',
           'SN_STRIP_RADIUS_CAP_SQ': '22500.0f', 'SN_STRIP_SCAN_MAX': '0x258u', 'SN_STRIP_COLLECT_MAX': '32u',
           'SN_STRIP_STEP_FRAMES': '4u', 'SN_STRIP_LOOP_FRAMES': '30u', 'SN_STRIP_PED_MODEL_SKIP': '0xf6a70676u'}


def rd(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]


def dis(va, n=8):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(va)}',
                           f'--stop-address={hex(va + n)}', str(ELF)], capture_output=True, text=True).stdout


STUB = r"""
#include <stdint.h>
#include <stdio.h>
#include "spawn_nearby.h"
int main(void) {
	for (int i = 0; i < SN_ROWS; i++) if (!spawn_nearby_blocker(i)) return 1;
	if (spawn_nearby_blocker(SN_ROWS) || spawn_nearby_blocker(-1)) return 2;
	uint64_t h0 = spawn_nearby_aircraft_hash(0), hl = spawn_nearby_aircraft_hash(SN_AIR_COUNT - 1);
	printf("air %llx %llx %llx\n", (unsigned long long)h0, (unsigned long long)hl, (unsigned long long)spawn_nearby_aircraft_hash(SN_AIR_COUNT));
	printf("dz %g %g %g %g %g\n", spawn_nearby_aircraft_dz(h0, 1, 0, 0), spawn_nearby_aircraft_dz(h0, 0, 0, 0),
	       spawn_nearby_aircraft_dz(h0, 1, 1, 0), spawn_nearby_aircraft_dz(h0, 1, 0, 1), spawn_nearby_aircraft_dz(0x1234, 1, 0, 0));
	uint32_t a, b;
	spawn_nearby_style_timers(100, 1, 0, &a, &b); printf("t1 %u %u\n", a, b);
	spawn_nearby_style_timers(100, 0, 1, &a, &b); printf("t2 %u %u\n", a, b);
	spawn_nearby_style_timers(100, 1, 1, &a, &b); printf("t3 %u %u\n", a, b);
	spawn_nearby_style_timers(100, 0, 0, &a, &b); printf("t4 %u %u\n", a, b);
	printf("due %d %d %d\n", spawn_nearby_style_due(10, 0), spawn_nearby_style_due(10, 11), spawn_nearby_style_due(11, 11));
	uint64_t ar[3]; spawn_nearby_style_args(1, 2, 0x5fbd8e4d, ar); printf("args %llx %llx %llx\n", (unsigned long long)ar[0], (unsigned long long)ar[1], (unsigned long long)ar[2]);
	printf("rad %g %g %g\n", spawn_nearby_strip_radius_sq(40), spawn_nearby_strip_radius_sq(150), spawn_nearby_strip_radius_sq(300));
	printf("loop %d %d\n", spawn_nearby_strip_loop_due(129, 100), spawn_nearby_strip_loop_due(130, 100));
	return 0;
}
"""


class SpawnNearby(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        t = pathlib.Path(cls.tmp.name)
        (t / 'm.c').write_text(STUB)
        obj = t / 'sn.o'
        w = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC), '-c',
                            str(SRC / 'spawn_nearby.c'), '-o', str(obj)], capture_output=True, text=True)
        assert w.returncode == 0, w.stderr
        b = subprocess.run(['cc', '-std=gnu17', '-I', str(SRC), str(t / 'm.c'), str(obj), '-o', str(t / 'm')],
                           capture_output=True, text=True)
        assert b.returncode == 0, b.stderr
        r = subprocess.run([t / 'm'], capture_output=True, text=True)
        cls.rc, cls.out = r.returncode, r.stdout

    def test_host_run(self):
        self.assertEqual(self.rc, 0, self.out)

    def test_aircraft(self):
        self.assertIn('air 964e35f77d2e6f77 ', self.out)
        self.assertIn('dz 400 0 0 0 0', self.out)

    def test_aircraft_table_in_elf(self):
        if not ELF.exists():
            self.skipTest('v0.6 ELF not present')
        data = ELF.read_bytes()
        hashes = [struct.unpack('<Q', rd(data, 0xf1e30 + i * 16, 8))[0] for i in range(218, 327)]
        src = (SRC / 'spawn_nearby.c').read_text()
        got = [int(x, 16) for x in re.findall(r'0x([0-9a-f]{16})ull', src)]
        self.assertEqual(got, hashes)
        self.assertEqual(len(got), 109)
        self.assertIn('last %x' % hashes[-1], 'last %x' % got[-1])

    def test_style_timers(self):
        self.assertIn('t1 105 0', self.out)    # (100+5)|1
        self.assertIn('t2 0 105', self.out)    # (100+5)|1
        self.assertIn('t3 105 191', self.out)  # (100+5)|1, (100+0x5a)|1
        self.assertIn('t4 0 0', self.out)
        self.assertIn('due 0 0 1', self.out)
        self.assertIn('args 1 2 5fbd8e4d', self.out)

    def test_strip_helpers(self):
        self.assertIn('rad 1600 22500 22500', self.out)
        self.assertIn('loop 0 1', self.out)

    def test_defines_match_source_text(self):
        src = (SRC / 'spawn_nearby.h').read_text()
        for name, site, const in NATIVES:
            m = re.search(r'#define %s 0x([0-9a-f]+)u\s*/\* v0\.6 0x([0-9a-f]+)' % name, src)
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16), const + BIAS, name)
            self.assertEqual(int(m.group(2), 16), site, name)
        for name, val in DEFINES.items():
            self.assertRegex(src, r'#define %s %s\b' % (name, re.escape(val)))
        self.assertEqual(327 - 218, 109)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_natives_in_elf(self):
        for name, site, const in NATIVES:
            self.assertIn('$0x%x, %%edi' % const, dis(site), name)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_constants_in_elf(self):
        data = ELF.read_bytes()
        for va, val in FLOATS.items():
            self.assertEqual(struct.unpack('<f', rd(data, va, 4))[0], val, hex(va))
        self.assertEqual(struct.unpack('<i', rd(data, 0x1186ac, 4))[0], 40)
        self.assertIn('$0x96, %eax', dis(0x60360, 6))
        self.assertIn('$0x258, %r14d', dis(0x603a7, 7))
        self.assertIn('$0x1e, %eax', dis(0x219c5, 3))
        self.assertIn('$0x4, %eax', dis(0x24fa, 3))
        self.assertIn('$0x1470, %rdx', dis(0x6335, 7))
        self.assertIn('$-0x17, %ecx', dis(0x6a87, 3))
        self.assertIn('pushq\t$0x5a', dis(0x16f00, 2))
        self.assertIn('$0x5, %eax', dis(0x16eda, 3))

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_globals_in_elf(self):
        pins = {0x6034: 0x1465d0, 0x16ec6: 0x141210, 0x16ee6: 0x141214, 0x24e1: 0x13cf10}
        for site, g in pins.items():
            self.assertIn('# 0x%x' % g, dis(site, 8), hex(site))

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_row_hosts_in_table(self):
        """Each row's menu entry points at the pinned global, read from the ELF row table (.data.rel.ro)."""
        data = ELF.read_bytes()
        for label, g in GLOBALS.items():
            pat = label.encode() + b'\0'
            va_str = None
            for m in re.finditer(re.escape(pat), data):
                for v, off, sz in SEGS:
                    if off <= m.start() < off + sz:
                        va_str = v + m.start() - off
                if va_str is None:
                    continue
                for p in re.finditer(re.escape(struct.pack('<Q', va_str)), data):
                    for v, off, sz in SEGS:
                        if off <= p.start() < off + sz:
                            va = v + p.start() - off
                    if struct.unpack('<Q', rd(data, va + 8, 8))[0] == g:
                        break
                else:
                    continue
                break
            else:
                self.fail(label)

    def test_verify_zero_mismatches(self):
        r = subprocess.run(['python3', str(REPO / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                            str(SRC / 'spawn_nearby.h')], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        import json
        self.assertEqual(json.loads(r.stdout)['mismatches'], [])


if __name__ == '__main__':
    unittest.main()
