"""Weapon > Fun guns: pins addresses, slots and constants of weapon_funguns.c (host only).

v0.6 source: leonida06-menu.elf .text 0x39432..0x3b54d and 0x1974e. Handler addresses are
v0.6 dispatcher addresses + 0x400000. Rodata constants are re-read from the ELF when it is
present, and tools/v06_port.py --verify must report 0 mismatches."""
import ctypes as C
import json
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
ELF = pathlib.Path(os.path.expanduser('~/.hermes/cache/scratch/leonida06-menu.elf'))

ACT, SETV, VEH = 0x708f5f0, 0x6f61490, 0x6eeeb50
LOADED, RELEASE, VALID, ISPED, REQ = 0x70d0cd0, 0x70d6590, 0x70d1c90, 0x70d2250, 0x70d1e10
SPAWN, DAMAGED, MARK, ATTACKER, KILL = 0x6fadd30, 0x6f6fcf0, 0x6f6dc80, 0x7046ca0, 0x6f5e690

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
int calls; uint64_t ch[32]; uint64_t ca[32][8]; int cs[32];
uint64_t ret0 = 0, ret1 = 0;
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
  if (calls < 32) { ch[calls] = h; cs[calls] = n; memset(ca[calls], 0, sizeof ca[calls]);
    for (int i = 0; i < n && i < 8; ++i) ca[calls][i] = a[i]; ++calls; }
  if (!out) return; out[0] = ret0; out[1] = ret1; out[2] = out[3] = 0; }
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { return fx_float(x) | (fx_float(y) << 32); }
"""


def f32(u):
    return struct.unpack('<f', struct.pack('<I', u & 0xFFFFFFFF))[0]


class V(C.Structure):
    _fields_ = [('x', C.c_float), ('y', C.c_float), ('z', C.c_float)]


class E(C.Structure):
    _fields_ = [('slot', C.c_uint64 * 2)]


class FunGuns(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        t = tempfile.TemporaryDirectory()
        cls.addClassCleanup(t.cleanup)
        (pathlib.Path(t.name) / 'stub.c').write_text(STUB)
        lib = pathlib.Path(t.name) / 'fg.so'
        p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                            '-shared', '-fPIC', str(SRC / 'weapon_funguns.c'),
                            str(pathlib.Path(t.name) / 'stub.c'), '-o', str(lib)],
                           capture_output=True, text=True, timeout=60)
        if p.returncode:
            raise AssertionError(p.stderr)
        L = cls.lib = C.CDLL(str(lib))
        for n in ('funguns_hold_scale', 'funguns_melee_factor', 'funguns_acquire_cap'):
            getattr(L, n).restype = C.c_float
        L.funguns_hold_scale.argtypes = [C.c_int]
        L.funguns_melee_factor.argtypes = [C.c_int]
        L.funguns_hold_distance.restype = C.c_float
        L.funguns_hold_distance.argtypes = [C.c_float, C.c_uint32, C.c_int]
        L.funguns_release_impulse.argtypes = [V, C.c_int, C.POINTER(V)]
        for n in ('funguns_melee_impulse_a', 'funguns_melee_impulse_b'):
            getattr(L, n).argtypes = [V, C.c_int, C.POINTER(V), C.POINTER(C.c_int)]
        L.funguns_force_apply.argtypes = [E, C.c_int, C.c_float, C.c_float, C.c_float]
        L.funguns_model_for_choice.argtypes = [C.c_int, C.POINTER(C.c_uint64)]
        L.funguns_blocker.restype = C.c_char_p
        L.funguns_kill_call.argtypes = [E, E]
        L.funguns_damaged_by.argtypes = [E, E]
        L.funguns_last_attacker.argtypes = [E]
        L.funguns_last_attacker.restype = E
        L.funguns_target_mark.argtypes = [E]
        L.funguns_spawn_done.argtypes = [E]
        L.funguns_model_loaded.argtypes = [C.c_uint64]
        L.funguns_model_release.argtypes = [C.c_uint64]

    def setUp(self):
        C.c_int.in_dll(self.lib, 'calls').value = 0
        C.c_uint64.in_dll(self.lib, 'ret0').value = 0
        C.c_uint64.in_dll(self.lib, 'ret1').value = 0

    def rec(self):
        n = C.c_int.in_dll(self.lib, 'calls').value
        h = (C.c_uint64 * 32).in_dll(self.lib, 'ch')
        a = (C.c_uint64 * 8 * 32).in_dll(self.lib, 'ca')
        s = (C.c_int * 32).in_dll(self.lib, 'cs')
        return [(h[i], list(a[i]), s[i]) for i in range(n)]

    # ---- row 3 / 7 / 8: scaling and clamps (0x39c89, 0x39cb6, 0x3952c, 0x394fc) ----
    def test_hold_scale(self):
        hs = self.lib.funguns_hold_scale
        self.assertEqual([hs(i) for i in (0, -1, 1, 5, 10, 11)], [6.0, 6.0, 6.0, 18.0, 33.0, 33.0])

    def test_hold_distance(self):
        hd = self.lib.funguns_hold_distance
        self.assertEqual(self.lib.funguns_acquire_cap(), 120.0)
        self.assertEqual(hd(50.0, 0x800, 0), 50.25)
        self.assertEqual(hd(50.0, 0x400, 0), 49.75)
        self.assertEqual(hd(50.0, 0xC00, 0), 50.0)
        self.assertEqual(hd(2.0, 0, 0), 3.0)   # min 3 m
        self.assertEqual(hd(2.0, 0, 2), 7.0)   # min 7 m for a ped (type 2)
        self.assertEqual(hd(119.9, 0x800, 0), 120.0)

    # ---- row 6 release impulse (0x39b40) ----
    def test_release_impulse(self):
        o = V()
        self.lib.funguns_release_impulse(V(1.0, 0.5, 0.25), 4, C.byref(o))
        self.assertEqual((o.x, o.y, o.z), (40.0, 20.0, 12.0))
        self.assertEqual(self.lib.funguns_release_activate(3), 0)
        self.assertEqual(self.lib.funguns_release_activate(2), 1)

    # ---- row 10 melee scaling (0x3a4a6 / 0x3b54d) ----
    def test_melee(self):
        mf = self.lib.funguns_melee_factor
        self.assertEqual([mf(i) for i in (0, 3, 10, 11)], [1.0, 3.0, 10.0, 10.0])
        o, a = V(), C.c_int()
        self.lib.funguns_melee_impulse_a(V(1.0, 0.0, 0.0), 3, C.byref(o), C.byref(a))
        self.assertEqual((o.x, o.y, o.z, a.value), (23.0, 0.0, 8.5, 1))   # f*5+8, f*1.5+4
        self.lib.funguns_melee_impulse_b(V(1.0, 0.0, 0.0), 3, C.byref(o), C.byref(a))
        self.assertEqual((o.x, o.y, o.z, a.value), (18.0, 0.0, 5.0, 0))   # f*4+6, f+2

    # ---- row 9: force wrapper 0x6c56f ----
    def test_force_apply(self):
        self.lib.funguns_force_apply(E((7, 8)), 1, 1.0, 2.0, 3.0)
        r = self.rec()
        self.assertEqual([(h, n) for h, _, n in r], [(ACT, 2), (SETV, 4)])
        self.assertEqual(r[0][1][:2], [7, 8])
        self.assertEqual(r[1][1][:4], [7, 8, self.fxy(1.0, 2.0), self.fl(3.0)])
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.funguns_force_apply(E((7, 8)), 0, 0.0, 0.0, 0.0)
        self.assertEqual([h for h, _, _ in self.rec()], [SETV])

    @staticmethod
    def fl(v):
        return struct.unpack('<I', struct.pack('<f', v))[0]

    def fxy(self, x, y):
        return self.fl(x) | (self.fl(y) << 32)

    # ---- row 4 models (rodata 0xfc3f0, 0x3a016..0x3a152) ----
    def test_model_table_and_stream(self):
        m = C.c_uint64()
        self.assertEqual(self.lib.funguns_model_for_choice(0, C.byref(m)), 0)
        self.assertEqual(self.lib.funguns_model_for_choice(10, C.byref(m)), 0)
        self.assertEqual(self.lib.funguns_model_for_choice(1, C.byref(m)), 1)
        self.assertEqual(m.value, 0x0323ea959daf6d5c)
        self.assertEqual(self.lib.funguns_model_for_choice(9, C.byref(m)), 1)
        self.assertEqual(m.value, 0xf66d786383a564c6)
        C.c_uint64.in_dll(self.lib, 'ret0').value = 1
        self.assertEqual(self.lib.funguns_model_stream(1), 1)
        r = self.rec()
        self.assertEqual([(h, n) for h, _, n in r], [(VALID, 2), (ISPED, 2), (REQ, 2)])
        self.assertEqual(r[2][1][:2], [0x0323ea959daf6d5c, 0])
        C.c_int.in_dll(self.lib, 'calls').value = 0
        C.c_uint64.in_dll(self.lib, 'ret0').value = 0
        self.assertEqual(self.lib.funguns_model_stream(1), 0)   # invalid model: no request
        self.assertEqual([h for h, _, _ in self.rec()], [VALID])
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.funguns_model_loaded(5)
        self.lib.funguns_model_release(5)
        self.lib.funguns_spawn_done(E((0x1122334455, 0x1_0000_0002)))
        r = self.rec()
        self.assertEqual([(h, n) for h, _, n in r], [(LOADED, 2), (RELEASE, 2), (SPAWN, 2)])
        self.assertEqual(r[2][1][:2], [0x1122334455, 2])

    # ---- row 11 / 12: damage and kill packs ----
    def test_kill_and_damage(self):
        self.lib.funguns_kill_call(E((1, 2)), E((3, 4)))
        self.lib.funguns_damaged_by(E((1, 2)), E((3, 4)))
        self.lib.funguns_last_attacker(E((5, 6)))
        self.lib.funguns_target_mark(E((1, 2)))
        r = self.rec()
        self.assertEqual([(h, n) for h, _, n in r], [(KILL, 7), (DAMAGED, 6), (ATTACKER, 2), (MARK, 2)])
        self.assertEqual(r[0][1][:7], [1, 2, 0, 3, 4, 0, 0])
        self.assertEqual(r[1][1][:6], [1, 2, 3, 4, 0, 0])

    def test_blockers(self):
        self.assertEqual(self.lib.funguns_row_count(), 13)
        free = [i for i in range(13) if not self.lib.funguns_blocker(i)]
        self.assertEqual(free, [3, 6, 10])   # rows fully transcribed
        self.assertTrue(all(self.lib.funguns_blocker(i) for i in set(range(13)) - set(free)))

    # ---- pinned against the v0.6 image ----
    def test_rodata_and_verify(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu ELF not present')
        d = ELF.read_bytes()

        def rd(va, n):
            return d[4096 + va:4096 + va + n]
        fl = lambda va: struct.unpack('<f', rd(va, 4))[0]
        self.assertEqual([fl(a) for a in (0xd3650, 0xd3654, 0xd37bc, 0xd3700, 0xd37a4, 0xd39c0, 0xd3824,
                                          0xd391c, 0xd369c, 0xd36e4, 0xd3744)],
                         [1.0, 10.0, 2.0, 6.0, 33.0, 3.0, 4.0, 5.0, 8.0, 1.5, 0.25])
        self.assertEqual(struct.unpack('<2f', rd(0xd4cf8, 8)), (3.0, 7.0))
        self.assertEqual(struct.unpack('<2I', rd(0xd4e30, 8)), (0x800, 0x400))
        words = struct.unpack('<5i', d[1150976 + 0x1193fc - 0x118000:][:20])  # data segment
        self.assertEqual(words, (120, 4, 5, 3, 0)[:4] + (words[4],))  # acquire cap, release, hold, melee
        self.assertEqual(struct.unpack('<9Q', rd(0xfc3f8, 72)),
                         (0x0323ea959daf6d5c, 0x90672f82474e460f, 0xe69175f200b551c1, 0x1bbce74e70dfe583,
                          0x502a0dac6f986643, 0xd824844d21a18524, 0xf54fe917bd4c3602, 0xd955e0d015e02b62,
                          0xf66d786383a564c6))
        p = subprocess.run(['python3', str(ROOT / 'tools/v06_port.py'), '--elf', str(ELF),
                            '--verify', str(SRC / 'weapon_funguns.c')], capture_output=True, text=True)
        self.assertEqual(json.loads(p.stdout)['mismatches'], [])


if __name__ == '__main__':
    unittest.main()
