import ctypes as C
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


SRC = Path(__file__).resolve().parents[1] / 'src'
KOMODO = (b'<Vehicle version="1" name="Komodo GT" author="AlexZero" '
          b'model="0x1122334455667788" neon="2">'
          b'<Part hash="0x12345678"/></Vehicle>')


class Garage(C.Structure):
    _fields_ = [('model', C.c_uint64), ('parts', C.c_uint32 * 250),
                ('part_count', C.c_size_t), ('name', C.c_char * 32),
                ('author', C.c_char * 32), ('neon', C.c_uint8),
                ('has_name', C.c_bool), ('has_author', C.c_bool)]


class Handling(C.Structure):
    _fields_ = [('present', C.c_uint16), ('value', C.c_int16 * 9)]


class CommunityGarageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        library = Path(tmp.name) / 'garage.so'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-pedantic',
                        '-Wall', '-Wextra', '-Werror', '-ffreestanding',
                        '-fno-builtin', '-O2', '-shared', '-fPIC',
                        str(SRC / 'community_garage.c'), '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.parse = cls.lib.community_garage_parse
        cls.parse.argtypes = [C.c_void_p, C.c_size_t, C.POINTER(Garage)]
        cls.parse.restype = C.c_bool
        cls.write = cls.lib.community_garage_write
        cls.write.argtypes = [C.POINTER(Garage), C.c_void_p, C.c_size_t]
        cls.write.restype = C.c_size_t

    def decode(self, src):
        # Pass exactly the supplied span (no required terminating NUL).
        buf = (C.c_char * len(src)).from_buffer_copy(src)
        result = Garage()
        self.assertTrue(self.parse(buf, len(buf), C.byref(result)), src[:160])
        return result

    def encode(self, preset):
        buf = C.create_string_buffer(8192)
        n = self.write(C.byref(preset), buf, len(buf))
        self.assertGreater(n, 0)
        self.assertEqual(buf.raw[n], 0)
        return buf.raw[:n]

    def test_documented_vehicle_round_trip(self):
        preset = self.decode(KOMODO)
        self.assertEqual((preset.has_name, preset.name, preset.has_author, preset.author),
                         (True, b'Komodo GT', True, b'AlexZero'))
        self.assertEqual((preset.model, preset.neon, preset.parts[:preset.part_count]),
                         (0x1122334455667788, 2, [0x12345678]))
        xml = self.encode(preset)
        root = ET.fromstring(xml)
        self.assertEqual(root.tag, 'Vehicle')
        self.assertEqual(root.attrib, {'version': '1', 'name': 'Komodo GT',
                                       'author': 'AlexZero', 'model': '0x1122334455667788',
                                       'neon': '2'})
        self.assertEqual([(n.tag, n.attrib) for n in root], [('Part', {'hash': '0x12345678'})])
        reread = self.decode(xml)
        self.assertEqual(self.encode(reread), xml)

    def assert_rejected(self, src):
        buf = (C.c_char * len(src)).from_buffer_copy(src)
        result = Garage()
        C.memset(C.byref(result), 0xA5, C.sizeof(result))
        before = bytes(result)
        self.assertFalse(self.parse(buf, len(buf), C.byref(result)), src[:160])
        self.assertEqual(bytes(result), before)

    def test_comments_and_unknown_elements_do_not_supply_parts(self):
        preset = self.decode(b'\xef\xbb\xbf<?xml version="1.0" encoding="UTF-8"?>\n'
                             b'<!-- intro --><Vehicle other="/ >" model = \'0012\'>'
                             b'<!-- <Part hash="0"/> --><extra note="a>b">text'
                             b'<Part hash="0"/><inner /></extra><Part hash="0012" x="y"/>'
                             b'</Vehicle ><!-- end -->')
        self.assertEqual((preset.model, preset.neon, preset.parts[:preset.part_count]),
                         (12, 0, [12]))
        self.assertFalse(preset.has_name)
        self.assertFalse(preset.has_author)
        self.assertNotIn(b'name=', self.encode(preset))
        self.assertEqual(self.decode(b'<Vehicle model="1"/>').part_count, 0)

    def test_malformed_xml_or_unsupported_root_is_rejected(self):
        for malformed in (b'', b'<Car model="1"/>', b'<Vehicle/>',
                          b'<Vehicle model="1">', b'<Vehicle model="1">\0</Vehicle>',
                          b'<Vehicle model="1"></VehicleX>', b'<Vehicle model="1"/>tail',
                          b'<Vehicle model="1"/><Vehicle model="2"/>',
                          b'<Vehicle model="1"model="2"/>', b'<Vehicle model="1" model="2"/>',
                          b'<Vehicle x="1" x="2" model="1"/>', b'<Vehicle model="1><Part/>',
                          b'<Vehicle model="1"><Part hash="42"></Part></Vehicle>',
                          b'<Vehicle model="1"><Part hash="42" / ></Vehicle>',
                          b'<Vehicle model="1"><ext><x></ext></Vehicle>',
                          b'<Vehicle model="1"><ext></ext extra="3"></Vehicle>',
                          b'<Vehicle model="1"><!-- a--b --></Vehicle>',
                          b'<Vehicle model="1"><!-- no end</Vehicle>',
                          b'<?xml rubbish?><Vehicle model="1"/>',
                          b'<!DOCTYPE Vehicle><Vehicle model="1"/>',
                          b'<Vehicle model="1"><![CDATA[data]]></Vehicle>',
                          b'<Vehicle><ModelHash>1</ModelHash><VehicleProperties neon="0"/>'
                          b'<SpoonerAttachments/></Vehicle>'):
            with self.subTest(xml=malformed):
                self.assert_rejected(malformed)

    def test_number_sizes_and_ranges(self):
        preset = self.decode(b'<Vehicle version="0x1" model="18446744073709551615" neon="010">'
                             b'<Part hash="4294967295"/><Part hash="0X000C"/></Vehicle>')
        self.assertEqual((preset.model, preset.neon, preset.parts[:preset.part_count]),
                         (2**64 - 1, 10, [2**32 - 1, 12]))
        for value in (b'', b'0', b'0x', b'0x0', b'-1', b'+1', b'1.5', b'08f', b'1junk',
                      b' 2', b'18446744073709551616', b'0x10000000000000000'):
            self.assert_rejected(b'<Vehicle model="' + value + b'"/>')
        for value in (b'', b'0', b'4294967296', b'0x100000000', b'1junk'):
            self.assert_rejected(b'<Vehicle model="1"><Part hash="' + value + b'"/></Vehicle>')
        self.assert_rejected(b'<Vehicle model="1"><Part /></Vehicle>')
        self.assert_rejected(b'<Vehicle model="1" neon="11"/>')
        self.assert_rejected(b'<Vehicle model="1" neon="red"/>')
        self.assert_rejected(b'<Vehicle model="1" version="2"/>')

    def test_label_entities_utf8_and_missing_vs_empty(self):
        preset = self.decode(b'<Vehicle model="1" name="R&amp;D &lt; &quot; &#x1F697;" '
                             b'author=\'Zo\xc3\xab &apos; &gt; &#65; &#9;\'/>')
        self.assertEqual(preset.name, 'R&D < " 🚗'.encode())
        self.assertEqual(preset.author, "Zoë ' > A \t".encode())
        xml = self.encode(preset)
        root = ET.fromstring(xml)
        self.assertEqual(root.attrib['name'].encode(), preset.name)
        self.assertEqual(root.attrib['author'].encode(), preset.author)
        self.assertEqual(self.encode(self.decode(xml)), xml)
        preset = self.decode(b'<Vehicle model="1" name=""/>')
        self.assertTrue(preset.has_name)
        self.assertFalse(preset.has_author)
        self.assertEqual(ET.fromstring(self.encode(preset)).attrib['name'], '')

    def test_labels_truncate_at_utf8_boundary_after_unescaping(self):
        preset = self.decode(b'<Vehicle model="1" name="' + b'&amp;' * 30 + b'\xc3\xa9Z" '
                             b'author="A\xffB\xc0\xafC\xed\xa0\x80D\xc2"/>')
        self.assertEqual(preset.name, b'&' * 30)
        self.assertEqual(preset.author, b'A?B??C???D?')
        self.assertEqual(self.decode(self.encode(preset)).author, preset.author)
        preset = self.decode(b'<Vehicle model="1" name="' + b'x' * 29 + b'\xc3\xa9Z"/>')
        self.assertEqual(preset.name, b'x' * 29 + b'\xc3\xa9')
        preset.name = b'name\xff\t\r\n'
        self.assertEqual(self.decode(self.encode(preset)).name, b'name?\t\r\n')
        preset.name = b'x' * 32
        buf = C.create_string_buffer(512)
        self.assertEqual(self.write(C.byref(preset), buf, len(buf)), 0)
        self.assertEqual(buf.raw, bytes(len(buf)))

    def test_malformed_entities_in_labels_and_ignored_xml(self):
        for value in (b'raw&', b'&bad;', b'&#0;', b'&#xD800;', b'&#xFFFE;',
                      b'&#x110000;', b'&#12;', b'&#x;', b'&#0x41;', b'&#99999999999999999;'):
            self.assert_rejected(b'<Vehicle model="1" name="' + b'x' * 31 + value + b'"/>')
        self.assert_rejected(b'<Vehicle model="1"><extra x="&bad;"/></Vehicle>')
        self.assert_rejected(b'<Vehicle model="1"><extra>&bad;</extra></Vehicle>')
        self.decode('<Vehicle model="1"><étiquette æ="x&amp;y">🚗</étiquette></Vehicle>'.encode())
        self.assert_rejected(b'<Vehicle model="1"><extra>\xff</extra></Vehicle>')

    def handling(self, preset):
        get = self.lib.community_garage_handling
        get.argtypes = [C.POINTER(Garage), C.POINTER(Handling)]
        get.restype = C.c_int
        result = Handling()
        C.memset(C.byref(result), 0xA5, C.sizeof(result))
        before = bytes(result)
        status = get(C.byref(preset), C.byref(result))
        if status != 1:
            self.assertEqual(bytes(result), before)
        return status, result

    def test_handling_tag_values_and_part_order_round_trip(self):
        expected = [0x12345678, 0xFEEC00FA, 0xFEEC6FFB, 0xFEEC87FF,
                    0xFEEC9001, 0xFEECF000, 0xFEECF001, 0xFFFFFFFF]
        preset = self.decode(b'<Vehicle model="1">' + b''.join(
            f'<Part hash="0x{part:08X}"/>'.encode() for part in expected) + b'</Vehicle>')
        rebuilt = self.decode(self.encode(preset))
        self.assertEqual(rebuilt.parts[:rebuilt.part_count], expected)
        status, result = self.handling(rebuilt)
        self.assertEqual(status, 1)
        self.assertEqual(result.present, (1 << 0) | (1 << 6) | (1 << 8))
        self.assertEqual(list(result.value), [250, 0, 0, 0, 0, 0, -5, 0, 2047])
        rebuilt.parts[2] = 0xFEEC6800
        self.assertEqual(self.handling(rebuilt)[1].value[6], -2048)
        rebuilt.parts[2] = 0xFEEC6FFF
        self.assertEqual(self.handling(rebuilt)[1].value[6], -1)

    def test_handling_without_marker_leaves_handling_alone(self):
        preset = self.decode(b'<Vehicle model="1"><Part hash="0xFEEC00FA"/>'
                             b'<Part hash="0xFEECF002"/></Vehicle>')
        self.assertEqual(self.handling(preset)[0], 0)
        preset.parts[1] = 0xFEECF001
        preset.parts[0] = 2
        status, result = self.handling(preset)
        self.assertEqual((status, result.present), (1, 0))

    def test_duplicate_handling_tags_are_preserved_without_inventing_precedence(self):
        preset = self.decode(b'<Vehicle model="1"><Part hash="0xFEECF001"/>'
                             b'<Part hash="0xFEEC0001"/><Part hash="0xFEEC0FFF"/></Vehicle>')
        rebuilt = self.decode(self.encode(preset))
        self.assertEqual(rebuilt.parts[:rebuilt.part_count], [0xFEECF001, 0xFEEC0001, 0xFEEC0FFF])
        self.assertEqual(self.handling(rebuilt)[0], -1)

    def test_file_entry_and_output_boundaries(self):
        document = b'<Vehicle model="1"/>'
        limit = 64 * 1024
        self.decode(document.ljust(limit))
        self.assert_rejected(document.ljust(limit + 1))
        def with_parts(n):
            return b'<Vehicle model="1">' + b'<Part hash="42"/>' * n + b'</Vehicle>'

        preset = self.decode(with_parts(250))
        self.assertEqual(preset.parts[:preset.part_count], [42] * 250)
        xml = self.encode(preset)
        self.assertEqual(self.decode(xml).part_count, 250)
        self.assert_rejected(with_parts(251))
        buf = C.create_string_buffer(b'!' * (len(xml) + 2), len(xml) + 2)
        before = buf.raw
        self.assertEqual(self.write(C.byref(preset), buf, len(xml)), 0)
        self.assertEqual(buf.raw, before)
        self.assertEqual(self.write(C.byref(preset), buf, len(xml) + 1), len(xml))
        self.assertEqual(buf.raw, xml + b'\0!')
        before = buf.raw
        for field, invalid in [('part_count', 251), ('model', 0), ('neon', 11)]:
            previous = getattr(preset, field)
            setattr(preset, field, invalid)
            self.assertEqual(self.write(C.byref(preset), buf, len(buf)), 0)
            self.assertEqual(buf.raw, before)
            setattr(preset, field, previous)
        preset.parts[249] = 0
        self.assertEqual(self.write(C.byref(preset), buf, len(buf)), 0)
        self.assertEqual(buf.raw, before)

    def test_parser_structure_limits_and_truncated_span(self):
        for n in range(len(KOMODO)):
            with self.subTest(length=n):
                self.assert_rejected(KOMODO[:n])
        start, end = b'<Vehicle model="1">', b'</Vehicle>'
        self.decode(start + b'<x>' * 63 + b'</x>' * 63 + end)
        self.assert_rejected(start + b'<x>' * 64 + b'</x>' * 64 + end)
        attrs = b''.join(f' a{i}=""'.encode() for i in range(128))
        self.decode(start + b'<x' + attrs + b'/>' + end)
        self.assert_rejected(start + b'<x' + attrs + b' overflow=""/>' + end)
