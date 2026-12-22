"""Fast swim: the exact game calls, constants and math of self_swim.c (host only).

v0.6 source pinned here: leonida06-menu.elf FUN_0013e60e, block .text 0x404ac..0x406b6
(the choice word 0x182328 = g_selfFastSwim). Handler addresses are the runtime values
(v0.6 image offset + 0x400000); the constants 0.5 / 1.0 / 1.5 / step come from the v0.6
rodata words 0xd3790 / 0xd3650 / 0xd36e4 / 0xd4ab8."""
import ctypes as C
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

from self_input import MENU, pad_input

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'

# runtime addresses
IS_SWIMMING = 0x70393b0   # hash ED6A4B3D621CD89C, v0.6 0x404ca, {ped} 2 slots
SPEED_VECTOR = 0x6f64340  # tsv GET_ENTITY_SPEED_VECTOR, v0.6 0x40514, {ped, 0} 3 slots
GET_COORDS = 0x6f5d2e0    # tsv GET_ENTITY_COORDS, v0.6 0x405bf, {ped, 1} 3 slots
RAY_START = 0x70d06f0     # hash 5CE1AA79C886F927 (LOS probe), v0.6 wrapper 0x5ebd4
RAY_RESULT = 0x70cf0a0    # hash AEF704E212175383 (GET_SHAPE_TEST_RESULT)
PED_PLACE = 0x6f69ae0     # hash 53E25C7ADC65CCAE (SET_ENTITY_COORDS_NO_OFFSET), v0.6 0x406b1

STEP = struct.unpack('<f', struct.pack('<I', 0x3D088889))[0]  # rodata 0xd4abc, 1/30


def f32(u):
    return struct.unpack('<f', struct.pack('<I', u & 0xFFFFFFFF))[0]


def u32(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"

void swim_next(void) { select_row(87, 2, 1); }

static FxEntity s_ped = {{11, 22}};

int calls;
uint64_t call_handler[32];
uint64_t call_args[32][8];
int call_slots[32];
int swimming = 1;
float vel[3] = {2.0f, 0.0f, 0.0f};
float pos[3] = {10.0f, 20.0f, 5.0f};
int ray_status = 2;
int ray_hit = 0;

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    if (calls < 32) {
        call_handler[calls] = handler;
        memset(call_args[calls], 0, sizeof call_args[calls]);
        for (int i = 0; i < slots && i < 8; ++i) call_args[calls][i] = args[i];
        call_slots[calls] = slots;
        ++calls;
    }
    out[0] = out[1] = out[2] = out[3] = 0;
    if (handler == 0x70393b0u) out[0] = (uint64_t)(unsigned)swimming;
    if (handler == 0x6f64340u) {
        uint32_t x, y, z;
        memcpy(&x, &vel[0], 4); memcpy(&y, &vel[1], 4); memcpy(&z, &vel[2], 4);
        out[0] = (uint64_t)x | ((uint64_t)y << 32);
        out[1] = z;
    }
    if (handler == 0x6f5d2e0u) {
        uint32_t x, y, z;
        memcpy(&x, &pos[0], 4); memcpy(&y, &pos[1], 4); memcpy(&z, &pos[2], 4);
        out[0] = (uint64_t)x | ((uint64_t)y << 32);
        out[1] = z;
    }
    if (handler == 0x70d06f0u) out[0] = 77; /* the probe handle */
    if (handler == 0x70cf0a0u) {
        out[0] = (uint64_t)(unsigned)ray_status;
        *(int32_t*)(uintptr_t)args[1] = ray_hit;
        float *end = (float*)(uintptr_t)args[2];
        end[0] = 111.0f; end[1] = 112.0f; end[2] = 113.0f;
    }
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y)
{
    uint64_t a = fx_float(x), b = fx_float(y);
    return a | (b << 32);
}
FxVec3 fx_vec3(const uint64_t out[4])
{
    FxVec3 v;
    uint32_t xy = (uint32_t)out[0], z = (uint32_t)out[1];
    memcpy(&v.x, &xy, 4); memcpy(&v.y, (char*)&out[0] + 4, 4); memcpy(&v.z, &z, 4);
    return v;
}
int fx_player(FxEntity* out) { *out = s_ped; return 1; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(pad_input() + STUB)
    lib = pathlib.Path(tmp) / 'swim.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DSELF_SWIM_TEST', '-D__attribute__(x)=', *MENU,
                        str(SRC / 'self_swim.c'), str(stub), '-lm', '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Swim(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.lib.self_swim_tick.restype = None

    def setUp(self):
        self.lib.self_swim_reset()
        C.c_int.in_dll(self.lib, 'calls').value = 0
        C.c_int.in_dll(self.lib, 'swimming').value = 1
        C.c_int.in_dll(self.lib, 'ray_status').value = 2
        C.c_int.in_dll(self.lib, 'ray_hit').value = 0
        C.c_int.in_dll(self.lib, 'g_selfFastSwim').value = 0
        for name, values in (('vel', (2.0, 0.0, 0.0)), ('pos', (10.0, 20.0, 5.0))):
            arr = (C.c_float * 3).in_dll(self.lib, name)
            for i, v in enumerate(values):
                arr[i] = v

    def recorded(self):
        n = C.c_int.in_dll(self.lib, 'calls').value
        handlers = list((C.c_uint64 * 32).in_dll(self.lib, 'call_handler')[:n])
        args = (C.c_uint64 * 8 * 32).in_dll(self.lib, 'call_args')
        slots = list((C.c_int * 32).in_dll(self.lib, 'call_slots')[:n])
        return [(handlers[i], list(args[i]), slots[i]) for i in range(n)]

    def float_arg(self, word):
        return f32(word & 0xFFFFFFFF)

    def test_off_and_gates(self):
        self.lib.self_swim_tick()
        self.assertEqual(self.recorded(), [])  # choice 0 = Off
        C.c_int.in_dll(self.lib, 'g_selfFastSwim').value = 1
        C.c_int.in_dll(self.lib, 'swimming').value = 0
        self.lib.self_swim_tick()
        rec = self.recorded()
        self.assertEqual([r[0] for r in rec], [IS_SWIMMING])
        self.assertEqual(rec[0][1][:2], [11, 22])  # {ped} 2 slots
        self.assertEqual(rec[0][2], 2)

    def test_too_slow_is_skipped(self):
        C.c_int.in_dll(self.lib, 'g_selfFastSwim').value = 1
        vel = (C.c_float * 3).in_dll(self.lib, 'vel')
        vel[0] = 0.4  # 0.5 > |v| (rodata 0xd3790)
        self.lib.self_swim_tick()
        self.assertEqual([r[0] for r in self.recorded()], [IS_SWIMMING, SPEED_VECTOR])

    def test_free_swim_step_probe_and_place(self):
        self.lib.swim_next()
        self.lib.self_swim_tick()
        rec = self.recorded()
        self.assertEqual([r[0] for r in rec],
                         [IS_SWIMMING, SPEED_VECTOR, GET_COORDS, RAY_START, RAY_RESULT, PED_PLACE])
        # the velocity and coords queries, with the v0.6 relative/alive flags
        self.assertEqual(rec[1][1][:3], [11, 22, 0])
        self.assertEqual(rec[1][2], 3)
        self.assertEqual(rec[2][1][:3], [11, 22, 1])
        # the probe: start = pos, end.xy = pos + 1.5 * t * v.xy, end.z = pos.z + t * v.z,
        # flags 19 (0x40631), the ped as the ignore entity, p8 = 0
        ray = rec[3]
        t = STEP  # level 1, cap 1/2 = 0.5 above the step
        self.assertEqual(ray[2], 8)
        self.assertAlmostEqual(self.float_arg(ray[1][0]), 10.0, places=5)
        self.assertAlmostEqual(self.float_arg(ray[1][0] >> 32), 20.0, places=5)
        self.assertAlmostEqual(self.float_arg(ray[1][1]), 5.0, places=5)
        self.assertAlmostEqual(self.float_arg(ray[1][2]), 10.0 + 1.5 * t * 2.0, places=4)
        self.assertAlmostEqual(self.float_arg(ray[1][2] >> 32), 20.0, places=5)
        self.assertAlmostEqual(self.float_arg(ray[1][3]), 5.0, places=5)
        self.assertEqual(ray[1][4], 19)
        self.assertEqual(ray[1][5], 11)
        self.assertEqual(ray[1][6], 22)
        self.assertEqual(ray[1][7], 0)
        # the result query takes the probe handle and the five out pointers, 6 slots
        result = rec[4]
        self.assertEqual(result[2], 6)
        self.assertEqual(result[1][0], 77)
        self.assertNotEqual(result[1][1], 0)
        self.assertNotEqual(result[1][2], 0)
        self.assertEqual(result[1][5], 0)
        # the placement {ped, target.xy, target.z, 1, 0, 0, 0}, target = pos + t * v
        place = rec[5]
        self.assertEqual(place[2], 8)
        self.assertEqual(place[1][0], 11)
        self.assertEqual(place[1][1], 22)
        self.assertAlmostEqual(self.float_arg(place[1][2]), 10.0 + t * 2.0, places=4)
        self.assertAlmostEqual(self.float_arg(place[1][2] >> 32), 20.0, places=5)
        self.assertAlmostEqual(self.float_arg(place[1][3]), 5.0, places=5)
        self.assertEqual(place[1][4:], [1, 0, 0, 0])  # 0x40668 vmovss, not a broadcast
        self.lib.swim_next()
        self.lib.swim_next()
        self.lib.swim_next()  # wrap to Off
        self.lib.self_swim_tick()
        self.assertEqual(self.recorded(), rec)

    def test_blocked_hit_rejects_the_step(self):
        C.c_int.in_dll(self.lib, 'g_selfFastSwim').value = 1
        C.c_int.in_dll(self.lib, 'ray_hit').value = 1  # the wrapper return (status 2 && hit)
        self.lib.self_swim_tick()
        self.assertNotIn(PED_PLACE, [r[0] for r in self.recorded()])  # 0x40647
        # the wrapper return is (status == 2 && hit): a probe that has not finished
        # (status != 2) is not a blocked hit, so the v0.6 step proceeds
        C.c_int.in_dll(self.lib, 'ray_status').value = 1
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.self_swim_tick()
        self.assertIn(PED_PLACE, [r[0] for r in self.recorded()])
        # and a hit without the status 2 is no hit at all
        C.c_int.in_dll(self.lib, 'ray_status').value = 2
        C.c_int.in_dll(self.lib, 'ray_hit').value = 0
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.self_swim_tick()
        self.assertIn(PED_PLACE, [r[0] for r in self.recorded()])

    def test_cap_limits_the_step_to_one_metre(self):
        C.c_int.in_dll(self.lib, 'g_selfFastSwim').value = 3
        vel = (C.c_float * 3).in_dll(self.lib, 'vel')
        vel[0] = 100.0  # t = min(0.033333335*3, 1.0/100) = 0.01
        self.lib.self_swim_tick()
        place = self.recorded()[5]
        self.assertAlmostEqual(self.float_arg(place[1][2]), 10.0 + 0.01 * 100.0, places=4)
        # and the probe reach stays 1.5x the capped step
        ray = self.recorded()[3]
        self.assertAlmostEqual(self.float_arg(ray[1][2]), 10.0 + 1.5 * 0.01 * 100.0, places=3)

    def test_level_scales_the_step(self):
        vel = (C.c_float * 3).in_dll(self.lib, 'vel')
        vel[0] = 4.0
        for level in (1, 2, 3):
            C.c_int.in_dll(self.lib, 'g_selfFastSwim').value = level
            C.c_int.in_dll(self.lib, 'calls').value = 0
            self.lib.self_swim_tick()
            place = self.recorded()[5]
            self.assertAlmostEqual(self.float_arg(place[1][2]), 10.0 + STEP * level * 4.0,
                                   places=4)


if __name__ == '__main__':
    unittest.main()
