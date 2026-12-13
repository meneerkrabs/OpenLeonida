"""Player Model Menu, second pass (playermodel_more.c): outfits.cfg writer pinned to leonida06-menu.elf,
and the Lucia/Jason target lookup. Host run shares tests/test_outfit_more.c."""
import pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'playermodel_more.c'
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]


def dis(a, b):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(a)}',
                           f'--stop-address={hex(b)}', str(ELF)], capture_output=True, text=True).stdout


def rd(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]


@unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
class ElfPins(unittest.TestCase):
    def test_writer_layout(self):
        d = dis(0x5f163, 0x5f20f)
        for pat in (r'0x15000331464f4c', r'0x136da8', r'0x136d98', r'0x136da0', r'0x136da4', r'leal\s+0x880\(,%rax,8\), %esi',
                    r'leal\s+0x890\(,%rax,8\), %ebx', r'callq\s+0x60c00', r'callq\s+0x61ba1', r'callq\s+0x60933'):
            self.assertRegex(d, pat)

    def test_fnv(self):
        d = dis(0x60c00, 0x60c1f)
        self.assertRegex(d, r'0x811c9dc5')
        self.assertRegex(d, r'imull\s+\$0x1000193')
        self.assertRegex(d, r'xorl\s+%esi, %eax')

    def test_file_ops(self):
        d = dis(0x61ba1, 0x61cab)
        for pat in (r'0x11a420', r'\$0x1ff', r'\$0x601', r'\$0x1b6', r'\(%r13\)', r'0x8\(%r13\)', r'0x10\(%r13\)', r'0x18\(%r13\)', r'0x20\(%r13\)'):
            self.assertRegex(d, pat)
        data = ELF.read_bytes()
        for va, s in ((0xd7b79, b'.tmp\0'), (0xd7b7e, b'/data/leonida\0'), (0xd99c2, b'/data/leonida/config\0'),
                      (0xd8f17, b'/data/leonida/config/outfits.cfg\0')):
            self.assertEqual(rd(data, va, len(s)), s)

    def test_header_bytes(self):
        self.assertEqual(struct.pack('<Q', 0x15000331464f4c)[:4], b'LOF1')

    def test_lucia_jason_lookup(self):
        d = dis(0x5d8, 0x65c) if False else dis(0x5d8, 0x660)
        for pat in (r'imulq\s+\$0xc', r'0xea750', r'callq\s+0x5ef7e', r'callq\s+0x5efe7', r'callq\s+0x5f096', r'cmpl\s+%ebx, %eax'):
            self.assertRegex(d, pat)
        self.assertRegex(dis(0x6eb, 0x760), r'0x128930')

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
        want = ['fnv e40c292c', 'size 2192 2224', 'fin 2224 15000331464f4c 4 1',
                'save 0 open 1 write 1 close 1 mkdir 2 ren 1',
                'paths /data/leonida /data/leonida/config /data/leonida/config/outfits.cfg.tmp /data/leonida/config/outfits.cfg',
                'short -2', 'neg -7', 'noop -1', 'tgt 1 1']
        self.assertEqual(out[out.index('fnv e40c292c'):][:len(want)], want)

    def test_fnv_reference(self):
        h = 0x811c9dc5
        for b in b'a':
            h = ((h ^ b) * 0x1000193) & 0xffffffff
        self.assertEqual(h, 0xe40c292c)


if __name__ == '__main__':
    unittest.main()
