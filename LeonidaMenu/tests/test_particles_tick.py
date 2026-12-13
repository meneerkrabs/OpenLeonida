"""Pin the v0.6 particle tick sequences through the host fx seam."""
import ctypes as C
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
BANK = 0xb7b61ed2


class Call(C.Structure):
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


def f(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def attached(effect, ent=(0x1111, 0x2222), bone=-1, scale=1.0):
    return (0x6f50510, [effect, *ent, bone % (1 << 64), 0, 0, 0, 0, f(scale), 0, 0, 0])


class ParticleTicks(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        out = Path(tmp.name) / 'particles.so'
        table = SRC / 'tables/menu_particles.c'
        if sys.platform == 'darwin':
            sanitized = Path(tmp.name) / table.name
            sanitized.write_text(re.sub(r'section\("\.table\.\w+"\), ', '', table.read_text()))
            table = sanitized
        subprocess.run(['cc', '-shared', '-fPIC', '-std=c17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(SRC), '-o', str(out), str(table),
                        str(SRC / 'particles_effects.c'), str(SRC / 'particles_menu.c'),
                        str(HERE / 'particles_tick_fx_stub.c')], check=True)
        self.lib = C.CDLL(str(out))
        self.tick = self.lib.particles_effects_tick

    def set(self, name, value):
        C.c_int32.in_dll(self.lib, name).value = value

    def rule(self, handler, *output):
        n = C.c_int.in_dll(self.lib, 'fx_host_rules')
        (C.c_uint64 * 16).in_dll(self.lib, 'fx_host_rule_handler')[n.value] = handler
        rows = (C.c_uint64 * 4 * 16).in_dll(self.lib, 'fx_host_rule_result')
        rows[n.value][:] = [*output, *([0] * (4 - len(output)))]
        n.value += 1

    def calls(self):
        n = C.c_int.in_dll(self.lib, 'fx_host_count').value
        return [(c.handler, list(c.args)[:c.slots]) for c in (Call * 256).in_dll(self.lib, 'fx_host_calls')[:n]]

    def test_body_loads_replaces_and_undoes(self):
        self.tick()
        self.assertEqual(self.calls(), [])
        self.set('gParticlesLoopedBodyFx', 3)
        self.tick()
        self.assertEqual(self.calls(), [(0x70d25f0, [BANK]), (0x70d2140, [BANK])])
        self.lib.fx_host_reset()
        self.rule(0x70d25f0, 1)
        self.rule(0x6f50510, 42)
        self.tick()
        self.assertEqual(self.calls(), [(0x70d25f0, [BANK]), (0x6f4f880, [BANK]), attached(0x0d2b8d34)])
        self.lib.fx_host_reset()
        self.tick()
        self.assertEqual(self.calls(), [])
        self.rule(0x70d25f0, 1)
        self.rule(0x6f50510, 43)
        self.set('gParticlesFxScale', 15)
        self.tick()
        self.assertEqual(self.calls(), [(0x6f4e940, [42]), (0x70d25f0, [BANK]),
                                        (0x6f4f880, [BANK]), attached(0x0d2b8d34, scale=1.5)])
        self.lib.fx_host_reset()
        self.set('gParticlesLoopedBodyFx', 0)
        self.set('world_extras_test_context', 0)
        self.tick()
        self.assertEqual(self.calls(), [])
        self.set('world_extras_test_context', 1)
        self.tick()
        self.tick()
        self.assertEqual(self.calls(), [(0x6f4e940, [43])])

    def test_wheels_use_four_bones_and_vehicle_loop_is_separate(self):
        self.rule(0x70d25f0, 1)
        self.rule(0x6eeeb50, 0x1234, 0x4321)
        self.rule(0x6f69dd0, 5)
        self.rule(0x6f50510, 9)
        self.set('gParticlesCarWheelTrail', 1)
        self.set('gParticlesLoopedOnMyVehicle', 2)
        self.tick()
        vehicle = (0x1234, 0x4321)
        expected = [(0x6eeeb50, [0x1111, 0x2222, 0])]
        for bone in (0xc5632281, 0x07f7a965, 0x6512e1d6, 0x638be088):
            expected += [(0x6f69dd0, [*vehicle, bone]), (0x70d25f0, [BANK]),
                         (0x6f4f880, [BANK]), attached(0x64c8155a, vehicle, 5)]
        expected += [(0x70d25f0, [BANK]), (0x6f4f880, [BANK]), attached(0xa6d6f37d, vehicle)]
        self.assertEqual(self.calls(), expected)
        self.lib.fx_host_reset()
        self.tick()
        self.assertEqual(self.calls(), [(0x6eeeb50, [0x1111, 0x2222, 0])] + [(0x6f4e940, [9])] * 5)

    def test_last_aimed_keeps_last_hit_and_off_removes_only_loop(self):
        aim = (C.c_uint64 * 2).in_dll(self.lib, 'particles_test_aim')
        hit = C.c_uint64.in_dll(self.lib, 'particles_test_aim_hit')
        aim[:] = [31, 32]
        hit.value = 1
        self.set('gParticlesOneShotTarget', 1)
        self.set('gParticlesOneShotOn', 4)
        self.set('gParticlesLoopedOnLastAimed', 1)
        self.rule(0x70d25f0, 1)
        self.rule(0x6f50510, 52)
        self.tick()
        self.assertEqual(self.calls()[0][0], 0x7084830)
        self.assertEqual(self.calls()[1:], [(0x70d25f0, [BANK]), (0x6f4f880, [BANK]),
                                            attached(0x64c8155a, (31, 32))])
        hit.value = 0
        self.lib.fx_host_reset()
        self.rule(0x70d25f0, 1)
        self.assertTrue(self.lib.particles_effects_action(115, 58, 1281))
        self.assertEqual(self.calls()[-1], (0x6f50fe0, [0x9ba6bac9,31,32,2**64-1,0,0,0,0,f(1),0,0,0]))
        self.lib.fx_host_reset()
        self.set('gParticlesOneShotTarget', 0)
        self.set('gParticlesLoopedOnLastAimed', 0)
        self.tick()
        self.assertEqual(self.calls(), [(0x6f4e940, [52])])

    def test_rainbow_updates_live_handle_without_respawn(self):
        clock = C.c_uint32.in_dll(self.lib, 'particles_test_time_ms')
        self.set('gParticlesLoopedBodyFx', 1)
        self.set('gParticlesLoopColour', 6)
        self.rule(0x70d25f0, 1)
        self.rule(0x6f50510, 61)
        self.tick()
        self.assertEqual(self.calls(), [(0x70d25f0, [BANK]), (0x6f4f880, [BANK]), attached(0x64c8155a),
                                        (0x6f4f140, [61, f(0.0), f(170/255), f(170/255)])])
        self.lib.fx_host_reset()
        clock.value = 99
        self.tick()
        self.assertEqual(self.calls(), [])
        clock.value = 100
        self.tick()
        self.assertEqual(self.calls(), [(0x6f4f140, [61, f(8/255), f(178/255), f(161/255)])])

    def test_repeat_obeys_tenths_and_stops(self):
        time = C.c_uint32.in_dll(self.lib, 'particles_test_time_ms')
        self.set('gParticlesRepeatEveryS', 5)
        self.set('gParticlesOneShotOn', 4)
        self.set('gParticlesRepeatOneShot', 1)
        self.rule(0x70d25f0, 1)
        time.value = 1000
        self.tick()
        time.value = 1499
        self.tick()
        self.assertEqual(self.calls(), [])
        time.value = 1500
        self.tick()
        self.assertEqual(self.calls(), [(0x70d25f0, [0x4f527c3c]), (0x6f4f880, [0x4f527c3c]),
                         (0x6f50fe0, [0x9ba6bac9, 0x1111, 0x2222, 2**64-1, 0,0,0,0,f(1),0,0,0])])
        self.lib.fx_host_reset()
        self.set('gParticlesRepeatOneShot', 0)
        time.value = 2000
        self.tick()
        self.assertEqual(self.calls(), [])
