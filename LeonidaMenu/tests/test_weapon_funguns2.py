"""Weapon > Fun guns laag 2: host-test van weapon_funguns2.c (stub voor fx_*), plus de verifier."""
import ctypes as C, pathlib, subprocess, tempfile, unittest, os, json, sys

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
ELF = pathlib.Path(os.path.expanduser('~/.hermes/cache/scratch/leonida06-menu.elf'))
STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
int calls; uint64_t ch[16]; uint64_t ca[16][8]; int cs[16]; uint64_t ret0, ret1;
int pcalls; uint64_t pfn[8]; uint64_t pa[8][4];
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
  if (calls < 16) { ch[calls] = h; cs[calls] = n; memset(ca[calls],0,sizeof ca[calls]);
    for (int i=0;i<n&&i<8;++i) ca[calls][i]=a[i];
    ++calls;
  }
  if (!out) return;
  out[0]=ret0; out[1]=ret1; out[2]=out[3]=0; }
uint64_t fx_float(float v){uint32_t u;memcpy(&u,&v,4);return u;}
uint64_t fx_xy(float x,float y){return fx_float(x)|(fx_float(y)<<32);}
FxPair fx_call_pair(uintptr_t fn,const uint64_t*a,int n){(void)n;pfn[pcalls]=fn;pa[pcalls][0]=a[0];pa[pcalls][1]=a[1];pcalls++;FxPair r={0x1234,0xffff00000007ull};return r;}
uint64_t fx_call_tail60(uintptr_t fn,const uint64_t*a,int n){(void)n;pfn[pcalls]=fn;pa[pcalls][0]=a[0];pa[pcalls][1]=a[1];pa[pcalls][2]=a[2];pcalls++;return 0;}
uint64_t fx_call(uintptr_t fn,const uint64_t*a,int n){(void)n;pfn[pcalls]=fn;pa[pcalls][0]=a[0];pcalls++;return 0;}
"""


class V(C.Structure):
    _fields_ = [('x', C.c_float), ('y', C.c_float), ('z', C.c_float)]


class E(C.Structure):
    _fields_ = [('slot', C.c_uint64 * 2)]


class FunGuns2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        t = tempfile.TemporaryDirectory(); cls.addClassCleanup(t.cleanup)
        d = pathlib.Path(t.name)
        (d / 'stub.c').write_text(STUB)
        lib = d / 'fg2.so'
        p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-shared', '-fPIC',
                            str(SRC / 'weapon_funguns2.c'), str(SRC / 'weapon_funguns.c'), str(d / 'stub.c'),
                            '-lm', '-o', str(lib)], capture_output=True, text=True, timeout=60)
        if p.returncode:
            raise AssertionError(p.stderr)
        cls.L = L = C.CDLL(str(lib))
        L.funguns2_hold_velocity.argtypes = [V, V, C.c_float, V, C.POINTER(V)]
        L.funguns2_field_in_range.argtypes = [C.c_int16, C.c_float, C.c_int16, C.c_float, C.c_float, C.c_float]
        L.funguns2_ped_on_foot.argtypes = [E]
        L.funguns2_keep_target.restype = C.c_uint64
        L.funguns2_keep_target.argtypes = [C.c_uint64, C.c_uint64]
        L.funguns2_blocker.restype = C.c_char_p

    def setUp(self):
        for n in ('calls', 'pcalls'):
            C.c_int.in_dll(self.L, n).value = 0
        C.c_uint64.in_dll(self.L, 'ret0').value = 0
        C.c_uint64.in_dll(self.L, 'ret1').value = 0

    def test_hit_gate(self):  # rij 0, 0x1976f: sub; cmp 0xd; jb
        self.assertEqual([self.L.funguns2_hit_gate(a, 100) for a in (112, 113, 150)], [0, 1, 1])

    def test_on_foot_slots(self):  # 0x197a5, 3 slots
        e = E((7, 9))
        self.assertEqual(self.L.funguns2_ped_on_foot(e), 1)
        self.assertEqual(C.c_int.in_dll(self.L, 'calls').value, 1)
        self.assertEqual((C.c_uint64 * 16).in_dll(self.L, 'ch')[0], 0x6eeeb50)
        self.assertEqual((C.c_int * 16).in_dll(self.L, 'cs')[0], 3)
        C.c_uint64.in_dll(self.L, 'ret0').value = 5
        self.assertEqual(self.L.funguns2_ped_on_foot(e), 0)

    def test_held_pressed_keep(self):  # rij 1
        L = self.L
        self.assertEqual(L.funguns2_held(1, 0, 0x200, 0), 1)
        self.assertEqual(L.funguns2_held(1, 1, 0x200, 0), 0)
        self.assertEqual(L.funguns2_held(0, 0, 0x200, 0), 0)
        self.assertEqual(L.funguns2_pressed(0, 1), 1)
        self.assertEqual(L.funguns2_pressed(1, 1), 0)
        self.assertEqual(L.funguns2_keep_target(5, 5), 5)
        self.assertEqual(L.funguns2_keep_target(5, 6), 0)

    def test_hold_velocity(self):  # rij 3/6, 0x3958f..0x39610
        o = V()
        ok = self.L.funguns2_hold_velocity(V(0, 0, 0), V(1, 0, 0), 2.0, V(0, 0, 0), C.byref(o))
        self.assertEqual((ok, o.x), (1, 16.0))
        ok = self.L.funguns2_hold_velocity(V(0, 0, 0), V(1, 0, 0), 10.0, V(0, 0, 0), C.byref(o))
        self.assertEqual(ok, 1); self.assertAlmostEqual(o.x, 45.0, 3)  # 80 -> 45
        ok = self.L.funguns2_hold_velocity(V(0, 0, 0), V(1, 0, 0), 100.0, V(0, 0, 0), C.byref(o))
        self.assertEqual(ok, 0)                                          # 800 > 300

    def test_field(self):  # rij 2
        L = self.L
        self.assertEqual(L.funguns2_field_in_range(0, 59.0, 0, 0.0, 0.0, 0.0), 1)
        self.assertEqual(L.funguns2_field_in_range(0, 61.0, 0, 0.0, 0.0, 0.0), 0)
        lst = (C.c_uint32 * 48)(); n = C.c_uint32(0)
        self.assertEqual(L.funguns2_field_add(lst, C.byref(n), 11), 1)
        self.assertEqual(L.funguns2_field_add(lst, C.byref(n), 11), 0)
        n.value = 48
        self.assertEqual(L.funguns2_field_add(lst, C.byref(n), 12), 0)
        self.assertEqual([L.funguns2_field_pick(i) for i in (0, 5, 1)], [133581651, 133581651, 58708102])

    def test_choice_spawn_wait(self):  # rij 4
        L = self.L
        self.assertEqual([L.funguns2_choice(i) for i in (-1, 0, 1, 9, 10)], [0, 0, 1, 9, 0])
        c = C.c_uint32(0)
        self.assertEqual(L.funguns2_spawn_wait(C.byref(c), 1), 1)
        c.value = 0x12b
        self.assertEqual(L.funguns2_spawn_wait(C.byref(c), 0), 0)
        self.assertEqual(L.funguns2_spawn_wait(C.byref(c), 0), -1)

    def test_spawn_create(self):  # 0x3a033 / 0x3a076 / 0x3a0ac
        h = (C.c_uint64 * 2)(); scratch = (C.c_uint8 * 16)()
        r = self.L.funguns2_spawn_create(C.c_uint64(0xabcdef), h, scratch)
        self.assertEqual(r, 1); self.assertEqual((h[0], h[1]), (0x1234, 7))
        pf = (C.c_uint64 * 8).in_dll(self.L, 'pfn')
        self.assertEqual((pf[0], pf[1]), (0x2ec0430, 0x1d07e80))
        self.L.funguns2_spawn_release(h)
        self.assertEqual(pf[2], 0x2eee7d0)

    def test_aim(self):  # rij 5
        L = self.L
        s = (C.c_uint64 * 2)(1, 2); c = (C.c_uint64 * 2)(1, 2)
        self.assertEqual(L.funguns2_aim_changed(1, 1, s, c), 0)
        c[0] = 9
        self.assertEqual(L.funguns2_aim_changed(1, 1, s, c), 2)
        self.assertEqual((L.funguns2_aim_rows(0), L.funguns2_aim_rows(4)), (3, 2))
        sb = (C.c_int8 * 2)(-1, 3)
        L.funguns2_aim_apply((C.c_uint64 * 2)(4, 5), sb)
        ca = (C.c_uint64 * 8 * 16).in_dll(L, 'ca')
        ch = (C.c_uint64 * 16).in_dll(L, 'ch')
        self.assertEqual((ch[0], ch[1]), (0x703ee80, 0x703ee80))
        self.assertEqual(list(ca[0])[:4], [4, 5, 0xd6, 0xffffffffffffffff])
        self.assertEqual(list(ca[1])[:4], [4, 5, 0x21, 3])
        L.funguns2_aim_default()
        self.assertEqual(ch[2], 0x707df70)

    def test_pad_melee_kill(self):  # rij 7..12
        L = self.L
        L.funguns2_pad_suppress.restype = C.c_uint32
        L.funguns2_pad_suppress.argtypes = [C.c_uint32] * 6
        self.assertEqual(L.funguns2_pad_suppress(0xc00, 1, 1, 0x200, 0, 0), 0)
        self.assertEqual(L.funguns2_pad_suppress(0xc00, 1, 0, 0x200, 0, 0), 0xc00)
        self.assertEqual(L.funguns2_melee_gate(0, 0), 0)
        self.assertEqual(L.funguns2_melee_gate(0, 1), 1)
        self.assertEqual(L.funguns2_melee_button(0x8000, 0), 1)
        self.assertEqual(L.funguns2_melee_button(0x8002, 0), 0)
        self.assertEqual(L.funguns2_kill_gate(1, 0), 1)
        self.assertEqual(L.funguns2_kill_gate(1, 1), 0)
        out = (C.c_float * 2)()
        L.funguns2_damage_dir.argtypes = [C.c_float] * 4 + [C.POINTER(C.c_float)]
        L.funguns2_damage_dir(3.0, 4.0, 0.0, 0.0, out)
        self.assertAlmostEqual(out[0], 3 / 5.01, 4)

    def test_blockers(self):
        self.assertEqual(self.L.funguns2_blocker(3), b'')
        self.assertTrue(self.L.funguns2_blocker(1))

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF ontbreekt')
    def test_verifier_zero(self):
        p = subprocess.run([sys.executable, str(ROOT / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                            str(SRC / 'weapon_funguns2.c')], capture_output=True, text=True)
        self.assertEqual(json.loads(p.stdout)['mismatches'], [])


if __name__ == '__main__':
    unittest.main()
