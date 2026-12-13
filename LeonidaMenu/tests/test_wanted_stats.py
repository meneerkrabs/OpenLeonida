import ctypes as C
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Item(C.Structure):
    _fields_ = [(k, C.c_uint8) for k in ('type', 'page', 'action', 'flags')] + [
        ('arg', C.c_int32), ('label', C.c_char_p), ('value', C.POINTER(C.c_int32)),
        ('min', C.c_int32), ('max', C.c_int32), ('step', C.c_int32),
        ('reserved', C.c_uint32), ('names', C.POINTER(C.c_char_p)), ('text', C.c_char_p)]


class Call(C.Structure):
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


class WantedStatsTest(unittest.TestCase):
    def calls(self):
        n = C.c_int.in_dll(self.lib, 'fx_host_count').value
        return [(c.handler, *c.args[:c.slots]) for c in (Call * 256).in_dll(self.lib, 'fx_host_calls')[:n]]

    def set_value(self, suffix, value):
        C.c_int32.in_dll(self.lib, 'g_' + suffix).value = value

    def stat_keys(self):
        keys = ((C.c_uint32 * 4) * 256).in_dll(self.lib, 'wanted_stats_test_keys')
        return [(list(keys[i]), call[2]) for i, call in enumerate(self.calls()) if call[0] == 0x70bc4d0]

    def rule(self, handler, value):
        n = C.c_int.in_dll(self.lib, 'fx_host_rules')
        (C.c_uint64 * 16).in_dll(self.lib, 'fx_host_rule_handler')[n.value] = handler
        ((C.c_uint64 * 4) * 16).in_dll(self.lib, 'fx_host_rule_result')[n.value][0] = value
        n.value += 1

    def test_wanted_actions_are_queued_and_use_ped_slots(self):
        self.lib.fx_host_reset()
        self.rule(0x6fbbb20, 6)
        self.set_value('wantedStars', 3)
        self.assertFalse(self.lib.wanted_menu_action(97, 46, 1))
        self.assertFalse(self.lib.wanted_menu_action(96, 46, 3))
        self.assertTrue(self.lib.wanted_menu_action(96, 46, 1))
        self.set_value('wantedStars', 2)
        self.assertEqual(self.calls(), [])
        self.lib.wanted_menu_tick()
        self.assertEqual(self.calls(), [(0x6fbbb20,), (0x6fb9f60, 0x1111, 0x2222, 2)])
        self.lib.fx_host_reset()
        self.lib.wanted_menu_tick()
        self.assertEqual(self.calls(), [])
        self.assertTrue(self.lib.wanted_menu_action(96, 46, 2))
        self.lib.wanted_menu_tick()
        self.assertIn((0x6fb9f60, 0x1111, 0x2222, 0), self.calls())
        self.set_value('wantedStars', 0)

    def test_wanted_cap_and_never_restore(self):
        self.lib.fx_host_reset()
        self.rule(0x6fbbb20, 6)
        self.rule(0x6fb9b40, 2)
        self.rule(0x6fbe9a0, 100)
        self.set_value('wantedMax', 4)
        self.lib.wanted_menu_tick()
        self.assertIn((0x6fbbf00, 99), self.calls())
        self.set_value('wantedNever', 1)
        self.lib.wanted_menu_tick()
        self.assertIn((0x6fbbea0, 0), self.calls())
        self.assertIn((0x6fb9f60, 0x1111, 0x2222, 0), self.calls())
        self.set_value('wantedNever', 0)
        self.lib.wanted_menu_tick()
        self.assertEqual(self.calls()[-2:], [(0x6fbe9a0, 4), (0x6fbbf00, 99)])
        self.set_value('wantedMax', 0)
        self.lib.wanted_menu_tick()
        self.assertEqual(self.calls()[-1], (0x6fbbea0, 6))

    def test_wanted_difficulty_and_unset(self):
        self.lib.fx_host_reset()
        self.set_value('wantedDifficulty', 2)
        self.lib.wanted_menu_tick()
        self.lib.wanted_menu_tick()
        self.set_value('wantedDifficulty', 0)
        self.lib.wanted_menu_tick()
        self.assertEqual(self.calls(), [(0x6fbee40, 0x1111, 0x2222, 0x3e800000),
                                        (0x6fbf2c0, 0x1111, 0x2222)])

    def test_wanted_ignore_restores_original_ped_on_switch_and_disable(self):
        class Ped(C.Structure):
            _fields_ = [('slot', C.c_uint64 * 2)]

        ped = Ped.in_dll(self.lib, 'fx_host_player')
        self.addCleanup(lambda: setattr(ped, 'slot', (C.c_uint64 * 2)(0x1111, 0x2222)))
        self.lib.fx_host_reset()
        self.set_value('wantedIgnore', 1)
        self.lib.wanted_menu_tick()
        ped.slot[:] = (0x3333, 0x4444)
        self.lib.wanted_menu_tick()
        self.set_value('wantedIgnore', 0)
        self.lib.wanted_menu_tick()
        self.assertEqual(self.calls(), [(0x6fba9d0, 0x1111, 0x2222, 1),
                                        (0x6fba9d0, 0x1111, 0x2222, 0),
                                        (0x6fba9d0, 0x3333, 0x4444, 1),
                                        (0x6fba9d0, 0x3333, 0x4444, 0)])

    def test_wanted_freeze_and_status(self):
        self.lib.fx_host_reset()
        self.rule(0x6fb9b40, 3)
        self.set_value('wantedFreeze', 1)
        self.lib.wanted_menu_tick()
        self.assertEqual(self.calls(), [(0x6fb9b40, 0x1111, 0x2222)])
        self.lib.fx_host_reset()
        self.rule(0x6fb9b40, 1)
        self.rule(0x6fbbb20, 6)
        self.rule(0x6fbe9a0, 100)
        self.lib.wanted_menu_tick()
        self.assertIn((0x6fb9f60, 0x1111, 0x2222, 3), self.calls())
        self.set_value('wantedFreeze', 0)
        self.lib.wanted_menu_set_visible(1)
        self.rule(0x6fbb1d0, 1)
        self.rule(0x6fc2550, 1)
        self.lib.wanted_menu_tick()
        item = Item()
        self.assertTrue(self.lib.wanted_menu_item(96, 1, C.byref(item), None))
        self.assertIn(b'1 of 6 stars', item.text)
        self.assertTrue(self.lib.wanted_menu_item(96, 2, C.byref(item), None))
        self.assertEqual(item.text, b'Chasing you')
        self.lib.wanted_menu_set_visible(0)

    def test_stats_max_all_both_characters(self):
        self.lib.fx_host_reset()
        self.assertFalse(self.lib.stats_menu_action(96, 44, 1))
        self.assertTrue(self.lib.stats_menu_action(97, 44, 1))
        self.assertEqual(self.calls(), [])
        self.lib.stats_menu_tick()
        self.assertEqual(len(self.calls()), 16)
        self.assertEqual([c for c in self.calls() if c[0] == 0x6ee56a0],
                         [(0x6ee56a0, 0x2fe5af54, stat + base, 100) for stat in range(4) for base in (0, 30)])
        self.assertEqual(self.stat_keys(), [([namespace, stat, 0xb3634b85, 0xffffffff], 100)
                                          for stat in (0x9dcaff51, 0xbce54899, 0x5370ce85, 0x3fcf821a)
                                          for namespace in (0xe118b47e, 0x87f41b44)])
        self.lib.fx_host_reset()
        self.assertTrue(self.lib.stats_menu_action(97, 44, 9))
        self.lib.stats_menu_tick()
        self.assertEqual(self.calls()[0], (0x6ee56a0, 0x257e5bac, 0, 100))
        self.assertTrue(all(k[2] == 0x25350e5c for k, _ in self.stat_keys()))
        self.assertEqual(C.c_int32.in_dll(self.lib, 'g_statsJasonFocus').value, 100)

    def test_stats_profile_transition_and_readbacks(self):
        self.lib.fx_host_reset()
        self.rule(0x70b1750, 5)
        self.rule(0x70b1a90, 3)
        self.rule(0x70ae7b0, 0x42920000)  # 73.f
        self.rule(0x6ee5550, 50)
        self.lib.stats_menu_set_visible(1)
        self.lib.stats_menu_tick()
        self.assertIn((0x70ae7b0, 0), self.calls())
        self.assertIn((0x6ee5550, 0x257e5bac, 3), self.calls())
        self.assertEqual(C.c_int32.in_dll(self.lib, 'g_statsRelation').value, 2)
        self.assertEqual(C.c_int32.in_dll(self.lib, 'g_statsPoints').value, 73)
        self.assertEqual(C.c_int32.in_dll(self.lib, 'g_statsLuciaProfile').value, 2)
        self.set_value('statsLuciaProfile', 0)
        self.lib.fx_host_reset()
        self.rule(0x70b1750, 5)
        self.rule(0x70b1a90, 3)
        self.lib.stats_menu_tick()
        self.assertEqual(self.calls(), [(0x70b1750, 0x2fe5af54), (0x70b1a90, 0x2fe5af54),
                                        (0x70b1af0, 0x2fe5af54, 0),
                                        (0x70afe00, 0x2fe5af54, 0xa03e7082, 0, 0)])
        self.lib.stats_menu_set_visible(0)
        self.lib.fx_host_reset()
        self.assertTrue(self.lib.stats_menu_action(97, 44, 2))
        self.lib.stats_menu_tick()

    def test_stats_slider_and_reset_profile(self):
        self.lib.fx_host_reset()
        self.set_value('statsLuciaMelee', 70)
        self.lib.stats_menu_tick()
        self.assertEqual(self.calls()[:2], [(0x6ee56a0, 0x2fe5af54, 2, 70), (0x6ee56a0, 0x2fe5af54, 32, 70)])
        self.assertEqual(len(self.calls()), 4)
        self.lib.fx_host_reset()
        for arg, key in [(2, 0x2fe5af54), (10, 0x257e5bac)]:
            self.assertTrue(self.lib.stats_menu_action(97, 44, arg))
            self.lib.stats_menu_tick()
            self.assertEqual(self.calls()[-2:], [(0x70b1af0, key, 0), (0x70add50, key, 0xc1c80000)])
        self.lib.fx_host_reset()
        self.assertTrue(self.lib.stats_menu_action(97, 42, 4))
        self.lib.stats_menu_tick()
        self.assertEqual(self.calls(), [])
        self.assertEqual(C.c_int.in_dll(self.lib, 'fx_host_fail').value, 1)

    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.fixture = json.loads((ROOT / 'tests/wanted_stats_rows.json').read_text())
        out = Path(tmp.name) / 'wanted_stats.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-Isrc',
                        'tests/wanted_stats_host.c', 'src/wanted_menu.c', 'src/stats_menu.c',
                        'src/wanted_effects.c', 'src/stats_effects.c', 'src/tables/menu_wanted.c',
                        'src/tables/menu_stats.c', '-o', str(out)], cwd=ROOT, check=True)
        cls.lib = C.CDLL(str(out))

    def test_00_reference_rows_and_elf_metadata(self):
        for area, page in [('wanted', 96), ('stats', 97)]:
            spec = self.fixture[area]
            page_fn = getattr(self.lib, area + '_menu_page')
            title = getattr(self.lib, area + '_menu_title')
            title.restype = C.c_char_p
            count = getattr(self.lib, area + '_menu_count')
            get = getattr(self.lib, area + '_menu_item')
            self.assertEqual(page_fn(page), 1)
            self.assertEqual(page_fn(193 - page), 0)
            self.assertEqual(title(page).decode(), spec['title'])
            self.assertEqual(count(page), len(spec['rows']))
            self.assertEqual(count(193 - page), 0)
            self.assertFalse(get(page, -1, C.byref(Item()), None))
            self.assertFalse(get(page, count(page), C.byref(Item()), None))
            for i, row in enumerate(spec['rows']):
                with self.subTest(area=area, index=i):
                    item = Item()
                    self.assertTrue(get(page, i, C.byref(item), None))
                    self.assertEqual((item.type, item.action, item.arg, item.label.decode()),
                                     (row['type'], row['action'], row['arg'], row['label']))
                    self.assertEqual((item.page, item.flags, item.min, item.max, item.step),
                                     (0, row['flags'], row['min'], row['max'], row['step']))
                    self.assertEqual(bool(item.value), 'initial' in row)
                    if item.value:
                        self.assertEqual(item.value[0], row['initial'])
                    self.assertEqual(bool(item.names), row['choices'] is not None)
                    if item.names:
                        self.assertEqual([item.names[j].decode() for j in range(item.max + 1)], row['choices'])
                    self.assertEqual(item.text.decode() if item.text else None, row['text'])
