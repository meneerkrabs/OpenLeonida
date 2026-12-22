"""abilities_more.c (Ghost rider tint + vehicle check, Superman pose, Hulk punch consumers): addresses, slots, lanes and
constants pinned against the host driver tests/test_abilities_more.c (recording fx stub) and, when the v0.6 menu-ELF is
present, against its bytes. tools/v06_port.py --verify must report 0 mismatches for abilities_more.h / .c."""
import json, math, os, pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
BIAS = 0x400000
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
CC = [os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-D__attribute__(x)=', '-I' + str(SRC)]
HAVE_ELF = ELF.exists()
F = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]


def run():
    with tempfile.TemporaryDirectory() as t:
        exe = pathlib.Path(t) / 'am'
        subprocess.run(CC + [str(HERE / 'test_abilities_more.c'), str(SRC / 'abilities_more.c'), str(SRC / 'weapon_funguns.c'),
                             str(SRC / 'loose_rows.c'), str(SRC / 'weapon_inventory2.c'), str(HERE / 'fx_host_stub.c'),
                             '-lm', '-o', str(exe)], check=True, timeout=120)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=30).stdout.splitlines()


def elf_read(va, n):
    d = ELF.read_bytes()
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v:off + va - v + n]


def dis(start, stop):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(start)}', f'--stop-address={hex(stop)}',
                           str(ELF)], capture_output=True, text=True).stdout


def defines(name):
    t = (SRC / name).read_text()
    out = {}
    for m in re.finditer(r'#define (\w+)\s+(0x[0-9a-fA-F]+)u?\s*(?:/\*\s*(.*?)\*/)?', t):
        out[m.group(1)] = (int(m.group(2), 16), m.group(3) or '')
    return out


class Abilities(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.out = run()
        cls.by = {}
        for l in cls.out:
            f = l.split('|')
            cls.by.setdefault(f[0], []).append(f[1:])
        cls.defs = defines('abilities_more.h')

    def test_end(self):
        self.assertEqual(self.out[-1], 'end')

    # ---- Ghost rider tint ----
    def test_tint_args(self):
        rows = {int(r[0]): r for r in self.by['tint']}
        self.assertEqual(rows[-1][1], '0')
        self.assertEqual(rows[0][1], '0')
        self.assertEqual(rows[1][1:], ['5', '7', '%x' % F(1.0), '%x' % F(25 / 255), '%x' % F(25 / 255), '0'])
        self.assertEqual(rows[2][1:], ['5', '7', '%x' % F(25 / 255), '%x' % F(1.0), '%x' % F(50 / 255), '0'])
        self.assertEqual(rows[5][1:], ['5', '7', '%x' % F(1.0), '%x' % F(190 / 255), '%x' % F(25 / 255), '0'])
        self.assertEqual(self.by['tint_h0'], [['0']])  # handle 0 sends nothing

    def test_tint_table_matches_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        b = elf_read(0x10224c, 15)
        self.assertEqual([tuple(b[i:i + 3]) for i in range(0, 15, 3)],
                         [(255, 25, 25), (25, 255, 50), (25, 80, 255), (180, 25, 255), (255, 190, 25)])
        self.assertEqual(struct.unpack('<f', elf_read(0xd3960, 4))[0], 255.0)

    def test_rainbow_triangle(self):
        r = {int(x[0]): tuple(int(v) for v in x[1:]) for x in self.by['rainbow']}
        for t, rgb in r.items():  # python model of FUN_0019bb39
            exp = []
            a, tt = 180 - t, t
            for _ in range(3):
                q, rem = divmod(tt, 180)
                v = rem if rem < 90 else q * 180 + a
                exp.append(((v * 255) & 0xffff) // 90)
                tt += 60
                a -= 60
            self.assertEqual(rgb, tuple(exp), t)
        self.assertEqual(self.by['rainbow2'], [['0', '170', '170']])

    def test_rainbow_tick_cadence(self):
        self.assertEqual(self.by['rb_tick'], [['3', '0', '3', '0']])  # every 3rd tick, 6th at double rate, only word 6
        calls = [c for c in self.by['rb_call']]
        self.assertEqual(len(calls), 6)
        self.assertEqual([(c[0], c[1]) for c in calls], [('6f4f140', '5')] * 6)

    def test_vehicle_valid(self):
        self.assertEqual(self.by['vv'], [['1', '0', '0', '0']])  # type 2 + aligned ptr + layout; type 3; null; no layout
        self.assertEqual(self.by['vv_unaligned'], [['0']])
        self.assertEqual(self.by['gv'][0][0], '1')
        self.assertEqual(self.by['gv_call'], [['6eeeb50', '3', '20002400', '1', '0']])

    def test_ghost_tick_tints_new_handles(self):
        self.assertEqual(self.by['gt'][0][0], '3')  # the three ped bones started in this tick each get the tint

    # ---- Superman pose ----
    def test_superman_sequence(self):
        self.assertEqual(self.by['sp_start'], [['1', '1', '0']])
        self.assertEqual(self.by['sp_start_c'], [['70d1830', '2', '7acdb4fa', '0']])
        self.assertEqual(self.by['sp_wait'], [['1', '1']])           # period frame, dictionary not loaded: one query only
        self.assertEqual(self.by['sp_off_period'], [['1', '0']])     # frames % 15 != 2 -> nothing
        self.assertEqual(self.by['sp_noreg'], [['1', '0']])          # no registry object -> no clip chosen
        self.assertEqual(self.by['sp_play'], [['2', '2']])
        c = self.by['sp_play_c']
        self.assertEqual(c[0], ['70d1940', '2', '7acdb4fa', '0'])
        self.assertEqual(c[1][:2], ['6f63630', '5'])
        self.assertEqual(c[1][4:], ['7acdb4fa', '1234', '1'])
        self.assertEqual(c[2][:2], ['713e140', '3'])
        self.assertEqual(self.by['sp_off'], [['0', '0']])
        off = self.by['sp_off_c']
        self.assertEqual([x[0] for x in off], ['6eeeb50', '711db30', '70d0d30'])
        self.assertEqual(off[1][1], '4')
        self.assertEqual(self.by['sp_off_idle'], [['0', '0']])

    def test_superman_constants_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        d = dis(0x9a1d8, 0x9a1e8) + dis(0x9a34c, 0x9a360) + dis(0x9a1c8, 0x9a1d4)
        self.assertIn('$0x6cd1940', d)
        self.assertIn('$0x7acdb4fa', d)
        self.assertIn('$0x44e21c90', d)
        self.assertIn('$0xf', d)
        self.assertEqual(self.defs['AM_SUPERMAN_DICT'][0], 0x7acdb4fa)
        self.assertEqual(self.defs['AM_SUPERMAN_CLIP_PREF'][0], 0x44e21c90)
        # play block of FUN_0016af9d: dict +8, clip +0xc, 1.0 at +0x14/+0x18, 0.25 at +0x20/+0x24, -1 at +0x28, 0.25 at +0x50
        self.assertEqual(struct.unpack('<f', elf_read(0xd3650, 4))[0], 1.0)
        self.assertEqual(struct.unpack('<f', elf_read(0xd3744, 4))[0], 0.25)

    def test_registry_reads(self):
        self.assertEqual(self.by['reg'], [['20001000']])
        self.assertEqual(self.by['reg_missing'], [['0']])
        self.assertEqual(self.by['collect'], [['2', '11']])
        self.assertEqual(self.by['has'], [['1', '0']])

    # ---- Hulk punch ----
    def test_player_direction_and_exclusion(self):
        self.assertEqual(self.by['dir'], [['1', '0.6', '0.8']])
        self.assertEqual(self.by['dir_slow'], [['0']])
        self.assertEqual(self.by['excl'], [['1', '0']])

    def test_scan_picks_nearest_in_front(self):
        self.assertEqual(self.by['scan'], [['200']])        # index 1 (2 m ahead) beats index 0 (3 m)
        self.assertEqual(self.by['scan_skip'], [['0']])     # skipping the player's own car keeps index 0
        self.assertEqual(self.by['scan_excl'], [['0']])     # excluded model, nothing left (a null object)
        self.assertEqual(self.by['scan_behind'], [['1']])   # the cone test is a plain dot product: index 2 behind is taken

    def test_melee_gate(self):
        self.assertEqual(self.by['melee_fist'], [['1']])    # weapon id 0 (bare hands) counts as melee
        c = self.by['melee_c'][0]
        self.assertEqual((c[0], c[1]), ('717d7e0', '5'))

    def test_ped_consumer_sequence(self):
        self.assertEqual(self.by['pt1'], [['100', '0', '100']])   # first sight: health remembered, no phase
        self.assertEqual(self.by['pt2'], [['60', '4', '101']])    # health dropped with bare hands: 4 impulse phases
        names = [c[0] for c in self.by['pt2_c']]
        self.assertEqual(names, ['7046ca0', '6f5d2e0', '6f5d3f0', '717d7e0', '70374d0', '6f5e690'])
        kill = self.by['pt2_c'][-1]
        self.assertEqual(kill[1], '7')
        self.assertEqual(kill[4:], ['0', '20002200', '1', '0', '0'])  # {target, 0, owner, 0, 0}
        self.assertEqual(self.by['pt3'], [['3']])
        force = self.by['pt3_c'][-1]
        self.assertEqual(force[:2], ['6f61490', '4'])             # SET_ENTITY_VELOCITY lane of the force wrapper 0x6c56f
        self.assertEqual(self.by['pt_veh'], [['0', '0']])         # in a vehicle: the consumer drops its target

    # ---- ELF pins ----
    def test_handlers_against_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        bad = []
        for name, (val, doc) in self.defs.items():
            if not name.startswith('AM_N_'):
                continue
            m = re.search(r'v0\.6 (0x[0-9a-f]+)', doc)
            self.assertIsNotNone(m, name)
            site = int(m.group(1), 16)
            # the immediate sits in a window around the site; the dispatcher or wrapper call follows within 0x40 bytes
            text = dis(site - 0x30, site + 0x40)
            hits = re.findall(r'\$0x([0-9a-f]+)', text)
            if f'{val - BIAS:x}' not in hits:
                bad.append((name, hex(val), hex(site)))
        self.assertEqual(bad, [])

    def test_constants_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        fl = lambda va: struct.unpack('<f', elf_read(va, 4))[0]
        self.assertEqual(fl(0xd36b8), 20.25)
        self.assertEqual(fl(0xd385c), 9.0)
        self.assertAlmostEqual(fl(0xd39bc), 0.3, places=6)
        self.assertEqual(fl(0xd3a74), 32.0)
        self.assertAlmostEqual(fl(0xd3858), 0.01, places=7)
        self.assertEqual(self.defs['AM_PUNCH_WINDOW_CAR'][0], 0x15)
        self.assertEqual(self.defs['AM_PUNCH_WINDOW_PED'][0], 0x1f)
        self.assertIn('#define AM_PUNCH_POOL_CAP 700u', (SRC / 'abilities_more.h').read_text())
        d = dis(0x3afb5, 0x3afbd)
        self.assertIn('$0x2bc', d)  # 700
        for va, exp in ((0x3b212, 0x15), (0x3b3da, 0x1e)):
            self.assertIn('$0x%x' % exp, dis(va - 6, va + 10))

    def test_excluded_models_and_melee_ids(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        got = [struct.unpack('<Q', elf_read(0xf1e30 + 16 * i, 8))[0] for i in range(318, 327)]
        txt = (SRC / 'abilities_more.c').read_text()
        for g in got:
            self.assertIn('0x%016xull' % g, txt)
        ids = [struct.unpack('<7I', elf_read(0xef550 + 28 * i, 28)) for i in range(0x6f)]
        melee = ['0x%08xu' % e[0] for e in ids if (e[6] >> 8) & 1]
        self.assertEqual(len(melee), 34)
        for m in melee:
            self.assertIn(m, txt)

    def test_verifier_zero_mismatches(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        for f in ('abilities_more.h', 'abilities_more.c'):
            p = subprocess.run(['python3', str(ROOT / 'tools/v06_port.py'), '--elf', str(ELF), '--verify', str(SRC / f)],
                               capture_output=True, text=True)
            self.assertEqual(json.loads(p.stdout)['mismatches'], [], f)

    def test_cross_compiles(self):
        clang = pathlib.Path('/opt/homebrew/opt/llvm@23/bin/clang')
        if not clang.exists():
            self.skipTest('no clang')
        with tempfile.TemporaryDirectory() as t:
            p = subprocess.run([str(clang), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding',
                                '-fno-builtin', '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2',
                                '-Wall', '-Wextra', '-Werror', '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c', str(SRC / 'abilities_more.c'),
                                '-o', str(pathlib.Path(t) / 'a.o')], capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, p.stderr)


if __name__ == '__main__':
    unittest.main()
