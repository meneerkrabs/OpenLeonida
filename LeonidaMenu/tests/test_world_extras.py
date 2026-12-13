"""Compile the actual World Extras rows and effects against the host fx seam."""
import ctypes as C
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

MENU = Path(__file__).resolve().parents[1]
AREAS = Path.home() / '.hermes/cache/scratch/v06-areas'
PAGES = {'ipl': {219:113, 253:114}, 'particles': {84:115, 156:116},
         'gamemods': {228:117, 105:118, 198:119}}


class Item(C.Structure):
    _fields_ = [('type', C.c_uint8), ('page', C.c_uint8), ('action', C.c_uint8),
                ('flags', C.c_uint8), ('arg', C.c_int32), ('label', C.c_char_p),
                ('value', C.POINTER(C.c_int32)), ('min', C.c_int32), ('max', C.c_int32),
                ('step', C.c_int32), ('reserved', C.c_uint32),
                ('names', C.POINTER(C.c_char_p)), ('text', C.c_char_p)]


class Call(C.Structure):
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


class WorldExtras(unittest.TestCase):
    def set(self, name, value):
        C.c_int.in_dll(self.lib, name).value = value

    def calls(self):
        count = C.c_int.in_dll(self.lib, 'fx_host_count').value
        return [(c.handler, list(c.args)[:c.slots]) for c in
                (Call*256).in_dll(self.lib, 'fx_host_calls')[:count]]

    def rule(self, handler, *output):
        count = C.c_int.in_dll(self.lib, 'fx_host_rules')
        (C.c_uint64*16).in_dll(self.lib, 'fx_host_rule_handler')[count.value] = handler
        slots = ((C.c_uint64*4)*16).in_dll(self.lib, 'fx_host_rule_result')[count.value]
        slots[:] = [*output, *([0]*(4-len(output)))]
        count.value += 1

    def test_particles_bank_request_then_one_shot(self):
        self.lib.fx_host_reset()
        act = self.lib.particles_effects_action
        self.set('gParticlesOneShotFx', 3)
        self.set('gParticlesOneShotOn', 4)
        self.set('gParticlesFxScale', 15)
        try:
            self.assertFalse(act(115, 58, 1281))
            self.assertEqual(self.calls(), [(0x70d25f0,[0xa2d6e714]), (0x70d2140,[0xa2d6e714])])
            self.lib.fx_host_reset()
            self.rule(0x70d25f0, 1)
            self.assertTrue(act(115, 58, 1281))
            self.assertEqual(self.calls(), [(0x70d25f0,[0xa2d6e714]), (0x6f4f880,[0xa2d6e714]),
                (0x6f50fe0,[0xa2657aa3,0x1111,0x2222,2**64-1,0,0,0,0,0x3fc00000,0,0,0])])
        finally:
            self.set('gParticlesOneShotFx', 0)
            self.set('gParticlesOneShotOn', 0)
            self.set('gParticlesFxScale', 10)

    def test_particles_vehicle_bone_and_guard(self):
        self.lib.fx_host_reset()
        act = self.lib.particles_effects_action
        self.set('gParticlesOneShotTarget', 2)
        try:
            self.set('world_extras_test_context', 0)
            self.assertFalse(act(115, 58, 1281))
            self.assertEqual(self.calls(), [])
            self.set('world_extras_test_context', 1)
            self.assertFalse(act(115, 58, 1281))
            self.assertEqual(self.calls(), [(0x6eeeb50, [0x1111, 0x2222, 0])])
            self.lib.fx_host_reset()
            self.rule(0x6eeeb50, 0x1234, 0x4321)
            self.rule(0x6f69dd0, 5)
            self.rule(0x70d25f0, 1)
            self.assertTrue(act(115, 58, 1281))
            self.assertEqual(self.calls()[1], (0x6f69dd0, [0x1234,0x4321,0x34c53e77]))
            self.assertEqual(self.calls()[-1], (0x6f50fe0,[0x9ba6bac9,0x1234,0x4321,5,0,0,0,0,0x3f800000,0,0,0]))
        finally:
            self.set('gParticlesOneShotTarget', 0)
            self.set('world_extras_test_context', 1)

    def test_particles_place_colour_and_remove_tracked_handles(self):
        self.lib.fx_host_reset()
        self.lib.world_extras_test_transform()
        self.rule(0x70d25f0, 1)
        self.rule(0x6f4f030, 42)
        self.set('gParticlesPlaceLoopedFxHere', 3)
        self.set('gParticlesLoopColour', 1)
        act = self.lib.particles_effects_action
        import struct
        def f(value):
            return int.from_bytes(struct.pack('<f', value), 'little')
        try:
            self.assertTrue(act(116, 58, 1288))
            self.assertEqual(self.calls(), [(0x70d25f0,[0xb7b61ed2]), (0x6f4f880,[0xb7b61ed2]),
                (0x6f4f030,[0x0d2b8d34,f(40.5)|(f(-44.0)<<32),f(29.05),0,0,f(1.0),0,0,0]),
                (0x6f4f140,[42,f(1.0),f(25/255),f(25/255)])])
            self.assertTrue(act(116, 58, 1289))
            self.assertEqual(self.calls()[-1], (0x6f4e940,[42]))
            self.lib.fx_host_reset()
            self.assertTrue(act(116, 58, 1289))
            self.assertEqual(self.calls(), [])
        finally:
            self.set('gParticlesPlaceLoopedFxHere', 0)
            self.set('gParticlesLoopColour', 0)

    @classmethod
    def setUpClass(cls):
        dst = tempfile.TemporaryDirectory()
        cls.addClassCleanup(dst.cleanup)
        lib = Path(dst.name) / 'extras.so'
        sources = [MENU / 'src' / filename for slug in PAGES for filename in
                   (f'{slug}_menu.c', f'{slug}_effects.c', f'tables/menu_{slug}.c')]
        if sys.platform == 'darwin':
            # Keep the production ELF .table.* sections; strip only section names
            # from throwaway Mach-O test inputs, as in the other table tests.
            for i, source in enumerate(sources):
                if source.parent.name != 'tables':
                    continue
                import re
                tmp = Path(dst.name) / source.name
                tmp.write_text(re.sub(r'section\("\.table\.\w+"\), ', '', source.read_text()))
                sources[i] = tmp
        subprocess.run(['cc', '-shared', '-fPIC', '-std=c17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(MENU/'src'), '-o', str(lib), *map(str, sources),
                        str(MENU/'tests/fx_host_stub.c'), str(MENU/'tests/world_extras_fx_stub.c')], check=True)
        cls.lib = C.CDLL(str(lib))
        cls.fixture = json.loads((MENU/'tests/world_extras_v06.json').read_text())

    def item(self, slug, page, index):
        get = getattr(self.lib, f'{slug}_menu_item')
        get.argtypes = [C.c_int32, C.c_int32, C.POINTER(Item), C.c_char_p]
        row = Item()
        self.assertEqual(get(page, index, C.byref(row), None), 1)
        return row

    def test_all_rows_metadata_and_order(self):
        for slug, pages in self.fixture.items():
            count = getattr(self.lib, f'{slug}_menu_count')
            for page, rows in pages.items():
                page = int(page)
                self.assertEqual(count(page), len(rows))
                for i, expected in enumerate(rows):
                    row = self.item(slug, page, i)
                    with self.subTest(slug=slug, page=page, i=i):
                        self.assertEqual([row.type, row.action, row.arg, row.label.decode()], expected['row'])
                        self.assertEqual(row.page, expected.get('target', 0))
                        self.assertEqual([row.flags, row.min, row.max, row.step], expected.get('range', [0]*4))
                        if row.type in (2, 3, 4):
                            self.assertEqual(row.value[0], expected.get('initial', 0))
                        if row.type == 4:
                            self.assertEqual([row.names[j].decode() for j in range(row.max+1)], expected['names'])

    def test_static_rows_against_original_area_json(self):
        for slug, mapping in PAGES.items():
            p = AREAS / f'{slug}.json'
            if not p.exists():
                self.skipTest('Original area JSON is not installed; bundled fixture still checked')
            indices = {}
            for source in json.loads(p.read_text()):
                page = mapping[source['page']]
                i = indices.get(page, 0)
                row = self.item(slug, page, i)
                self.assertEqual([row.type, row.action, row.arg, row.label.decode()],
                                 [source[k] for k in ('type', 'action', 'arg', 'label')])
                indices[page] = i+1

    def test_page_and_bounds(self):
        for slug, pages in self.fixture.items():
            has = getattr(self.lib, f'{slug}_menu_page')
            get = getattr(self.lib, f'{slug}_menu_item')
            title = getattr(self.lib, f'{slug}_menu_title')
            title.restype = C.c_char_p
            for page in range(-1, 257):
                self.assertEqual(bool(has(page)), str(page) in pages)
                if has(page):
                    self.assertTrue(title(page))
                    self.assertFalse(get(page, -1, C.byref(Item()), None))
                    self.assertFalse(get(page, len(pages[str(page)]), C.byref(Item()), None))
                    self.assertFalse(get(page, 0, None, None))

    def test_keyed_action_does_not_fall_through(self):
        pfx = self.lib.particles_menu_action
        pfx.restype = C.c_bool
        self.assertFalse(pfx(116, 58, 1281))
        self.assertFalse(pfx(115, 58, 1289))
        self.assertTrue(pfx(115, 58, 1281))
        self.lib.particles_menu_tick()
        ipl = self.lib.ipl_menu_action
        ipl.restype = C.c_bool
        self.assertFalse(ipl(114, 70, 0))
        self.assertTrue(ipl(113, 70, -1))
        self.lib.ipl_menu_tick()
        gm = self.lib.gamemods_menu_action
        gm.restype = C.c_bool
        self.assertFalse(gm(119, 63, 1))
        self.assertFalse(gm(118, 73, 1))
        self.assertTrue(gm(119, 73, 1))
        self.lib.gamemods_menu_tick()
