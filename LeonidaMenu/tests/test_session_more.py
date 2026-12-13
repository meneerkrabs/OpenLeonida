"""Session options, second layer (src/session_more.c): decisions, flag words, row sites and constants pinned against
the v0.6 menu-ELF (when present) and run on a host driver. Rows stay inert (blockers S-LINK, S-CH45, S-GHOST)."""
import json
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent
ELF = pathlib.Path(os.environ.get('LEONIDA06_MENU_ELF', pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'))
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000
CC = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC)]

DRIVER = r'''
#include <stdio.h>
#include <string.h>
#include "session_more.h"
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) { (void)h; (void)a; (void)n; if (out) memset(out, 0, 32); }
int main(void) {
    for (int i = 0; i < 8; ++i) {
        printf("row|%s|%x|%x|%x|%x|%x\n", g_smRows[i].row, g_smRows[i].word, g_smRows[i].sites[0], g_smRows[i].sites[1],
               g_smRows[i].sites[2], g_smRows[i].sites[3]);
    }
    printf("find|%d|%d\n", sm_row("Friendly fire") != 0, sm_row("nope") != 0);
    printf("sync|%d|%d|%d|%d|%d|%d\n", sm_sync_area_gate(1, 1, 1, 0, 1), sm_sync_area_gate(0, 1, 1, 0, 1), sm_sync_area_gate(1, 0, 1, 0, 1),
           sm_sync_area_gate(1, 1, 0, 0, 1), sm_sync_area_gate(1, 1, 1, 1, 1), sm_sync_area_gate(1, 1, 1, 0, 2));
    printf("flags|%x|%x|%x|%x|%x\n", sm_sync_flags(0, 0, 0, 0), sm_sync_flags(5, 1, 0, 0), sm_sync_flags(0, 2, 1, 0),
           sm_sync_flags(1, 2, 1, 0x1234), sm_sync_flags(0, 3, 0, 0));
    printf("pop|%g|%g|%g|%g|%g|%g\n", sm_pop_radius(0), sm_pop_radius(29), sm_pop_radius(30), sm_pop_radius(200), sm_pop_radius(201),
           sm_pop_radius(120));
    printf("pops|%g|%g\n", sm_pop_radius_scaled(100), sm_pop_radius_scaled(500));
    printf("clamp|%d|%d|%d|%d\n", sm_radius_clamp(0), sm_radius_clamp(100), sm_radius_clamp(550), sm_radius_clamp(5000));
    printf("ffb|%d|%d|%d|%d|%d\n", sm_ff_damage_byte(0, 0, 0), sm_ff_damage_byte(1, 0, 0), sm_ff_damage_byte(0, 1, 1),
           sm_ff_damage_byte(7, 1, 0), sm_ff_damage_byte(1, 3, 3));
    printf("ffg|%d|%d|%d|%d|%d\n", sm_ff_gate(1, 0, 4, 0), sm_ff_gate(0, 0, 4, 0), sm_ff_gate(1, 1, 4, 0), sm_ff_gate(1, 0, 3, 0),
           sm_ff_gate(1, 0, 4, 1));
    printf("ffl|%d|%d|%d|%d|%d|%d\n", sm_ff_ignore_log(0, 0x191, 10, 0), sm_ff_ignore_log(1, 0x190, 10, 0), sm_ff_ignore_log(1, 0x191, 10, 0),
           sm_ff_ignore_log(1, 0x192, 10, 0), sm_ff_ignore_log(1, 0x190, 10, 9), sm_ff_ignore_log(1, 0x190, 10, 8));
    int lg;
    int e1 = sm_engine_adopt(0, 1, &lg); int l1 = lg;
    int e2 = sm_engine_adopt(1, 1, &lg); int l2 = lg;
    int e3 = sm_engine_adopt(0, 0, &lg);
    printf("eng|%d|%d|%d|%d|%d\n", e1, l1, e2, l2, e3);
    return 0;
}
'''


def vread(d, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v: off + va - v + n]
    raise KeyError(hex(va))


def dis(a, b):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(a)}', f'--stop-address={hex(b)}', str(ELF)],
                          capture_output=True, text=True).stdout


class SessionMore(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        t = pathlib.Path(tmp.name)
        (t / 'drv.c').write_text(DRIVER)
        subprocess.run(CC + [str(t / 'drv.c'), str(SRC / 'session_more.c'), str(SRC / 'session_overlay.c'), '-o', str(t / 'sm')],
                       check=True, timeout=60)
        out = subprocess.run([str(t / 'sm')], capture_output=True, text=True, timeout=30).stdout.splitlines()
        cls.by = {}
        for l in out:
            f = l.split('|')
            cls.by.setdefault(f[0], []).append(f[1:])
        cls.src = (SRC / 'session_more.c').read_text()
        cls.hdr = (SRC / 'session_more.h').read_text()
        cls.d = ELF.read_bytes() if ELF.exists() else None

    def one(self, k):
        return self.by[k][0]

    # ---------------------------------------------------------------- header + verifier
    def test_header_constants(self):
        for name, val in (('SM_NATIVE_POP_QUERY', 0x6f1b410), ('SM_NATIVE_POP_PAIR', 0x6fb9b40), ('SM_W_HOST', 0x119474),
                          ('SM_W_SYNC_AREA', 0x119478), ('SM_W_POP_RADIUS', 0x119fac), ('SM_W_FLAGS_IN', 0x119fa4),
                          ('SM_W_FF', 0x16282c), ('SM_W_FF_LIVE', 0x162830), ('SM_W_ROLE', 0x162834), ('SM_W_ENGINE', 0x162c90),
                          ('SM_W_ROLE2', 0x178d80), ('SM_W_OUT', 0x178d84), ('SM_W_FLAGS_OUT', 0x16f8a0), ('SM_W_DMG_BYTE', 0x16e817),
                          ('SM_POP_MIN', 30), ('SM_POP_MAX', 200), ('SM_POP_TICK', 0x1e), ('SM_POP_LOG', 0x12c)):
            m = re.search(r'#define\s+%s\s+(0x[0-9a-fA-F]+|\d+)u?\b' % name, self.hdr)
            self.assertIsNotNone(m, name)
            self.assertEqual(int(m.group(1), 0), val, name)

    def test_verifier_zero_mismatches(self):
        if not ELF.exists():
            self.skipTest('no v0.6 menu-ELF')
        r = subprocess.run(['python3', str(REPO / 'tools' / 'v06_port.py'), '--elf', str(ELF), '--verify', str(SRC / 'session_more.h')],
                           capture_output=True, text=True, timeout=120)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(json.loads(r.stdout)['mismatches'], [])

    @unittest.skipUnless(ELF.exists(), 'no v0.6 menu-ELF')
    def test_natives_in_elf(self):
        for site, want in ((0x7f37a, 0x6f1b410), (0x7f317, 0x6fb9b40)):
            m = re.search(r'movl\s+\$0x([0-9a-f]+),\s*%edi', dis(site, site + 8))
            self.assertIsNotNone(m, hex(site))
            self.assertEqual(int(m.group(1), 16) + BIAS, want, hex(site))

    # ---------------------------------------------------------------- rows
    def test_row_table_matches_overlay_words(self):
        rows = self.by['row']
        self.assertEqual(len(rows), 8)
        ov = (SRC / 'session_overlay.c').read_text()
        for label, word, s0, s1, s2, s3 in rows:
            m = re.search(r'"Session options", "%s",\s+0x([0-9a-f]+),.*?0x([0-9a-f]+), "B-' % re.escape(label), ov)
            self.assertIsNotNone(m, label)
            self.assertEqual(int(word, 16), int(m.group(1), 16), label)       # same word as session_overlay
            self.assertEqual(int(s0, 16), int(m.group(2), 16), label)         # same primary site
        self.assertEqual(self.one('find'), ['1', '0'])

    @unittest.skipUnless(ELF.exists(), 'no v0.6 menu-ELF')
    def test_every_site_reads_its_word(self):
        for label, word, *sites in self.by['row']:
            w = int(word, 16)
            ok = {w} | ({0x162830} if label == 'Friendly fire' else set())   # consumers read the live copy
            for s in sites:
                s = int(s, 16)
                if not s:
                    continue
                text = dis(s, s + 0x10)
                self.assertTrue(any(re.search(r'#\s+0x%x\b' % x, text) for x in ok), '%s site %x' % (label, s))

    # ---------------------------------------------------------------- decisions pinned to ELF constants
    @unittest.skipUnless(ELF.exists(), 'no v0.6 menu-ELF')
    def test_constants_in_elf(self):
        f = lambda va: struct.unpack('<f', vread(self.d, va, 4))[0]
        self.assertEqual((f(0xd3798), f(0xd38d4)), (30.0, 200.0))
        self.assertAlmostEqual(f(0xd395c), 1.4, places=6)
        self.assertEqual(vread(self.d, 0x7f191 + 2, 1), bytes([0x1e]))           # cmpl $0x1e,%eax
        self.assertEqual(vread(self.d, 0x7f349 + 1, 4), struct.pack('<I', 0xc8))  # cmpl $0xc8,%eax
        self.assertIn('cmpl\t$0x1f', dis(0x7eff1 - 6, 0x7eff4))                   # sync-area log-rate window
        self.assertIn('cmpl\t$0x1d', dis(0x7f2ed, 0x7f2f0))                       # jbe: query every 0x1e frames
        self.assertIn('cmpl\t$0x12c', dis(0x7f417, 0x7f41c))
        self.assertEqual(vread(self.d, 0x8d8aa + 3, 2), struct.pack('<H', 0xfe70))
        self.assertEqual(vread(self.d, 0x8d8a1 + 2, 4), struct.pack('<I', (-0x191) & 0xffffffff))

    def test_sync_area_gate(self):
        self.assertEqual(self.one('sync'), ['1', '0', '0', '0', '0', '0'])

    def test_sync_flags(self):
        self.assertEqual([int(x, 16) for x in self.one('flags')], [0, 3, 0xc, 0x12340d, 0])

    def test_pop_radius(self):
        self.assertEqual(self.one('pop'), ['30', '30', '30', '200', '200', '120'])
        self.assertEqual(self.one('pops'), ['140', '280'])

    def test_radius_clamp_uses_row_range(self):
        self.assertEqual(self.one('clamp'), ['100', '100', '550', '1000'])

    def test_friendly_fire_consumers(self):
        self.assertEqual(self.one('ffb'), ['0', '4', '3', '5', '7'])
        self.assertEqual(self.one('ffg'), ['1', '0', '0', '0', '0'])
        # ff==0 logs; ids 0x191..0x191+0xfe6f log; any other id only when the last log is <= 1 frame old
        self.assertEqual([int(x) for x in self.one('ffl')], [1, 0, 1, 1, 1, 0])

    def test_engine_adopt(self):
        self.assertEqual(self.one('eng'), ['1', '1', '1', '0', '0'])

    # ---------------------------------------------------------------- housekeeping
    def test_blockers_named_and_inert(self):
        for name in ('S-LINK', 'S-CH45', 'S-GHOST'):
            self.assertIn(name, self.src)
        self.assertNotIn('fx_write', self.src)
        self.assertNotIn('fx_native(', self.src)
        self.assertNotIn('fx_call', self.src)


if __name__ == '__main__':
    unittest.main()
