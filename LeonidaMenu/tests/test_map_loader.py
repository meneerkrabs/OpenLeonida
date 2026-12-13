import json
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

MENU = Path(__file__).resolve().parents[1]
BUILD = Path.home() / '.local/share/gta6-ship/build'
MAPS = [(BUILD / 'f1b-binnenwandmeting/rompprofiel/boegbrug-met-binnenbordes.xml', 16),
        (BUILD / 'brug-loopstrook-9p65frc1/route-compleet.xml', 95)]


def required_text(element, key):
    text = element.findtext(key)
    if text is None:
        raise ValueError(f'missing XML field: {key}')
    return text


def f32bits(text):
    return struct.pack('>f', float(text)).hex()


class MapLoader(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.worker = Path(cls.tmp.name) / 'worker'
        subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Isrc',
                        'tests/map_loader_worker.c', 'tests/fx_host_stub.c',
                        'src/map_xml.c', 'src/map_loader.c', 'src/mcp_map.c',
                        'src/spooner_spawn.c', '-lm', '-o', str(cls.worker)], cwd=MENU, check=True)

    def run_worker(self, *args):
        return subprocess.check_output([self.worker, *args], text=True)

    def test_real_xml_values_bit_exact(self):
        for path, count in MAPS:
            with self.subTest(path=path.name):
                root = ET.parse(path).getroot()
                expected = ['ref ' + ' '.join(f32bits(required_text(root, 'ReferenceCoords/' + k)) for k in 'XYZ')]
                for p in root.findall('Placement'):
                    expected.append(' '.join([f'{int(required_text(p, "ModelHash"), 16):016x}',
                                              str(int(required_text(p, 'InitialHandle'))), required_text(p, 'HashName'),
                                              *(f32bits(required_text(p, 'PositionRotation/' + k))
                                                for k in ('X', 'Y', 'Z', 'Pitch', 'Roll', 'Yaw'))]))
                self.assertEqual(len(expected) - 1, count)
                self.assertEqual(self.run_worker('parse', path).splitlines(), expected)
                self.assertEqual(self.run_worker('load', path).strip(),
                                 f'total={count} placed={count} skipped=0 failed=0')

    def test_map_loader_ticks(self):
        self.assertEqual(self.run_worker('ticks').strip(), 'tick checks OK')

    def test_creator_abi(self):
        self.assertEqual(self.run_worker('abi').strip(), 'creator ABI checks OK')

    def test_mcp(self):
        replies = [json.loads(l)['result'] for l in self.run_worker('mcp').splitlines()]
        self.assertEqual([r.get('isError', False) for r in replies], [True] * 6 + [False, True, False])
        self.assertEqual(replies[-3]['content'][0]['text'], 'queued=1')
        self.assertEqual(replies[-1]['content'][0]['text'], 'state=opening total=0 placed=0 skipped=0 failed=0 error=none')
