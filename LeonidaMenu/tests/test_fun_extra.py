"""Exact Fun batch native traces, using the existing recorder (no game binary)."""
import ctypes as C
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


def f(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def xy(x, y):
    return f(x) | f(y) << 32


# spawn_moving.c zelf (Spooner-creator + snelheid) heeft zijn eigen test (test_spawn_moving.py); hier telt alleen wat fun_extra.c
# aan spawn_moving_meteor / spawn_moving_money doorgeeft en hoe vaak.
SPAWN_STUB = r'''
#include <stdint.h>
#include "spawn_moving.h"
int sm_meteors, sm_moneys, sm_cash;
float sm_meteor_pos[3], sm_meteor_dir[3], sm_meteor_speed, sm_money_player[3], sm_money_r1, sm_money_r2;
void sm_reset(void) { sm_meteors = sm_moneys = sm_cash = 0; }
int spawn_moving_meteor(const float pos[3], const float dir[3], float speed)
{
    for (int i = 0; i < 3; i++) { sm_meteor_pos[i] = pos[i]; sm_meteor_dir[i] = dir[i]; }
    sm_meteor_speed = speed; ++sm_meteors; return 1;
}
int spawn_moving_money(const float player[3], float r1, float r2, int32_t cash)
{
    for (int i = 0; i < 3; i++) sm_money_player[i] = player[i];
    sm_money_r1 = r1; sm_money_r2 = r2; sm_cash = cash; ++sm_moneys; return 1;
}
'''


class Call(C.Structure):
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


class FunExtra(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        lib = pathlib.Path(tmp.name) / 'fun_extra.so'
        spawn_stub = pathlib.Path(tmp.name) / 'spawn_moving_stub.c'
        spawn_stub.write_text(SPAWN_STUB)
        subprocess.run([os.getenv('CC', 'cc'), '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(SRC), str(SRC / 'fun_extra.c'), str(SRC / 'fun_menu.c'),
                        str(HERE / 'fx_host_stub.c'), str(spawn_stub), '-lm', '-o', str(lib)],
                       check=True, capture_output=True, text=True, timeout=60)
        cls.lib = C.CDLL(str(lib))
        cls.lib.fun_extra_action.argtypes = [C.c_int32, C.c_uint8, C.c_int32]

    def state(self, name):
        return C.c_int.in_dll(self.lib, name)

    def setUp(self):
        self.lib.fun_menu_reset()
        self.lib.fx_host_reset()
        self.lib.fun_extra_reset()
        self.lib.sm_reset()

    def rule(self, handler, *slots):
        count = self.state('fx_host_rules')
        (C.c_uint64 * 16).in_dll(self.lib, 'fx_host_rule_handler')[count.value] = handler
        lane = (C.c_uint64 * 4 * 16).in_dll(self.lib, 'fx_host_rule_result')[count.value]
        lane[:] = list(slots) + [0] * (4 - len(slots))
        count.value += 1

    def entities(self, kind, *pairs):
        out = (C.c_uint64 * 2 * 32).in_dll(self.lib, 'fx_host_' + kind)
        for i, pair in enumerate(pairs):
            out[i][:] = pair
        self.state('fx_host_' + ('vehicle' if kind == 'vehicles' else 'ped') + '_count').value = len(pairs)

    def calls(self):
        return [(c.handler, tuple(c.args[:c.slots])) for c in
                (Call * 256).in_dll(self.lib, 'fx_host_calls')[:self.state('fx_host_count').value]]

    def ticks(self, total):
        for _ in range(total):
            self.lib.fun_extra_tick()

    def test_meteor_shower_every_twenty_ticks_above_the_player(self):
        player = (C.c_float * 3).in_dll(self.lib, 'fx_host_player_pos')
        self.state('g_funMeteorShower').value = 1
        self.ticks(1)
        self.assertEqual(self.state('sm_meteors').value, 1)
        pos = (C.c_float * 3).in_dll(self.lib, 'sm_meteor_pos')
        self.assertTrue(45 <= pos[2] - player[2] < 75, pos[2] - player[2])
        self.assertEqual((C.c_float * 3).in_dll(self.lib, 'sm_meteor_dir')[2], -1.0)
        self.assertTrue(40 <= C.c_float.in_dll(self.lib, 'sm_meteor_speed').value < 70)
        self.ticks(19)
        self.assertEqual(self.state('sm_meteors').value, 1)
        self.ticks(1)
        self.assertEqual(self.state('sm_meteors').value, 2)
        self.state('g_funMeteorShower').value = 0
        self.ticks(100)
        self.assertEqual(self.state('sm_meteors').value, 2)
        self.assertEqual(self.state('sm_moneys').value, 0)

    def test_money_rain_every_45_frames_with_the_default_cash_slider(self):
        player = (C.c_float * 3).in_dll(self.lib, 'fx_host_player_pos')
        self.state('g_funMoneyRain').value = 1
        self.ticks(44)
        self.assertEqual(self.state('sm_moneys').value, 0)
        self.ticks(1)
        self.assertEqual(self.state('sm_moneys').value, 1)
        self.assertEqual(list((C.c_float * 3).in_dll(self.lib, 'sm_money_player')), list(player))
        self.assertTrue(0 <= C.c_float.in_dll(self.lib, 'sm_money_r1').value <= 10)
        self.assertTrue(0 <= C.c_float.in_dll(self.lib, 'sm_money_r2').value <= 10)
        self.assertEqual(self.state('sm_cash').value, 10000)  # v0.6-slider 0x11902c, standaard
        self.ticks(45)
        self.assertEqual(self.state('sm_moneys').value, 2)
        self.state('g_funMoneyRain').value = 0
        self.ticks(100)
        self.assertEqual(self.state('sm_moneys').value, 2)
        self.assertEqual(self.state('sm_meteors').value, 0)

    def test_vehicle_explosion_excludes_current_vehicle_and_pins_call(self):
        self.entities('vehicles', (3, 4), (7, 8))
        self.rule(0x6eeeb50, 3, 4)
        self.rule(0x6f5edb0, 1)
        self.rule(0x6f68f00, 3)
        action = self.lib.fun_extra_action
        self.assertEqual(action(63, 45, 10), 0)
        self.assertEqual(action(62, 52, 10), 0)
        self.assertEqual(action(62, 45, 10), 1)
        self.assertEqual(action(62, 45, 10), 0)
        self.assertEqual(self.calls(), [])
        self.ticks(1)
        self.assertEqual(self.calls(), [
            (0x6eeeb50, (0x1111, 0x2222, 0)), (0x719f040, ()), (0x707c390, (0,)),
            (0x6f5edb0, (7, 8)), (0x6f68f00, (7, 8)),
            *[(0x71a74c0, (7, 8, i & 0xffffffff)) for i in range(-1, 15)],
            (0x7192a70, (7, 8, 1, 0, 0, 0)),
        ])
        self.assertEqual(self.state('fx_host_ok').value, 1)
        self.ticks(1)
        self.assertEqual(len([c for c in self.calls() if c[0] == 0x7192a70]), 1)

    def test_vehicle_with_protected_occupant_is_skipped(self):
        self.entities('vehicles', (7, 8))
        self.rule(0x6f5edb0, 1)
        self.rule(0x6f68f00, 1)
        self.rule(0x71a74c0, 0x1111, 0x2222)
        self.assertEqual(self.lib.fun_extra_action(62, 45, 10), 1)
        self.ticks(1)
        self.assertEqual(self.calls()[-1], (0x71a74c0, (7, 8, 0xffffffff)))
        self.assertEqual(self.state('fx_host_fail').value, 1)

    def test_drunk_stumble_abi_cadence_and_off(self):
        self.state('g_funDrunkMode').value = 1
        self.ticks(1)
        probe, blast = self.calls()
        self.assertEqual(probe, (0x6eeeb50, (0x1111, 0x2222, 0)))
        self.assertEqual(blast[0], 0x6f55d00)
        self.assertEqual(blast[1][1:], (f(29), 10, 0, 0, 0, 1, 0))
        x, y = struct.unpack('<ff', struct.pack('<Q', blast[1][0]))
        length = (4 ** 2 + 59 ** 2) ** .5
        self.assertAlmostEqual(x, 10 + .7 * 4 / length, places=5)
        self.assertAlmostEqual(y, 20 + .7 * 59 / length, places=5)
        self.ticks(253)  # 180 + rng(120) - 1, where the RNG returns 74
        self.assertEqual(self.calls(), [probe, blast])
        self.ticks(1)
        self.assertEqual(len(self.calls()), 4)
        self.assertEqual(self.calls()[-1][0], 0x6f55d00)
        self.state('g_funDrunkMode').value = 0
        self.ticks(600)
        self.assertEqual(len(self.calls()), 4)

    def test_drunk_stumble_skips_while_in_vehicle(self):
        self.rule(0x6eeeb50, 0, 8)  # both result slots matter
        self.state('g_funDrunkMode').value = 1
        self.ticks(255)
        self.assertEqual(self.calls(), [(0x6eeeb50, (0x1111, 0x2222, 0))] * 2)

    def test_fireworks_cadence_slots_and_off(self):
        self.ticks(5)
        self.assertEqual(self.calls(), [])
        self.state('g_funFireworks').value = 1
        self.ticks(1)
        self.assertEqual(self.calls(), [(0x6f55d00, (xy(15.00545883178711, 93.83052062988281),
                                                   f(56), 21, 0, 0, 1, 0, 0))])
        self.ticks(11)
        self.assertEqual(len(self.calls()), 1)
        self.ticks(1)
        self.assertEqual(len(self.calls()), 2)
        self.state('g_funFireworks').value = 0
        self.ticks(24)
        self.assertEqual(len(self.calls()), 2)

    def test_ped_launch_teleports_then_applies_followup_in_v06_order(self):
        self.entities('peds', (7, 8))
        self.rule(0x705c570, 0x1234)
        self.rule(0x6f68f00, 3)
        self.assertEqual(self.lib.fun_extra_action(62, 45, 7), 1)
        self.ticks(1)
        self.assertEqual(self.calls()[-1], (0x6f753e0, (7, 8, xy(8, 19), f(60), f(1e9), 0, 0, 0)))
        self.ticks(1)
        self.assertEqual(self.calls()[-3:], [
            (0x6f55d00, (xy(10.6, 20), f(29), 10, 0, 0, 0, 1, 0)),
            (0x708f5f0, (7, 8)), (0x6f61490, (7, 8, xy(0, 0), f(-4))),
        ])

    def test_launch_everything_vehicle_stage_precedes_ped_stage(self):
        self.entities('vehicles', (3, 4))
        self.entities('peds', (7, 8))
        self.rule(0x6f5edb0, 1)
        self.rule(0x6f68f00, 3)
        self.rule(0x705c570, 0x1234)
        self.assertEqual(self.lib.fun_extra_action(63, 45, 15), 1)
        self.ticks(1)
        self.assertEqual(self.calls()[-2:], [(0x708f5f0, (3, 4)),
                                             (0x6f61490, (3, 4, xy(-2, -1), f(59)))])
        self.ticks(1)
        self.assertEqual(self.calls()[-1][0], 0x6f753e0)
        self.assertEqual(self.state('fx_host_ok').value, 1)

    def test_launch_loop_off_cancels_the_pending_ped_stage(self):
        self.entities('vehicles', (3, 4))
        self.entities('peds', (7, 8))
        self.rule(0x6f5edb0, 1)
        self.rule(0x6f68f00, 3)
        self.rule(0x705c570, 0x1234)
        self.state('g_funLaunchLoop').value = 1
        self.ticks(90)
        self.assertEqual(self.calls(), [])
        self.ticks(1)
        self.assertEqual(self.calls()[-1], (0x6f61490, (3, 4, xy(-2, -1), f(59))))
        trace = self.calls()
        self.state('g_funLaunchLoop').value = 0
        self.ticks(100)
        self.assertEqual(self.calls(), trace)
        self.assertEqual(self.state('fx_host_ok').value, 0)

    def test_knock_down_is_the_v06_blast_not_a_guessed_ragdoll_native(self):
        self.entities('peds', (7, 8))
        self.rule(0x705c570, 0x1234)
        self.rule(0x6f68f00, 3)
        self.assertEqual(self.lib.fun_extra_action(62, 45, 8), 1)
        self.ticks(1)
        self.assertEqual(self.calls(), [
            (0x707c390, (0,)), (0x6eeeb50, (7, 8, 0)), (0x705c570, (7, 8)),
            (0x6f68f00, (7, 8)), (0x6f55d00, (xy(10, 20), f(29), 10, 0, 0, 0, 1, 0)),
        ])
