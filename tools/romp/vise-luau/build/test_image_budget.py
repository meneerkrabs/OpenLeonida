"""Exercise the build's budget gate with synthetic PT_LOAD extents."""
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


class ImageBudget(unittest.TestCase):
    def test_rounding_and_inclusive_limit(self):
        script = Path(__file__).with_name('build.sh').read_text()
        code = script.split('python3 - "$WORK" <<\'PY\'\n')[1].split('\nPY')[0]
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            (work / 'mdsl').mkdir()
            (work / 'LeonidaMenu').mkdir()
            blob = b'MDSL-fixture'
            (work / 'mdsl/menu.bin').write_bytes(blob)
            for end, accepted in [(0x27ffff, True), (0x280000, True),
                                  (0x280001, False), (0x284000, False)]:
                with self.subTest(end=hex(end)):
                    image = bytearray(256)
                    struct.pack_into('<Q', image, 32, 64)
                    struct.pack_into('<HH', image, 54, 56, 1)
                    struct.pack_into('<IIQQQQQQ', image, 64, 1, 7, 0, 0,
                                     0, 256, end, 0x4000)
                    image += blob + b'/data/leonida/menu/menu.bin\0'
                    (work / 'LeonidaMenu/LeonidaMenu.elf').write_bytes(image)
                    result = subprocess.run(['python3', '-', directory], input=code,
                                            text=True, capture_output=True)
                    self.assertEqual(result.returncode == 0, accepted, result.stderr)
                    if not accepted:
                        self.assertIn('Menu budget exceeded', result.stderr)


if __name__ == '__main__':
    unittest.main()
