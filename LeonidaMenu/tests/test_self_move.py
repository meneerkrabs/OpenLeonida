"""Movement > Super run + Run speed: the exact addresses, lanes and constants of the
v0.6 disassembly (leonida06-menu.elf @ 0xa2bc..0xa75b), pinned against src/self_move.c.

The embedded C stub answers the game calls with scripted world state and records every
fx_native call; this file asserts the call sequences, the slot counts, the packed
arguments and the numeric results, plus the handler/constant defines in the source.
"""
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

from self_input import MENU, pad_input

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / "src"
MODULE = SRC / "self_move.c"

PED0, PED1 = 0x1111, 0x2222
H_VEHICLE = 0x6EEEB50
H_GATE_PASS = 0x7120250
H_GATE_STOP_A = 0x70374D0
H_GATE_STOP_B = 0x70393B0
H_HEIGHT = 0x6F6CD60
H_SPEED_VECTOR = 0x6F64340
H_GET_COORDS = 0x6F5D2E0
H_RAY_START = 0x70D06F0
H_RAY_RESULT = 0x70CF0A0
H_PED_PLACE = 0x6F69AE0


def f32(x):
    return struct.unpack("f", struct.pack("f", x))[0]


def xy_slot(v):
    return struct.unpack("<Q", struct.pack("<ff", v[0], v[1]))[0]


def decode_xy(slot):
    return struct.unpack("<ff", struct.pack("<Q", slot & 0xFFFFFFFFFFFFFFFF))


STUB = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"
#include "self_move.h"

static int s_players;

static FxEntity s_ped = {{0x1111, 0x2222}};
static FxVec3 s_pos = {100.0f, 200.0f, 30.0f};
static float s_speed[3] = {4.0f, 0.0f, 0.0f};
static float s_above = 0.5f;
static int s_gatePass = 1, s_gateStopA = 0, s_gateStopB = 0, s_vehicle = 0, s_rayBlocked = 0;

int fx_player(FxEntity* out) { ++s_players; *out = s_ped; return 1; }
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }
FxVec3 fx_vec3(const uint64_t out[4]) { float f[4]; memcpy(f, out, 16); return (FxVec3){f[0], f[1], f[2]}; }

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    printf("CALL 0x%lx %d", (unsigned long)handler, slots);
    for (int i = 0; i < slots; ++i) printf(" %llu", (unsigned long long)args[i]);
    printf("\n");
    if (!out) return;
    memset(out, 0, 4 * sizeof(uint64_t));
    switch ((uint32_t)handler) {
    case 0x6eeeb50u: out[0] = (uint64_t)s_vehicle; break;
    case 0x7120250u: out[0] = (uint64_t)s_gatePass; break;
    case 0x70374d0u: out[0] = (uint64_t)s_gateStopA; break;
    case 0x70393b0u: out[0] = (uint64_t)s_gateStopB; break;
    case 0x6f6cd60u: out[0] = fx_float(s_above); break;
    case 0x6f64340u: {
        float v[4] = {s_speed[0], s_speed[1], s_speed[2], 0.0f};
        memcpy(out, v, 16);
        break;
    }
    case 0x6f5d2e0u: {
        float v[4] = {s_pos.x, s_pos.y, s_pos.z, 0.0f};
        memcpy(out, v, 16);
        break;
    }
    case 0x70d06f0u: out[0] = 0x5A5A; break;
    case 0x70cf0a0u: {
        int32_t* flag = (int32_t*)(uintptr_t)args[1];
        float zero[3] = {0.0f, 0.0f, 0.0f};
        *flag = s_rayBlocked;
        memcpy((void*)(uintptr_t)args[2], zero, sizeof zero);
        out[0] = s_rayBlocked ? 2 : 0;
        break;
    }
    default: break;
    }
}

static void reset(void)
{
    s_pos = (FxVec3){100.0f, 200.0f, 30.0f};
    s_speed[0] = 4.0f; s_speed[1] = 0.0f; s_speed[2] = 0.0f;
    s_above = 0.5f;
    s_gatePass = 1; s_gateStopA = 0; s_gateStopB = 0; s_vehicle = 0; s_rayBlocked = 0;
    g_selfSuperRun = 0; g_selfRunSpeed = 0;
}

int main(void)
{
    printf("SCENARIO pre\n");
    self_move_tick();
    printf("SCENARIO toggle-off\n");
    self_move_tick();
    printf("SCENARIO in-vehicle\n");
    g_selfSuperRun = 1; s_vehicle = 1;
    self_move_tick();
    printf("SCENARIO gate-pass-clear\n");
    s_vehicle = 0; s_gatePass = 0;
    self_move_tick();
    printf("SCENARIO gate-stop-a\n");
    s_gatePass = 1; s_gateStopA = 1;
    self_move_tick();
    printf("SCENARIO gate-stop-b\n");
    s_gateStopA = 0; s_gateStopB = 1;
    self_move_tick();
    printf("SCENARIO too-high\n");
    s_gateStopB = 0; s_above = 2.0f;
    self_move_tick();
    printf("SCENARIO too-slow\n");
    s_above = 0.5f; s_speed[0] = 1.0f;
    self_move_tick();
    printf("SCENARIO ray-blocked\n");
    s_speed[0] = 4.0f; s_rayBlocked = 1;
    self_move_tick();
    printf("SCENARIO happy\n");
    s_rayBlocked = 0; g_selfRunSpeed = 2; /* x3 in the v0.6 wording, scale (float)(2+1) */
    self_move_tick();
    printf("SCENARIO slider-0\n");
    reset();
    g_selfSuperRun = 1; g_selfRunSpeed = 0; /* scale 1.0f: pins dt = table entry 1 (1/30) */
    self_move_tick();
    printf("SCENARIO slider-out-of-range\n");
    reset();
    g_selfSuperRun = 1; g_selfRunSpeed = 5; /* out of range: scale stays 1.0f */
    self_move_tick();
    printf("SCENARIO slider-3-fast\n");
    reset();
    g_selfSuperRun = 1; g_selfRunSpeed = 3; s_speed[0] = 30.0f; /* step above the 1.2f cap */
    self_move_tick();
    reset();
    printf("SCENARIO menu-run\n");
    select_row(86, 2, 1);
    for (int i = 0; i < 4; ++i) {
        self_move_tick();
        select_row(86, 3, 1);
    }
    assert(g_selfRunSpeed == 0);
    printf("SCENARIO menu-blocked\n");
    s_ped.slot[1]++;
    s_rayBlocked = 1;
    self_move_tick();
    printf("SCENARIO menu-off\n");
    select_row(86, 2, 1);
    s_rayBlocked = 0;
    s_players = 0;
    self_move_tick();
    printf("PLAYERS %d\n", s_players);
    return 0;
}
"""


class SelfMove(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        exe = pathlib.Path(cls.tmp.name) / "self-move"
        subprocess.run(
            [os.getenv("CC", "cc"), "-std=c17", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
             "-D__attribute__(x)=", "-x", "c", "-", str(MODULE), *MENU, "-lm", "-o", str(exe)],
            input=pad_input() + STUB, text=True, check=True, timeout=60)
        out = subprocess.run([str(exe)], capture_output=True, text=True, check=True, timeout=20)
        cls.out = out.stdout
        cls.source = MODULE.read_text()
        cls.scenarios = {"pre": []}  # the first tick in main() runs before any SCENARIO marker
        current = "pre"  # the first tick in main() runs before any SCENARIO marker
        for line in cls.out.splitlines():
            if line.startswith("SCENARIO "):
                current = line.split(None, 1)[1]
                cls.scenarios[current] = []
            elif line.startswith("CALL "):
                parts = line.split()
                cls.scenarios[current].append((int(parts[1], 16), int(parts[2]), [int(x) for x in parts[3:]]))

    def calls(self, name):
        return self.scenarios[name]

    def assertFloat(self, slot, expected, tol=5e-4):
        actual = struct.unpack("f", struct.pack("I", slot & 0xFFFFFFFF))[0]
        self.assertLessEqual(abs(actual - expected), tol * max(1.0, abs(expected)), f"{actual} != {expected}")

    def test_scenarios_ran_clean(self):
        self.assertEqual(self.calls("pre"), [])
        self.assertEqual(self.calls("toggle-off"), [])
        self.assertEqual(len(self.scenarios), 16)

    def test_menu_speed_wrap_blocked_ray_and_idle(self):
        placed = [args for h, n, args in self.calls("menu-run") if h == H_PED_PLACE]
        self.assertEqual(len(placed), 4)
        for scale, args in enumerate(placed, 1):
            x, y = decode_xy(args[2])
            self.assertAlmostEqual(x, 100 + 4 * scale / 30, places=5)
            self.assertEqual(y, 200)
        blocked = self.calls("menu-blocked")
        self.assertEqual([h for h, _, _ in blocked[-2:]], [H_RAY_START, H_RAY_RESULT])
        self.assertEqual(blocked[-2][2][5:7], [PED0, PED1 + 1])
        self.assertNotIn(H_PED_PLACE, [h for h, _, _ in blocked])
        self.assertEqual(self.calls("menu-off"), [])
        self.assertIn("PLAYERS 0", self.out.splitlines())

    def test_gates_stop_in_the_v06_order(self):
        prefix = [(H_VEHICLE, 3, [PED0, PED1, 0])]
        self.assertEqual([c[:2] for c in self.calls("in-vehicle")], [(H_VEHICLE, 3)])
        self.assertEqual([c[0] for c in self.calls("gate-pass-clear")], [H_VEHICLE, H_GATE_PASS])
        self.assertEqual([c[0] for c in self.calls("gate-stop-a")], [H_VEHICLE, H_GATE_PASS, H_GATE_STOP_A])
        self.assertEqual([c[0] for c in self.calls("gate-stop-b")], [H_VEHICLE, H_GATE_PASS, H_GATE_STOP_A, H_GATE_STOP_B])
        self.assertEqual([c[0] for c in self.calls("too-high")], [c[0] for c in prefix] + [H_GATE_PASS, H_GATE_STOP_A, H_GATE_STOP_B, H_HEIGHT])
        self.assertEqual([c[0] for c in self.calls("too-slow")], [c[0] for c in prefix] + [H_GATE_PASS, H_GATE_STOP_A, H_GATE_STOP_B, H_HEIGHT, H_SPEED_VECTOR])
        for name in ("too-high", "too-slow", "gate-pass-clear", "gate-stop-a", "gate-stop-b", "in-vehicle"):
            self.assertNotIn(H_PED_PLACE, [c[0] for c in self.calls(name)])

    def test_height_and_speed_gates_use_one_and_three(self):
        # the height gate reads the 3-slot {ped, 0} shape and stops before the speed vector
        self.assertIn((H_HEIGHT, 3), [(c[0], c[1]) for c in self.calls("too-high")])
        self.assertNotIn(H_SPEED_VECTOR, [c[0] for c in self.calls("too-high")])
        slow = [c for c in self.calls("too-slow")]
        self.assertEqual(slow[-1][0], H_SPEED_VECTOR)
        self.assertEqual(slow[-1][2], [PED0, PED1, 0])

    def test_blocked_ray_skips_the_placement(self):
        calls = self.calls("ray-blocked")
        self.assertEqual(calls[-2][0], H_RAY_START)
        self.assertEqual(calls[-1][0], H_RAY_RESULT)
        self.assertNotIn(H_PED_PLACE, [c[0] for c in calls])
        result = calls[-1][2]
        self.assertEqual(result[5], 0)  # the sixth slot is the zero the wrapper writes

    def test_happy_path_pins_every_address_lane_and_constant(self):
        calls = self.calls("happy")
        self.assertEqual([c[0] for c in calls], [
            H_VEHICLE, H_GATE_PASS, H_GATE_STOP_A, H_GATE_STOP_B, H_HEIGHT,
            H_SPEED_VECTOR, H_GET_COORDS, H_RAY_START, H_RAY_RESULT, H_PED_PLACE])
        self.assertEqual([c[1] for c in calls], [3, 2, 2, 2, 3, 3, 3, 8, 6, 8])
        dt = f32(1.0 / 30.0)               # v0.6 table 0xd4ab8[1], the port keeps 0x14ea28 == 0
        scale = 3.0                        # slider 2 -> (float)(2 + 1)
        scale_dt = f32(scale * dt)
        step = f32(4.0 * scale_dt)
        factor = 1.0                       # step 0.4 <= 1.2
        dir_scale = f32(f32(f32(0.45) / step) + 1.0)
        reach = f32(dir_scale * f32(factor * scale_dt))
        z_lift = f32(30.0 + 0.3)
        ray = calls[7][2]
        self.assertEqual(ray[0], xy_slot([100.0, 200.0]))           # start.xy = coords.xy
        self.assertFloat(ray[1], z_lift)                            # start.z = coords.z + 0.3f (0xd39bc)
        self.assertFloat(ray[2], f32(100.0 + f32(reach * 4.0)))     # end.xy + direction scale
        self.assertEqual(decode_xy(ray[2])[1], 200.0)
        self.assertFloat(ray[3], z_lift)
        self.assertEqual(ray[4], 19)                                # 0xa6b5 pushq $0x13
        self.assertEqual(ray[5:], [PED0, PED1, 0])
        result = calls[8][2]
        self.assertEqual(result[0], 0x5A5A)                         # the wrapper passes the ray id on
        self.assertGreater(result[1], 0x10000)                      # &flag travels as a slot value
        self.assertGreater(result[2], 0x10000)                      # &pos
        self.assertGreater(result[3], 0x10000)                      # &material
        self.assertGreater(result[4], 0x10000)                      # &normal
        self.assertEqual(result[5], 0)
        place = calls[9][2]
        self.assertEqual(place[0], PED0)
        self.assertEqual(place[1], PED1)
        self.assertFloat(place[2], f32(100.0 + f32(factor * scale_dt * 4.0)))  # plain factor, 0xa70f
        self.assertEqual(decode_xy(place[2])[1], 200.0)
        self.assertFloat(place[3], f32(f32(30.0 + scale_dt) + f32(factor * scale_dt * 0.0)))
        self.assertEqual(place[4], 1)                               # rodata 0xd38b4, slots 4..7
        self.assertEqual(place[5:], [0, 0, 0])

    def test_run_speed_scale_and_dt_choice(self):
        # slider 0 -> scale 1.0f; z must carry 1/30, not 1/60: this pins dt index 1.
        place = self.calls("slider-0")[-1][2]
        self.assertFloat(place[3], f32(30.0 + f32(1.0 * f32(1.0 / 30.0))))
        self.assertFloat(place[2], f32(100.0 + f32(f32(1.0 * f32(1.0 / 30.0)) * 4.0)))
        # slider 5 (out of the v0.6 range 0..3) -> scale stays 1.0f
        place = self.calls("slider-out-of-range")[-1][2]
        self.assertFloat(place[3], f32(30.0 + f32(1.0 * f32(1.0 / 30.0))))
        # slider 3, speed 30: step 4.0 > the 1.2f cap -> factor 0.3, direction scale 1.375
        dt = f32(1.0 / 30.0)
        scale_dt = f32(4.0 * dt)
        step = f32(30.0 * scale_dt)
        factor = f32(f32(1.2) / step)
        ray = self.calls("slider-3-fast")[-3][2]
        reach = f32(1.375 * f32(factor * scale_dt))
        self.assertFloat(ray[2], f32(100.0 + f32(reach * 30.0)))
        place = self.calls("slider-3-fast")[-1][2]
        self.assertFloat(place[2], f32(100.0 + f32(factor * scale_dt * 30.0)))
        self.assertFloat(place[3], f32(f32(30.0 + scale_dt) + f32(factor * scale_dt * 0.0)))

    def test_source_pins_the_disassembly_values(self):
        pins = {
            "H_VEHICLE_PED_IS_IN": "0x6eeeb50u",
            "H_GATE_PASS": "0x7120250u",
            "H_GATE_STOP_A": "0x70374d0u",
            "H_GATE_STOP_B": "0x70393b0u",
            "H_HEIGHT_ABOVE": "0x6f6cd60u",
            "H_SPEED_VECTOR": "0x6f64340u",
            "H_GET_COORDS": "0x6f5d2e0u",
            "H_RAY_START": "0x70d06f0u",
            "H_RAY_RESULT": "0x70cf0a0u",
            "H_PED_PLACE": "0x6f69ae0u",
            "K_MAX_ABOVE": "1.3f",
            "K_MIN_SPEED": "3.0f",
            "K_STEP_CAP": "1.2f",
            "K_DIR_FAST": "1.375f",
            "K_DIR_SLOW": "0.45f",
            "K_Z_LIFT": "0.3f",
            "K_RAY_SLOT4": "19u",
        }
        for name, value in pins.items():
            self.assertRegex(self.source, rf"#define {name} {re.escape(value)}\b")
        self.assertIn("kDt[2] = {1.0f / 60.0f, 1.0f / 30.0f}", self.source)  # rodata 0xd4ab8
        self.assertIn("(float)(v + 1)", self.source)                        # 0xa333..0xa33b
        self.assertIn("if (v >= 0 && v <= 3)", self.source)                 # 0xa31f..0xa331
        self.assertIn("g_selfSuperRun", self.source)                        # v0.6 0x14ea24
        self.assertIn("g_selfRunSpeed", self.source)                        # v0.6 0x119060


if __name__ == "__main__":
    unittest.main()
