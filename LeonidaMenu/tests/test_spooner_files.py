"""spooner_files.c / rows_misc.c: host worker + ELF pins. Writer output is parsed by the real map_xml.c."""
from pathlib import Path
import re, subprocess, tempfile, unittest

ROOT = Path(__file__).resolve().parents[1]
ELF = Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]


def rd(va, n):
    d = ELF.read_bytes()
    for v, o, s in SEGS:
        if v <= va < v + s:
            return d[o + va - v:o + va - v + n]


class Pins(unittest.TestCase):
    @unittest.skipUnless(ELF.exists(), 'v0.6 elf missing')
    def test_row_groups_in_elf(self):
        # group 3 row 0 / row 2 and group 4 row 0: action byte 0x43, arg 0x41/0x40/0x51
        for base, args in ((0xd1670, (0x41, 0x40)), (0xd1730, (0x51, 0x50))):
            r0, r2 = rd(base, 0x40), rd(base + 0x80, 0x40)
            self.assertEqual((r0[2], r0[4]), (0x43, args[0]))
            self.assertEqual((r2[2], r2[4]), (0x43, args[1]))
            self.assertEqual(rd(base + 0x40, 4)[0], 4)

    @unittest.skipUnless(ELF.exists(), 'v0.6 elf missing')
    def test_index_layout(self):
        self.assertEqual(rd(0xdf8e4, 20).split(b'\0')[0], b'More files not shown')

    def test_host_worker(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / 'w'
            subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', 'src', 'tests/spooner_files_worker.c',
                            'src/spooner_files.c', 'src/rows_misc.c', 'src/map_xml.c', '-lm', '-o', str(exe)], cwd=ROOT, check=True)
            r = subprocess.run([exe], capture_output=True, text=True, timeout=20)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertEqual(r.stdout.strip().splitlines()[-1], '0 checks failed')


if __name__ == '__main__':
    unittest.main()
