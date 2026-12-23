"""Walk on water / air, flight: the exact game calls, lanes and constants of
self_air.c (host only).

v0.6 source pinned here: leonida06-menu.elf FUN_0013e60e (.text 0x3e60e..0x41554) and
the surface tail 0x41559..0x43038. Choice words from the v0.6 row table
(0xcc278/0xcc2c0/0xcc300/0xcc380/0xcc400): 0x182350 Walk on, 0x18234c Magic carpet,
0x182348 Jetpack, 0x182370 Psychokinesis, 0x182344 Sink in water; Smash/Throw are the
timed requests 0x104/0x109 (menu action 58, args 260/265). Handler addresses are the
runtime values (v0.6 image offset + 0x400000)."""
import ctypes as C
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'

# runtime addresses (v0.6 image offset + 0x400000)
PLAYER_PED = 0x707c1d0   # tsv PLAYER_PED_ID, v0.6 helper 0x5c598 @ 0x5c5b5, 0 slots
GET_COORDS = 0x6f5d2e0   # tsv GET_ENTITY_COORDS, v0.6 0x5c60d, {ent0, ent1, 1} 3 slots
RAY_START = 0x70d06f0    # hash 5CE1AA79C886F927 (LOS probe), v0.6 wrapper 0x5ebd4
RAY_RESULT = 0x70cf0a0   # hash AEF704E212175383 (GET_SHAPE_TEST_RESULT)
PED_PLACE = 0x6f69ae0    # hash 53E25C7ADC65CCAE (SET_ENTITY_COORDS_NO_OFFSET),
                         #  v0.6 0x40767 (sink) / 0x414ac (flight), 8 slots
VEHICLE_OF_PED = 0x6eeeb50  # tsv GET_VEHICLE_PED_IS_IN, v0.6 0x3f9f9 / 0x412f4, 3 slots
GRAVITY = 0x703a1f0      # hash 495269F5600BB849 SET_PED_GRAVITY, v0.6 0x9a155, 3 slots
FRAME_SECONDS = 0x6fc4550  # 0 slots, out = frame seconds, v0.6 0x40199
HEADING = 0x6f5fa60      # tsv SET_ENTITY_HEADING, v0.6 0x4154a, 3 slots
SPEED_VECTOR = 0x6f64340  # tsv GET_ENTITY_SPEED_VECTOR, v0.6 0x42e1d, 3 slots
GROUND = 0x71739e0       # GET_GROUND_Z via menu wrapper 0x5e9d9, v0.6 0x41658, 4 slots
ACTIVATE_PHYSICS = 0x708f5f0  # hash 0F1DF8CF8EFCEE52, v0.6 0x40edb / 0x413db, 2 slots
SET_VELOCITY = 0x6f61490  # tsv SET_ENTITY_VELOCITY, v0.6 0x40f08 / 0x413f3, 4 slots
UNKNOWN_5682 = 0x707c390  # tsv 5682, hash DA47D31E9BE29968, v0.6 0x410ea, 0 slots
FREE_AIMING = 0x7084830  # hash F47CF152597E83EE, v0.6 0x3f963, 2 slots

# v0.6 rodata constants
SINK_PROBE = -1.2        # 0xd38f0
SINK_STEP = struct.unpack('<f', struct.pack('<I', 0x3DA3D70A))[0]  # 0xd4880[1], 0.08
FLIGHT_FLAGS = 19        # 0x403bb, pushq $0x13
FLIGHT_DT = struct.unpack('<f', struct.pack('<I', 0x3D088889))[0]  # 0xd388c, 1/30
FLIGHT_LIFT = 0.5        # 0xd3790
GROUND_RAISE = 1.0       # 0xd3650
GROUND_LIFT = -1.0       # 0xd36fc
TRIM = 0.05              # 0xd4dc8[1]
PK_INSIDE = 3.0          # 0xd39c0
PK_LIFT_CONST = 6.0      # 0xd3700


def f32(u):
    return struct.unpack('<f', struct.pack('<I', u & 0xFFFFFFFF))[0]


def u32(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"

int32_t g_selfWalkOn, g_selfMagicCarpet, g_selfJetpack;
int32_t g_selfPsychokinesis, g_selfSinkWater;

static FxEntity s_ped = {{11, 22}};

int calls;
uint64_t call_handler[64];
uint64_t call_args[64][8];
int call_slots[64];
int no_ped;
float vel[3] = {2.0f, 0.0f, 0.0f};
float pos[3] = {10.0f, 20.0f, 5.0f};
int ray_status = 2;
int ray_hit = 0;
int ground_status = 2;
float ground_z = 4.0f;
uint32_t keys_word;
float other_dx = 8.0f; /* other entities sit this far east of the player */

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    if (calls < 64) {
        call_handler[calls] = handler;
        memset(call_args[calls], 0, sizeof call_args[calls]);
        for (int i = 0; i < slots && i < 8; ++i) call_args[calls][i] = args[i];
        call_slots[calls] = slots;
        ++calls;
    }
    if (!out) return; /* fire-and-forget calls pass out = 0 */
    out[0] = out[1] = out[2] = out[3] = 0;
    if (handler == 0x707c1d0u) {
        if (no_ped) return;
        out[0] = s_ped.slot[0];
        out[1] = s_ped.slot[1];
    }
    if (handler == 0x6eeeb50u) { out[0] = 0; out[1] = 0; } /* on foot */
    if (handler == 0x6f5d2e0u) {
        uint32_t x, y, z;
        memcpy(&x, &pos[0], 4); memcpy(&y, &pos[1], 4); memcpy(&z, &pos[2], 4);
        if (args[0] != s_ped.slot[0] || args[1] != s_ped.slot[1]) {
            float xx = pos[0] + other_dx; memcpy(&x, &xx, 4);
        }
        out[0] = (uint64_t)x | ((uint64_t)y << 32);
        out[1] = z;
    }
    if (handler == 0x6f64340u) {
        uint32_t x, y, z;
        memcpy(&x, &vel[0], 4); memcpy(&y, &vel[1], 4); memcpy(&z, &vel[2], 4);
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
    if (handler == 0x71739e0u) {
        out[0] = (uint64_t)(unsigned)ground_status;
        *(float*)(uintptr_t)args[3] = ground_z;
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
uint32_t fx_read32(uintptr_t addr) { (void)addr; return keys_word; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = s_ped; return !no_ped; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; out->x = pos[0]; out->y = pos[1]; out->z = pos[2]; return 1; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'air.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DSELF_AIR_TEST',
                        str(SRC / 'self_air.c'), str(stub), '-lm', '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Air(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        for name in ('self_air_sink_tick', 'self_air_jetpack_tick',
                     'self_air_psychokinesis_tick', 'self_air_surface_tick',
                     'self_air_smash_request', 'self_air_throw_request',
                     'self_air_smash_phase', 'self_air_reset'):
            getattr(cls.lib, name).restype = None if name.endswith('tick') or name == 'reset' else C.c_int
        cls.lib.self_air_pk_set_targets.restype = None
        cls.ent = C.c_uint64 * 2

    def setUp(self):
        self.lib.self_air_reset()
        C.c_int.in_dll(self.lib, 'calls').value = 0
        C.c_int.in_dll(self.lib, 'no_ped').value = 0
        C.c_int.in_dll(self.lib, 'ray_status').value = 2
        C.c_int.in_dll(self.lib, 'ray_hit').value = 0
        C.c_int.in_dll(self.lib, 'ground_status').value = 2
        C.c_float.in_dll(self.lib, 'ground_z').value = 4.0
        C.c_uint32.in_dll(self.lib, 'keys_word').value = 0
        C.c_float.in_dll(self.lib, 'other_dx').value = 8.0
        for name in ('g_selfWalkOn', 'g_selfMagicCarpet', 'g_selfJetpack',
                     'g_selfPsychokinesis', 'g_selfSinkWater'):
            C.c_int.in_dll(self.lib, name).value = 0
        for name, values in (('vel', (2.0, 0.0, 0.0)), ('pos', (10.0, 20.0, 5.0))):
            arr = (C.c_float * 3).in_dll(self.lib, name)
            for i, v in enumerate(values):
                arr[i] = v

    def recorded(self):
        n = C.c_int.in_dll(self.lib, 'calls').value
        handlers = list((C.c_uint64 * 64).in_dll(self.lib, 'call_handler')[:n])
        args = (C.c_uint64 * 8 * 64).in_dll(self.lib, 'call_args')
        slots = list((C.c_int * 64).in_dll(self.lib, 'call_slots')[:n])
        return [(handlers[i], list(args[i]), slots[i]) for i in range(n)]

    def fa(self, word):
        return f32(word & 0xFFFFFFFF)

    # ---- Sink in water (word 0x182344, v0.6 0x406be..0x40774) ----

    def test_sink_off_and_without_ped(self):
        self.lib.self_air_sink_tick()
        self.assertEqual(self.recorded(), [])  # the choice word gate 0x406be
        C.c_int.in_dll(self.lib, 'g_selfSinkWater').value = 1
        C.c_int.in_dll(self.lib, 'no_ped').value = 1
        self.lib.self_air_sink_tick()
        self.assertEqual([r[0] for r in self.recorded()], [PLAYER_PED])  # 0 slots

    def test_sink_clear_water_places_one_step_down(self):
        C.c_int.in_dll(self.lib, 'g_selfSinkWater').value = 1
        self.lib.self_air_sink_tick()
        rec = self.recorded()
        self.assertEqual([r[0] for r in rec],
                         [PLAYER_PED, GET_COORDS, RAY_START, RAY_RESULT, PED_PLACE])
        # the coords query, alive flag 1 (v0.6 helper 0x5c598 @ 0x5c60d)
        self.assertEqual(rec[1][1][:3], [11, 22, 1])
        self.assertEqual(rec[1][2], 3)
        # the probe: start = pos, end = {pos.xy, pos.z - 1.2} (rodata 0xd38f0),
        # flags 1 (0x406fd), the ped ignored, p8 = 0
        ray = rec[2]
        self.assertEqual(ray[2], 8)
        self.assertEqual(ray[1][0], u32(10.0) | (u32(20.0) << 32))
        self.assertEqual(ray[1][1], u32(5.0))
        self.assertEqual(ray[1][2], u32(10.0) | (u32(20.0) << 32))
        self.assertAlmostEqual(self.fa(ray[1][3]), 5.0 + SINK_PROBE, places=5)
        self.assertEqual(ray[1][4], 1)
        self.assertEqual(ray[1][5], 11)
        self.assertEqual(ray[1][6], 22)
        self.assertEqual(ray[1][7], 0)
        # the result query: the probe handle and five out pointers, 6 slots
        self.assertEqual(rec[3][2], 6)
        self.assertEqual(rec[3][1][0], 77)
        self.assertNotEqual(rec[3][1][1], 0)
        self.assertEqual(rec[3][1][5], 0)
        # the placement {ped0, ped1, xy, z - 0.08, 1, 1, 1, 1} (0xd4880[1], 0xd38b4)
        place = rec[4]
        self.assertEqual(place[2], 8)
        self.assertEqual(place[1][0], 11)
        self.assertEqual(place[1][1], 22)
        self.assertEqual(place[1][2], u32(10.0) | (u32(20.0) << 32))
        self.assertAlmostEqual(self.fa(place[1][3]), 5.0 - SINK_STEP, places=5)
        self.assertEqual(place[1][4:], [1, 1, 1, 1])

    def test_sink_probe_hit_keeps_the_ped_up(self):
        C.c_int.in_dll(self.lib, 'g_selfSinkWater').value = 1
        C.c_int.in_dll(self.lib, 'ray_hit').value = 1  # the wrapper return (status 2 && hit)
        self.lib.self_air_sink_tick()
        self.assertNotIn(PED_PLACE, [r[0] for r in self.recorded()])  # 0x40715

    # ---- Jetpack (word 0x182348, v0.6 0x3feb3..0x41554) ----

    def test_jetpack_gates(self):
        self.lib.self_air_jetpack_tick()
        self.assertEqual(self.recorded(), [])  # the choice word gate 0x3fec2
        C.c_int.in_dll(self.lib, 'g_selfJetpack').value = 1
        C.c_int.in_dll(self.lib, 'no_ped').value = 1
        self.lib.self_air_jetpack_tick()
        self.assertEqual([r[0] for r in self.recorded()], [PLAYER_PED])
        # the on-foot gate (0x3fecc): with the stub answering on-foot, the flight
        # sequence runs — covered by test_jetpack_flight_call_sequence.

    def test_jetpack_flight_call_sequence(self):
        C.c_int.in_dll(self.lib, 'g_selfJetpack').value = 1
        self.lib.self_air_jetpack_tick()
        rec = self.recorded()
        # the first tick latches gravity and probes; the placement waits for
        # counter 0x1823a8 to pass 11 (0x4042d)
        self.assertEqual([r[0] for r in rec],
                         [PLAYER_PED, VEHICLE_OF_PED, GET_COORDS, GRAVITY,
                          FRAME_SECONDS, RAY_START, RAY_RESULT])
        # the on-foot gate {ped0, ped1, 0}, both result qwords zero (0x3f9f9)
        self.assertEqual(rec[1][1][:3], [11, 22, 0])
        self.assertEqual(rec[1][2], 3)
        # gravity off, latched ({ped0, ped1, 0}, 3 slots, v0.6 0x9a155)
        self.assertEqual(rec[3][1][:3], [11, 22, 0])
        self.assertEqual(rec[3][2], 3)
        # frame seconds, 0 slots (v0.6 0x40199)
        self.assertEqual(rec[4][2], 0)
        # the probe carries the flight flags 19 (0x403bb)
        self.assertEqual(rec[5][1][4], FLIGHT_FLAGS)
        self.assertEqual(rec[5][2], 8)
        # run out the placement counter: ground probe, placement, heading
        for _ in range(11):
            C.c_int.in_dll(self.lib, 'calls').value = 0
            self.lib.self_air_jetpack_tick()
        rec = self.recorded()
        self.assertEqual([r[0] for r in rec],
                         [PLAYER_PED, VEHICLE_OF_PED, GET_COORDS, FRAME_SECONDS,
                          RAY_START, RAY_RESULT, GROUND, PED_PLACE, HEADING])
        self.assertNotIn(GRAVITY, [r[0] for r in rec])  # the latch holds
        # the ground probe {xy, z + 0.5, 1, &ground} (menu wrapper 0x5e9d9)
        probe = rec[6]
        self.assertEqual(probe[2], 4)
        self.assertAlmostEqual(self.fa(probe[1][1]), 5.0 + FLIGHT_LIFT, places=5)
        self.assertEqual(probe[1][2], 1)
        self.assertNotEqual(probe[1][3], 0)
        # the placement {ped0, ped1, xy, z + 0.5, 1, 1, 1, 1} (0x414ac, 0xd3790)
        place = rec[7]
        self.assertEqual(place[1][0], 11)
        self.assertEqual(place[1][1], 22)
        self.assertEqual(place[1][2], u32(10.0) | (u32(20.0) << 32))
        self.assertAlmostEqual(self.fa(place[1][3]), 5.0 + FLIGHT_LIFT, places=5)
        self.assertEqual(place[1][4:], [1, 1, 1, 1])
        # the heading query {ped0, ped1, float} (0x4154a)
        self.assertEqual(rec[8][2], 3)
        self.assertEqual(rec[8][1][:2], [11, 22])

    def test_jetpack_probe_hit_defers_the_placement(self):
        C.c_int.in_dll(self.lib, 'g_selfJetpack').value = 1
        C.c_int.in_dll(self.lib, 'ray_hit').value = 1
        self.lib.self_air_jetpack_tick()
        self.assertNotIn(PED_PLACE, [r[0] for r in self.recorded()])  # 0x403e3
        C.c_int.in_dll(self.lib, 'ray_hit').value = 0
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.self_air_jetpack_tick()
        self.assertNotIn(PED_PLACE, [r[0] for r in self.recorded()])  # counter < 11
        for _ in range(11):  # 0x4042d: place once word 0x1823a8 passes 11
            C.c_int.in_dll(self.lib, 'calls').value = 0
            self.lib.self_air_jetpack_tick()
        self.assertIn(PED_PLACE, [r[0] for r in self.recorded()])

    # ---- Psychokinesis / Throw / Smash (word 0x182370, requests 0x104 / 0x109) ----

    def test_pk_gates(self):
        self.lib.self_air_psychokinesis_tick()
        self.assertEqual(self.recorded(), [])  # the choice word gate 0x40c38
        C.c_int.in_dll(self.lib, 'g_selfPsychokinesis').value = 1
        C.c_int.in_dll(self.lib, 'no_ped').value = 1
        self.lib.self_air_psychokinesis_tick()
        self.assertEqual([r[0] for r in self.recorded()], [PLAYER_PED])

    def test_pk_float_loop_calls(self):
        C.c_int.in_dll(self.lib, 'g_selfPsychokinesis').value = 1
        car = (C.c_uint64 * 2)(33, 44)
        self.lib.self_air_pk_set_targets(car, 1)
        self.lib.self_air_psychokinesis_tick()
        rec = self.recorded()
        # player, on-foot gate, player coords, car coords, filter, force pair
        self.assertEqual([r[0] for r in rec],
                         [PLAYER_PED, VEHICLE_OF_PED, GET_COORDS, GET_COORDS,
                          FREE_AIMING, ACTIVATE_PHYSICS, SET_VELOCITY])
        # the free-aim filter {ent0, ent1} (v0.6 0x3f963)
        self.assertEqual(rec[4][1][:2], [33, 44])
        self.assertEqual(rec[4][2], 2)
        # ACTIVATE_PHYSICS {ent0, ent1} 2 slots (v0.6 0x40edb)
        self.assertEqual(rec[5][1][:2], [33, 44])
        self.assertEqual(rec[5][2], 2)
        # SET_ENTITY_VELOCITY {ent0, ent1, xy, z} 4 slots (v0.6 0x40f08)
        sv = rec[6]
        self.assertEqual(sv[2], 4)
        self.assertEqual(sv[1][:2], [33, 44])
        self.assertEqual(sv[1][2], u32(18.0) | (u32(20.0) << 32))
        self.assertAlmostEqual(self.fa(sv[1][3]), 5.0, places=5)

    def test_pk_cars_too_close_are_skipped(self):
        C.c_int.in_dll(self.lib, 'g_selfPsychokinesis').value = 1
        C.c_float.in_dll(self.lib, 'other_dx').value = 1.0  # 1 m: below the 3 m radius
        car = (C.c_uint64 * 2)(33, 44)
        self.lib.self_air_pk_set_targets(car, 1)
        self.lib.self_air_psychokinesis_tick()
        self.assertNotIn(SET_VELOCITY, [r[0] for r in self.recorded()])

    def test_throw_request_sets_the_flag_only(self):
        # 0x109: a successful request alone sets the throw flag (v0.6 0x18239c)
        self.assertEqual(self.lib.self_air_throw_request(), 0)  # no psychokinesis
        C.c_int.in_dll(self.lib, 'g_selfPsychokinesis').value = 1
        self.assertEqual(self.lib.self_air_throw_request(), 1)
        car = (C.c_uint64 * 2)(33, 44)
        self.lib.self_air_pk_set_targets(car, 1)
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.self_air_psychokinesis_tick()
        sv = [r for r in self.recorded() if r[0] == SET_VELOCITY]
        self.assertEqual(len(sv), 1)
        self.assertAlmostEqual(self.fa(sv[0][1][3]), 5.0 + PK_LIFT_CONST, places=5)
        # the launch pass reset the list timer (0x41385), the flag persists
        self.assertEqual(self.lib.self_air_smash_phase(), 0)

    def test_smash_request_sets_the_phase(self):
        # 0x104 (menu action 58, arg 260): the timed request phase word 0x182374
        C.c_int.in_dll(self.lib, 'g_selfPsychokinesis').value = 1
        self.assertEqual(self.lib.self_air_smash_request(), 0)  # psychokinesis owns the list
        C.c_int.in_dll(self.lib, 'g_selfPsychokinesis').value = 0
        self.assertEqual(self.lib.self_air_smash_request(), 1)
        self.assertEqual(self.lib.self_air_smash_phase(), 1)

    # ---- Walk on / Magic carpet (words 0x182350 / 0x18234c, v0.6 0x415b0..0x43038) ----

    def test_surface_off(self):
        self.lib.self_air_surface_tick()
        self.assertEqual(self.recorded(), [])  # both choice words are 0

    def test_surface_mode_entry_and_per_tick(self):
        C.c_int.in_dll(self.lib, 'g_selfWalkOn').value = 1  # Water
        self.lib.self_air_surface_tick()
        rec = self.recorded()
        self.assertEqual([r[0] for r in rec],
                         [PLAYER_PED, GET_COORDS, GROUND, SPEED_VECTOR, PED_PLACE])
        # the ground probe {xy, z + 1.0, 1, &ground} (v0.6 0x41658, wrapper 0x5e9d9)
        probe = rec[2]
        self.assertEqual(probe[2], 4)
        self.assertEqual(probe[1][0], u32(10.0) | (u32(20.0) << 32))
        self.assertAlmostEqual(self.fa(probe[1][1]), 5.0 + GROUND_RAISE, places=5)
        self.assertEqual(probe[1][2], 1)
        self.assertNotEqual(probe[1][3], 0)
        # the per-tick speed query {ped0, ped1, 0} (v0.6 0x42e1d)
        self.assertEqual(rec[3][1][:3], [11, 22, 0])
        # the placement rides the proven 8-slot shape at the hover height
        # (ground 4.0 - 1.0 = 3.0, rodata 0xd36fc)
        self.assertEqual(rec[4][2], 8)
        self.assertAlmostEqual(self.fa(rec[4][1][3]), 3.0, places=4)
        self.assertEqual(rec[4][1][4:], [1, 1, 1, 1])

    def test_surface_carpet_beats_walk_on_and_air_trims_lower(self):
        C.c_int.in_dll(self.lib, 'g_selfWalkOn').value = 1
        C.c_int.in_dll(self.lib, 'g_selfMagicCarpet').value = 1  # 0x415b0: carpet wins
        self.lib.self_air_surface_tick()
        self.assertIn(PED_PLACE, [r[0] for r in self.recorded()])
        # air mode adds the -0.4 hover offset (0x42dd3): the stub ground is 4.0,
        # hover = 3.0, air hover = 2.6; the placement z rides that height.
        C.c_int.in_dll(self.lib, 'g_selfMagicCarpet').value = 0
        C.c_int.in_dll(self.lib, 'g_selfWalkOn').value = 2
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.self_air_surface_tick()
        place = [r for r in self.recorded() if r[0] == PED_PLACE]
        self.assertEqual(len(place), 1)
        self.assertAlmostEqual(self.fa(place[0][1][3]), 2.6, places=4)

    def test_surface_carpet_alone_hovers_in_air_and_off_stops(self):
        # Magic carpet without Walk on (word 0x18234c alone): mode 2, the air hover of 0x415b0/0x416c7.
        # The board prop of the v0.6 row is not ported; this is the air half of "air + board".
        C.c_int.in_dll(self.lib, 'g_selfMagicCarpet').value = 1
        self.lib.self_air_surface_tick()
        rec = self.recorded()
        self.assertEqual([r[0] for r in rec], [PLAYER_PED, GET_COORDS, GROUND, SPEED_VECTOR, PED_PLACE])
        self.assertEqual(rec[4][1][:2], [11, 22])
        self.assertAlmostEqual(self.fa(rec[4][1][3]), 4.0 + GROUND_LIFT - 0.4, places=4)   # 0x42dd3 air offset
        self.assertEqual(rec[4][1][4:], [1, 1, 1, 1])
        C.c_int.in_dll(self.lib, 'calls').value = 0
        (C.c_float * 3).in_dll(self.lib, 'vel')[:] = (0, 0, 0)     # standing still: probe only, no placement
        self.lib.self_air_surface_tick()
        self.assertNotIn(PED_PLACE, [r[0] for r in self.recorded()])
        C.c_int.in_dll(self.lib, 'calls').value = 0
        C.c_int.in_dll(self.lib, 'g_selfMagicCarpet').value = 0    # off: no probe, no placement, no board to drop
        self.lib.self_air_surface_tick()
        self.assertEqual(self.recorded(), [])
        C.c_int.in_dll(self.lib, 'g_selfMagicCarpet').value = 1
        C.c_int.in_dll(self.lib, 'no_ped').value = 1               # no player ped: one lookup, nothing else
        self.lib.self_air_surface_tick()
        self.assertEqual([r[0] for r in self.recorded()], [PLAYER_PED])


if __name__ == '__main__':
    unittest.main()
