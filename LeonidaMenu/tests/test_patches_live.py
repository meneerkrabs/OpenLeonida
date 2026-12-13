"""Host-only proof of VI-Patches camera ABI and FPS stores; no game memory mapped."""
import ctypes as C
import pathlib
import subprocess
import tempfile
import unittest

SRC = pathlib.Path(__file__).resolve().parents[1] / 'src'
STUB = r'''
#include "fx.h"
#include "patches_effects.h"
#include "patches_sites.h"
int32_t g_patchesFps, g_patchesFirstPerson;
static int32_t other[2];
int32_t* patches_menu_value(int kind) { return kind == PATCH_FPS_40 ? &g_patchesFps : &other[kind]; }
int32_t patches_menu_want(int kind) { return kind == PATCH_FPS_40 && g_patchesFps == 1; }
int count, vehicle, before, allowed, ped, fail;
uint64_t ids[32], args_log[32][3];
int slots_log[32];
void fx_native(uintptr_t id, const uint64_t* args, int slots, uint64_t out[4]) {
    int i = count++;
    if (i < 32) {
        ids[i] = id;
        slots_log[i] = slots;
        for (int j = 0; j < slots && j < 3; ++j) args_log[i][j] = args[j];
    }
    if (!out) return;
    out[0] = id == 0x6f1d160 ? before : id == 0x6f1c8b0 ? allowed : 0;
    out[1] = id == 0x6eeeb50 ? vehicle : 0;
    out[2] = out[3] = 0;
}
int fx_player(FxEntity* out) { out->slot[0] = 11; out->slot[1] = 22; return ped; }
void fx_sound_fail(void) { ++fail; }
static _Alignas(8) uint8_t text[2][8] = {
    {0x05,0xaa,0x7c,0x84,0x0a,0xff,0x3d,0xe8},
    {0xc6,0x05,0x39,0x8f,0x6e,0x0a,0xff,0xc5},
};
static _Alignas(8) uint8_t driver[][8] = {
    {0x07,0x8b,0x83,0x1c,0x0e,0x00,0x00,0xc6},
    {0x00,0x41,0x8b,0x86,0x04,0x02,0x00,0x00},
    {0xf9,0xff,0xff,0xc5,0xfa,0x11,0x05,0xa5},
    {0x75,0xc3,0x06,0x0f,0xb6,0x83,0x18,0x0e},
    {0x39,0xc5,0xfa,0x11,0x05,0x67,0xec,0x9b},
    {0x06,0xba,0x08,0x00,0x00,0x00,0x48,0x8b},
};
uint32_t fields[4] = {30,33333,100,200};
uint8_t mode = 2;
int maps = 1, code_ready = 1, timing_ready = 1;
uint8_t* driver_bytes(void) { return &driver[0][0]; }
uint8_t* map_text(uint32_t offset) {
    if (offset == 0x3f73e58) return text[0];
    if (offset == 0x40d2bc8) return text[1];
    static const uint32_t blocks[] = {0x3f73e50,0x40d2be0,0x3f73ef0,0x3f73ef8,0x41ec830,0x41ec838};
    for (unsigned i = 0; i < sizeof blocks / sizeof blocks[0]; ++i)
        if (offset == blocks[i]) return driver[i];
    return 0;
}
uint8_t* map_timing(uint32_t offset) {
    switch (offset) {
    case 0xdc86f00: return (uint8_t*)&fields[0];
    case 0xe3be220: return maps ? (uint8_t*)&fields[1] : 0;
    case 0xabab49c: return (uint8_t*)&fields[2];
    case 0xabab4a0: return (uint8_t*)&fields[3];
    case 0xe7bbb08: return &mode;
    default: return 0;
    }
}
int ready(void) { return code_ready; }
int timing(void) { return timing_ready; }
void install(void) {
    patches_effects_init(map_text, ready);
    patches_effects_init_fps(map_timing, timing);
}
'''


class PatchesLive(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        stub = pathlib.Path(tmp.name) / 'stub.c'
        stub.write_text(STUB)
        lib = stub.with_suffix('.so')
        subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(SRC), str(SRC / 'patches_effects.c'), str(stub), '-o', str(lib)],
                       check=True, capture_output=True, text=True, timeout=30)
        self.fx = C.CDLL(str(lib))
        self.tick = self.fx.patches_effects_tick

    def set(self, **values):
        for key, value in values.items():
            C.c_int.in_dll(self.fx, key).value = value

    def calls(self):
        n = C.c_int.in_dll(self.fx, 'count').value
        ids = (C.c_uint64 * 32).in_dll(self.fx, 'ids')
        slots = (C.c_int * 32).in_dll(self.fx, 'slots_log')
        args = ((C.c_uint64 * 3) * 32).in_dll(self.fx, 'args_log')
        self.set(count=0)
        return [(ids[i], tuple(args[i][:slots[i]])) for i in range(n)]

    def ticks(self, n):
        for _ in range(n):
            self.tick()

    def test_camera_enables_and_restores_exact_abi(self):
        self.set(ped=1, allowed=1, g_patchesFirstPerson=1)
        self.ticks(3)
        self.assertEqual(self.calls(), [(0x6eeeb50, (11, 22, 0)), (0x6f1d160, ()),
                                        (0x6f1c8b0, ()), (0x6f189b0, (1,))])
        self.set(g_patchesFirstPerson=0)
        self.ticks(10)
        self.assertEqual(self.calls(), [(0x6f189b0, (0,))])
        self.ticks(10)
        self.assertEqual(self.calls(), [])

    def test_camera_does_not_override_vehicle_or_initial_first_person(self):
        self.set(ped=1, vehicle=5, before=1, allowed=1, g_patchesFirstPerson=1)
        self.ticks(3)
        self.assertEqual(self.calls(), [(0x6eeeb50, (11, 22, 0)), (0x6f1d160, ())])
        self.set(g_patchesFirstPerson=0)
        self.ticks(10)
        self.assertEqual(self.calls(), [])

    def test_camera_waits_until_eligible(self):
        self.set(ped=1, vehicle=5, allowed=1, g_patchesFirstPerson=1)
        self.ticks(3)
        self.assertEqual(self.calls(), [(0x6eeeb50, (11, 22, 0)), (0x6f1d160, ())])
        self.set(vehicle=0, allowed=0)
        self.ticks(10)
        self.assertEqual(self.calls(), [(0x6eeeb50, (11, 22, 0))] * 3 +
                         [(0x6f1d160, ()), (0x6f1c8b0, ())])
        self.set(g_patchesFirstPerson=0)
        self.ticks(10)
        self.assertEqual(self.calls(), [])

    def test_fps_all_modes_restore_and_refresh(self):
        self.fx.install()
        self.tick()
        data = (C.c_uint32 * 4).in_dll(self.fx, 'fields')
        mode = C.c_uint8.in_dll(self.fx, 'mode')
        self.fx.driver_bytes.restype = C.c_void_p
        driver = (C.c_uint8 * 48).from_address(self.fx.driver_bytes())
        stock = bytes(driver)
        changed = bytes.fromhex('07 8b 05 a9 30 d1 09 c6 00 8b 05 19 43 bb 09 90 '
                                'f9 ff ff eb 06 11 05 a5') + stock[24:]
        clip = 0x39aec33e
        for choice, want, byte, code in [(1, [40,25000,clip,clip], 3, 1),
                                         (3, [60,16666,clip,clip], 255, 0),
                                         (2, [30,33333,clip,clip], 2, 0),
                                         (0, [30,33333,100,200], 2, 0)]:
            self.set(g_patchesFps=choice)
            self.tick()
            self.assertEqual((list(data), mode.value, self.fx.patches_effects_state(2)), (want, byte, code))
            self.assertEqual(bytes(driver), changed if choice else stock)
            if choice:
                data[1] = 17
                self.tick()
                self.assertEqual(list(data), want)

    def test_fps_is_inert_without_loader_code_capability(self):
        self.set(code_ready=0, timing_ready=0, g_patchesFps=1)
        self.fx.install()
        self.fx.driver_bytes.restype = C.c_void_p
        driver = (C.c_uint8 * 48).from_address(self.fx.driver_bytes())
        stock = bytes(driver)
        self.ticks(2)
        for choice in (2, 3, 0):
            self.set(g_patchesFps=choice)
            self.ticks(2)
        self.assertEqual(self.fx.patches_effects_state(2), 0)
        self.assertEqual(bytes(driver), stock)
        self.assertEqual(list((C.c_uint32 * 4).in_dll(self.fx, 'fields')), [30,33333,100,200])
        self.assertEqual(C.c_uint8.in_dll(self.fx, 'mode').value, 2)

    def test_fps_refuses_foreign_driver_without_writing(self):
        self.fx.install()
        self.tick()
        self.fx.driver_bytes.restype = C.c_void_p
        driver = (C.c_uint8 * 48).from_address(self.fx.driver_bytes())
        driver[33] ^= 1  # fourth site is a guard, not a write
        before = bytes(driver)
        self.set(g_patchesFps=2)
        self.tick()
        self.assertEqual(bytes(driver), before)
        self.assertEqual(list((C.c_uint32 * 4).in_dll(self.fx, 'fields')), [30,33333,100,200])
        self.assertEqual(C.c_int.in_dll(self.fx, 'fail').value, 1)

    def test_fps_does_not_partially_write_missing_data(self):
        self.set(maps=0)
        self.fx.install()
        self.tick()
        self.set(g_patchesFps=1)
        self.tick()
        self.assertEqual(self.fx.patches_effects_state(2), 0)
        self.assertEqual(list((C.c_uint32 * 4).in_dll(self.fx, 'fields')), [30,33333,100,200])
        self.assertEqual(C.c_uint8.in_dll(self.fx, 'mode').value, 2)
        self.assertEqual(C.c_int.in_dll(self.fx, 'fail').value, 1)
