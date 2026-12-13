"""bodyguard_veh.c (vehicle creation of Vehicle attackers + the chauffeur row): addresses, slots, lanes and constants pinned
against the host driver tests/test_bodyguard_veh.c (recording fx stub, fake game memory) and, when the v0.6 menu-ELF is
present, against its bytes. tools/v06_port.py --verify must report 0 mismatches for bodyguard_veh.h / .c."""
import json, math, pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
BIAS = 0x400000
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
CC = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-D__attribute__(x)=', '-I' + str(SRC)]
HAVE_ELF = ELF.exists()
F = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]


def run():
    with tempfile.TemporaryDirectory() as t:
        exe = pathlib.Path(t) / 'bv'
        subprocess.run(CC + [str(HERE / 'test_bodyguard_veh.c'), str(SRC / 'bodyguard_veh.c'), str(SRC / 'bodyguard_more.c'),
                             str(SRC / 'tables' / 'decoded.c'), str(SRC / 'tables' / 'weapon_list.c'),
                             str(HERE / 'fx_host_stub.c'), '-lm', '-o', str(exe)], check=True, timeout=120)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=30).stdout.splitlines()


def elf_read(va, n):
    d = ELF.read_bytes()
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v:off + va - v + n]
    raise KeyError(hex(va))


def dis(start, stop):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(start)}', f'--stop-address={hex(stop)}',
                           str(ELF)], capture_output=True, text=True).stdout


def defines(name):
    out = {}
    for m in re.finditer(r'#define (\w+)\s+(\(?-?0x[0-9a-fA-F]+u?\)?|\(?-?[0-9.]+f?\)?)\s*(?:/\*\s*(.*?)\*/)?', (SRC / name).read_text()):
        out[m.group(1)] = (m.group(2), m.group(3) or '')
    return out


class Veh(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.out = run()
        cls.by = {}
        for l in cls.out:
            f = l.split('|')
            cls.by.setdefault(f[0], []).append(f[1:])
        cls.defs = defines('bodyguard_veh.h')

    def test_end(self):
        self.assertEqual(self.out[-1], 'end')

    # ---- FUN_0015b90e ----
    def test_heading_matches_atan2(self):
        for a, b, got, ref in self.by['atan2']:
            self.assertAlmostEqual(float(got), float(ref), places=4, msg=(a, b))
        pi_const = struct.unpack('<f', elf_read(0xd39ec, 4))[0] if HAVE_ELF else math.pi
        self.assertAlmostEqual(pi_const, math.pi, places=6)

    def test_heading_polynomial_constants(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        c = (SRC / 'bodyguard_veh.c').read_text()
        for va, hexv in ((0xd3620, 0xbc400a47), (0xd3a90, 0x3d57ab02), (0xd3a68, 0xbdee745b), (0xd3930, 0x3e463042),
                         (0xd3934, 0xbeaa4da0), (0xd3938, 0x3f7ffe82), (0xd383c, 0x3fc90fdb), (0xd39ec, 0x40490fdb)):
            self.assertEqual(struct.unpack('<I', elf_read(va, 4))[0], hexv, hex(va))
            self.assertIn('0x%08xu' % hexv, c)

    # ---- waypoint + ground z ----
    def test_waypoint(self):
        self.assertEqual(self.by['wp_none'], [['0']])
        self.assertEqual(self.by['wp'], [['1', '123.5', '-45.25']])
        self.assertEqual(self.by['wp_unset'], [['0']])

    def test_waypoint_ground(self):
        self.assertEqual(self.by['wpz'][0][:5], ['1', '0', '123.5', '-45.25', '0'])
        call = self.by['wpz_c'][0]
        self.assertEqual(call[:2], ['71739e0', '4'])
        self.assertEqual(call[2], '%x' % ((F(-45.25) << 32) | F(123.5)))  # fx_xy
        self.assertEqual(call[3], '%x' % F(1500.0))                         # probe z rodata 0xd37fc
        self.assertEqual(call[4], '1')
        self.assertEqual(self.by['wpz_nogr'], [['1', '7.5']])               # no ground: fallback z (param_2 + 8)
        self.assertEqual(self.by['wpz_nowp'], [['0', '1']])                 # "Set a waypoint first"

    def test_waypoint_addresses_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        d = dis(0x5ccaf, 0x5cce8)
        self.assertIn('$0xb392958', d)
        self.assertIn('0x14a(%rcx)', d)
        self.assertIn('0xd0(%rcx)', d)
        self.assertIn('0xd4(%rcx)', d)
        self.assertEqual(self.defs['BV_A_WAYPOINT_CTX'][0], '0x0b392958u')
        self.assertEqual(struct.unpack('<f', elf_read(0xd37fc, 4))[0], 1500.0)
        self.assertIn('$0x6d739e0', dis(0x5ea13, 0x5ea1c))

    # ---- placement (FUN_0019bc68) ----
    def test_placement(self):
        air = self.by['place_air'][0]
        self.assertEqual(air[:3], ['100', '165', '29.1'])  # 100 + 0*-35, 200 + 1*-35, z 30 - 0.9
        gr = self.by['place_gr'][0]
        self.assertEqual(gr[:3], ['100', '165', '52.3'])   # ground 12 + 0.3 + heli offset 40
        self.assertEqual(self.by['place_x'][0][:2], ['65', '200'])
        self.assertAlmostEqual(float(self.by['place_x'][0][2]), -math.pi / 2, places=4)

    def test_placement_constants_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        fl = lambda va: struct.unpack('<f', elf_read(va, 4))[0]
        self.assertAlmostEqual(fl(0xd39e4), -0.9, places=6)
        self.assertEqual(fl(0xd3798), 30.0)
        self.assertAlmostEqual(fl(0xd39bc), 0.3, places=6)
        self.assertEqual(fl(0xd399c), 900.0)
        self.assertEqual(fl(0xd3a74), 32.0)
        self.assertEqual(fl(0xd3870), 40.0)
        self.assertEqual(fl(0xd369c), 8.0)
        d = dis(0x9bd82, 0x9bd8c)
        self.assertIn('0x7261f9eaa39b720e', d)

    def test_request_queue(self):
        self.assertEqual(self.by['rq'][0], ['1', '1', '1', '0', '0'])
        calls = self.by['rq_c']
        self.assertEqual([c[0] for c in calls], ['6eeeb50', '71739e0', '70d1e10'])  # release check, ground probe, REQUEST_MODEL
        self.assertEqual(calls[2][1:], ['2', '96ced66c211414ed', '0'])
        self.assertEqual(self.by['rq_busy'], [['0', '0']])                  # a pending request blocks a second one, no natives
        self.assertEqual(self.by['rq_heli'][0][:2], ['1', '4'])             # slot 2 bit set for the helicopter hash
        self.assertEqual(self.by['rq_heli'][0][2], '69.1')                  # 30 - 0.9 + 40

    def test_request_block_layout(self):
        got = dict((kv.split('=')[0], int(kv.split('=')[1], 16)) for kv in self.by['block'][0][0].split(',') if kv)
        self.assertEqual(got['0'], 0xed)
        for off in ('1c', '1d', '1e', '1f'):
            self.assertEqual(got[off], 0xff)             # i32 -1 at +0x1c
        self.assertEqual((got['3a'], got['45']), (1, 1))  # bytes at +0x3a / +0x45
        self.assertEqual((got['56'], got['57']), (0x40, 0x40))  # 3.0f at +0x54

    def test_request_block_matches_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        text = dis(0x44a9d, 0x44b4a)
        self.assertIn('# 0x184944', text)  # 3.0f -> offset 0x54 of 0x1848f0
        self.assertEqual(0x184944 - 0x1848f0, 0x54)
        self.assertEqual(0x18492a - 0x1848f0, 0x3a)
        self.assertEqual(0x184935 - 0x1848f0, 0x45)
        self.assertEqual(0x18490c - 0x1848f0, 0x1c)
        self.assertEqual(0x184910 - 0x1848f0, 0x20)
        self.assertEqual(0x184918 - 0x1848f0, 0x28)
        self.assertEqual(0x184920 - 0x1848f0, 0x30)

    def test_queue_tick(self):
        self.assertEqual(self.by['qt1'], [['0', '1', '1']])     # status 1: still working
        self.assertEqual(self.by['qt2'], [['0', '2']])          # status 5: wait for the vehicle
        self.assertEqual(self.by['qt3'][0][:2], ['1', '0'])     # found: handle taken, queue idle
        self.assertEqual(self.by['qt3'][0][2], self.by['qt3'][0][3])  # stored in slot 1
        self.assertEqual(self.by['qt_far'], [['0', '2', '1']])  # more than 30 m away: no match
        self.assertEqual(self.by['qt_giveup'], [['1', '0']])    # 0x4b0 ticks without a match

    def test_slot_release(self):
        self.assertEqual(self.by['rel'], [['1', '1', '2cca6b0']])       # unoccupied car deleted through 0x2cca6b0
        self.assertEqual(self.by['rel_occupied'], [['0', '1']])         # the player's own car is kept, slot stays flagged

    # ---- ped creation ----
    def test_ped_request_block(self):
        got = dict((kv.split('=')[0], int(kv.split('=')[1], 16)) for kv in self.by['preq'][0][0].split(',') if kv)
        self.assertEqual((got['0'], got['4'], got['8']), (1, 7, 6))     # u16 1, u32 7, u16 6
        self.assertEqual((got['c'], got['d']), (0xcd, 0xab))            # model id at +0xc
        self.assertEqual(got['10'], 1)                                  # 0x30 bytes of the local ped's +0x40.. at +0x10
        self.assertEqual(got['3f'], 0x30)
        self.assertEqual((got['64'], got['69']), (1, 1))                # bytes +0x64, +0x69 = 1
        self.assertEqual((got['54'], got['58'], got['5c']), (0x11, 0x22, 0x33))  # the prepared result's three dwords
        self.assertEqual(got['a4'], 0x10)
        self.assertEqual((got['10c'], got['10d'], got['10e']), (0xff, 0xff, 1))  # 0x1ffff
        self.assertEqual((got['128'], got['129'], got['12a']), (0xff, 0xff, 1))  # 0xffffffff0001ffff
        self.assertEqual(got['15c'], 0xff)                              # rodata 0xd4450 block

    def test_ped_request_matches_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        text = dis(0x5d11c, 0x5d250)
        rel = {'0x133b80': 0, '0x133b90': 0x10, '0x133ba0': 0x20, '0x133bc0': 0x40, '0x133bc8': 0x48, '0x133bcc': 0x4c,
               '0x133bd4': 0x54, '0x133bdc': 0x5c, '0x133bf8': 0x78, '0x133c24': 0xa4, '0x133c8c': 0x10c, '0x133ca8': 0x128,
               '0x133cdc': 0x15c, '0x133b84': 4, '0x133b88': 8, '0x133b8c': 0xc, '0x133be0': 0x60, '0x133be4': 0x64, '0x133be9': 0x69}
        for addr in rel:
            self.assertIn('# ' + addr, text, addr)
        for addr, off in rel.items():
            self.assertEqual(int(addr, 16) - 0x133b80, off, addr)
        self.assertEqual(elf_read(0xd4450, 16).hex(), 'ffff010000000000ffff0100ffffffff')
        for h in ('$0x57a8970', '$0x23cd9a0', '$0x1c32910'):
            self.assertIn(h, text)

    def test_ped_create_calls(self):
        self.assertEqual(self.by['pcreate'], [['0', '1', '57a8970']])           # refused: only the create call
        self.assertEqual(self.by['pcreate2'][0][2:], ['57a8970', '23cd9a0'])    # created: create then init
        self.assertEqual(self.by['prep'][0][:3], ['1', '1234', '7'])            # rax + edx masked to 32 bit
        self.assertEqual(self.by['prep'][0][3], '2ec0430')
        self.assertEqual(self.by['prep0'], [['0']])
        self.assertEqual(self.by['pstart'], [['1d07e80', '1']])

    def test_model_registry(self):
        self.assertEqual(self.by['mid'][0][0], '3f1234')  # 0x7f1234 & 0x3fffff
        self.assertEqual(self.by['mid_other'], [['0']])
        self.assertEqual(self.by['mid_sentinel'], [['0']])
        self.assertEqual(self.by['mid_extra'], [['3f1234']])  # the extra list must hold an entry equal in the low 22 bits
        self.assertEqual(self.by['mid_extra_miss'], [['0']])

    # ---- chauffeur ----
    def test_chauffeur_start(self):
        self.assertEqual(self.by['ch_nowp'], [['0', '1', '0']])
        self.assertEqual(self.by['ch_start'][0][:5], ['1', '1', '1', '0', '96ced66c211414ed'])  # slot 0, car hash
        c = self.by['ch_start_c']
        self.assertEqual([x[0] for x in c], ['6eeeb50', '71739e0', '70d1e10'])
        self.assertEqual(c[1][3], '%x' % F(30.0 + 30.0))  # probe z = player z + 30 (spot z 30)

    def test_chauffeur_sequence(self):
        self.assertEqual(self.by['ch_t1'], [['0', '1', '2']])  # request accepted: waiting for the car
        self.assertEqual(self.by['ch_t2'], [['0', '2', '0']])  # car found: ped request
        self.assertEqual(self.by['ch_t3'][0][:2], ['0', '3'])
        self.assertEqual(self.by['ch_t3'][0][2:], ['1', '1'])   # prepare through the rax+rdx call, start through the tail60 call
        self.assertEqual(self.by['ch_t3_c'], [['70d1e10', '2', '4c526f3bba2d8444', '0']])
        self.assertEqual(self.by['ch_t4'], [['0', '3']])        # ped poll says no: keep waiting
        t5 = self.by['ch_t5']
        self.assertEqual(t5[0][:2], ['1', '4'])
        names = [c[0] for c in self.by['ch_t5_c']]
        self.assertEqual(names, ['6fadd30', '70d0cd0', '70d6590', '6eed140', '703ee80', '6eed140', '71739e0', '7133f10'])
        warp = self.by['ch_t5_c'][3]
        self.assertEqual(warp[1], '5')
        self.assertEqual(warp[-1], 'ffffffffffffffff')          # driver seat -1
        self.assertEqual(self.by['ch_t5_c'][4][4:], ['33', '1'])  # FUN_0015eb86: id 0x33, flag 1
        self.assertEqual(self.by['ch_t5_c'][5][-1], '0')          # player into seat 0
        drive = self.by['ch_t5_c'][-1]
        self.assertEqual(drive[1], '9')                           # bm_chauffeur_task with a waypoint: 9 slots
        self.assertEqual(drive[-2:], ['104083', '41200000'])
        self.assertEqual(self.by['ch_giveup'], [['-1', '0']])
        self.assertEqual(self.by['ch_reuse'], [['2']])
        self.assertEqual(self.by['ch_reuse_c'][-1][2:4], ['20008600', '1'])
        self.assertEqual(self.by['ch_reuse_c'][-1][0], '7133f10')

    def test_chauffeur_fx_calls(self):
        self.assertEqual([x[0] for x in self.by['ch_fxcall']], ['57a8970', '23cd9a0', 'c962f0', '2eee7d0'])

    def test_native_addresses_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        bad = []
        for name, (val, doc) in self.defs.items():
            if not name.startswith('BV_N_'):
                continue
            m = re.search(r'v0\.6 (0x[0-9a-f]+)', doc)
            self.assertIsNotNone(m, name)
            site = int(m.group(1), 16)
            hits = re.findall(r'\$0x([0-9a-f]+)', dis(site - 0x30, site + 0x40))
            v = int(val.strip('()u'), 16)
            if f'{v - BIAS:x}' not in hits:
                bad.append((name, hex(v), hex(site)))
        self.assertEqual(bad, [])

    def test_plain_functions_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        pins = {'BV_F_PED_CREATE': 0x5d1bc, 'BV_F_PED_INIT': 0x5d223, 'BV_F_RELEASE_A': 0x5d244, 'BV_F_VEH_REQUEST': 0x44b5d,
                'BV_F_DELETE_VEHICLE': 0x639c3, 'BV_F_PED_PREPARE': 0x9bc05, 'BV_F_PED_START': 0x9bc35}
        txt = (SRC / 'bodyguard_veh.h').read_text() + (SRC / 'bodyguard_veh.c').read_text()
        for name, site in pins.items():
            m = re.search(r'#define %s\s+0x0*([0-9a-f]+)u' % name, txt)
            self.assertIsNotNone(m, name)
            self.assertIn('$0x' + m.group(1), dis(site, site + 8), name)

    def test_verifier_zero_mismatches(self):
        if not HAVE_ELF:
            self.skipTest('no ELF')
        for f in ('bodyguard_veh.h', 'bodyguard_veh.c'):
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
                                '-Wall', '-Wextra', '-Werror', '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c', str(SRC / 'bodyguard_veh.c'),
                                '-o', str(pathlib.Path(t) / 'a.o')], capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, p.stderr)


if __name__ == '__main__':
    unittest.main()
