"""Weather setting: the hold re-assertion of world_weather.c (host only).

Root cause this pins down: the menu applies the picked weather with one
SET_WEATHER_TYPE (byte-identical to v0.6, raw/LeonidaMenu.disasm.txt 0x19f5..0x1a69),
after which the game's own weather scheduler overrides the type again. v0.6 patched
that out loader-side ("weather fix", notes/patches.md); this port has no such loader
patch, so the menu re-asserts the picked hash while "Hold the picked weather" is on.
The native call itself (handler + exact v0.6 slot values) is asserted here.
"""
import ctypes as C
import pathlib
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'

SET_WEATHER_TYPE = 0x6fc52e0            # 0x01F6A4A5A6E8B0E5
CLEAR_WEATHER_TYPE_PERSIST = 0x6fcc050  # 0xECE1B51627A201A3
SUNNY = 0x614a1f91                      # kWeather[0]
RAIN = 0x54a69840                       # kWeather[9]
PERIOD = 128

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"

int32_t g_wxReq;
int32_t g_wxHold = 1;
int32_t g_frame;

int calls;
uint64_t call_handler[64];
uint64_t call_args[64][8];
int call_slots[64];

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    (void)out;
    if (calls < 64) {
        call_handler[calls] = handler;
        memset(call_args[calls], 0, sizeof call_args[calls]);
        for (int i = 0; i < slots && i < 8; ++i) call_args[calls][i] = args[i];
        call_slots[calls] = slots;
        ++calls;
    }
}
uint64_t fx_float(float v) { (void)v; return 0; }
uint64_t fx_xy(float x, float y) { (void)x; (void)y; return 0; }
FxVec3 fx_vec3(const uint64_t out[4]) { (void)out; FxVec3 v = {0, 0, 0}; return v; }
int fx_valid(FxEntity e) { (void)e; return 0; }
int fx_player(FxEntity* out) { (void)out; return 0; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; (void)out; return 0; }
int fx_nearby_peds(float radius, FxEntity* out, int max) { (void)radius; (void)out; (void)max; return 0; }
int fx_nearby_vehicles(float radius, FxEntity* out, int max) { (void)radius; (void)out; (void)max; return 0; }
void fx_sound_ok(void) {}
void fx_sound_fail(void) {}
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
uint64_t fx_read64(uintptr_t addr) { (void)addr; return 0; }
uint32_t fx_read32(uintptr_t addr) { (void)addr; return 0; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'weather.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', str(SRC / 'world_weather.c'), str(stub),
                        '-o', str(lib)], capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class WeatherHold(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.lib.world_weather_tick.restype = C.c_int
        cls.lib.world_weather_tick.argtypes = []
        cls.lib.world_weather_held.restype = C.c_uint32

    def setUp(self):
        self.g = lambda name: C.c_int32.in_dll(self.lib, name)
        self.g('g_wxReq').value = 0
        self.g('g_wxHold').value = 1
        self.g('g_frame').value = 0
        self.reset()

    def reset(self):
        C.c_int.in_dll(self.lib, 'calls').value = 0

    def calls(self):
        return C.c_int.in_dll(self.lib, 'calls').value

    def handler(self, i):
        return (C.c_uint64 * 64).in_dll(self.lib, 'call_handler')[i]

    def args(self, i):
        return list((C.c_uint64 * 8 * 64).in_dll(self.lib, 'call_args')[i])[:7]

    def slots(self, i):
        return (C.c_int * 64).in_dll(self.lib, 'call_slots')[i]

    def run_ticks(self, n):
        self.last_return = 0
        for _ in range(n):
            self.last_return = self.lib.world_weather_tick()
            self.g('g_frame').value += 1

    def test_pick_applies_once_with_the_v06_args(self):
        self.g('g_wxReq').value = SUNNY
        self.assertEqual(self.lib.world_weather_tick(), 1)   # explicit request: confirm sound
        self.assertEqual(self.calls(), 1)
        self.assertEqual(self.handler(0), SET_WEATHER_TYPE)
        self.assertEqual(self.slots(0), 7)
        self.assertEqual(self.args(0), [SUNNY, 1, 1, 0, 0, 0, 1])
        self.assertEqual(self.g('g_wxReq').value, 0)          # request consumed exactly once
        self.assertEqual(self.lib.world_weather_held(), SUNNY)
        self.reset()
        # held: silent for a full period, then exactly one re-assert with the same args
        self.run_ticks(PERIOD)
        self.assertEqual(self.calls(), 0)
        self.run_ticks(1)
        self.assertEqual(self.calls(), 1)
        self.assertEqual(self.args(0), [SUNNY, 1, 1, 0, 0, 0, 1])

    def test_hold_reasserts_with_the_same_args_and_no_sound(self):
        self.g('g_wxReq').value = RAIN
        self.lib.world_weather_tick()
        self.reset()
        self.run_ticks(PERIOD)
        self.assertEqual(self.calls(), 0)
        self.run_ticks(1)                                        # re-assert is silent
        self.assertEqual(self.last_return, 0)
        self.assertEqual(self.calls(), 1)
        self.assertEqual(self.handler(0), SET_WEATHER_TYPE)
        self.assertEqual(self.args(0), [RAIN, 1, 1, 0, 0, 0, 1])
        self.reset()
        self.run_ticks(PERIOD - 1)
        self.assertEqual(self.calls(), 0)
        self.run_ticks(1)                                        # next period boundary
        self.assertEqual(self.calls(), 1)
        self.assertEqual(self.args(0), [RAIN, 1, 1, 0, 0, 0, 1])

    def test_natural_weather_clears_the_hold(self):
        self.g('g_wxReq').value = RAIN
        self.lib.world_weather_tick()
        self.run_ticks(PERIOD + 1)                               # one re-assert happened
        self.g('g_wxReq').value = 1                              # "Natural weather" (action 21)
        self.reset()
        self.assertEqual(self.lib.world_weather_tick(), 1)
        self.assertEqual(self.calls(), 1)
        self.assertEqual(self.handler(0), CLEAR_WEATHER_TYPE_PERSIST)
        self.assertEqual(self.slots(0), 0)
        self.assertEqual(self.lib.world_weather_held(), 0)
        self.reset()
        self.run_ticks(PERIOD * 3)
        self.assertEqual(self.calls(), 0)                        # nothing held any more

    def test_hold_off_restores_the_v06_one_shot_behaviour(self):
        self.g('g_wxHold').value = 0
        self.g('g_wxReq').value = SUNNY
        self.assertEqual(self.lib.world_weather_tick(), 1)
        self.assertEqual(self.args(0), [SUNNY, 1, 0, 0, 0, 0, 1])  # p2 follows the row
        self.assertEqual(self.lib.world_weather_held(), SUNNY)     # remembered...
        self.reset()
        self.run_ticks(PERIOD * 4)
        self.assertEqual(self.calls(), 0)                          # ...but never re-applied

    def test_a_new_pick_updates_the_hold(self):
        self.g('g_wxReq').value = SUNNY
        self.lib.world_weather_tick()
        self.g('g_wxReq').value = RAIN
        self.assertEqual(self.lib.world_weather_tick(), 1)
        self.assertEqual(self.lib.world_weather_held(), RAIN)
        self.reset()
        self.run_ticks(PERIOD + 1)
        self.assertEqual(self.calls(), 1)
        self.assertEqual(self.args(0), [RAIN, 1, 1, 0, 0, 0, 1])

    def test_wraparound_of_the_frame_counter(self):
        self.g('g_wxReq').value = RAIN
        self.g('g_frame').value = -16            # 0xfffffff0: the counter wraps through 0
        self.lib.world_weather_tick()
        self.reset()
        self.run_ticks(PERIOD + 1)                # fires on the tick that reaches the wrapped due
        self.assertEqual(self.calls(), 1)
        self.assertEqual(self.args(0), [RAIN, 1, 1, 0, 0, 0, 1])

    def test_wiring_keeps_the_v06_call_shape(self):
        inc = (SRC / 'hook_world.inc').read_text()
        # wind_tick dispatches through the module at the v0.6 dispatch point...
        self.assertIn('world_weather_tick()', inc)
        self.assertIn('hook_sound(0x45021b6f)', inc)
        self.assertNotIn('NATIVE_0x01F6A4A5A6E8B0E5', inc)         # no second, divergent copy of the call
        source = (SRC / 'world_weather.c').read_text()
        # ...and the exact v0.6 slot values live in exactly one place.
        self.assertIn('uint64_t args[7] = {hash, 1, (uint64_t)(g_wxHold != 0), 0, 0, 0, 1};', source)
        self.assertIn('fx_native(NATIVE_0x01F6A4A5A6E8B0E5, args, 7, 0);', source)
        self.assertIn('fx_native(NATIVE_0xECE1B51627A201A3, 0, 0, 0);', source)


if __name__ == '__main__':
    unittest.main()
