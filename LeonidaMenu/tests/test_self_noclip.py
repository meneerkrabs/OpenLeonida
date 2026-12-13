"""No clip: the movement arithmetic and the exact game calls of self_noclip.c (host only)."""
import ctypes as C
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
LOADER = HERE.parent.parent / 'LeonidaLoader' / 'source'

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"

int32_t g_selfNoClip;
int32_t g_selfNoClipSpeed;
int32_t g_selfThroughWalls;
int32_t g_selfSuperman;
int32_t g_open;
int32_t g_ui_active;
int32_t g_frame;
uint32_t g_padButtons;

static FxEntity s_ped = {11, 22};
static FxVec3 s_pos = {100.0f, 200.0f, 30.0f};
static float s_heading = 0.0f;

int calls;
uint64_t call_handler[32];
uint64_t call_args[32][8];
int call_slots[32];

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    (void)out;
    if (calls < 32) {
        call_handler[calls] = handler;
        memset(call_args[calls], 0, sizeof call_args[calls]);
        for (int i = 0; i < slots && i < 8; ++i) call_args[calls][i] = args[i];
        call_slots[calls] = slots;
        ++calls;
    }
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y)
{
    uint64_t a = fx_float(x), b = fx_float(y);
    return a | (b << 32);
}
int fx_player(FxEntity* out) { *out = s_ped; return 1; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; *out = s_pos; return 1; }
float nc_test_heading(FxEntity ped) { (void)ped; return s_heading; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'noclip.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-I' + str(LOADER),
                        '-shared', '-fPIC', '-DSELF_NOCLIP_TEST', str(SRC / 'self_noclip.c'), str(stub),
                        '-o', str(lib)], capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Noclip(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.step = cls.lib.self_noclip_step
        cls.step.argtypes = [C.c_void_p, C.c_float, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int,
                             C.c_float, C.c_float]
        cls.step.restype = C.c_int

    def state(self, what):
        return C.c_int32.in_dll(self.lib, what)

    def calls(self):
        return C.c_int.in_dll(self.lib, 'calls').value

    def handlers(self):
        return list((C.c_uint64 * 32).in_dll(self.lib, 'call_handler')[:self.calls()])

    def args(self, i):
        return list((C.c_uint64 * 8 * 32).in_dll(self.lib, 'call_args')[i])

    def reset(self):
        C.c_int.in_dll(self.lib, 'calls').value = 0

    def vec(self, x=0.0, y=0.0, z=0.0):
        return (C.c_float * 3)(x, y, z)

    def test_heading_zero_moves_along_y(self):
        v = self.vec(0, 0, 5)
        self.assertEqual(self.step(v, 0.0, 1, 0, 0, 0, 0, 0, 0, 6.0, 1.0 / 60), 1)
        self.assertAlmostEqual(v[0], 0.0, places=4)
        self.assertAlmostEqual(v[1], 0.1, places=4)
        self.assertAlmostEqual(v[2], 5.0, places=4)

    def test_heading_ninety_moves_along_x(self):
        v = self.vec()
        self.step(v, 1.57079633, 1, 0, 0, 0, 0, 0, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[0], 0.1, places=4)
        self.assertAlmostEqual(v[1], 0.0, places=3)   # Taylor cos is exact to about 1e-4

    def test_diagonal_is_not_faster(self):
        v = self.vec()
        self.step(v, 0.0, 1, 0, 0, 1, 0, 0, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[0] ** 2 + v[1] ** 2, 0.01, places=5)

    def test_vertical_fast_and_idle(self):
        v = self.vec()
        self.step(v, 0.0, 0, 0, 0, 0, 1, 0, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[2], 0.1, places=5)
        self.step(v, 0.0, 0, 0, 0, 0, 0, 1, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[2], 0.0, places=5)
        w = self.vec()
        self.step(w, 0.0, 1, 0, 0, 0, 0, 0, 1, 6.0, 1.0 / 60)
        self.assertAlmostEqual(w[1], 0.4, places=4)
        u = self.vec(1, 2, 3)
        self.assertEqual(self.step(u, 0.0, 0, 0, 0, 0, 0, 0, 0, 6.0, 1.0 / 60), 0)
        self.assertEqual(list(u), [1, 2, 3])

    def test_tick_collides_moves_and_restores(self):
        lib = self.lib
        self.reset()
        self.state('g_selfNoClip').value = 0
        lib.self_noclip_tick()
        self.assertEqual(self.calls(), 0)                                   # off: no game call at all

        self.state('g_selfNoClip').value = 1
        C.c_int32.in_dll(lib, 'g_selfNoClipSpeed').value = 1   # Normal = 6 m/s
        C.c_uint32.in_dll(lib, 'g_padButtons').value = 0
        lib.self_noclip_tick()                                              # enable: collision off, then hold
        self.assertEqual(self.handlers(), [0x6f76c60, 0x6f753e0])
        self.assertEqual(self.args(0)[:3], [11, 22, 0])                     # collision off
        hold = self.args(1)
        self.assertEqual((hold[0], hold[1]), (11, 22))
        holdf = [struct.unpack('<f', struct.pack('<I', (hold[2] >> (32 * k)) & 0xffffffff))[0] for k in (0, 1)]
        holdz = struct.unpack('<f', struct.pack('<I', hold[3] & 0xffffffff))[0]
        self.assertEqual([round(v, 2) for v in holdf] + [round(holdz, 2)], [100.0, 200.0, 30.0])

        self.reset()
        C.c_uint32.in_dll(lib, 'g_padButtons').value = 0x0010               # D-pad up: forward, heading 0 = +Y
        lib.self_noclip_tick()
        self.assertEqual(self.handlers(), [0x6f753e0])                     # one absolute position per tick
        a = self.args(0)
        x, y = (struct.unpack('<f', struct.pack('<I', (a[2] >> (32 * k)) & 0xffffffff))[0] for k in (0, 1))
        z = struct.unpack('<f', struct.pack('<I', a[3] & 0xffffffff))[0]
        self.assertAlmostEqual(x, 100.0, places=3)
        self.assertAlmostEqual(y, 200.3, places=3)   # dt = 1/20 s (20 scriptticks per seconde, op de console gemeten)
        self.assertAlmostEqual(z, 30.0, places=3)
        self.reset()
        lib.self_noclip_tick()                                             # no input still sets the held position
        self.assertEqual(self.handlers(), [0x6f753e0])
        self.assertEqual(lib.self_noclip_state(), 1)

        self.reset()
        self.state('g_selfNoClip').value = 0
        lib.self_noclip_tick()                                              # undo: collision back on
        self.assertEqual(self.handlers(), [0x6f76c60])
        self.assertEqual(self.args(0)[:3], [11, 22, 1])
        self.assertEqual(lib.self_noclip_state(), 0)


    def test_superman_uses_the_same_proven_path(self):
        """Superman is hetzelfde bewezen pad als No clip, met L1/R1 verticaal."""
        lib = self.lib
        self.reset()
        C.c_int32.in_dll(lib, 'g_selfNoClip').value = 0
        C.c_int32.in_dll(lib, 'g_selfThroughWalls').value = 0
        C.c_int32.in_dll(lib, 'g_selfSuperman').value = 1
        C.c_uint32.in_dll(lib, 'g_padButtons').value = 0x0800            # R1: omhoog
        lib.self_noclip_tick()
        self.assertEqual(self.handlers(), [0x6f76c60, 0x6f753e0])       # collisie uit, positie gezet
        self.assertEqual(self.args(0)[:3], [11, 22, 0])
        move = self.args(1)
        z = struct.unpack('<f', struct.pack('<I', move[3] & 0xffffffff))[0]
        self.assertGreater(z, 30.0)                                     # 12 m/s * 1/20 s = 0,6 m omhoog
        self.assertAlmostEqual(z, 30.6, places=3)

        self.reset()
        C.c_uint32.in_dll(lib, 'g_padButtons').value = 0                # niets ingedrukt: alleen vasthouden
        lib.self_noclip_tick()
        self.assertEqual(self.handlers(), [0x6f753e0])

        self.reset()
        C.c_int32.in_dll(lib, 'g_selfSuperman').value = 0               # uit: collisie terug aan
        lib.self_noclip_tick()
        self.assertEqual(self.handlers(), [0x6f76c60])
        self.assertEqual(self.args(0)[:3], [11, 22, 1])

if __name__ == '__main__':
    unittest.main()