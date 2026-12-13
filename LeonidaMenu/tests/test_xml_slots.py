import ctypes as c
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
PAGES = {195: 185, 249: 186, 252: 187}

class MenuItem(c.Structure):
    _fields_ = [('type', c.c_uint8), ('page', c.c_uint8), ('action', c.c_uint8),
                ('flags', c.c_uint8), ('arg', c.c_int32), ('label', c.c_char_p),
                ('value', c.POINTER(c.c_int32)), ('min', c.c_int32), ('max', c.c_int32),
                ('step', c.c_int32), ('reserved', c.c_uint32), ('names', c.c_void_p),
                ('text', c.c_char_p)]

class Entity(c.Structure):
    _fields_ = [('slot', c.c_uint64 * 2)]

class Part(c.Structure):
    _fields_ = [('token', c.c_uint32), ('category', c.c_uint32)]

class Call(c.Structure):
    _fields_ = [('handler', c.c_uint64), ('slots', c.c_int), ('args', c.c_uint64 * 12)]

Lookup = c.CFUNCTYPE(c.c_uint32, c.c_uint32)

class XmlSlotsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        lib = Path(tmp.name) / 'slots.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                        '-D__attribute__(x)=', '-I', str(SRC), str(SRC / 'xml_slots_menu.c'),
                        str(SRC / 'tables/menu_xml_slots.c'), str(SRC / 'xml_slots_effects.c'),
                        str(SRC / 'community_garage.c'), str(SRC / 'community_outfit.c'),
                        str(HERE / 'fx_host_stub.c'), str(HERE / 'xml_slots_fs_stub.c'), '-o', str(lib)], check=True)
        cls.lib = c.CDLL(str(lib))
        cls.lib.xml_slots_take_spawn_model.restype = c.c_uint64
        cls.lib.xml_slots_apply_parts.argtypes = [Entity, c.POINTER(Part), c.c_uint, Lookup]
        cls.lib.xml_slots_stage_xml.argtypes = [c.c_int32, c.c_int32, c.c_char_p, c.c_size_t]
        cls.lib.xml_slots_test_reply.argtypes = [c.c_char_p, c.c_uint, c.c_uint, c.c_bool]
        cls.lib.xml_slots_menu_item.argtypes = [c.c_int32, c.c_int32, c.POINTER(MenuItem), c.c_void_p]
        cls.lib.xml_slots_menu_title.restype = c.c_char_p
        cls.lib.xml_slots_menu_action.restype = c.c_bool

    def item(self, page, index):
        item = MenuItem()
        self.assertEqual(self.lib.xml_slots_menu_item(page, index, c.byref(item), None), 1)
        return item

    def test_exact_v06_rows(self):
        fixture = json.loads((HERE / 'xml_slots_v06.json').read_text())
        self.assertEqual(len(fixture), 22)
        for original, page in PAGES.items():
            rows = [r for r in fixture if r['page'] == original]
            self.assertEqual(self.lib.xml_slots_menu_page(page), 1)
            self.assertEqual(self.lib.xml_slots_menu_count(page), len(rows))
            for i, row in enumerate(rows):
                with self.subTest(page=original, row=i):
                    got = self.item(page, i)
                    self.assertEqual((got.type, got.action, got.arg, got.label.decode()),
                                     (row['type'], row['action'], row['arg'], row['label']))
            for i in [-1, len(rows)]:
                self.assertEqual(self.lib.xml_slots_menu_item(page, i, c.byref(MenuItem()), None), 0)

    def test_links_and_slider_abi(self):
        self.assertEqual([self.item(185, i).page for i in range(6)], [47, 52, 51, 50, 188, 189])
        self.assertEqual(self.item(187, 0).page, 20)
        for page, index, hi in [(186, 0, 10), (187, 2, 20)]:
            item = self.item(page, index)
            self.assertEqual((item.min, item.max, item.step, item.value[0]), (1, hi, 1, 1))
        self.assertNotEqual(c.addressof(self.item(186, 0).value.contents), c.addressof(self.item(187, 2).value.contents))
        self.assertEqual(self.lib.xml_slots_menu_page(190), 0)

    def test_requests_keep_slot_and_scope(self):
        req = c.c_uint32.in_dll(self.lib, 'g_xmlSlotsReq')
        slot = c.c_int32.in_dll(self.lib, 'g_xmlSlotsReqSlot')
        page = c.c_int32.in_dll(self.lib, 'g_xmlSlotsReqPage')
        start = req.value
        setting = self.item(186, 0).value
        setting[0] = 9
        try:
            self.assertFalse(self.lib.xml_slots_menu_action(187, 51, 3))
            self.assertFalse(self.lib.xml_slots_menu_action(186, 51, 5))
            self.assertTrue(self.lib.xml_slots_menu_action(186, 51, 2))
            self.assertEqual((req.value, page.value, slot.value), (start + 1, 186, 9))
            setting[0] = 11
            self.assertFalse(self.lib.xml_slots_menu_action(186, 51, 3))
            self.assertEqual(req.value, start + 1)
        finally:
            setting[0] = 1

    def test_stock_spawn_reads_two_chunks_and_preserves_full_hash(self):
        lib = self.lib
        lib.fx_host_reset()
        xml = b'<Vehicle version="1" model="0x813B4B530E463889"/>'
        setting = self.item(186, 0).value
        setting[0] = 10
        try:
            self.assertTrue(lib.xml_slots_menu_action(186, 51, 3))
            setting[0] = 1  # queued slot is captured at press time
            lib.xml_slots_menu_tick()
            self.assertEqual((c.c_char * 128).in_dll(lib, 'xml_slots_test_path').value,
                             b'/data/leonida/xml/garage/recovered-garage-slot-10.xml')
            lib.xml_slots_test_reply(xml[:12], 12, len(xml), True)
            self.assertEqual(lib.xml_slots_take_spawn_model(), 0)
            lib.xml_slots_menu_tick()
            self.assertEqual(c.c_uint.in_dll(lib, 'xml_slots_test_offset').value, 12)
            lib.xml_slots_test_reply(xml[12:], len(xml) - 12, len(xml), True)
            self.assertEqual(lib.xml_slots_take_spawn_model(), 0x813B4B530E463889)
            self.assertEqual(lib.xml_slots_take_spawn_model(), 0)
            self.assertEqual(c.c_int.in_dll(lib, 'fx_host_count').value, 0)
        finally:
            setting[0] = 1

    def test_clear_session_and_fail_closed_on_preset_parts(self):
        lib = self.lib
        lib.fx_host_reset()
        custom = b'<Vehicle model="1"><Part hash="0xFEECF001"/></Vehicle>'
        setting = self.item(186, 0).value
        setting[0] = 8
        try:
            self.assertEqual(lib.xml_slots_stage_xml(186, 8, custom, len(custom)), 1)
            self.assertEqual(lib.xml_slots_stage_xml(186, 8, b'x', 1), 0)
            self.assertTrue(lib.xml_slots_menu_action(186, 51, 3))
            lib.xml_slots_menu_tick()
            self.assertEqual(lib.xml_slots_take_spawn_model(), 0)
            self.assertIn(b'look restoration unavailable', self.item(186, 1).text)
            self.assertTrue(lib.xml_slots_menu_action(186, 51, 4))
            lib.xml_slots_menu_tick()
            self.assertEqual(self.item(186, 1).text, b'Cleared for this session')
            self.assertEqual(c.c_int.in_dll(lib, 'fx_host_ok').value, 1)
            self.assertTrue(lib.xml_slots_menu_action(186, 51, 3))
            lib.xml_slots_menu_tick()
            self.assertEqual(c.c_int.in_dll(lib, 'fx_host_fail').value, 1)
            self.assertEqual(lib.xml_slots_take_spawn_model(), 0)
        finally:
            setting[0] = 1

    def test_registered_mod_diff_uses_two_entity_lanes_and_preserves_categories(self):
        lib = self.lib
        lib.fx_host_reset()
        xml = b'<Vehicle model="12"><Part hash="3"/><Part hash="4"/><Part hash="99"/><Part hash="3"/></Vehicle>'
        setting = self.item(186, 0).value
        setting[0] = 7
        try:
            self.assertEqual(lib.xml_slots_stage_xml(186, 7, xml, len(xml)), 1)
            self.assertTrue(lib.xml_slots_menu_action(186, 51, 3))
            lib.xml_slots_menu_tick()
            self.assertEqual(lib.xml_slots_take_spawn_model(), 12)
            current = (Part * 3)(Part(4, 8), Part(5, 9), Part(6, 0x8c570222))
            lookup = Lookup(lambda token: {3: 7, 4: 8}.get(token, 0))
            car = Entity((0x111, 0x222))
            self.assertEqual(lib.xml_slots_apply_parts(car, current, len(current), lookup), 1)
            calls = (Call * 256).in_dll(lib, 'fx_host_calls')
            count = c.c_int.in_dll(lib, 'fx_host_count').value
            self.assertEqual([(x.handler, x.slots, list(x.args[:3])) for x in calls[:count]],
                             [(0x71a0790, 3, [0x111, 0x222, 5]), (0x7193a60, 3, [0x111, 0x222, 3])])
        finally:
            setting[0] = 1

    def test_outfit_xml_checked_without_applying(self):
        lib = self.lib
        lib.fx_host_reset()
        xml = b'<Outfit model="1" base="2"><Item hash="3" variant="4"/></Outfit>'
        self.assertEqual(lib.xml_slots_stage_xml(187, 1, xml, len(xml)), 1)
        self.assertEqual(self.item(187, 3).text, b'Outfit XML checked; apply unavailable')
        self.assertTrue(lib.xml_slots_menu_action(187, 52, 30))
        self.assertEqual(c.c_int.in_dll(lib, 'fx_host_count').value, 0)
