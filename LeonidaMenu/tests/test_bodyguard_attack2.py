"""Bodyguard > Spawn and attackers (v0.6 p181): addresses, slots, lanes and constants of the group-8 rows pinned
against src/bodyguard_attack2.c (host driver tests/test_bodyguard_attack2.c on tests/fx_host_stub.c) and, when the
v0.6 menu-ELF is present, against its bytes. Inert rows (Vehicle attackers, Clone of me as) are pinned as inert."""
import os, pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
BIAS = 0x400000
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
CC = [os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I' + str(SRC)]
CLANG = pathlib.Path('/opt/homebrew/opt/llvm@23/bin/clang')
F = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]


def run():
    with tempfile.TemporaryDirectory() as t:
        exe = pathlib.Path(t) / 'ba2'
        subprocess.run(CC + [str(HERE / 'test_bodyguard_attack2.c'), str(SRC / 'bodyguard_attack2.c'),
                             str(HERE / 'fx_host_stub.c'), '-o', str(exe)], check=True, timeout=60)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=30).stdout.splitlines()


def elf_read(va, n):
    d = ELF.read_bytes()
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v:off + va - v + n]


class Attack2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.out = run()
        cls.by = {}
        for l in cls.out:
            f = l.split('|')
            cls.by.setdefault(f[0], []).append(f[1:])

    def calls(self, tag):
        return [(int(c[0], 16), int(c[1]), [int(x, 16) for x in c[2:]]) for c in self.by.get(tag, [])]

    def test_end(self):
        self.assertEqual(self.out[-1], 'end')

    # ---- row 1: Spawn attackers weapon (0x6b345 grant, 0x4461e..0x446be) ----
    def test_weapon_grant_lanes(self):
        self.assertEqual(self.by['eq_ret'], [['1']])
        self.assertEqual(self.calls('eq'), [(0x717a0b0, 4, [0x55, 0x66, 0x8171d92, 0x66532dd])])
        w = [(int(a, 16), int(v, 16)) for a, v in self.by['eqw']]
        base = 0x30000018
        # hash, grant value, 0, 500, 0 (16-byte store at +0x1c), then the 0x14-byte restore
        self.assertEqual(w[:5], [(base, 0x78f78bad), (base + 4, 0x24de69e6), (base + 8, 0), (base + 12, 500), (base + 16, 0)])
        self.assertEqual(w[5:], [(base + 4 * i, 0xa0 + i) for i in range(5)])
        self.assertEqual(self.by['eq_restored'], [['a0', 'a4']])

    def test_weapon_table_and_grants(self):
        table = {1: (0x362c337e, 0x56942ded), 2: (0x78f78bad, 0x24de69e6), 3: (0xf238661c, 0x097f53ad),
                 4: (0x298d4e30, 0xae11dba5), 5: (0x5dd5e66d, 0xba1880ba), 6: (0xd1882243, 0x636719b7)}
        for r in self.by['eq_wh']:
            hh, aa = table[int(r[0])]
            self.assertEqual((int(r[1], 16), int(r[2], 16)), (hh, aa))
        for r in self.by['eq_w']:
            self.assertEqual(int(r[1], 16), 0x717a0b0)

    def test_weapon_refusals(self):
        self.assertEqual(self.by['eq_none'], [['0', '0']])    # Weapon None: no native, no write
        self.assertEqual(self.by['eq_kind3'], [['0', '0']])   # kinds 3 and 5 skip the weapon block
        self.assertEqual(self.by['eq_animal'], [['0', '0']])  # ped info +0x264 != 0xf6a70676
        self.assertEqual(self.by['eq_noctx'], [['0', '0']])   # no script context (id 0x8171d92 / magic 0xa72fa80)

    def test_spawn_attackers_job(self):
        self.assertEqual(self.by['b_action'], [['1']])
        self.assertEqual(self.by['b_again'], [['0', '1']])    # busy: refused with the fail sound
        self.assertEqual(self.by['b_model'], [['768', '2', '2', '0']])  # Security model, 2 requests, 2 owned, finished
        c = self.calls('b')
        handlers = [h for h, _, _ in c]
        self.assertEqual(handlers.count(0x717a0b0), 2)        # weapon grant per ped
        self.assertEqual(handlers.count(0x711bf30), 2)        # kind-1 combat task per ped
        self.assertLess(handlers.index(0x717a0b0), handlers.index(0x705db90))  # weapon before setup
        first = [x for x in c if x[2][0] == 0x100]
        self.assertIn((0x705db90, 3, [0x100, 0, 0x4bad542c]), first)
        self.assertIn((0x6f2e990, 3, [0x100, 0, 2]), first)
        self.assertIn((0x703b740, 3, [0x100, 0, 0x28]), first)
        self.assertIn((0x7064320, 3, [0x100, 0, 1]), first)
        self.assertIn((0x711bf30, 8, [0x100, 0, 0x1111, 0x2222, 0, 0, 0xffffffffffffffff, 0]), first)
        attrs = [(a[2], a[3]) for h, n, a in first if h == 0x6f2fda0]
        self.assertEqual(attrs, [(6, 1), (7, 1), (16, 1), (17, 1), (23, 1), (36, 1), (43, 1), (102, 1),
                                 (138, 0), (143, 0), (154, 0)])
        self.assertTrue(all(n == 4 for h, n, a in first if h == 0x6f2fda0))

    # ---- row 4: Passengers in my car (case 0xb, seat scan 0x6be1f/0x6be4e) ----
    def test_passengers(self):
        self.assertEqual(self.by['c_noveh'], [['0', '1', '0']])  # no vehicle: fail sound, no request
        self.assertEqual(self.by['c_action'], [['1']])
        self.assertEqual(self.by['c_state'], [['835', '1', '0']])  # Cartel model, owned kind 4
        c = self.calls('c')
        self.assertEqual(c[0], (0x6eeeb50, 3, [0x1111, 0x2222, 0]))
        self.assertEqual(c[1], (0x71ab1d0, 2, [0x77, 0x88]))
        self.assertEqual(c[2], (0x7197c60, 3, [0x77, 0x88, 0]))
        self.assertIn((0x6eed140, 5, [0x100, 0, 0x77, 0x88, 0]), c)           # warp into seat 0
        self.assertIn((0x705db90, 3, [0x100, 0, 0xa448ef1c]), c)              # guard group, not attacker group
        self.assertNotIn(0x711bf30, [h for h, _, _ in c])                     # no combat task
        self.assertEqual(self.by['c_full'], [['0', '0']])                     # no free seat: refused, no job
        self.assertEqual(self.by['c_seat'], [['0', '77', '88']])

    # ---- row 5: Sentry here (case 0xc, 0x44dbb..0x44ec8) ----
    def test_sentry(self):
        self.assertEqual(self.by['d_action'], [['1']])
        self.assertEqual(self.by['d_state'], [['652', '1', '0']])  # SWAT model, kind 2
        c = self.calls('d')
        order = [(h, a[2:]) for h, n, a in c if a and a[0] == 0x100 and h != 0x6f5b4f0]
        self.assertEqual(order[0], (0x705db90, [0xa448ef1c]))
        self.assertEqual(order[1], (0x7064320, [1]))
        self.assertIn((0x6f63a70, 3, [0x100, 0, 1]), c)
        self.assertIn((0x6f641e0, 3, [0x100, 0, 1]), c)
        self.assertIn((0x6f32640, 4, [0x100, 0, F(60.0), 0]), c)
        task = [x for x in c if x[0] == 0x7132350]
        self.assertEqual(task, [(0x7132350, 10, [0x100, 0, (F(20.0) << 32) | F(10.0), F(30.0), F(60.0),
                                                   0xffffffffffffffff, 0, 0, 0, 0])])
        self.assertNotIn(0x711bf30, [h for h, _, _ in c])        # a sentry never gets a combat task
        self.assertNotIn(0x6eed140, [h for h, _, _ in c])        # nor the follow/warp setup
        self.assertEqual(self.by['d_noroom'], [['0']])           # pool gate 0x61d96 blocks the task native

    # ---- rows 2 and 3 stay inert with a named blocker ----
    def test_inert_rows(self):
        self.assertEqual(self.by['e_inert'], [['-1', '-1', '0', '0']])  # no native, no spawn request
        self.assertEqual(self.by['e_block'], [['1', '1', '0']])

    def test_vehicle_plan(self):
        pl = {int(r[0]): r[1:] for r in self.by['f_plan']}
        self.assertEqual(pl[0], ['96ced66c211414ed', '0', '1', '835', '2', '6'])   # Car, slot counter%3+1
        self.assertEqual(pl[1], ['7261f9eaa39b720e', '40', '2', '835', '2', '6'])  # Heli, +40.0
        self.assertEqual(pl[2][2], '3')
        self.assertEqual(pl[3][2], '1')
        self.assertEqual(self.by['f_anchor_nogr'], [['-25', '20', '29.1']])   # pos + fwd * -35, z - 0.9
        self.assertEqual(self.by['f_anchor_gr'], [['10', '-15', '45.3']])     # ground z + 0.3 + 40
        self.assertEqual(self.by['f_seat'], [['-1', '0', '1', '2']])
        self.assertEqual(self.by['f_combat_calls'], [['1']])                  # driver: no task, others: task
        warp = [c for c in self.calls('fw') if c[0] == 0x6eed140]
        self.assertEqual([c[2][4] for c in warp], [0xffffffffffffffff, 0])

    def test_clone_adoption(self):
        self.assertEqual(self.by['f_clone'], [['187', '0', '0']])  # empty-slot mask 0xba + 1, only for Enemy
        self.assertEqual(self.by['f_adopt'], [['2', '1', '4', '0']])
        self.assertEqual(self.by['g_before'], [['1', '1']])
        self.assertEqual(self.by['g_del42'], [['1', '0', '1']])    # mask 0x42 = kinds 1 and 6, passenger (4) stays
        self.assertEqual(self.by['g_del7e'], [['1', '0']])

    # ---- source defines + ELF bytes ----
    def test_source_defines(self):
        s = (SRC / 'bodyguard_attack2.c').read_text()
        defs = dict((m.group(1), int(m.group(2), 16)) for m in re.finditer(r'#define\s+(BA2_\w+)\s+0x([0-9a-fA-F]+)[uUlL]*\b', s))
        expect = {'BA2_N_GET_VEHICLE': 0x6eeeb50, 'BA2_N_SEAT_COUNT': 0x71ab1d0, 'BA2_N_SEAT_FREE': 0x7197c60,
                  'BA2_N_WARP': 0x6eed140, 'BA2_N_REL_GROUP': 0x705db90, 'BA2_N_COMBAT_ATTR': 0x6f2fda0,
                  'BA2_N_ATTACKER_A': 0x6f2e990, 'BA2_N_ATTACKER_B': 0x703b740, 'BA2_N_NO_EVENTS': 0x7064320,
                  'BA2_N_TASK_COMBAT': 0x711bf30, 'BA2_N_INVINCIBLE': 0x6f63a70, 'BA2_N_SENTRY_A': 0x6f641e0,
                  'BA2_N_SENTRY_B': 0x6f32640, 'BA2_N_SENTRY_TASK': 0x7132350, 'BA2_N_GIVE_CTX': 0x717a0b0,
                  'BA2_GROUP_ATTACKER': 0x4bad542c, 'BA2_GROUP_GUARD': 0xa448ef1c, 'BA2_CTX_ID': 0x8171d92,
                  'BA2_CTX_ARG': 0x66532dd, 'BA2_CTX_MAGIC': 0xa72fa80, 'BA2_A_CTX_ARRAY': 0xc71ee78,
                  'BA2_A_CTX_COUNT': 0xc71ee80, 'BA2_HUMAN_CLASS': 0xf6a70676}
        for k, v in expect.items():
            self.assertEqual(defs.get(k), v, k)
        for k in ('BA2_N_GET_VEHICLE', 'BA2_N_WARP', 'BA2_N_TASK_COMBAT'):  # the site comments verify_source reads
            self.assertRegex(s, k + r'\s+0x[0-9a-f]+u\s+/\* v0\.6 0x[0-9a-f]+')

    @unittest.skipUnless(ELF.exists(), 'v0.6 menu-ELF not present')
    def test_elf_bytes(self):
        d = lambda va, n: elf_read(va, n)
        self.assertEqual(struct.unpack('<7I', d(0xfb9b0, 28)), (0, 0x362c337e, 0x78f78bad, 0xf238661c, 0x298d4e30, 0x5dd5e66d, 0xd1882243))
        self.assertEqual(list(d(0xd4e80, 8)), [6, 7, 16, 17, 23, 36, 43, 102])
        self.assertEqual(list(d(0xfce40, 3)), [138, 143, 154])
        self.assertEqual(struct.unpack('<4Q', d(0xfbae0 + 8, 32))[0::2], (0x4c526f3bba2d8444, 0xe30935864a8fdb5a))
        self.assertEqual(struct.unpack('<Q', d(0xfbae0 + 40, 8))[0], 0x052c28dd4e645be0)
        # grant value table 0xf8c20 indexed by the position of the hash in the 0x6f-entry table 0xef550 (stride 28)
        idx = {}
        for i in range(0x6f):
            idx[struct.unpack('<I', d(0xef550 + 28 * i, 4))[0]] = i
        for h, a in [(0x362c337e, 0x56942ded), (0x78f78bad, 0x24de69e6), (0xf238661c, 0x097f53ad),
                     (0x298d4e30, 0xae11dba5), (0x5dd5e66d, 0xba1880ba), (0xd1882243, 0x636719b7)]:
            self.assertEqual(struct.unpack('<I', d(0xf8c20 + 4 * idx[h], 4))[0], a)
        self.assertEqual(struct.unpack('<4H', d(0xd3840, 8)), (0, 500, 0, 49844))
        self.assertEqual([struct.unpack('<f', d(a, 4))[0] for a in (0xd37f8, 0xd3870, 0xd3798)], [-35.0, 40.0, 30.0])
        self.assertAlmostEqual(struct.unpack('<f', d(0xd39e4, 4))[0], -0.9, 6)
        self.assertAlmostEqual(struct.unpack('<f', d(0xd39bc, 4))[0], 0.3, 6)
        # menu-global value pointers of the p181 rows (row record: value pointer at +0x18 of the choice rows)
        for tgt in (0x184278, 0x11a058, 0x11a080, 0x184284, 0x18427c):
            self.assertTrue(any(struct.unpack_from('<Q', ELF.read_bytes(), off + i)[0] == tgt
                                for v, off, sz in SEGS if v >= 0xbccf0 for i in range(0xccb00 - v, 0xccd00 - v, 8)
                                if 0 <= i < sz), hex(tgt))

    @unittest.skipUnless(ELF.exists() and CLANG.exists(), 'ELF or clang missing')
    def test_verify_and_crosscompile(self):
        r = subprocess.run(['python3', str(REPO / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                            str(SRC / 'bodyguard_attack2.c')], capture_output=True, text=True, timeout=120)
        self.assertIn('"mismatches": []', r.stdout, r.stdout + r.stderr)
        with tempfile.TemporaryDirectory() as t:
            r = subprocess.run([str(CLANG), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding',
                                '-fno-builtin', '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi',
                                '-mbmi2', '-Wall', '-Wextra', '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c',
                                str(SRC / 'bodyguard_attack2.c'), '-o', t + '/a.o'], capture_output=True, text=True)
            self.assertEqual((r.returncode, r.stderr), (0, ''))


if __name__ == '__main__':
    unittest.main()
