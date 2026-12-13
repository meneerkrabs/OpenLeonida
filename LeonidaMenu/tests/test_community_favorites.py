import ctypes as C
from pathlib import Path
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

SRC = Path(__file__).resolve().parents[1] / 'src'


class Favorites(C.Structure):
    _fields_ = [('name', C.c_char * 32), ('author', C.c_char * 32),
                ('count', C.c_uint), ('hashes', C.c_uint64 * 255)]


class CommunityFavoritesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        library = Path(temp.name) / 'favorites.so'
        subprocess.run(['cc', '-std=c17', '-O2', '-ffreestanding', '-fno-builtin',
                        '-Wall', '-Wextra', '-Werror', '-pedantic', '-shared', '-fPIC',
                        str(SRC / 'community_favorites.c'), '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.parse_xml = cls.lib.community_favorites_parse
        cls.parse_xml.argtypes = [C.c_void_p, C.c_size_t, C.POINTER(Favorites)]
        cls.parse_xml.restype = C.c_int

    def assert_parses(self, xml):
        result = Favorites()
        # Pass an exactly sized span, not an implicitly NUL-terminated C string.
        buf = C.create_string_buffer(xml, len(xml))
        self.assertEqual(self.parse_xml(buf, len(xml), C.byref(result)), 1)
        return result

    def assert_rejects(self, xml):
        result = Favorites(name=b'stale', author=b'stale', count=255)
        buf = C.create_string_buffer(xml, len(xml))
        self.assertEqual(self.parse_xml(buf, len(xml), C.byref(result)), 0)
        self.assertEqual((result.name, result.author, result.count), (b'', b'', 0))

    def test_ignores_comments_attributes_and_unknown_subtrees(self):
        result = self.assert_parses(b'\xef\xbb\xbf<?xml version="1.0" encoding="UTF-8"?>\n'
                                    b'<!--before--><Favorites extra="a>b">'
                                    b'<Ignored><Model hash="bad"/><X>text</X></Ignored>'
                                    b'<!-- <Model hash="bad"/> --><Models/><Model extra=\'x\' hash=\'0012\' />'
                                    b'<Model hash="18446744073709551615"/><Model hash="0xFFFFFFFFFFFFFFFF"/>'
                                    b'</Favorites><!--after-->')
        self.assertEqual((result.name, result.author), (b'', b''))
        self.assertEqual(result.hashes[:result.count], [12, 2**64 - 1, 2**64 - 1])

    def test_strict_hashes(self):
        for value in (b'', b'0', b'0x000', b'0x', b'-1', b'+1', b' 1', b'1 ', b'1.0',
                      b'1e3', b'0xfg', b'0b10', b'18446744073709551616', b'0x10000000000000000'):
            with self.subTest(value=value):
                self.assert_rejects(b'<Favorites><Model hash="' + value + b'"/></Favorites>')

    def test_numeric_version_one(self):
        for version in (b'01', b'0x1', b'0X1'):
            xml = b'<Favorites version="' + version + b'"><Model hash="0X2"/></Favorites>'
            with self.subTest(version=version):
                result = self.assert_parses(xml)
                self.assertEqual(result.hashes[:result.count], [2])

    def test_rejects_duplicate_attributes_even_on_ignored_elements(self):
        for xml in (b'<Favorites x="1" x="2"><Model hash="1"/></Favorites>',
                    b'<Favorites><X y="1" y="2"/><Model hash="1"/></Favorites>'):
            with self.subTest(xml=xml):
                self.assert_rejects(xml)

    def test_rejects_bad_documents(self):
        for xml in (b'<Other><Model hash="1"/></Other>', b'<Favorites/>', b'<Favorites></Favorites>',
                    b'<Favorites><Model hash="1"/>', b'<Favorites><Model hash="1"/></Favorite>',
                    b'<Favorites version="2"><Model hash="1"/></Favorites>',
                    b'<Favorites version="1" version="1"><Model hash="1"/></Favorites>',
                    b'<Favorites><Model/></Favorites>', b'<Favorites><Model hash="1" hash="2"/></Favorites>',
                    b'<Favorites><Model hash="1"></Model></Favorites>',
                    b'<Favorites><Model hash="1"/ ></Favorites>',
                    b'<Favorites><Other><X></Other><Model hash="1"/></Favorites>',
                    b'<Favorites><Other><Model hash="1"/></Other></Favorites>',
                    b'<Favorites><Model hash="1"/></Favorites><Other/>',
                    b'<Favorites><Model hash="1"/></Favorites>\x00',
                    b'<Favorites><Model hash="1"/><!--unterminated</Favorites>',
                    b'<Favorites><!--a--b--><Model hash="1"/></Favorites>',
                    b'<!DOCTYPE Favorites><Favorites><Model hash="1"/></Favorites>'):
            with self.subTest(xml=xml):
                self.assert_rejects(xml)

    def test_model_limit(self):
        prefix = b'<Favorites>'
        suffix = b'</Favorites>'
        model = b'<Model hash="1"/>'
        result = self.assert_parses(prefix + model * 255 + suffix)
        self.assertEqual(result.count, 255)
        self.assert_rejects(prefix + model * 256 + suffix)

    def test_input_size_limit(self):
        xml = b'<Favorites><Model hash="1"/></Favorites>'
        at_limit = xml + b' ' * (65536 - len(xml))
        self.assertEqual(self.assert_parses(at_limit).count, 1)
        self.assert_rejects(at_limit + b' ')

    def test_depth_limit_for_ignored_elements(self):
        def doc(depth):
            return (b'<Favorites>' + b'<X>' * (depth - 1) + b'</X>' * (depth - 1) +
                    b'<Model hash="1"/></Favorites>')

        self.assertEqual(self.assert_parses(doc(64)).count, 1)
        self.assert_rejects(doc(65))

    def test_ignores_elements_and_attributes_with_utf8_names(self):
        result = self.assert_parses('<Favorites 例="a"><é><Model hash="bad"/></é>'
                                    '<Model hash="1"/></Favorites>'.encode())
        self.assertEqual(result.hashes[:result.count], [1])

    def test_every_truncated_prefix_fails(self):
        xml = (b'<?xml version="1.0" encoding="UTF-8"?><!--ignored-->'
               b'<Favorites name="A&amp;B"><Other/><Model hash="0xE2"/></Favorites>')
        for n in range(len(xml)):
            with self.subTest(n=n):
                self.assert_rejects(xml[:n])
        self.assertEqual(self.assert_parses(xml).count, 1)

    def test_decodes_xml_entities_in_labels(self):
        result = self.assert_parses(b'<Favorites name="A&amp;&lt;&gt;&quot;&apos;&#65;&#x1F680;" author="x&#10;y\tz">'
                                    b'<Model hash="1"/></Favorites>')
        self.assertEqual(result.name, 'A&<>"\'A🚀'.encode())
        self.assertEqual(result.author, b'x\ny z')

    def test_label_utf8_repair_and_truncation(self):
        result = self.assert_parses(b'<Favorites name="bad\xff\xed\xa0\x80!' + 'é'.encode() + b'" author="' +
                                    b'x' * 30 + 'é'.encode() + b'y"><Model hash="1"/></Favorites>')
        self.assertEqual(result.name, b'bad????!' + 'é'.encode())
        self.assertEqual(result.author, b'x' * 30)
        result = self.assert_parses(b'<Favorites name="' + b'&amp;' * 32 + b'"><Model hash="1"/></Favorites>')
        self.assertEqual(result.name, b'&' * 31)

    def test_rejects_malformed_attribute_values(self):
        for value in (b'&unknown;', b'&amp', b'raw&text', b'<', b'\x01', b'&#;', b'&#x;',
                      b'&#0;', b'&#xD800;', b'&#x110000;', b'&#18446744073709551616;'):
            with self.subTest(value=value):
                self.assert_rejects(b'<Favorites name="' + value + b'"><Model hash="1"/></Favorites>')
        self.assert_rejects(b'<Favorites name="' + b'a' * 31 + b'&broken;"><Model hash="1"/></Favorites>')

    def write_xml(self, favorites, buf, cap):
        write = self.lib.community_favorites_write
        write.argtypes = [C.POINTER(Favorites), C.c_void_p, C.c_size_t]
        write.restype = C.c_size_t
        return write(C.byref(favorites), buf, cap)

    def test_writer_escapes_and_round_trips(self):
        raw_name = 'é &<>"\'\n\r\t'.encode()
        favorites = Favorites(name=raw_name, author=b'bad\xff', count=3)
        favorites.hashes[:3] = [1, 2**64 - 1, 1]
        buf = C.create_string_buffer(1024)
        n = self.write_xml(favorites, buf, len(buf))
        self.assertGreater(n, 0)
        xml = buf.value
        self.assertEqual(len(xml), n)
        self.assertIn(b'&amp;&lt;&gt;&quot;&apos;', xml)
        root = ET.fromstring(xml)
        self.assertEqual(root.tag, 'Favorites')
        self.assertEqual(root.attrib, {'version': '1', 'name': raw_name.decode(), 'author': 'bad?'})
        self.assertEqual([m.attrib['hash'] for m in root],
                         ['0x0000000000000001', '0xFFFFFFFFFFFFFFFF', '0x0000000000000001'])
        result = self.assert_parses(xml)
        self.assertEqual((result.name, result.author), (raw_name, b'bad?'))
        self.assertEqual(result.hashes[:result.count], favorites.hashes[:favorites.count])

    def test_writer_respects_capacity_including_terminator(self):
        favorites = Favorites(count=255, name=b'"' * 31, author=b'&' * 31)
        favorites.hashes[:] = range(1, 256)
        large = C.create_string_buffer(16384)
        n = self.write_xml(favorites, large, len(large))
        self.assertGreater(n, 0)
        result = self.assert_parses(large.value)
        self.assertEqual((result.name, result.author, result.count), (b'"' * 31, b'&' * 31, 255))
        exact = C.create_string_buffer(n + 2)
        exact[n + 1] = b'!'
        self.assertEqual(self.write_xml(favorites, exact, n + 1), n)
        self.assertEqual(exact.value, large.value)
        self.assertEqual(exact[n + 1], b'!')
        exact[n] = b'!'
        self.assertEqual(self.write_xml(favorites, exact, n), 0)
        self.assertEqual(exact.value, b'')
        self.assertEqual(exact[n], b'!')
        exact[0] = b'!'
        self.assertEqual(self.write_xml(favorites, exact, 0), 0)
        self.assertEqual(exact[0], b'!')
        self.assertEqual(self.write_xml(favorites, None, n + 1), 0)

    def test_writer_rejects_invalid_input(self):
        for favorites in (Favorites(), Favorites(count=256), Favorites(count=1),
                          Favorites(count=1, name=b'x' * 32, hashes=(C.c_uint64 * 255)(1))):
            with self.subTest(count=favorites.count, name=favorites.name):
                buf = C.create_string_buffer(b'stale', 512)
                self.assertEqual(self.write_xml(favorites, buf, len(buf)), 0)
                self.assertEqual(buf.value, b'')

    def test_documented_example(self):
        result = self.assert_parses(b'<Favorites version="1" name="Gang members" author="AlexZero">\n'
                                    b'  <Model hash="0x3907B800D6180FB1"/>\n</Favorites>')
        self.assertEqual((result.name, result.author), (b'Gang members', b'AlexZero'))
        self.assertEqual(result.hashes[:result.count], [0x3907B800D6180FB1])


if __name__ == '__main__':
    unittest.main()
