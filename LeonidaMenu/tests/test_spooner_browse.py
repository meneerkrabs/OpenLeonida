"""Spooner browser, owned database and trailer ABI (no game or console)."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

MENU = Path(__file__).resolve().parents[1]
ROOT = MENU.parent


class SpoonerBrowse(unittest.TestCase):
    def test_browser_database_trailer(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            exe = tmp / 'test'
            fixture = tmp / 'fixture.inc'
            fixture.write_text('static const CatalogCategory kCategories[] = {{"Fixture", 0, 1}};\n'
                               'static const CatalogObject kObjects[] = {{UINT64_C(0xfedcba9876543210), "Fixture prop"}};\n')
            flags = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-Isrc']
            sources = ['tests/spooner_browse_worker.c', 'src/spooner_browser.c',
                       'src/spooner_effects.c', 'src/spooner_trailer.c', 'src/tables/decoded.c']
            for extra in ([], [f'-DSPOONER_CATALOG_INCLUDE="{fixture}"']):
                subprocess.run(flags + extra + sources + ['-o', str(exe)], cwd=MENU, check=True)
                subprocess.run([exe], check=True, timeout=5)

    def test_loose_spawn_creator_position_and_finish(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'loose'
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Isrc',
                            'tests/spooner_loose_worker.c', 'tests/fx_host_stub.c', 'src/map_xml.c',
                            'src/map_loader.c', 'src/mcp_map.c', 'src/spooner_spawn.c', '-lm', '-o', str(exe)],
                           cwd=MENU, check=True)
            subprocess.run([exe], cwd=tmp, check=True, timeout=5)

    def test_catalog_import_validates_offsets(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            source = tmp / 'spawn.bin'
            dest = tmp / 'out.inc'
            header = struct.pack('<8I', 0x3150534c, 1, 0, 1, 64, 1, 96, 48).ljust(64, b'\0')
            cat = struct.pack('<II24s', 0, 1, b'Example')
            prop = struct.pack('<Q40s', 0xfedcba9876543210, b'prop_am_fixture')
            cmd = [sys.executable, str(ROOT / 'tools/import_spooner_catalog.py'), str(source), str(dest)]
            source.write_bytes(header + cat + prop)
            subprocess.run(cmd, check=True, capture_output=True)
            output = dest.read_text()
            self.assertIn('{"Example", 0, 1}', output)
            self.assertIn('{UINT64_C(0xfedcba9876543210), "fixture"}', output)
            for bad in (header[:63], header + cat + prop[:-1], header + struct.pack('<II24s', 1, 1, b'Example') + prop):
                source.write_bytes(bad)
                self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
                self.assertEqual(dest.read_text(), output)
