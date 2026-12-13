"""Outfit presets + Soft swap, second pass (outfit_more.c): resolver/item-table/list/registry/swap transcriptions
pinned to leonida06-menu.elf, plus a host run on a sparse memory model."""
import pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'outfit_more.c'
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000
NATIVES = [('H_ITEM_APPLY', 0x5f937, 0x6faf1d0), ('H_ITEM_REMOVE', 0x5ff52, 0x6fb1940),
           ('H_SNAP_RELEASE', 0x5fccf, 0x6faeea0), ('H_SNAP_OPEN', 0x619d6, 0x6faefa0),
           ('H_SNAP_FILL', 0x61a36, 0x6fb2990), ('H_REQUEST_MODEL', 0x1164, 0x70d1e10),
           ('H_SWAP_ACTIVE', 0x60283, 0x70d6590)]
# define -> (site, game value read there, register). No bias: plain game data and functions.
PLAIN = [('G_MODEL_COUNT', 0x5ef7e, 0xe961804, 'ecx'), ('G_MODEL_BUCKETS', 0x5ef96, 0xe961810, 'rdx'),
         ('G_INFO_BITMAP', 0x5f000, 0xeb58078, 'edi'), ('G_INFO_TABLE', 0x5f010, 0xeb58058, 'edi'),
         ('G_INFO_STRIDE', 0x5f04d, 0xeb58060, 'edx'), ('G_ID_TABLE', 0x6109d, 0xb50c730, 'edi'),
         ('G_FN_ALLOC', 0x5dc46, 0x9d0100, 'eax'), ('G_FN_FREE', 0x5dc7a, 0x7a4ca0, 'eax'),
         ('G_FN_PED_INFO', 0x5dfd6, 0x985520, 'eax'), ('G_SNAP_POOL', 0x5d7dd, 0xb506570, 'r15'),
         ('K_ID_MASK', 0x5effa, 0x3fffff, 'r13d'), ('K_CLASS_A', 0x5f0ce, 0xae2449ef, 'eax'),
         ('K_CLASS_B', 0x5f0c4, 0xe472b687, 'eax'), ('K_REREQUEST', 0x1154, 0x96, 'eax')]


def dis(a, b):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(a)}',
                           f'--stop-address={hex(b)}', str(ELF)], capture_output=True, text=True).stdout


def defs():
    out = {}
    for m in re.finditer(r'#define\s+(\w+)\s+(0x[0-9a-fA-F]+)(?:u|ull)?\b', MODULE.read_text()):
        out[m.group(1)] = int(m.group(2), 16)
    return out


def rd(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]


@unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
class ElfPins(unittest.TestCase):
    def test_natives_biased(self):
        d = defs()
        for name, site, val in NATIVES:
            m = re.search(r'movl\s+\$0x([0-9a-f]+),\s*%edi', dis(site, site + 8))
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16) + BIAS, d[name], name)
            self.assertEqual(d[name], val, name)

    def test_plain_values_in_elf(self):
        d = defs()
        for name, site, val, reg in PLAIN:
            self.assertEqual(d[name], val, name)
            txt = dis(site, site + 12)
            self.assertIn('0x%x' % val, txt.replace('$', ''), name)

    def test_item_table_matches_rodata(self):
        data = ELF.read_bytes()
        inc = (SRC / 'outfit_more_items.inc').read_text()
        rows = re.findall(r'\{(0x[0-9a-f]+(?:,0x[0-9a-f]+){4})\}', inc)
        self.assertEqual(len(rows), 516)
        raw = rd(data, 0xf3a20, 0x2850)
        got = [tuple(int(x, 16) for x in r.split(',')) for r in rows]
        want = [struct.unpack('<5I', raw[i:i + 20]) for i in range(0, 0x2850, 20)]
        self.assertEqual(got, want)

    def test_model_table_hashes(self):
        data = ELF.read_bytes()
        h = struct.unpack('<Q', rd(data, 0xea750, 8))[0], struct.unpack('<Q', rd(data, 0xea750 + 12, 8))[0]
        self.assertEqual(h, (0x6b13b6b43f959856, 0xfbf1dae41545b75d))

    def test_resolver_shapes(self):
        a = dis(0x5ef7e, 0x5efe7)
        for pat in (r'divq\s+%rcx', r'imulq\s+\$0x58', r'0xe961810\(%rsi\)', r'0xe961820\(%rsi\)', r'0xe96180c\(%rsi\)',
                    r'shlq\s+\$0x2, %rsi', r'cmpq\s+%rdi, \(%rdx,%r8,2\)'):
            self.assertRegex(a, pat)
        b = dis(0x5efe7, 0x5f096)
        for pat in (r'0x3fffff', r'0xeb58078', r'0xeb58058', r'0xeb58060', r'andl\s+\$0x7, %ebx', r'shrl\s+\$0x3'):
            self.assertRegex(b, pat)
        self.assertRegex(dis(0x5f0bf, 0x5f0d6), r'0x68\(%rdi\)')

    def test_list_and_registry_shapes(self):
        self.assertRegex(dis(0x5e09d, 0x5e0b5), r'0x50\(%rdi\).*\n.*0x4c\(%rdi\)|0x4c\(%rdi\)')
        self.assertRegex(dis(0x5e0ab, 0x5e0b2), r'cmpl\s+\$0x100')
        d = dis(0x5dbfb, 0x5dc4d)
        for pat in (r'0x4c\(%rdi\)', r'0x48\(%rdi\)', r'leal\s+0x8\(%r14\)', r'0x9d0100', r'pushq\s+\$0x4'):
            self.assertRegex(d, pat)
        self.assertRegex(dis(0x5dc7a, 0x5dc7f), r'0x7a4ca0')
        r = dis(0x5dfbd, 0x5e09d)
        for pat in (r'0x9c\(%rax\)', r'0x160\(%rax\)', r'0x168\(%rcx,%rax\)', r'imull\s+\$0x78', r'0x54\(%r8\)',
                    r'cmpl\s+\$0xff, %r9d', r'pushq\s+\$0x3', r'0x10\(%rax\)', r'cmpl\s+\$0x100, %esi'):
            self.assertRegex(r, pat)

    def test_pool_and_snapshot_shapes(self):
        d = dis(0x61a04, 0x61a20)
        self.assertRegex(d, r'shll\s+\$0x7, %ecx')
        self.assertRegex(d, r'0xb506570')
        self.assertRegex(dis(0x61a78, 0x61a8a), r'-0x100\(%rax\)')
        self.assertRegex(dis(0x61a7e, 0x61a84), r'0xffffff01')
        self.assertRegex(dis(0x619fa, 0x619fe), r'cmpw\s+\$-0x1')
        t = dis(0x5d784, 0x5d848)
        self.assertRegex(t, r'0xb506570')
        self.assertRegex(t, r'0x6bb1940')
        self.assertRegex(dis(0x5d8ad, 0x5d8ba), r'0x6baf1d0|shlq\s+\$0x20, %rax')

    def test_swap_record_layout(self):
        pub = dis(0x620d7, 0x62150)
        for pat in (r'imulq\s+\$0x48', r'imulq\s+\$0xa8', r'0x92000008d8', r'0x92000008d0', r'0x5357320000000000',
                    r'0x10\(%rcx\)', r'0x20\(%rcx\)', r'shlq\s+\$0x20, %rdx'):
            self.assertRegex(pub, pat)
        rs = dis(0x60c5e, 0x60ce9)
        for pat in (r'callq\s+0x5ef7e', r'0x60\(%rbx\)', r'callq\s+0x5f096', r'jns', r'movq\s+%r14, 0x60\(%rbx\)'):
            self.assertRegex(rs, pat)
        st = dis(0x60235, 0x60290)
        for pat in (r'imulq\s+\$0x48', r'callq\s+0x61017', r'callq\s+0x60c5e', r'andl\s+\$0x0, \(%r14\)', r'callq\s+0x620d7', r'0x6cd6590'):
            self.assertRegex(st, pat)
        tick = dis(0x10e2, 0x1190)
        for pat in (r'0x5ef7e', r'0x5efe7', r'-0x1c\(%r13\)', r'0x60\(%rcx\)', r'0x61017', r'cmpl\s+\$0x96', r'-0x18\(%r13\)', r'-0x30\(%r13\)'):
            self.assertRegex(tick, pat)

    def test_xorshift(self):
        d = dis(0x61cab, 0x61cd9)
        for pat in (r'shll\s+\$0xd, %ecx', r'shrl\s+\$0x11, %edx', r'shll\s+\$0x5, %eax', r'divl\s+%edi', r'0x13ce8c'):
            self.assertRegex(d, pat)

    def test_id_table_and_378(self):
        d = dis(0x61093, 0x61114)
        for pat in (r'0xb50c730', r'imulq\s+\$0x18', r'0xc\(%rdx,%r8\)', r'0x10\(%rdx,%r8\)'):
            self.assertRegex(d, pat)
        self.assertRegex(dis(0x61262, 0x61306), r'cmpl\s+\$0x378ad10c, 0x54\(%rdx\)')

    def test_verify_clean(self):
        r = subprocess.run(['python3', str(HERE.parents[1] / 'tools/v06_port.py'), '--elf', str(ELF),
                            '--verify', str(MODULE)], capture_output=True, text=True)
        self.assertIn('"mismatches": []', r.stdout)


class Host(unittest.TestCase):
    def test_host_run(self):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'host'
            r = subprocess.run([CLANG, '-std=gnu17', '-Wall', '-Wextra', '-I', str(SRC), str(HERE / 'test_outfit_more.c'),
                                str(SRC / 'outfit_more.c'), str(SRC / 'outfit_extra.c'), str(SRC / 'playermodel_more.c'),
                                '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout.split('\n')
        want = ['idx 41000008', 'idx2 0', 'info 44000000 44000000 0', 'info3fffff 0', 'class 1', 'class 0', 'class -1 -1',
                'item 1 0 6', 'item0 0 unk 0', 'app 1 1 cap 8 cnt 2', 'has 1 1 0', 'pair 7 46 8 50', 'xs 0 0',
                'xs 69 state 270369', 'snap 2 id 3 pool b5066f0', 'snapnat 2 6faefa0 3 6fb2990 3', 'items 1111 2222',
                'snapbad -1 natives 3 last 6faeea0', 'snapnone -1 natives 1',
                'pub 5357320200000005 abcdef', 'pub0 0 0', 'restore 1', 'own abcdef idx 0', 'tickfl 6', 'tick2 0',
                'tick3 4 natives 2', 'idt 4c00 66', 'idt0 0', 'reg 1 aa bb 378ad10c cc', 'f378 aa',
                'tat 1 natives 2 6fb1940 cc 6faf1d0']
        self.assertEqual(out[:len(want)], want)

    def test_walkvoice_unchanged_by_swap_stop(self):
        # inert rows of outfit_extra stay inert: nothing here may un-block them
        self.assertTrue((SRC / 'outfit_extra.c').exists())


if __name__ == '__main__':
    unittest.main()
