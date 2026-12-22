"""First person (on foot): the exact game calls and phases of self_camera.c (host only).

v0.6 sources pinned here: leonida06-menu.elf .text 0x12ae0..0x12c2b (the applier in the
fun_frame % 10 == 3 phase, vehicle probe % 3 == 0) with the saved word 0x119344 and the
toggle word 0x153634 (= g_selfFirstPerson). Handler addresses are the runtime values
(v0.6 image offset + 0x400000)."""
import ctypes as C
import os
import pathlib
import subprocess
import tempfile
import unittest

from self_input import MENU, pad_input

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'

# runtime addresses
SET_MODE = 0x6f189b0       # v0.6 0x6c239 (wrapper FUN_0016c219), 1 slot {mode}
GET_MODE = 0x6f1d160       # v0.6 0x12ba2, 0 slots, out lane 0 & 1 = first-person bit
CAM_RENDERING = 0x6f1c8b0  # tsv IS_GAMEPLAY_CAM_RENDERING, v0.6 0x12bf0
VEH_PED_IS_IN = 0x6eeeb50  # tsv GET_VEHICLE_PED_IS_IN, v0.6 0x12b3a, {ped, 0} 3 slots

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"

void first_person(void) { select_row(84, 3, 1); }

static FxEntity s_ped = {{11, 22}};

int calls;
uint64_t call_handler[64];
uint64_t call_args[64][4];
int call_slots[64];
uint64_t mode_get_result;      /* 0x6f1d160 out lane 0 */
uint64_t cam_rendering_result; /* 0x6f1c8b0 out lane 0 */
uint64_t vehicle_result;       /* 0x6eeeb50 out lane 0 */

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    if (calls < 64) {
        call_handler[calls] = handler;
        memset(call_args[calls], 0, sizeof call_args[calls]);
        for (int i = 0; i < slots && i < 4; ++i) call_args[calls][i] = args[i];
        call_slots[calls] = slots;
        ++calls;
    }
    out[0] = out[1] = out[2] = out[3] = 0;
    if (handler == 0x6f1d160u) out[0] = mode_get_result;
    if (handler == 0x6f1c8b0u) out[0] = cam_rendering_result;
    if (handler == 0x6eeeb50u) out[0] = vehicle_result;
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y)
{
    uint64_t a = fx_float(x), b = fx_float(y);
    return a | (b << 32);
}
int fx_player(FxEntity* out) { *out = s_ped; return 1; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(pad_input() + STUB)
    lib = pathlib.Path(tmp) / 'camera.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DSELF_CAMERA_TEST', '-D__attribute__(x)=', *MENU,
                        str(SRC / 'self_camera.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Camera(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.lib.self_camera_tick.restype = None
        cls.lib.self_camera_reset.restype = None

    def recorded(self):
        n = C.c_int.in_dll(self.lib, 'calls').value
        handlers = list((C.c_uint64 * 64).in_dll(self.lib, 'call_handler')[:n])
        args = (C.c_uint64 * 4 * 64).in_dll(self.lib, 'call_args')
        slots = list((C.c_int * 64).in_dll(self.lib, 'call_slots')[:n])
        return [(handlers[i], list(args[i]), slots[i]) for i in range(n)]

    def clear_calls(self):
        C.c_int.in_dll(self.lib, 'calls').value = 0

    def calls_of(self, handler):
        return [r for r in self.recorded() if r[0] == handler]

    def tick(self, times=1):
        for _ in range(times):
            self.lib.self_camera_tick()

    def setUp(self):
        self.lib.self_camera_reset()
        self.clear_calls()
        C.c_uint64.in_dll(self.lib, 'mode_get_result').value = 0
        C.c_uint64.in_dll(self.lib, 'cam_rendering_result').value = 0
        C.c_uint64.in_dll(self.lib, 'vehicle_result').value = 0
        C.c_int.in_dll(self.lib, 'g_selfFirstPerson').value = 0

    def test_phase_3_applies_third_to_first(self):
        C.c_int.in_dll(self.lib, 'g_selfFirstPerson').value = 1
        C.c_uint64.in_dll(self.lib, 'cam_rendering_result').value = 1
        self.tick(2)
        self.assertEqual(self.recorded(), [])  # frames 1 and 2 are outside both phases
        self.tick()  # frame 3: % 3 == 0 and % 10 == 3
        rec = self.recorded()
        # 0x12ae0: the vehicle probe {ped, 0}, 3 slots, runtime 0x6eeeb50
        self.assertEqual(rec[0], (VEH_PED_IS_IN, [11, 22, 0, 0], 3))
        # 0x12b9a: the mode getter, 0 slots
        self.assertEqual(rec[1], (GET_MODE, [0, 0, 0, 0], 0))
        # 0x12bf0: the gameplay camera gate, 0 slots
        self.assertEqual(rec[2], (CAM_RENDERING, [0, 0, 0, 0], 0))
        # 0x12c0e: the setter with mode 1, 1 slot
        self.assertEqual(rec[3], (SET_MODE, [1, 0, 0, 0], 1))
        self.assertEqual(len(rec), 4)
        # the vehicle probe keeps running on its own phase (v0.6 0x12ae0 runs before the
        # toggle check); only the applier phase matters at frame 6
        self.clear_calls()
        C.c_uint64.in_dll(self.lib, 'mode_get_result').value = 1  # already first person
        self.tick(3)  # frames 4, 5, 6: the probe fires on 6
        self.assertEqual([r[0] for r in self.recorded()], [VEH_PED_IS_IN])

    def test_mode_bit_set_does_nothing(self):
        C.c_int.in_dll(self.lib, 'g_selfFirstPerson').value = 1
        C.c_uint64.in_dll(self.lib, 'mode_get_result').value = 1
        self.tick(3)
        self.assertEqual([r for r in self.recorded() if r[0] == SET_MODE], [])  # 0x12bda

    def test_in_vehicle_does_not_engage(self):
        C.c_int.in_dll(self.lib, 'g_selfFirstPerson').value = 1
        C.c_uint64.in_dll(self.lib, 'vehicle_result').value = 5  # 0x153630
        self.tick(3)
        handlers = [r[0] for r in self.recorded()]
        self.assertIn(VEH_PED_IS_IN, handlers)
        self.assertNotIn(SET_MODE, handlers)        # 0x12bee
        self.assertNotIn(CAM_RENDERING, handlers)   # the mode was 0, so the gate is next

    def test_cam_not_rendering_waits(self):
        C.c_int.in_dll(self.lib, 'g_selfFirstPerson').value = 1
        self.tick(3)
        self.assertEqual(self.calls_of(SET_MODE), [])  # 0x12c09

    def test_disable_restores_zero_once(self):
        C.c_uint64.in_dll(self.lib, 'cam_rendering_result').value = 1
        self.lib.first_person()
        self.tick(3)
        self.assertEqual(self.calls_of(SET_MODE), [(SET_MODE, [1, 0, 0, 0], 1)])
        self.lib.first_person()
        self.clear_calls()
        self.tick(9)  # before frame 13
        self.assertEqual(self.calls_of(SET_MODE), [])
        self.tick()
        self.assertEqual(self.calls_of(SET_MODE), [(SET_MODE, [0, 0, 0, 0], 1)])
        self.clear_calls()
        self.tick(30)
        self.assertEqual(self.recorded(), [])

    def test_first_apply_after_idle_checks_current_vehicle(self):
        self.tick(12)
        self.clear_calls()
        C.c_uint64.in_dll(self.lib, 'vehicle_result').value = 5
        C.c_uint64.in_dll(self.lib, 'cam_rendering_result').value = 1
        self.lib.first_person()
        self.tick()  # frame 13: no periodic vehicle probe
        self.assertEqual(len(self.calls_of(VEH_PED_IS_IN)), 1)
        self.assertEqual(self.calls_of(SET_MODE), [])
        self.lib.first_person()
        self.tick(10)
        self.assertEqual(self.calls_of(SET_MODE), [])  # never engaged, nothing to restore

    def test_idle_never_resets_camera(self):
        self.tick(30)
        self.assertEqual(self.recorded(), [])

    def test_pre_existing_first_person_survives_both_cycles(self):
        path = os.environ.get('LEONIDA06_MENU_ELF')
        if path:
            from v06_evidence import elf_bytes
            saved = elf_bytes(pathlib.Path(path).read_bytes(), 0x119344, 4)
            self.assertEqual(int.from_bytes(saved, 'little', signed=True), -1)
        C.c_uint64.in_dll(self.lib, 'mode_get_result').value = 1
        for _ in range(2):
            self.lib.first_person()
            self.tick(10)
            self.assertEqual(len(self.calls_of(GET_MODE)), 1)
            self.lib.first_person()
            self.tick(10)
            self.assertEqual(self.calls_of(SET_MODE), [])
            self.clear_calls()


if __name__ == '__main__':
    unittest.main()
