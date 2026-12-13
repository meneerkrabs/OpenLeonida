"""Exercise the local export command using synthetic data, never user saves."""

import ctypes
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from xml.etree import ElementTree as ET

try:
    from . import legacy_garage
except ImportError:
    import legacy_garage


SCRIPT = Path(__file__).with_name('community_preset_export.py')


def legacy_blob():
    body = bytearray(legacy_garage.FILE_SIZE - legacy_garage.HEADER.size)
    start = legacy_garage.SLOT_SIZE * 3
    struct.pack_into('<QHB', body, start, 0xFEDCBA9876543210, 4, 10)
    struct.pack_into('<4I', body, start + 16, 0xFEECF001, 0xFFFFFFFF, 0x1234, 0xFFFFFFFF)
    checksum = 0x811C9DC5
    for b in body:
        checksum = ((checksum ^ b) * 0x1000193) & 0xFFFFFFFF
    return legacy_garage.HEADER.pack(b'LGR1', 1, 10, checksum, 250) + body


class ExportTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = tempfile.TemporaryDirectory()
        cls.addClassCleanup(build.cleanup)
        src = SCRIPT.parents[1] / 'LeonidaMenu' / 'src'
        lib = Path(build.name) / 'codecs.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-o', str(lib), *(
            str(src / f'community_{kind}.c') for kind in ('garage', 'outfit', 'favorites'))], check=True)
        cls.codecs = ctypes.CDLL(str(lib))

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source = self.root / 'snapshot.cfg'
        self.output = self.root / 'preset.xml'

    def command(self, kind, *options):
        return [sys.executable, '-B', str(SCRIPT), kind, str(self.source), str(self.output), *options]

    def run_export(self, kind, *options):
        return subprocess.run(self.command(kind, *options), capture_output=True, text=True, timeout=5)

    def assert_codec_accepts(self, kind, xml):
        parse = getattr(self.codecs, f'community_{kind}_parse')
        parse.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p]
        parse.restype = ctypes.c_int if kind == 'favorites' else ctypes.c_bool
        decoded = (ctypes.c_uint64 * 2048)()  # aligned, larger than every codec result struct
        self.assertEqual(parse(xml, len(xml), decoded), 1)

    def test_select_legacy_slot_preserves_full_width_model_and_all_ordered_parts(self):
        source = legacy_blob()
        self.source.write_bytes(source)
        result = self.run_export('legacy-garage', '--slot', '4')
        self.assertEqual((result.returncode, result.stdout, result.stderr),
                         (0, f'Exported (local file only): {self.output}\n', ''))
        self.assertEqual(self.source.read_bytes(), source)
        self.assertEqual(self.output.read_bytes(),
                         b"<?xml version='1.0' encoding='utf-8'?>\n"
                         b'<Vehicle version="1" name="Recovered garage slot 4" model="0xFEDCBA9876543210" neon="10">'
                         b'<Part hash="0xFEECF001" /><Part hash="0xFFFFFFFF" /><Part hash="0x00001234" />'
                         b'<Part hash="0xFFFFFFFF" /></Vehicle>\n')
        self.assert_codec_accepts('garage', self.output.read_bytes())

    def write_snapshot(self, snapshot):
        data = json.dumps(snapshot, ensure_ascii=False).encode()
        self.source.write_bytes(data)
        return data

    def test_garage_snapshot_keeps_opaque_and_handling_records(self):
        data = self.write_snapshot({'name': 'A & <B>', 'author': 'Zoë',
                                    'model': '0xFEDCBA9876543210', 'neon': 3,
                                    'parts': ['0xFEECF001', '0xFEEC6FFB', 7, 7]})
        result = self.run_export('garage')
        self.assertEqual((result.returncode, result.stdout, result.stderr),
                         (0, f'Exported (local file only): {self.output}\n', ''))
        root = ET.fromstring(self.output.read_bytes())
        self.assertEqual(root.tag, 'Vehicle')
        self.assertEqual(root.attrib, {'version': '1', 'name': 'A & <B>', 'author': 'Zoë',
                                       'model': '0xFEDCBA9876543210', 'neon': '3'})
        self.assertEqual([(child.tag, child.attrib) for child in root], [
            ('Part', {'hash': f'0x{value:08X}'}) for value in (0xFEECF001, 0xFEEC6FFB, 7, 7)])
        self.assertEqual(self.source.read_bytes(), data)
        self.assert_codec_accepts('garage', self.output.read_bytes())

    def test_outfit_snapshot_preserves_variants_base_and_opaque_tag_map(self):
        self.write_snapshot({'model': '0x3907B800D6180FB1', 'base': '0x1A2B3C4D',
                             'items': [{'hash': 17}, {'hash': '0xF0F10007', 'variant': '0xFFFFFFFF'}]})
        result = self.run_export('outfit')
        self.assertEqual((result.returncode, result.stdout, result.stderr),
                         (0, f'Exported (local file only): {self.output}\n', ''))
        root = ET.fromstring(self.output.read_bytes())
        self.assertEqual((root.tag, root.attrib), ('Outfit', {'version': '1',
                         'model': '0x3907B800D6180FB1', 'base': '0x1A2B3C4D'}))
        self.assertEqual([(child.tag, child.attrib) for child in root], [
            ('Item', {'hash': '0x00000011'}), ('Item', {'hash': '0xF0F10007', 'variant': '0xFFFFFFFF'})])
        self.assert_codec_accepts('outfit', self.output.read_bytes())

    def test_favorites_snapshot_preserves_model_order_and_duplicates(self):
        self.write_snapshot({'name': 'Stars', 'models': ['0xFFFFFFFFFFFFFFFF', 9, 9]})
        result = self.run_export('favorites')
        self.assertEqual((result.returncode, result.stdout, result.stderr),
                         (0, f'Exported (local file only): {self.output}\n', ''))
        root = ET.fromstring(self.output.read_bytes())
        self.assertEqual((root.tag, root.attrib), ('Favorites', {'version': '1', 'name': 'Stars'}))
        self.assertEqual([(child.tag, child.attrib) for child in root], [
            ('Model', {'hash': f'0x{value:016X}'}) for value in (0xFFFFFFFFFFFFFFFF, 9, 9)])
        self.assert_codec_accepts('favorites', self.output.read_bytes())

    def test_existing_file_directory_or_symlink_is_never_replaced(self):
        source = self.write_snapshot({'models': [1]})
        expected = (1, '', f'Export refused: destination already exists: {self.output}\n')
        self.output.write_bytes(b'original')
        result = self.run_export('favorites')
        self.assertEqual((result.returncode, result.stdout, result.stderr), expected)
        self.assertEqual(self.output.read_bytes(), b'original')
        self.output.unlink()
        self.output.mkdir()
        result = self.run_export('favorites')
        self.assertEqual((result.returncode, result.stdout, result.stderr), expected)
        self.assertTrue(self.output.is_dir())
        self.output.rmdir()
        missing = self.root / 'missing'
        self.output.symlink_to(missing)
        result = self.run_export('favorites')
        self.assertEqual((result.returncode, result.stdout, result.stderr), expected)
        self.assertEqual(self.output.readlink(), missing)
        self.assertFalse(missing.exists())
        self.assertEqual(self.source.read_bytes(), source)
        self.assertEqual(set(self.root.iterdir()), {self.source, self.output})

    def test_simultaneous_writers_have_exactly_one_winner(self):
        self.write_snapshot({'models': [1]})
        with subprocess.Popen(self.command('favorites'), stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True) as a, \
             subprocess.Popen(self.command('favorites'), stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True) as b:
            results = [proc.communicate(timeout=5) for proc in (a, b)]
        self.assertEqual(sorted([a.returncode, b.returncode]), [0, 1])
        self.assertCountEqual(results, [(f'Exported (local file only): {self.output}\n', ''),
                              ('', f'Export refused: destination already exists: {self.output}\n')])
        self.assert_codec_accepts('favorites', self.output.read_bytes())
        self.assertEqual(set(self.root.iterdir()), {self.source, self.output})

    def test_invalid_snapshots_create_nothing(self):
        for kind, snapshot in (
            ('garage', {'model': 1, 'neon': 0, 'parts': [1] * 251}),
            ('garage', {'model': True, 'neon': 0, 'parts': []}),
            ('outfit', {'model': 1, 'items': [{'hash': 1, 'variant': 0x100000000}]}),
            ('outfit', {'model': 1, 'items': [], 'name': 'é' * 16}),
            ('favorites', {'models': []}),
            ('favorites', {'models': [0]}),
            ('favorites', {'models': [1] * 256}),
        ):
            with self.subTest(kind=kind, snapshot=str(snapshot)[:80]):
                original = self.write_snapshot(snapshot)
                result = self.run_export(kind)
                self.assertEqual((result.returncode, result.stdout), (1, ''))
                self.assertTrue(result.stderr.startswith('Export refused: '))
                self.assertEqual(set(self.root.iterdir()), {self.source})
                self.assertEqual(self.source.read_bytes(), original)

    def test_rejects_nonregular_source_without_blocking(self):
        os.mkfifo(self.source)
        result = self.run_export('favorites')
        self.assertEqual((result.returncode, result.stdout, result.stderr),
                         (1, '', 'Export refused: source must be a regular file\n'))
        self.assertFalse(self.output.exists())


if __name__ == '__main__':
    unittest.main()
