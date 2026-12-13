"""Pins slots, bits, site tables and inert gates of the 11 blocked VI-Patches rows (v0.6)."""
import os, pathlib, re, struct, subprocess, sys, tempfile, unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SRC = (ROOT / 'src' / 'patches_extra2.c').read_text()
ELF = pathlib.Path(os.path.expanduser('~/.hermes/cache/scratch/leonida06-menu.elf'))
SITES = ROOT / 'notes' / 'v06-loader-vipatch-sites.txt'
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
DRIVER = r'''
#include <stdio.h>
#include "patches_extra2.h"
int main(void){
  static const int rows[11]={0,1,2,3,4,5,6,13,14,15,17};
  for(int i=0;i<11;i++){int r=rows[i]; const Px2Row*p=px2_row(r);
    printf("r %d %x %d %d %u %u mask=%x\n",r,p->slot,p->bit0,p->loader_consumes,p->nvalues,p->nsets,px2_bits_mask(r));
    for(unsigned s=0;s<2;s++){const Px2Site*x; unsigned n=px2_sites(r,s,&x); printf("s %d %u %u",r,s,n);
      for(unsigned k=0;k<n;k++)printf(" %x:%u",x[k].addr,x[k].len); printf("\n");}
    printf("g %d %d %d\n",r,px2_loader_pending(r),px2_blocker(r)!=0);}
  printf("x %d %d\n",px2_row(7)==0,px2_loader_pending(7)); return 0; }
'''
def d(n): return int(re.search(r'#define\s+%s\s+0x([0-9a-f]+)' % n, SRC).group(1), 16)

class T(unittest.TestCase):
    def test_slots_vs_elf(self):
        if not ELF.exists(): self.skipTest('no ELF')
        sys.path.insert(0, str(ROOT.parents[0] / 'tools')); import v06_port as v
        data = ELF.read_bytes()
        names = dict(PX2_SLOT_FPS=0, PX2_SLOT_RESOLUTION=1, PX2_SLOT_PROPRESET=2, PX2_SLOT_ULTRAWIDE=3,
                     PX2_SLOT_SKIPLOGOS=4, PX2_SLOT_WEATHER=5, PX2_SLOT_NOBLOOM=6, PX2_SLOT_FREECAM=13,
                     PX2_SLOT_LUCIA=14, PX2_SLOT_NOCLOTHING=15, PX2_SLOT_CLOSEFIX=17)
        for n, row in names.items():
            rec = v.read_vaddr(data, 0xcd080 + 0x40 * row, 0x40)
            self.assertEqual(struct.unpack_from('<Q', rec, 16)[0], d(n), n)
        self.assertEqual((d('PX2_ADDR_FREECAM_FLAG'), d('PX2_ADDR_FPS_BYTE')), (0xebc7e00, 0xebbbb08))

    def test_c(self):
        with tempfile.TemporaryDirectory() as td:
            t = pathlib.Path(td); (t / 'd.c').write_text(DRIVER)
            subprocess.check_call([CLANG, '-I', str(ROOT / 'src'), str(t / 'd.c'), str(ROOT / 'src/patches_extra2.c'),
                                   str(ROOT / 'src/patches_extra.c'), '-o', str(t / 'x')])
            out = subprocess.check_output([str(t / 'x')], text=True).splitlines()
        rows = {int(l.split()[1]): l.split() for l in out if l.startswith('r ')}
        self.assertEqual(rows[1][-1], 'mask=c000'); self.assertEqual(rows[2][-1], 'mask=30000')
        self.assertEqual(rows[3][-1], 'mask=c0000'); self.assertEqual(rows[5][-1], 'mask=1800')
        self.assertEqual(rows[14][-1], 'mask=600'); self.assertEqual(rows[0][-1], 'mask=c02000')
        self.assertEqual(rows[4][-1], 'mask=100000'); self.assertEqual(rows[17][-1], 'mask=40')
        self.assertEqual(rows[6][-1], 'mask=10'); self.assertEqual(rows[13][-1], 'mask=100')
        self.assertEqual(rows[15][-1], 'mask=200000')
        self.assertTrue(all(l.split()[2] == '1' for l in out if l.startswith('g ')))  # loader still to consume
        self.assertTrue(all(l.split()[3] == '1' for l in out if l.startswith('g ')))
        self.assertIn('x 1 0', out)

    def test_sites_vs_loader_dump(self):
        txt = SITES.read_text(); secs = {}; cur = None
        for l in txt.splitlines():
            m = re.match(r'== (.*) \(\d+ sites\)', l)
            if m: cur = m.group(1); secs[cur] = []; continue
            m = re.match(r'\s+site \d+: addr=0x([0-9a-f]+) len=(\d+)', l)
            if m: secs[cur].append('%x:%s' % (int(m.group(1), 16), m.group(2)))
        with tempfile.TemporaryDirectory() as td:
            t = pathlib.Path(td); (t / 'd.c').write_text(DRIVER)
            subprocess.check_call([CLANG, '-I', str(ROOT / 'src'), str(t / 'd.c'), str(ROOT / 'src/patches_extra2.c'),
                                   str(ROOT / 'src/patches_extra.c'), '-o', str(t / 'x')])
            out = subprocess.check_output([str(t / 'x')], text=True).splitlines()
        got = {(int(l.split()[1]), int(l.split()[2])): l.split()[4:] for l in out if l.startswith('s ')}
        exp = {(0, 0): '40 fps', (1, 0): '1080p', (1, 1): '720p', (2, 0): 'ps5 preset on ps5 pro with taa',
               (2, 1): 'ps5 preset on ps5 pro with pssr', (3, 0): 'ultrawide 21:9', (3, 1): 'ultrawide 32:9',
               (4, 0): 'skip intro logos', (5, 0): 'weather fix', (5, 1): 'weather fix classic', (6, 0): 'no bloom',
               (13, 0): 'freecam', (14, 0): 'mandy replaces lucia', (14, 1): 'vicky replaces lucia',
               (15, 0): 'no clothing', (17, 0): 'close game fix'}
        for k, n in exp.items(): self.assertEqual(got[k], secs[n], n)
        self.assertEqual(len(got[(2, 0)]), 44); self.assertEqual(len(got[(2, 1)]), 22)

if __name__ == '__main__':
    unittest.main()
