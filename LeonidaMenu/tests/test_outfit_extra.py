"""Outfit presets + Soft swap (v0.6): addresses, slots and constants of outfit_extra.c, pinned to
leonida06-menu.elf (+0x400000 bias on dispatcher immediates), plus a host run on the recording fx stub."""
import pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'outfit_extra.c'
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000

# (define, movl site, runtime handler, slots, dispatcher call site, register)
NATIVES = [
    ('H_ITEM_APPLY', 0x5f937, 0x6faf1d0, 2, 0x5f959, 'edi'),
    ('H_ITEM_REMOVE', 0x5ff52, 0x6fb1940, 2, 0x5ff6c, 'edi'),
    ('H_SNAP_SYNC', 0x5f380, 0x6fadd30, 2, 0x5f38b, 'edi'),
    ('H_SNAP_RELEASE', 0x5fccf, 0x6faeea0, 1, 0x5fcd4, 'edi'),
    ('H_REQUEST_MODEL', 0x1164, 0x70d1e10, 2, 0x119b, 'edi'),
    ('H_MODEL_DONE', 0x68f2, 0x70d1ff0, 1, 0x6909, 'edi'),     # via wrapper 0x62365 (esi=1 -> edx)
    ('H_SWAP_ACTIVE', 0x60283, 0x70d6590, 2, 0x60288, 'edi'),  # via wrapper 0x5d01a (pushq $2)
    ('H_SAVE_A', 0x15391, 0x71a0790, 3, 0x15396, 'edi'),
    ('H_SAVE_B', 0x153b7, 0x7193a60, 3, 0x153cf, 'edi'),
]
# plain game functions: (define, site, value, register); no bias
PLAIN = [('D_FN_ITEM_A', 0x5fbb2, 0x6034f60, 'eax'), ('D_FN_ITEM_B', 0x5fbb7, 0x6034dc0, 'ecx'),
         ('D_FN_STATE', 0x5fc4c, 0x6048470, 'eax'), ('D_FN_REGISTRY', 0x5f8c1, 0x82deb0, 'eax'),
         ('D_FN_PED_INFO', 0x5dfd6, 0x985520, 'eax'), ('A_POOL_FIRST', 0x5f8a1, 0xe95fb08, 'r15d'),
         ('K_DEFAULT_ITEM', 0x5f89c, 0x44e21c90, 'eax'), ('K_SENTINEL', 0x5fb21, 0xf0f10201, 'edx'),
         ('K_FALLBACK_HASH', 0x5f712, 0x917311a8, 'ecx')]
# menu data addresses read at a site: define -> (site, address in the '# 0x..' comment)
DATA = {'A_ID_STATE': (0x5f929, 0x136558), 'A_CUR_PED': (0x5f828, 0x136560), 'A_SLOT21': (0x5f27b, 0x136590),
        'A_SLOT21_ITEMS': (0x5f65d, 0x1365a0), 'A_SLOT_TABLE': (0x5f28c, 0x136d98),
        'A_ITEM_BUF': (0x5f541, 0x13b340), 'A_REG_TABLE': (0x5d7a7, 0x129340), 'A_REG_INDEX': (0x5df3e, 0x129310),
        'A_REG_BASE': (0x5df44, 0x129250), 'A_ITEM_TABLE': (0x5e7a2, 0xf3a20), 'A_RAND_STATE': (0x61cab, 0x13ce8c),
        'A_SWAP_TABLE': (0x61020, 0x136450), 'A_WV_TABLE': (0x61019, 0x1399d0), 'A_WV_FLAG': (0x113c, 0x1399b4),
        'A_SWAP_SELECT': (0x6678, 0x139634)}
CONSTS = {'K_REQ_NAKED': -1, 'K_REQ_RANDOM': -2, 'K_REQ_TATTOO': -5, 'K_REQ_UNDO': 0x14, 'K_REQ_SLOT21': 0x15,
          'K_MAX_ITEMS': 0x40, 'K_SENTINEL_MASK': 0xf0f10000, 'K_TATTOO_TYPE': 7, 'A_POOL_END': 0xe95fb98}


def dis(a, b):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(a)}',
                           f'--stop-address={hex(b)}', str(ELF)], capture_output=True, text=True).stdout


def lines(a, b):
    return [l for l in dis(a, b).splitlines() if re.match(r'\s+[0-9a-f]+:', l)]


def defs():
    out = {}
    for m in re.finditer(r'#define\s+(\w+)\s+\(?(-?(?:0x[0-9a-fA-F]+|\d+))u?\)?', MODULE.read_text()):
        out[m.group(1)] = int(m.group(2), 0)
    return out


@unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
class ElfPins(unittest.TestCase):
    def test_natives(self):
        d = defs()
        for name, site, val, slots, call, reg in NATIVES:
            if name in d:
                self.assertEqual(d[name], val, name)
            m = re.search(r'movl\s+\$0x([0-9a-f]+),\s*%' + reg, dis(site, site + 8))
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16) + BIAS, val, name)
            self.assertIn('callq', ''.join(l for l in lines(call, call + 1)), name)

    def test_native_slots(self):
        for name, site, val, slots, call, reg in NATIVES:
            if name in ('H_MODEL_DONE',):
                # wrapper 0x62365 passes esi (=1 at 0x68fb) as the slot count
                self.assertRegex(dis(0x68f7, 0x6909), r'pushq\s+\$0x1')
                continue
            if name == 'H_SWAP_ACTIVE':
                self.assertRegex(dis(0x5d03b, 0x5d03d), r'pushq\s+\$0x2')
                continue
            ctx = ' '.join(lines(call - 0x30, call + 1)[-12:])
            self.assertRegex(ctx, r'pushq\s+\$0x%x' % slots, name)

    def test_plain_functions_have_no_bias(self):
        d = defs()
        for name, site, val, reg in PLAIN:
            self.assertEqual(d[name], val, name)
            m = re.search(r'movl\s+\$0x([0-9a-f]+),\s*%' + reg, dis(site, site + 8))
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16), val, name)

    def test_menu_data(self):
        d = defs()
        for name, (site, va) in DATA.items():
            self.assertEqual(d[name], va, name)
            self.assertIn('# 0x%x' % va, dis(site, site + 8), name)
        for name, val in CONSTS.items():
            self.assertEqual(d[name] & 0xffffffff, val & 0xffffffff, name)

    def test_requests_at_sites(self):
        self.assertRegex(dis(0x221e4, 0x221e6), r'pushq\s+\$-0x2')
        self.assertRegex(dis(0x221e8, 0x221ea), r'pushq\s+\$-0x1')
        self.assertRegex(dis(0x221ec, 0x221ee), r'pushq\s+\$-0x5')
        self.assertRegex(dis(0x21f4e, 0x21f50), r'pushq\s+\$0x14')   # 0x6055d(0x14)
        self.assertRegex(dis(0x2b08d, 0x2b08f), r'pushq\s+\$0x15')   # 0x6055d(0x15)
        for site in (0x21f51, 0x22171, 0x2b093, 0x4141d):
            self.assertIn('callq', dis(site, site + 1))
            self.assertRegex(dis(site, site + 5), r'0x6055d')
        self.assertRegex(dis(0x221f9, 0x221fe), r'0x5f39c')

    def test_engine_request_compares(self):
        d = dis(0x5f44f, 0x5f460)
        self.assertRegex(d, r'cmpl\s+\$-0x6,\s*%r13d')
        self.assertRegex(d, r'cmpl\s+\$-0x5,\s*%r13d')
        self.assertRegex(dis(0x5f56a, 0x5f570), r'cmpl\s+\$-0x2,\s*%r13d')
        self.assertRegex(dis(0x5f63e, 0x5f646), r'cmpl\s+\$-0x3,\s*%r13d')
        self.assertRegex(dis(0x5f653, 0x5f659), r'cmpl\s+\$0x15,\s*%r13d')

    def test_item_table_and_rodata(self):
        data = ELF.read_bytes()
        self.assertRegex(dis(0x5e7af, 0x5e7b6), r'cmpq\s+\$0x2850')  # 516 items * 0x14
        self.assertRegex(dis(0x5e7ab, 0x5e7af), r'leaq\s+0x14')
        self.assertEqual(0x2850 // 0x14, 516)
        # fallback hash table (rodata 0xf8df8): index 0 is the hash at 0x5f722
        for v, off, sz in SEGS:
            if v <= 0xf8df8 < v + sz:
                self.assertEqual(struct.unpack('<I', data[off + 0xf8df8 - v:off + 0xf8df8 - v + 4])[0], 0xb7174333)

    def test_walkvoice_layout(self):
        d = dis(0x61017, 0x61092)
        for pat in (r'imulq\s+\$0xa8', r'imulq\s+\$0x48', r'0x40\(%rcx,%rdx\)', r'shll\s+\$0x6', r'leaq\s+0x28\(%rdx,%rax\)',
                    r'0x14\(%rax,%rdi,2\)', r'cmpl\s+\$0x4', r'cmpl\s+\$0x8', r'0x4\(%rax,%rdi,2\)'):
            self.assertRegex(d, pat)
        self.assertRegex(dis(0x6025a, 0x6025f), r'0x61017')
        self.assertRegex(dis(0x1145, 0x114a), r'0x61017')
        self.assertRegex(dis(0x113c, 0x1142), r'0x1399b4')

    def test_swap_owner_write(self):
        self.assertRegex(dis(0x1132, 0x113c), r'cmpq\s+%rax,\s*0x60\(%rcx\)')
        self.assertRegex(dis(0x1138, 0x113c), r'movq\s+%rax,\s*0x60\(%rcx\)')
        self.assertRegex(dis(0x666b, 0x6672), r'leal\s+-0x9\(%r15\),\s*%eax')   # request 9/10
        self.assertRegex(dis(0x6683, 0x6687), r'cmpl\s+\$0x9,\s*%r15d')

    def test_verify_clean(self):
        r = subprocess.run(['python3', str(HERE.parents[1] / 'tools/v06_port.py'), '--elf', str(ELF),
                            '--verify', str(MODULE)], capture_output=True, text=True)
        self.assertIn('"mismatches": []', r.stdout)


class Host(unittest.TestCase):
    def test_host_run(self):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'host'
            r = subprocess.run(['clang', '-std=gnu17', '-Wall', '-Wextra', '-I', str(SRC), str(HERE / 'test_outfit_extra.c'),
                                str(HERE / 'fx_host_stub.c'), str(HERE / 'fx_write_stub.c'), str(SRC / 'outfit_extra.c'),
                                '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout.split('\n')
        want = ['r 1', 'apply 6faf1d0 2 55 2200000011', 'remove 6fb1940 2 55 44e21c90', 'sync 6fadd30 2 aaaa bbbb',
                'release 6faeea0 1 7 0', 'reqmodel 70d1e10 2 1234567890abcdef 0', 'done 70d1ff0 1 9 0',
                'swap 70d6590 2 77 0', 'calls 7', 'inert 11 calls 0',
                'req 2147483647 2147483647 -1 -2 -5 20 -2 -5 2147483647 2147483647 2147483647',
                'w1 2', 'v 11 2222333344445555', 'w2 0', 'w3 2', 'v 99 7777888899990000', 'w4 1 5']
        self.assertEqual(out[:len(want)], want)


if __name__ == '__main__':
    unittest.main()
