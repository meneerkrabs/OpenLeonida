import struct
import unittest
from xml.etree import ElementTree as ET


def garage():
    body = bytearray(10160)
    start = 2 * 1016
    struct.pack_into('<QHB', body, start, 0x1234567890ABCDEF, 2, 4)
    struct.pack_into('<2I', body, start + 16, 0x1234, 0xFEECF001)
    digest = 2166136261
    for value in body:
        digest = ((digest ^ value) * 16777619) & 0xFFFFFFFF
    return struct.pack('<4sHHII', b'LGR1', 1, 10, digest, 250) + body


class LegacyGarage(unittest.TestCase):
    def test_exports_occupied_slot_without_renumbering_or_changing_parts(self):
        from legacy_garage import garage_xml
        result = garage_xml(garage())
        self.assertEqual(list(result), [3])
        root = ET.fromstring(result[3])
        self.assertEqual(root.attrib, dict(version='1', name='Recovered garage slot 3',
                                           model='0x1234567890ABCDEF', neon='4'))
        self.assertEqual([x.attrib['hash'] for x in root], ['0x00001234', '0xFEECF001'])

    def test_rejects_bad_header_truncation_or_corruption(self):
        from legacy_garage import garage_xml
        good = garage()
        for bad in (b'WRNG' + good[4:], good[:-1], good[:-1] + b'\x01'):
            with self.subTest(length=len(bad)), self.assertRaises(ValueError):
                garage_xml(bad)
