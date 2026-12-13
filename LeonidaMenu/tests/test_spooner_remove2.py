"""Pins kSpoonerRemove rows 3-5 (v0.6 transcription): addresses, slots, constants; host logic test."""
from pathlib import Path
import json, re, subprocess, tempfile, unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
ELF = Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
H = (SRC / 'spooner_remove2.h').read_text()

C = r'''
#include <stdio.h>
#include <string.h>
#include "spooner_remove2.h"
static int dels, types[128]; static unsigned long deleted[64]; static int local=99, inveh=77;
static int et(void*c, Sr2Handle h){(void)c; return types[h.lo];}
static int lp(void*c, Sr2Handle h){(void)c; return (int)h.lo==local;}
static int pi(void*c, Sr2Handle h){(void)c; return (int)h.lo==inveh;}
static void dl(void*c, Sr2Handle h){(void)c; deleted[dels++]=h.lo;}
#define CHK(x) do{ if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);return 1;} }while(0)
int main(void){
 Sr2Ops o={et,lp,pi,dl,0};
 Sr2Handle a[32]; memset(a,0,sizeof a); Sr2Handle v[8]; memset(v,0,sizeof v);
 for(int i=0;i<32;i++){a[i].lo=i+1; types[i+1]=3;}
 a[3].lo=99; types[99]=3;            /* local ped is never deleted */
 a[4].lo=50; types[50]=2;            /* wrong type is kept alive but slot cleared */
 sr2_retire_animals(&o,a,0x3u|(1u<<3)|(1u<<4)); /* slots 0,1,3,4 */
 CHK(dels==2 && deleted[0]==1 && deleted[1]==2);
 CHK(a[0].lo==0 && a[3].lo==0 && a[4].lo==0 && a[5].lo==6);
 dels=0; for(int i=0;i<8;i++){v[i].lo=60+i; types[60+i]=2;} v[2].lo=77; types[77]=2; v[5].lo=61; types[61]=4;
 sr2_delete_everything(&o,a,v);
 CHK(v[2].lo==77);                    /* player inside: kept */
 CHK(v[0].lo==0 && v[7].lo==0 && v[5].lo==0);
 CHK(dels==28+5);                     /* 28 live animals + 5 vehicles (two wrong-typed, one occupied) */
 Sr2Blip b={SR2_BLIP_NEAR_TYPE,1,(5u<<8),0,10.f,10.f}; float org[2]={0,0}; float far_[2]={100,100};
 CHK(sr2_blip_swept(&b,5,org,0,0));
 CHK(!sr2_blip_swept(&b,5,far_,0,0));
 CHK(!sr2_blip_swept(&b,5,0,0,0));    /* near type needs an origin */
 CHK(!sr2_blip_swept(&b,4,org,0,0));  /* index != gen>>8 */
 b.type=SR2_BLIP_ALWAYS_TYPE; CHK(sr2_blip_swept(&b,5,0,0,0)); CHK(sr2_blip_swept(&b,5,far_,0,0));
 uint32_t pr[2]={1,b.gen}; CHK(!sr2_blip_swept(&b,5,0,pr,2));
 b.dead=1; CHK(!sr2_blip_swept(&b,5,0,0,0)); b.dead=0; b.active=0; CHK(!sr2_blip_swept(&b,5,0,0,0));
 CHK(sr2_row(0)&&sr2_row(2)&&!sr2_row(3)&&strstr(sr2_row(1)->blocker,"BLOCKED"));
 puts("spooner remove2: ok"); return 0; }
'''

class Remove2(unittest.TestCase):
    def d(self, n):
        return int(re.search(r'#define %s\s+(0x[0-9a-fA-F]+|\d+)u?\b' % n, H).group(1), 0)

    def test_constants(self):
        for n, v in dict(SR2_GET_VEHICLE_PED_IS_IN=0x6eeeb50, SR2_VEH_SLOTS=3, SR2_VEH_OUT_BYTES=0x20,
                         SR2_ANIMAL_SLOTS=0x20, SR2_VEHICLE_SLOTS=8, SR2_ANIMAL_TABLE_ELF=0x120d30,
                         SR2_VEHICLE_TABLE_ELF=0x146cc0, SR2_ANIMAL_STATE_ELF=0x146f20,
                         SR2_BLIP_ALWAYS_TYPE=0x9a7fb0bf, SR2_BLIP_NEAR_TYPE=0x3ea0a440,
                         SR2_PROTECT_ENTRIES=0x50, SR2_PROTECT_STRIDE=0x28, SR2_SWEEP_POOL_MAX=0x2000,
                         SR2_BLIP_TYPE_OFF=0x88, SR2_BLIP_GEN_OFF=0x140, SR2_LOCAL_PED_GLOBAL=0xe0dbcb0,
                         SR2_TYPE_VEHICLE=2, SR2_TYPE_PED=3, SR2_TYPE_OBJECT=4).items():
            self.assertEqual(self.d(n), v, n)
        self.assertIn('2500.0f', H)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF missing')
    def test_verify_zero_mismatches(self):
        r = subprocess.run(['python3', str(ROOT / 'tools/v06_port.py'), '--elf', str(ELF),
                            '--verify', str(SRC / 'spooner_remove2.h')], capture_output=True, text=True)
        self.assertEqual(json.loads(r.stdout)['mismatches'], [], r.stdout)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF missing')
    def test_elf_bytes(self):
        import sys; sys.path.insert(0, str(ROOT / 'tools'))
        import v06_port as p
        data = ELF.read_bytes()
        self.assertEqual(p.floats_at(data, [0xd3abc])['0xd3abc'], 2500.0)
        self.assertEqual(p.read_vaddr(data, 0x65bd5, 5)[1:], bytes.fromhex('bfb07f9a'))   # cmpl $0x9a7fb0bf,%eax
        self.assertEqual(p.read_vaddr(data, 0x65be2, 5)[1:], bytes.fromhex('40a4a03e'))   # cmpl $0x3ea0a440,%eax
        self.assertEqual(p.read_vaddr(data, 0x8efc, 4), bytes.fromhex('6aff5fe8')[:4])    # pushq $-1; popq %rdi

    def test_logic_and_clang(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t); (t / 't.c').write_text(C)
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC), str(t / 't.c'),
                            str(SRC / 'spooner_remove2.c'), '-o', str(t / 'x')], check=True)
            r = subprocess.run([t / 'x'], capture_output=True, text=True)
            self.assertIn('spooner remove2: ok', r.stdout + r.stderr)

if __name__ == '__main__':
    unittest.main()
