import ctypes as C
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class Item(C.Structure):
    _fields_ = [('type', C.c_uint8), ('page', C.c_uint8), ('action', C.c_uint8),
                ('flags', C.c_uint8), ('arg', C.c_int32), ('label', C.c_char_p),
                ('value', C.POINTER(C.c_int32)), ('min', C.c_int32), ('max', C.c_int32),
                ('step', C.c_int32), ('reserved', C.c_uint32),
                ('names', C.POINTER(C.c_char_p)), ('text', C.c_char_p)]


class Call(C.Structure):
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


class Camera(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        lib = Path(tmp.name) / 'camera.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                        '-D__attribute__(x)=', '-I', str(SRC), '-o', str(lib), str(HERE / 'camera_host.c'),
                        str(HERE / 'fx_host_stub.c'), str(SRC / 'camera_menu.c'),
                        str(SRC / 'camera_effects.c'), str(SRC / 'tables/menu_camera.c')], check=True)
        cls.lib = C.CDLL(str(lib))
        cls.lib.camera_menu_item.argtypes = [C.c_int32, C.c_int32, C.POINTER(Item), C.c_char_p]
        cls.lib.camera_menu_action.argtypes = [C.c_int32, C.c_uint8, C.c_int32]
        cls.lib.camera_menu_action.restype = C.c_bool
        cls.lib.fx_float.argtypes = [C.c_float]
        cls.lib.fx_float.restype = C.c_uint64
        cls.lib.fx_xy.argtypes = [C.c_float, C.c_float]
        cls.lib.fx_xy.restype = C.c_uint64
        cls.calls = (Call * 256).in_dll(cls.lib, 'fx_host_calls')
        cls.handlers = (C.c_uint64 * 16).in_dll(cls.lib, 'fx_host_rule_handler')
        cls.results = ((C.c_uint64 * 4) * 16).in_dll(cls.lib, 'fx_host_rule_result')

    def state(self, name):
        return C.c_int32.in_dll(self.lib, name)

    def rule(self, handler, value):
        count = self.state('fx_host_rules')
        i = count.value
        self.handlers[i] = handler
        self.results[i][:] = [value, 0, 0, 0]
        count.value += 1

    def tick(self):
        self.state('fx_host_count').value = 0
        self.lib.camera_menu_tick()
        return [(c.handler, tuple(c.args[:c.slots])) for c in self.calls[:self.state('fx_host_count').value]]

    def item(self, page, row):
        item = Item()
        self.assertTrue(self.lib.camera_menu_item(page, row, C.byref(item), None))
        return item

    def test_00_rows(self):
        fixture = json.loads((HERE / 'camera-v06.json').read_text())
        self.assertEqual(len(fixture), 36)
        for old, new in [(96, 98), (83, 99), (97, 100), (226, 101)]:
            rows = [r for r in fixture if r['page'] == old]
            self.assertEqual(self.lib.camera_menu_count(new), len(rows))
            for i, r in enumerate(rows):
                it = self.item(new, i)
                self.assertEqual((it.type, it.action, it.arg, it.label.decode()),
                                 (r['type'], r['action'], r['arg'], r['label']))
                if 'min' in r:
                    self.assertEqual((it.min, it.max, it.step, it.flags, it.value[0]),
                                     (r['min'], r['max'], r['step'], r['flags'], r['start']))
                if 'choices' in r:
                    self.assertEqual([it.names[k].decode() for k in range(it.max + 1)], r['choices'])
                if 'target' in r:
                    self.assertEqual(it.page, r['target'])
            self.assertFalse(self.lib.camera_menu_item(new, -1, None, None))
            self.assertFalse(self.lib.camera_menu_item(new, len(rows), None, None))
        for page in [34, 97, 102, 103, 226]:
            self.assertFalse(self.lib.camera_menu_page(page))
        # Delegation: all four values are the identical live kPostFx pointers.
        post = (Item * 9).in_dll(self.lib, 'kPostFx')
        for i, k in enumerate([5, 7, 6, 8]):
            self.assertEqual(C.addressof(self.item(100, i).value.contents), C.addressof(post[k].value.contents))

    def test_10_grading(self):
        hashes = [0x21503bc7, 0x71e83fea, 0x344e6782, 0xd5765b94, 0x2ba93730,
                  0x0970d4e7, 0xd1f4b132, 0xcc6151cd, 0xf7945daf, 0x6fbf7afc,
                  0x70daf639, 0x266e317b, 0x82ae3e2f]
        f = self.lib.fx_float
        self.lib.fx_host_reset()
        self.assertEqual(self.tick(), [])
        for i, h in enumerate(hashes):
            it = self.item(101, i + 1)
            default = it.value[0]
            it.value[0] = 100
            expected = [(0x6f88760, (h,))]
            if default == it.min:
                expected += [(0x6f8acb0, (h, f(1)))]
            else:
                expected += [(0x6f8b510, (h, 0, 0)), (0x6f8b510, (h, 1, f(1)))]
            self.assertEqual(self.tick(), expected)
            self.assertEqual(self.tick(), [])
            self.assertFalse(self.lib.camera_menu_action(98, 69, 0))
            self.assertFalse(self.lib.camera_menu_action(101, 69, 1))
            self.assertTrue(self.lib.camera_menu_action(101, 69, 0))
            self.assertEqual(self.tick(), [(0x6f88a90, (h,))])
            self.assertEqual(it.value[0], default)

    def test_15_grading_negative_and_recovery(self):
        h = 0xd5765b94
        f = self.lib.fx_float
        self.lib.fx_host_reset()
        it = self.item(101, 4)
        it.value[0] = 25
        apply = [(0x6f88760, (h,)), (0x6f8b510, (h, 0, f(0.5))), (0x6f8b510, (h, 1, 0))]
        self.assertEqual(self.tick(), apply)
        for _ in range(29):
            self.assertEqual(self.tick(), [])
        self.assertEqual(self.tick(), [(0x6f8b430, (h,))] + apply)
        self.rule(0x6f8b430, 1)
        for _ in range(29):
            self.assertEqual(self.tick(), [])
        self.assertEqual(self.tick(), [(0x6f8b430, (h,))])
        it.value[0] = 50
        self.assertEqual(self.tick(), [(0x6f88a90, (h,))])

    def test_20_shake_night_and_requests(self):
        f = self.lib.fx_float
        self.lib.fx_host_reset()
        self.item(99, 7).value[0] = 1
        self.assertEqual(self.tick(), [(0x6f1c0a0, ()), (0x6f1a130, (0xec6aa82d, f(1)))])
        self.item(99, 8).value[0] = 20
        self.item(99, 7).value[0] = 2
        self.assertEqual(self.tick(), [(0x6f1cd30, (1,)), (0x6f1c0a0, ()), (0x6f1a130, (0x38208c89, f(2)))])
        self.item(99, 7).value[0] = 0
        self.assertEqual(self.tick(), [(0x6f1cd30, (1,))])
        for on, expected in [(1, 0x8655eac1), (0, 1)]:
            self.item(100, 4).value[0] = on
            self.assertEqual(self.tick(), [])
            self.assertEqual(self.state('g_fxReq').value & 0xffffffff, expected)
            self.state('g_fxReq').value = 0
            self.assertEqual(self.tick(), [])
            self.assertEqual(self.state('g_fxReq').value, 0)
        for page, row in [(98, 0), (98, 5), (98, 6), (99, 0), (99, 3), (100, 5)]:
            self.item(page, row).value[0] = 1
        self.assertTrue(self.lib.camera_menu_action(98, 59, 0))
        self.assertEqual(self.tick(), [])
        self.assertEqual(self.item(98, 0).value[0], 50)

    def test_30_scripted_camera(self):
        f = self.lib.fx_float
        self.lib.fx_host_reset()
        self.rule(0x6f1bc70, 7)
        self.rule(0x6f18ac0, 1)
        self.rule(0x6f19270, 1)
        self.rule(0x6fc4550, f(0.05))
        top = self.item(99, 1).value
        orbit = self.item(99, 4).value
        top[0] = 1
        calls = self.tick()
        self.assertEqual(calls[:5], [(0x6f1bc70, (0x19286a9, 0)), (0x6f18ac0, (7, 0)),
                         (0x6f1a190, (7, 0x1111, 0x2222, 0, f(20), 0)),
                         (0x6f19430, (7, f(-1.55), 0, 2, 0)), (0x6f18c30, (7, 1))])
        self.assertIn((0x6f1a040, (1, 0, 0, 1, 0, 0)), calls)
        self.item(99, 2).value[0] = 35
        self.assertIn((0x6f1a190, (7, 0x1111, 0x2222, 0, f(35), 0)), self.tick())
        orbit[0] = 1
        calls = self.tick()
        self.assertEqual(top[0], 0)
        self.assertIn((0x6f1a040, (0, 0, 0, 1, 0, 0)), calls)
        self.assertIn((0x6f18540, (7, 1)), calls)
        self.assertIn((0x6f19e00, (7, 0x1111, 0x2222, 0, f(0.5), 1)), calls)
        pos = [args for addr, args in calls if addr == 0x6f18860][-1]
        self.item(99, 5).value[0] = 15
        self.item(99, 6).value[0] = -30
        self.assertNotEqual(pos, [args for addr, args in self.tick() if addr == 0x6f18860][-1])
        orbit[0] = 0
        self.assertEqual(self.tick(), [(0x6f18ac0, (7, 0)), (0x6f1a040, (0, 0, 0, 1, 0, 0)), (0x6f18540, (7, 1))])
        # If a cutscene took over the rendering, release only our own handle.
        self.results[2][0] = 0
        orbit[0] = 1
        self.tick()
        for _ in range(10):
            self.tick()
        self.assertEqual(self.tick(), [(0x6f18ac0, (7, 0)), (0x6f19270, (7, 0)), (0x6f18540, (7, 1))])
        self.assertEqual(orbit[0], 0)
