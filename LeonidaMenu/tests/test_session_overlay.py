"""Session options (8 rows) + Overlay Menu (5 rows): addresses, slots, words and constants pinned against
src/session_overlay.c (host driver built on the fly) and, when the v0.6 menu-ELF is present, against its bytes.
Every row is inert (blocker named); the test pins that too."""
import pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
BIAS = 0x400000
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
CC = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-DSESSION_OVERLAY_TEST', '-I' + str(SRC)]

DRIVER = r'''
#include <stdio.h>
#include <string.h>
#include "session_overlay.h"
static uint64_t last_a[6]; static uintptr_t last_h; static int last_n, calls; static uint64_t ret0;
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
	last_h = h; last_n = n; ++calls; memcpy(last_a, a, n * 8);
	if (out) { out[0] = ret0; out[1] = out[2] = out[3] = 0; }
}
int main(void) {
	for (int i = 0; i < SO_ROWS; i++)
		printf("row|%s|%s|%x|%d|%d|%d|%d|%x|%d\n", g_soRows[i].page, g_soRows[i].row, g_soRows[i].word,
		       g_soRows[i].init, g_soRows[i].min, g_soRows[i].max, g_soRows[i].step, g_soRows[i].site,
		       so_row_live(i));
	for (int i = 0; i < 5; i++) printf("popctl|%x|%u|%x\n", g_soPopctl[i][0], g_soPopctl[i][1], g_soPopctl[i][2]);
	printf("role|%d|%d|%d|%d|%d|%d\n", so_role(0, 0, 0, 0), so_role(1, 0, 0, 0), so_role(1, 6, 5, 5),
	       so_role(1, 7, 5, 6), so_role(0, 6, 0, 6), so_role(1, 4, 5, 6));
	printf("radius|%g|%g|%g|%g|%g\n", so_radius_limit(500, 0), so_radius_limit(500, 1), so_radius_limit(0x4f, 0),
	       so_radius_limit(0x50, 0), so_radius_limit(100, 1));
	printf("oor|%d|%d|%d|%d\n", so_out_of_range(500.5f, 500, 0), so_out_of_range(500, 500, 0),
	       so_out_of_range(470, 500, 1), so_out_of_range(470, 500, 0));
	printf("tag|%d|%d|%d|%d|%d\n", so_name_tag_gate(1, 399.9f, 1), so_name_tag_gate(1, 400, 1),
	       so_name_tag_gate(0, 10, 0), so_name_tag_gate(1, 10, 2), so_name_tag_los_due(18, 10));
	printf("tagdue|%d|%d\n", so_name_tag_los_due(17, 10), so_name_tag_los_due(4, 0xfffffffcu));
	FxEntity a = {{0x11, 0x22}}, b = {{0x33, 0x44}};
	ret0 = 3; int los = so_name_tag_los(a, b);
	printf("los|%d|%lx|%d|%d|%lx|%lx|%lx|%lx|%lx|%lx\n", los, (unsigned long)last_h, last_n, calls,
	       (unsigned long)last_a[0], (unsigned long)last_a[1], (unsigned long)last_a[2],
	       (unsigned long)last_a[3], (unsigned long)last_a[4], (unsigned long)last_a[5]);
	ret0 = 2; printf("los0|%d\n", so_name_tag_los(a, b));
	printf("bar|%d|%d|%d\n", so_status_bar_gate(1, 1), so_status_bar_gate(1, 0), so_status_bar_gate(0, 1));
	printf("ping|%s|%s|%s|%s|%s\n", so_ping_colour(0), so_ping_colour(0x4f), so_ping_colour(0x50),
	       so_ping_colour(0x95), so_ping_colour(0x96));
	printf("ghost|%d|%d|%d\n", so_ghost_error_mm(-1.0f), so_ghost_error_mm(0.0f), so_ghost_error_mm(1.2345f));
	SoFps s; so_fps_init(&s);
	printf("fps0|%u|%u|%ld\n", s.fps, s.tenths, (long)s.last_us);
	int r0 = so_fps_step(&s, 1000000, 100);          /* first call: window restart */
	int r1 = so_fps_step(&s, 1400000, 112);          /* 400 ms < 500 ms: no sample */
	int r2 = so_fps_step(&s, 2000000, 160);          /* 1 s, 60 frames */
	int r3 = so_fps_step(&s, 2600000, 160);          /* same frame: nothing */
	printf("fps|%d|%d|%d|%d|%u|%u\n", r0, r1, r2, r3, s.fps, s.tenths);
	int r4 = so_fps_step(&s, 2600000 + 3000000, 220);   /* 3 s gap >= 0x2dc6c1 us: restart, no sample */
	printf("fpsgap|%d|%u\n", r4, s.fps);
	so_fps_step(&s, 5600000 + 1000000, 280);
	so_fps_step(&s, 6600000 + 500000, 305);
	printf("fps2|%u|%u\n", s.fps, s.tenths);
	printf("col|%x|%x|%x|%x|%x\n", so_fps_colour(60), so_fps_colour(0x1c), so_fps_colour(0x1b),
	       so_fps_colour(0x14), so_fps_colour(0x13));
	puts("end");
	return 0;
}
'''


def run():
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t)
        (t / 'drv.c').write_text(DRIVER)
        subprocess.run(CC + [str(t / 'drv.c'), str(SRC / 'session_overlay.c'), '-o', str(t / 'so')],
                       check=True, timeout=60)
        return subprocess.run([str(t / 'so')], capture_output=True, text=True, timeout=30).stdout.splitlines()


def elf_read(va, n):
    d = ELF.read_bytes()
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v:off + va - v + n]


def dis(a, b):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(a)}',
                           f'--stop-address={hex(b)}', str(ELF)], capture_output=True, text=True).stdout


class SessionOverlay(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.out = run()
        cls.by = {}
        for l in cls.out:
            f = l.split('|')
            cls.by.setdefault(f[0], []).append(f[1:])
        cls.src = (SRC / 'session_overlay.c').read_text()

    def test_end(self):
        self.assertEqual(self.out[-1], 'end')

    # ---- row table: words, ranges, sites, inertness ----
    def test_rows(self):
        rows = [(r[0], r[1], int(r[2], 16), *map(int, r[3:7]), int(r[7], 16), int(r[8])) for r in self.by['row']]
        want = [
            ('Session options', 'Host the world', 0x119474, 1, 0, 0, 0, 0x3da93, 0),
            ('Session options', 'Sync area (peds + traffic)', 0x119478, 1, 0, 0, 0, 0x7eef9, 0),
            ('Session options', 'Shared world up to (m)', 0x119fa8, 500, 100, 1000, 50, 0x827be, 0),
            ('Session options', 'Friendly fire', 0x16282c, 0, 0, 0, 0, 0x3da85, 0),
            ('Session options', 'Show name tag', 0x119780, 1, 0, 0, 0, 0x7d41a, 0),
            ('Session options', 'Status bar (top of the screen)', 0x119640, 1, 0, 0, 0, 0x3d790, 0),
            ('Session options', 'Debug overlay', 0x16d6d4, 0, 0, 0, 0, 0x7d61d, 0),
            ('Session options', 'Sync engine (set by the session)', 0x162c90, 0, 0, 0, 0, 0x3c464, 0),
            ('Overlay Menu', 'FPS', 0x184fa0, 0, 0, 0, 0, 0x50788, 0),
            ('Overlay Menu', 'Frame time (ms)', 0x184fa4, 0, 0, 0, 0, 0x51e3c, 0),
            ('Overlay Menu', 'CPU temperature', 0x184fa8, 0, 0, 0, 0, 0x50797, 0),
            ('Overlay Menu', 'GPU temperature', 0x184fac, 0, 0, 0, 0, 0x507a4, 0),
            ('Overlay Menu', 'Fan speed', 0x184fb0, 0, 0, 0, 0, 0x507b1, 0),
        ]
        self.assertEqual(rows, want)

    def test_blockers_named(self):
        for name in ('B-ROLE', 'B-CH45', 'B-GHOST', 'B-TAGDRAW', 'B-STATUSUI', 'B-DEBUGUI', 'B-RENDER', 'B-SENSOR'):
            self.assertIn(name + ':', self.src)

    # ---- natives ----
    def test_name_tag_los_call(self):
        f = self.by['los'][0]
        self.assertEqual(f[:4], ['1', '6f6c170', '6', '1'])
        self.assertEqual([int(x, 16) for x in f[4:]], [0x11, 0x22, 0x33, 0x44, 1, 0])
        self.assertEqual(self.by['los0'], [['0']])

    def test_popctl_table(self):
        self.assertEqual([(int(a, 16), int(n), int(s, 16)) for a, n, s in self.by['popctl']],
                         [(0x71950d0, 1, 0x7eee1), (0x7065da0, 1, 0x7f1bd), (0x706a230, 1, 0x7f1d0),
                          (0x706abe0, 1, 0x7f1e3), (0x71c3b10, 1, 0x7f1f6)])

    # ---- decisions ----
    def test_role(self):
        # .text 0x3daa3: link_state & -2 == 6 (states 6 and 7), both ids non-zero -> (ids differ) + 1
        self.assertEqual(self.by['role'], [['0', '1', '1', '2', '0', '1']])

    def test_radius(self):
        # 500 m; 500 - 40 once out; below 0x50 -> 80 floor; 100 - 40
        self.assertEqual([float(x) for x in self.by['radius'][0]], [500.0, 460.0, 80.0, 80.0, 60.0])

    def test_out_of_range(self):
        self.assertEqual(self.by['oor'], [['1', '0', '1', '0']])

    def test_name_tag(self):
        self.assertEqual(self.by['tag'], [['1', '0', '0', '0', '1']])
        self.assertEqual(self.by['tagdue'], [['0', '1']])

    def test_status_bar_and_ping(self):
        self.assertEqual(self.by['bar'], [['1', '0', '0']])
        self.assertEqual(self.by['ping'], [['#5CFF8A', '#5CFF8A', '#FFC857', '#FFC857', '#FF6B6B']])

    def test_ghost_error(self):
        self.assertEqual(self.by['ghost'], [['-1', '0', '1234']])

    def test_fps(self):
        self.assertEqual(self.by['fps0'], [['65535', '0', '0']])
        # restart, 400 ms (< 0x7a120 us), 60 frames in 1 s, same frame again
        self.assertEqual(self.by['fps'], [['0', '0', '1', '0', '60', '167']])
        # a 3.6 s gap (>= 0x2dc6c1 us) restarts the window and keeps the old value
        self.assertEqual(self.by['fpsgap'], [['0', '60']])
        # 25 frames in exactly 500 ms (the minimum window): 50 fps, 20.0 ms
        self.assertEqual(self.by['fps2'], [['50', '200']])

    def test_fps_colour(self):
        self.assertEqual(self.by['col'], [['5ce07a', '5ce07a', 'ffc83c', 'ffc83c', 'ff4b4b']])

    # ---- the v0.6 bytes ----
    @unittest.skipUnless(ELF.exists(), 'v0.6 menu-ELF not present')
    def test_elf_constants(self):
        f = lambda va: struct.unpack('<f', elf_read(va, 4))[0]
        self.assertEqual(f(0xd39dc), 80.0)
        self.assertEqual(f(0xd3780), -40.0)
        self.assertEqual(f(0xd3704), 400.0)
        self.assertEqual(f(0xd3640), 1000.0)
        self.assertEqual(elf_read(0x119fa8, 4), struct.pack('<i', 500))
        self.assertEqual(elf_read(0x11a2cc, 4), struct.pack('<I', 0xffff))
        for w in (0x119474, 0x119478, 0x119780, 0x119640):
            self.assertEqual(elf_read(w, 4), struct.pack('<I', 1), hex(w))
        for s, t in ((0xe6758, b'#5CFF8A'), (0xd6ace, b'#FFC857'), (0xe7dbb, b'#FF6B6B')):
            self.assertEqual(elf_read(s, 7), t)

    @unittest.skipUnless(ELF.exists(), 'v0.6 menu-ELF not present')
    def test_elf_row_sites(self):
        # each row's site reads the row's word (rip-relative load/compare/store)
        for r in self.by['row']:
            word, site = int(r[2], 16), int(r[7], 16)
            text = dis(site, site + 0x20)
            self.assertIn('# 0x%x' % word, text.replace('\t', ' '), r[1])

    @unittest.skipUnless(ELF.exists(), 'v0.6 menu-ELF not present')
    def test_elf_row_records(self):
        # Overlay Menu records: label pointer is followed by the word pointer (.data.rel.ro 0xd03a0..)
        d = {0xea2af: 0x184fa4, 0xe783b: 0x184fa8, 0xe82da: 0x184fac, 0xdf854: 0x184fb0}
        for label, word in d.items():
            lab = label - 0x1000
            hit = False
            for base in range(0xd03a0, 0xd0500, 8):
                a, b = struct.unpack('<QQ', elf_read(base, 16))
                if a == lab and struct.unpack('<Q', elf_read(base + 8 + 8, 8))[0] == word:
                    hit = True
            self.assertTrue(hit or any(struct.unpack('<Q', elf_read(b, 8))[0] == word
                                       for b in range(0xd03a0, 0xd0500, 8)), hex(word))

    @unittest.skipUnless(ELF.exists(), 'v0.6 menu-ELF not present')
    def test_elf_native_sites(self):
        for tag, site, want in (('los', 0x7d4ce, 0x6b6c170), ('trains', 0x7eee1, 0x6d950d0),
                                ('a', 0x7f1bd, 0x6c65da0), ('b', 0x7f1d0, 0x6c6a230),
                                ('c', 0x7f1e3, 0x6c6abe0), ('d', 0x7f1f6, 0x6dc3b10)):
            b = elf_read(site, 5)
            self.assertEqual(b[0], 0xbf, tag)             # mov $imm32, %edi
            self.assertEqual(struct.unpack('<I', b[1:])[0], want, tag)
        self.assertEqual(elf_read(0x7d4cb, 3), bytes([0x6a, 0x06, 0x5a]))   # push 6; pop rdx -> 6 slots


if __name__ == '__main__':
    unittest.main()
