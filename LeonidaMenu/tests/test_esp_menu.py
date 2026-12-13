import ctypes as C
import json
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class Item(C.Structure):
    _fields_ = [('type', C.c_uint8), ('page', C.c_uint8), ('action', C.c_uint8),
                ('flags', C.c_uint8), ('arg', C.c_int32), ('label', C.c_char_p),
                ('value', C.POINTER(C.c_int32)), ('min', C.c_int32), ('max', C.c_int32),
                ('step', C.c_int32), ('reserved', C.c_int32),
                ('names', C.POINTER(C.c_char_p)), ('text', C.c_char_p)]


class Call(C.Structure):
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


class TestEspMenu(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory(dir=HERE.parent)
        cls.addClassCleanup(temp.cleanup)
        work = Path(temp.name)
        lib = work / 'esp.so'
        pages = (SRC / 'tables/menu_pages.c').read_text()
        legacy = work / 'legacy.c'
        # Compile the actual existing rows, omitting unrelated areas and ELF sections.
        rows = []
        for name in ('kEspCol', 'kEsp', 'kMisc', 'kPostFx'):
            match = re.search(r'^const [^\n]*\b' + name + r'\[.*?^};', pages, re.M | re.S)
            if match is None:
                raise AssertionError(f'Legacy table missing: {name}')
            rows.append(match.group(0))
        legacy.write_text('#include "tables.h"\n#include "globals.h"\n#include "esp_menu.h"\n#include "patches_menu.h"\n#include "viceonline_menu.h"\n' +
                          '\n'.join(re.sub(r'__attribute__\(\(section\([^)]*\), used\)\)', '', row)
                                    for row in rows) +
                          '\nint esp_host_route(int page) { return esp_menu_route(page); }\n')
        table = work / 'menu_esp.c'
        table.write_text(re.sub(r'section\("\.table\." #n\), ', '',
                                (SRC / 'tables/menu_esp.c').read_text()))
        subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(SRC), '-o', str(lib), *map(str, [SRC / 'esp_menu.c',
                        SRC / 'esp_effects.c', table, legacy, SRC / 'globals.c', HERE / 'fx_host_stub.c'])], check=True)
        cls.dll = C.CDLL(str(lib))
        cls.dll.esp_menu_count.argtypes = [C.c_int32]
        cls.dll.esp_menu_item.argtypes = [C.c_int32, C.c_int32, C.POINTER(Item), C.c_void_p]
        cls.dll.esp_menu_action.argtypes = [C.c_int32, C.c_uint8, C.c_int32]
        cls.dll.esp_effects_action.argtypes = cls.dll.esp_menu_action.argtypes
        cls.dll.esp_menu_title.argtypes = [C.c_int32]
        cls.dll.esp_menu_title.restype = C.c_char_p
        cls.dll.esp_snap_y.argtypes = []
        cls.dll.esp_snap_y.restype = C.c_float

    def value(self, name):
        return C.c_int32.in_dll(self.dll, name)

    def row(self, page, index):
        if page == 34:
            return (Item * 9).in_dll(self.dll, 'kPostFx')[index]
        item = Item()
        self.assertEqual(self.dll.esp_menu_item(page, index, C.byref(item), None), 1)
        return item

    def test_all_rows_against_input_json(self):
        source = json.loads((HERE / 'esp_rows_v06.json').read_text())
        self.assertEqual(len(source), 46)
        for old, new in ((28, 165), (33, 166), (34, 34)):
            rows = [r for r in source if r['page'] == old]
            if old != 34:
                self.assertEqual(self.dll.esp_menu_count(new), len(rows))
            for i, r in enumerate(rows):
                with self.subTest(page=old, row=i):
                    item = self.row(new, i)
                    self.assertEqual((item.type, item.action, item.arg, item.label.decode()),
                                     (r['type'], r['action'], r['arg'], r['label']))

    def test_navigation_and_existing_rows(self):
        old = (Item * 19).in_dll(self.dll, 'kEsp')
        for i, j in enumerate((0, 5, 6, 8, 9, 10, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 30, 31, 32)):
            new = self.row(165, j)
            self.assertEqual(C.cast(new.value, C.c_void_p).value, C.cast(old[i].value, C.c_void_p).value)
            self.assertEqual((new.flags, new.min, new.max, new.step),
                             (old[i].flags, old[i].min, old[i].max, old[i].step))
        self.assertEqual(self.dll.esp_host_route(28), 165)
        self.assertEqual(self.dll.esp_host_route(33), 166)
        self.assertEqual(self.dll.esp_host_route(34), 34)
        self.assertEqual(self.row(166, 3).page, 165)
        # Misc links: View & Camera, Screen Effects and Effects Menu now go to the camera module (98, 100, 101);
        # VI-Patches, Mission Replay and Overlay to the patches module; ESP and ViceOnline stay on their own pages.
        self.assertEqual([self.row(166, i).page for i in (0, 1, 2)], [98, 100, 101])
        self.assertEqual([self.row(166, i).page for i in (5, 6, 7)], [104, 106, 105])
        for i in (3, 4):
            target = self.row(166, i).page
            self.assertIn(target, range(165, 171))
            self.assertGreater(self.dll.esp_menu_count(target), 0)
        self.assertEqual(self.row(167, 0).page, 34)
        self.assertEqual([self.row(34, i).page for i in (1, 2, 3)], [35, 35, 35])
        self.assertEqual(self.dll.esp_menu_item(165, 33, C.byref(Item()), None), 0)
        self.assertEqual(self.dll.esp_menu_item(165, -1, C.byref(Item()), None), 0)
        self.assertEqual(self.dll.esp_menu_count(171), 0)
        self.assertFalse(self.dll.esp_menu_action(166, 0, 0))
        self.assertFalse(self.dll.esp_effects_action(34, 24, 0))  # existing dispatch owns this

    def test_snap_origin(self):
        row = self.row(165, 7)
        self.assertEqual((row.min, row.max, row.step), (0, 2, 0))
        self.assertEqual([row.names[i] for i in range(3)], [b'Top', b'Centre', b'Bottom'])
        orig = row.value[0]
        try:
            for i, expected in ((0, -0.04), (1, 0.5), (2, 1.04), (3, -0.04)):
                row.value[0] = i
                self.assertAlmostEqual(self.dll.esp_snap_y(), expected, places=5)
        finally:
            row.value[0] = orig

    def test_limit(self):
        row = self.row(165, 29)
        self.assertEqual((row.min, row.max, row.step, row.value[0]), (1, 16, 1, 10))
        for given, expected in ((0, 1), (-1, 1), (1, 1), (10, 10), (16, 16), (40, 16)):
            row.value[0] = given
            self.assertEqual(self.dll.esp_npc_limit(), expected)
        row.value[0] = 10

    def test_menu_time_native_and_restore(self):
        row = self.row(166, 8)
        self.assertEqual([row.names[i] for i in range(2)], [b'Off', b'Slow motion'])
        count = self.value('fx_host_count')
        frm = self.value('g_frame')
        calls = (Call * 256).in_dll(self.dll, 'fx_host_calls')
        self.dll.fx_host_reset()
        row.value[0] = 1
        self.value('g_open').value = 1
        self.value('g_ui_active').value = 1
        self.dll.esp_menu_tick()
        self.assertEqual(count.value, 0)
        self.value('g_ui_active').value = 0
        frm.value = 1
        self.dll.esp_menu_tick()
        self.dll.esp_menu_tick()
        self.assertEqual(count.value, 1)
        frm.value = 30
        self.dll.esp_menu_tick()
        self.value('g_open').value = 0
        self.dll.esp_menu_tick()
        self.dll.esp_menu_tick()
        self.assertEqual(count.value, 3)
        for i, value in enumerate((0x3e800000, 0x3e800000, 0x3f800000)):
            self.assertEqual((calls[i].handler, calls[i].slots, calls[i].args[0]), (0x6fc4840, 1, value))
        row.value[0] = 0
