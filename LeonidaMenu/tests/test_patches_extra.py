"""Pins addresses, slots and constants of the VI-Patches rows (v0.6 menu-ELF) and the mask bits."""
import os, pathlib, re, subprocess, tempfile, unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SRC = (ROOT / 'src' / 'patches_extra.c').read_text()
ELF = pathlib.Path(os.path.expanduser('~/.hermes/cache/scratch/leonida06-menu.elf'))
DRIVER = r'''
#include <stdio.h>
#include "patches_extra.h"
int main(void){
  for (int r=0;r<=17;r++) for (int v=0;v<=3;v++) printf("%d %d %d\n",r,v,(int)patches_extra_bit(r,v));
  for (int c=0;c<4;c++){ printf("b %d %u\n",c,patches_extra_fps_byte(c,0x42)); const uint32_t*p=patches_extra_fps_preset(c);
    printf("p %d %x %x %x %x\n",c,p[0],p[1],p[2],p[3]); }
  return 0; }
'''

def d(name):
    return int(re.search(r'#define\s+%s\s+0x([0-9a-f]+)' % name, SRC).group(1), 16)

class T(unittest.TestCase):
    def test_addresses(self):
        for n, v in dict(PX_ADDR_FPS_BYTE=0xebbbb08, PX_ADDR_FREECAM_FLAG=0xebc7e00, PX_FPS_TABLE=0x115b10,
                         PX_FPS_PTRS=0xd4040, PX_TRIPLE_TABLE=0x11a3b0, PX_FREECAM_ROW=0x184f90,
                         PX_FREECAM_PREV=0x18a1b0, PX_LOADER_MAGIC=0x534d5654).items():
            self.assertEqual(d(n), v, n)

    def test_elf_constants(self):
        if not ELF.exists(): self.skipTest('no ELF')
        import sys; sys.path.insert(0, str(ROOT.parents[0] / 'tools'))
        import v06_port as v, struct
        data = ELF.read_bytes()
        t = struct.unpack('<16I', v.read_vaddr(data, 0x115b10, 64))
        self.assertEqual(t[4:6], (0x28, 0x61a8)); self.assertEqual(t[12:14], (0x3c, 0x411a))
        self.assertEqual(t[0:4], (0,) * 4)

    def test_c(self):
        with tempfile.TemporaryDirectory() as td:
            (pathlib.Path(td) / 'd.c').write_text(DRIVER)
            exe = pathlib.Path(td) / 'x'
            subprocess.check_call(['clang', '-I', str(ROOT / 'src'), str(pathlib.Path(td) / 'd.c'),
                                   str(ROOT / 'src' / 'patches_extra.c'), '-o', str(exe)])
            out = subprocess.check_output([str(exe)], text=True).splitlines()
        bits = {tuple(map(int, l.split())) [:2]: int(l.split()[2]) for l in out if l[0].isdigit()}
        self.assertEqual([bits[(1, v)] for v in (1, 2)], [14, 15])
        self.assertEqual([bits[(2, v)] for v in (1, 2)], [16, 17])
        self.assertEqual([bits[(3, v)] for v in (1, 2)], [18, 19])
        self.assertEqual([bits[(5, v)] for v in (0, 1, 2)], [11, 12, -1])
        self.assertEqual([bits[(14, v)] for v in (1, 2)], [9, 10])
        self.assertEqual((bits[(0, 1)], bits[(4, 1)], bits[(6, 1)], bits[(13, 1)], bits[(15, 1)], bits[(17, 1)]),
                         (13, 20, 4, 8, 21, 6))
        self.assertIn('b 1 3', out); self.assertIn('b 3 255', out); self.assertIn('b 2 66', out)
        self.assertIn('p 1 28 61a8 39aec33e 39aec33e', out)

if __name__ == '__main__':
    unittest.main()
