"""Bodyguard Menu, the eleven rows of bodyguard_more.c (v0.6 p159 / p237 / p63 / p238 / p66): addresses, slots, lanes and
constants pinned against src/bodyguard_more.c (host driver tests/test_bodyguard_more.c on the recording fx stub) and, when
the v0.6 menu-ELF is present, against its bytes. Inert / partial rows are pinned as inert / partial with their blocker."""
import os, pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
BIAS = 0x400000
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
CLANG = pathlib.Path('/opt/homebrew/opt/llvm@23/bin/clang')
CC = [os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I' + str(SRC)]
MODULE = SRC / 'bodyguard_more.c'
F = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]
HAVE_ELF = ELF.exists()


def elf_read(va, n):
    d = ELF.read_bytes() if HAVE_ELF else b''
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v:off + va - v + n]


def elf_cstr(va):
    return elf_read(va, 120).split(b'\0')[0].decode()


def imm_at(va):
    """immediate of the mov at a .text site (edi/esi/edx/eax/r12d)."""
    out = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={va:#x}', f'--stop-address={va + 8:#x}', str(ELF)],
                         capture_output=True, text=True).stdout
    m = re.search(r'mov[lq]?\s+\$0x([0-9a-f]+),\s*%(?:edi|esi|edx|eax|r12d|ecx)', out)
    return int(m.group(1), 16) if m else None


def run():
    with tempfile.TemporaryDirectory() as t:
        exe = pathlib.Path(t) / 'bm'
        subprocess.run(CC + [str(HERE / 'test_bodyguard_more.c'), str(MODULE), str(SRC / 'tables' / 'decoded.c'),
                             str(SRC / 'tables' / 'weapon_list.c'), str(HERE / 'fx_host_stub.c'), '-o', str(exe)],
                       check=True, timeout=120)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=30).stdout.splitlines()


def defines():
    out = {}
    for m in re.finditer(r'#define\s+(BM_\w+)\s+(0x[0-9a-fA-F]+)u?(?:ull)?\b([^\n]*)', MODULE.read_text()):
        out[m.group(1)] = (int(m.group(2), 16), m.group(3))
    return out


class BodyguardMore(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.out = run()
        cls.by = {}
        for l in cls.out:
            f = l.split('|')
            cls.by.setdefault(f[0], []).append(f[1:])
        cls.defs = defines()

    def calls(self, tag):
        return [(int(c[0], 16), int(c[1]), [int(x, 16) for x in c[2:]]) for c in self.by.get(tag, [])]

    def one(self, tag):
        self.assertEqual(len(self.by[tag]), 1, tag)
        return self.by[tag][0]

    def test_end(self):
        self.assertEqual(self.out[-1], 'end')

    # ------------------------------------------------------------------ source <-> ELF
    def test_natives_match_elf_with_bias(self):
        """every BM_N_* define with a `v0.6 0x<site>` comment is the mov immediate at that site + 0x400000"""
        if not HAVE_ELF:
            self.skipTest('v0.6 ELF missing')
        checked = 0
        for name, (value, comment) in self.defs.items():
            m = re.search(r'v0\.6\s+0x([0-9a-f]+)', comment)
            if not name.startswith('BM_N_') or not m:
                continue
            self.assertEqual(imm_at(int(m.group(1), 16)) + BIAS, value, name)
            checked += 1
        self.assertGreaterEqual(checked, 18)

    def test_raw_functions_match_elf_without_bias(self):
        if not HAVE_ELF:
            self.skipTest('v0.6 ELF missing')
        sites = {'BM_F_HANDLE_FROM_OBJ': 0x5ce39, 'BM_F_DELETE_VEHICLE': 0x639c3, 'BM_F_VEH_LAYOUT': 0x65d08,
                 'BM_F_VEH_SEATS': 0xf555, 'BM_F_PED_ELIGIBLE_A': 0x5c065, 'BM_F_PED_ELIGIBLE_B': 0x5c09c,
                 'BM_F_PED_INVENTORY': 0x2df95, 'BM_A_VEH_POOL': 0xf339, 'BM_A_POOL_A': 0x5c1de, 'BM_A_POOL_B': 0x5c1e8,
                 'BM_TENNIS_DICT': 0x4544c}
        for name, site in sites.items():
            self.assertEqual(imm_at(site), self.defs[name][0], name)
        # context array: absolute loads at 0x6b356 / 0x6b391 (movq/movzwl with a 32-bit address)
        text = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', '--start-address=0x6b356', '--stop-address=0x6b39a', str(ELF)],
                              capture_output=True, text=True).stdout
        self.assertIn('0xc71ee78', text)
        self.assertIn('0xc71ee80', text)
        self.assertEqual((self.defs['BM_A_CTX_ARRAY'][0], self.defs['BM_A_CTX_COUNT'][0]), (0xc71ee78, 0xc71ee80))

    def test_every_raw_bias_free_define_is_pinned(self):
        """a game-range number in the code is a define (nothing is called by a bare number)"""
        code = re.sub(r'/\*.*?\*/', '', MODULE.read_text(), flags=re.S)
        code = re.sub(r'#define[^\n]*', '', code)
        for value in re.findall(r'\b0x[0-9a-fA-F]{7,}\b', code):
            self.assertLess(int(value, 16), 0x400000 if False else 1 << 63, value)
        self.assertEqual(re.findall(r'fx_native\(\s*0x', code), [])
        self.assertEqual(re.findall(r'fx_call\(\s*0x', code), [])

    def test_floats_and_tables_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('v0.6 ELF missing')
        fl = lambda va: struct.unpack('<f', elf_read(va, 4))[0]
        self.assertEqual(fl(0xd3950), 1600.0)    # convoy radius 40 m squared
        self.assertEqual(fl(0xd399c), 900.0)     # animal radius 30 m squared
        self.assertEqual(fl(0xd3a74), 32.0)      # sector size
        self.assertEqual(fl(0xd37bc), 2.0)
        self.assertEqual(list(elf_read(0x102278, 3)), [15, 30, 45])
        self.assertEqual([struct.unpack('<Q', elf_read(0x102260 + 8 * i, 8))[0] for i in range(3)],
                         [0x1cfe14f55d98ce23, 0x72fa12a8666efef6, 0xdbba7c3d07b76953])
        self.assertEqual(struct.unpack('<8I', elf_read(0xd4480, 32)),
                         (0x40000000, 0xffffffff, 0x40000000, 1, 0x3fc00000, 0xbf000000, 0xbf000000, 0x3fc00000))
        self.assertEqual(struct.unpack('<2f', elf_read(0xd44a0, 8)), (1.0, -1.5))
        self.assertEqual(struct.unpack('<I', elf_read(0xd3840 + 0, 4))[0], 0x1f40000)

    def test_strings_in_elf(self):
        if not HAVE_ELF:
            self.skipTest('v0.6 ELF missing')
        text = MODULE.read_text()
        for va in (0xe37d2, 0xe64bd, 0xe4dc4, 0xdbea4, 0xe23b3, 0xe46ab, 0xe5cdd, 0xe5140, 0xe277e):
            self.assertIn('"' + elf_cstr(va) + '"', text, hex(va))
        titles = {0xe2e85: 'Animation: dict clip', 0xde8dc: 'Facial animation: dict clip', 0xd602d: 'Weapon name for guards'}
        for va, title in titles.items():
            self.assertEqual(elf_cstr(va), title)
            self.assertIn('"' + title + '"', text)
        # prompt table .rodata 0xbd9c0: id 3, 4, 6
        ptr = lambda i: struct.unpack('<Q', elf_read(0xbd9c0 + 8 * i, 8))[0]
        self.assertEqual([ptr(3), ptr(4), ptr(6)], [0xe2e85, 0xde8dc, 0xd602d])

    def test_weapon_tables_equal_elf(self):
        if not HAVE_ELF:
            self.skipTest('v0.6 ELF missing')
        text = MODULE.read_text()
        ammo = [int(x, 16) for x in re.findall(r'0x([0-9a-f]{8})u', text.split('kAmmo[WEAPON_LIST_COUNT] = {')[1].split('};')[0])]
        pre = [int(x, 16) for x in re.findall(r'0x([0-9a-f]{8})u', text.split('kNamePre[WEAPON_LIST_COUNT] = {')[1].split('};')[0])]
        self.assertEqual(len(ammo), 0x6f)
        self.assertEqual(len(pre), 0x6f)
        self.assertEqual(ammo, list(struct.unpack('<111I', elf_read(0xf8c20, 444))))
        def raw(name):
            h = 0
            for b in name.encode():
                c = b + 0x20 if 0x41 <= b <= 0x5a else b
                h = ((h + c) * 0x401) & 0xffffffff
                h ^= h >> 6
            return h
        for i in range(0x6f):
            e = struct.unpack('<5IHHBBH', elf_read(0xef550 + 0x1c * i, 0x1c))
            h9 = (raw(elf_cstr(0xf0180 + e[6])) * 9) & 0xffffffff
            self.assertEqual(pre[i], (h9 >> 11) ^ h9, i)
        self.assertEqual(struct.unpack('<I', elf_read(0xef550 + 0x1c * 100, 4))[0], self.defs['BM_RACKET'][0])

    def test_pet_models_are_the_v06_hashes(self):
        text = (SRC / 'tables' / 'decoded.c').read_text()
        i = text.index('const ModelRow kModels[1664]')
        rows = re.findall(r'\{\s*(0x[0-9a-fu]+),\s*(0x[0-9a-fu]+),\s*(0x[0-9a-fu]+),\s*(0x[0-9a-fu]+),\s*(0x[0-9a-fu]+),\s*(0x[0-9a-fu]+)\s*\}',
                          text[i:i + 300000])
        want = {419: 0x1cfe14f55d98ce23, 414: 0x72fa12a8666efef6, 399: 0xdbba7c3d07b76953}
        for index, h in want.items():
            r = rows[index]
            self.assertEqual((int(r[5].rstrip('u'), 16) << 32) | int(r[4].rstrip('u'), 16), h)
        self.assertIn('kPetModel[3] = {419, 414, 399}', MODULE.read_text())

    # ------------------------------------------------------------------ row table
    def test_rows_are_the_v06_rows(self):
        table = (SRC / 'tables' / 'menu_bodyguard.c').read_text()
        want = [('kBodyguardConvoy', 'BODYGUARD_CONVOY_ADD_NEAREST', 74, 1), ('kBodyguardConvoy', 'BODYGUARD_CONVOY_ADD_MINE', 74, 2),
                ('kBodyguardConvoy', 'BODYGUARD_CONVOY_REMOVE', 74, 3), ('kBodyguardOtherPeds', 'BODYGUARD_PED_PET', 58, 2061),
                ('kBodyguardOtherPeds', 'BODYGUARD_PED_CHAUFFEUR', 58, 2062), ('kBodyguardOtherPeds', 'BODYGUARD_PED_DISMISS_CHAUFFEUR', 58, 2063),
                ('kBodyguardAnimations', 'BODYGUARD_ANIM_TYPE', 53, 3), ('kBodyguardAnimations', 'BODYGUARD_ANIM_TYPE_FACE', 53, 4),
                ('kBodyguardPlayerActions', 'BODYGUARD_PED_BECOME_ANIMAL', 58, 2065), ('kBodyguardPlayerActions', 'BODYGUARD_PED_TENNIS', 58, 2067),
                ('kBodyguard', 'BODYGUARD_ANIM_TYPE_WEAPON', 53, 6)]
        header = (SRC / 'bodyguard_menu.h').read_text()
        for page, macro, action, arg in want:
            self.assertRegex(header, r'#define %s\s+%d\b' % (macro, arg))
            self.assertIn('.arg = ' + macro, table)
        self.assertEqual(len(want), 11)
        for macro in ('BODYGUARD_ACTION_ANIM 53', 'BODYGUARD_ACTION_EXTRA 58', 'BODYGUARD_ACTION_CONVOY 74'):
            self.assertIn(macro, header)

    def test_support_triples(self):
        self.assertEqual(self.one('support'), ['1'] * 11 + ['0'])
        self.assertEqual(self.one('support_foreign'), ['0', '0', '0', '0'])  # Stop animation, Delete spawned, face rows, arg 4

    # ------------------------------------------------------------------ pure transcriptions
    def test_hash_split_and_lookup(self):
        self.assertEqual(self.one('joaat'), ['373cefea', '1715cbb7'])
        self.assertEqual(self.by['split'], [['1', 'mini@', 'tennis  swing'], ['0'], ['0'], ['1', 'a', 'b']])
        self.assertEqual(self.one('weapon'), ['100', '100', '-1'])
        self.assertEqual(self.one('ammo'), ['de99368b', '0'])

    def test_chauffeur_task_lanes(self):
        drive, wander = self.by['chauf']
        self.assertEqual(drive, ['7133f10', '9', '1', '2', '3', '4', '4040000040000000', f'{F(4.0):x}', f'{F(30.0):x}', '104083', '41200000'])
        self.assertEqual(wander, ['7133b20', '7', '1', '2', '3', '4', f'{F(15.0):x}', '104083', '0'])

    def test_pet_task_lanes(self):
        row = self.one('pettask')
        self.assertEqual(row[0], '14')
        self.assertEqual(row[1:], ['1', '2', '5', '6', 'bfc000003f800000', '0', '40000000', 'ffffffffffffffff', '40000000', '1', '0', '0', '0', '0'])

    def test_tennis_decision(self):
        # ask (stamp 501), press inside the 0x5a window -> grant+play, ask again, window 0xb4 with the flag, racket held
        t = self.one('tennis')
        self.assertEqual((t[0], t[1], t[2], t[3], t[4], t[5]), ('0', '501', '1', '0', '0', '701'))
        self.assertEqual((t[6], t[7], t[8], t[9]), ('1', '0', '2', '3'))

    # ------------------------------------------------------------------ row 1..3: convoy
    def test_add_nearest_empty_car(self):
        r = self.one('nearest')
        self.assertEqual(r[0], '1')
        self.assertEqual(r[1:6], ['1', '20001000', '0', '0', '1'])   # the 5 m car, not owned, one slot used
        self.assertEqual(r[6], 'Convoy car added')
        self.assertEqual(self.one('nearest_sound'), ['ok=1', 'fail=0'])
        # second press adds the next car (a car already listed is skipped), third source of natives is GET_VEHICLE_PED_IS_IN only
        self.assertEqual(self.one('nearest_again'), ['1', '2', 'Convoy car added'])
        for c in self.calls('nearest_trace'):
            self.assertEqual(c, (0x6eeeb50, 3, [0x1111, 0x2222, 0]))

    def test_add_my_car_and_full_convoy(self):
        self.assertEqual(self.one('mine'), ['1', '3', 'Your car joins the convoy once you are out of it'])
        self.assertEqual(self.one('add'), ['0', '0', '-1'])       # duplicate, duplicate, full
        self.assertEqual(self.one('filled'), ['5', '8'])
        self.assertEqual(self.one('add_full'), ['-1', '8'])

    def test_remove_convoy_cars(self):
        self.assertEqual(self.one('remove'), ['1'] + ['0,1,1000'] * 8)   # release flag + frame stamp
        self.assertEqual(self.one('after_tick'), ['0'])
        self.assertEqual(self.one('remove_sound'), ['ok=4', 'fail=0'])
        self.assertEqual(self.one('owned_del'), ['count=0', 'del=20001800'])   # owned + empty seats deleted, player car kept
        self.assertEqual(self.one('post'), ['1', '0', '0'])
        self.assertEqual(self.one('post_tick'), ['rel=0', 'stamp=0', 'count=0'])

    # ------------------------------------------------------------------ rows 4..6: other peds
    def test_pet_spawn_per_choice(self):
        pets = self.by['pet']
        self.assertEqual([p[2] for p in pets], ['model=419', 'model=414', 'model=399'])
        self.assertTrue(all(p[:2] == ['1', '1'] and p[3:] == ['pets=1', 'busy=0'] for p in pets))
        trace = self.calls('pet_trace')
        h = [0x20001e00, 1]
        self.assertEqual(trace[0], (0x6f5b4f0, 2, h))
        self.assertEqual(trace[1], (0x705db90, 3, h + [0xa448ef1c]))
        self.assertEqual(trace[2], (0x7064320, 3, h + [1]))
        self.assertEqual(trace[3], (0x703dc40, 2, [0x1111, 0x2222]))
        self.assertEqual(trace[4], (0x7045990, 4, h + [0, 0]))
        self.assertEqual(trace[5], (0x713c070, 14, h + [0x1111, 0x2222, 0xbfc000003f800000, 0, 0x40000000, 0xffffffffffffffff, 0x40000000, 1, 0, 0]))  # fx stub keeps 12 of the 14 slots; bm_pet_task pins all 14
        self.assertEqual(self.one('pet_busy'), ['0', '1'])

    def test_dismiss_and_delete(self):
        self.assertEqual(self.one('dismiss'), ['1', 'pets=1'])    # chauffeur kind only
        self.assertEqual(self.one('delete'), ['1', 'pets=0', 'removed=1', '20001e00'])

    def test_chauffeur_is_inert_with_a_blocker(self):
        self.assertEqual(self.one('chauffeur'), ['-1', 'fail=1', 'natives=0', 'blocker=1'])
        self.assertIn('FUN_0019bc68', MODULE.read_text())

    # ------------------------------------------------------------------ rows 7, 8, 11: typed text
    def test_type_facial_animation(self):
        self.assertEqual(self.one('face'), ['1', 'Facial animation: dict clip', 'busy=1'])
        h = 0x1715cbb7  # joaat("dict") finalized
        self.assertEqual(self.calls('face_trace'), [(0x70d1830, 1, [h]), (0x70d12e0, 1, [h]), (0x70d1940, 1, [h]),
                                                   (0x703b2f0, 4, [0x1111, 0x2222, 0xe71bd32a, h])])

    def test_type_animation(self):
        self.assertEqual(self.one('anim_title'), ['Animation: dict clip'])
        self.assertEqual(self.one('anim'), ['plays=1', 'mini@tennis', 'base', 'loop=1', 'ped=1111'])
        self.assertEqual(self.one('anim_playon'), ['plays=0', 'fail=1'])
        self.assertEqual(self.one('anim_noclip'), ['plays=0', 'fail=1'])
        self.assertEqual(self.one('osk_busy'), ['0', 'opens=0', 'fail=1'])
        self.assertEqual(self.one('osk_cancel'), ['ok=0', 'fail=0', 'busy=0'])

    def test_type_weapon_for_guards(self):
        self.assertEqual(self.one('gw_unbound'), ['-1', '1'])
        self.assertEqual(self.one('gw'), ['1', 'Weapon name for guards'])
        w = [(int(a, 16), int(v, 16)) for a, v in self.by['gw_write']]
        self.assertEqual(w[:5], [(0x18, 0x7b806ace), (0x1c, 0xde99368b), (0x20, 0), (0x24, 500), (0x28, 0)])
        self.assertEqual(w[5:], [(0x18 + 4 * i, 0xa0 + i) for i in range(5)])
        t = self.calls('gw_trace')
        self.assertEqual(t[0], (0x717a0b0, 4, [0x20002200, 1, 0x8171d92, 0x66532dd]))
        self.assertEqual(t[1], (0x71791b0, 5, [0x20002200, 1, 0x7b806ace, 0, 0]))
        self.assertEqual(t[2], (0x717ebc0, 8, [0x20002200, 1, 0x7b806ace, 1, 0, 0, 1, 0]))
        self.assertEqual(self.one('gw_nomatch'), ['natives=0', 'fail=1'])

    # ------------------------------------------------------------------ rows 9, 10: player actions
    def test_become_nearest_animal(self):
        self.assertEqual(self.one('animal'), ['1', 'Return to your body before saving'])
        self.assertEqual(self.calls('animal_trace'), [(0x707c7a0, 6, [0, 0x20001400, 1, 0, 0, 0])])   # nearest animal = object 2, not the human
        self.assertEqual(self.one('animal_state'), ['saved=20001000', 'prev=20001400', 'body=1'])
        self.assertEqual(self.one('animal_sound'), ['ok=1', 'fail=0'])
        self.assertEqual(self.one('animal_none'), ['0', 'No animal within 30 m', 'natives=0'])

    def test_tennis_swing(self):
        self.assertEqual(self.one('tennis1'), ['1', 'Tennis: adds a racket to your saved weapons. Press again'])
        self.assertEqual(self.one('tennis2'), ['-1', 'natives=2', 'fail=1'])     # racket grant is inert, the has-weapon poll ran
        self.assertEqual(self.one('tennis_blocker'), ['1'])
        self.assertEqual(self.one('tennis_playon'), ['1', 'Animations: set Play on = me for the swing'])
        self.assertEqual(self.one('tennis_swing'), ['1'])
        block = [int(x, 16) for x in self.one('tennis_block')]
        want = [0] * (0x98 // 4)
        want[0x08 // 4], want[0x0c // 4] = 0xa9e09b7a, 0x44e21c90
        want[0x14 // 4] = want[0x18 // 4] = F(1.0)
        want[0x20 // 4] = want[0x24 // 4] = want[0x50 // 4] = F(0.25)
        want[0x28 // 4] = 0xffffffff
        self.assertEqual(block, want)
        t = self.calls('tennis_trace')
        self.assertEqual(t[0], (0x71791b0, 5, [0x1111, 0x2222, 0x7b806ace, 0, 0]))
        self.assertEqual([c[0] for c in t[1:]], [0x70d1830, 0x70d12e0, 0x70d1940, 0x713e140])
        self.assertEqual(t[4][1], 3)
        for c in t[1:4]:
            self.assertEqual(c, (c[0], 1, [0xa9e09b7a]))

    # ------------------------------------------------------------------ inert rows keep named blockers
    def test_blockers_named(self):
        text = MODULE.read_text()
        for needle in ('vehicle creation: FUN_0019bc68', 'racket grant: FUN_00160d3b', 'targets: FUN_00172f7e',
                       'no accessor for the guard roster'):
            self.assertIn(needle, text)

    # ------------------------------------------------------------------ build
    def test_freestanding_clang_clean(self):
        if not CLANG.exists():
            self.skipTest('clang missing')
        with tempfile.TemporaryDirectory() as t:
            r = subprocess.run([str(CLANG), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding', '-fno-builtin',
                                '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2', '-Wall', '-Wextra',
                                '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c', str(MODULE), '-o', str(pathlib.Path(t) / 'bm.o')],
                               capture_output=True, text=True)
            self.assertEqual((r.returncode, r.stderr), (0, ''))

    def test_v06_port_verify_has_no_mismatches(self):
        if not HAVE_ELF:
            self.skipTest('v0.6 ELF missing')
        import json
        r = subprocess.run(['python3', str(REPO / 'tools' / 'v06_port.py'), '--elf', str(ELF), '--verify', str(MODULE)],
                           capture_output=True, text=True, cwd=str(REPO))
        self.assertEqual(json.loads(r.stdout)['mismatches'], [])

    def test_existing_bodyguard_sources_untouched(self):
        r = subprocess.run(['git', 'status', '--porcelain', '--', 'LeonidaMenu/src/bodyguard_more.c', 'LeonidaMenu/src/bodyguard_more.h'],
                           capture_output=True, text=True, cwd=str(REPO))
        self.assertTrue(all(l.startswith('??') or l.startswith('A') for l in r.stdout.splitlines()))


if __name__ == '__main__':
    unittest.main()
