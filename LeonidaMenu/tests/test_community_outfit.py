import ctypes as C
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


SRC = Path(__file__).resolve().parents[1] / 'src'
ITEM_MAX = 255
XML_MAX = 64 * 1024
# The Outfit example of XML_COMMUNITY.md, byte for byte, its comment line included.
DOCUMENTED = (b'<?xml version="1.0" encoding="UTF-8"?>\n'
              b'<!-- Leonida Outfit (XML_COMMUNITY.md). Share it: copy this file into /data/leonida/xml/outfits/ -->\n'
              b'<Outfit version="1" name="Beach day" author="AlexZero" model="0x3907B800D6180FB1" base="0x1A2B3C4D">\n'
              b'  <Item hash="0x12345678" variant="0x9ABCDEF0"/>\n'
              b'  <Item hash="0x0BADF00D" variant="0x00000000"/>\n'
              b'</Outfit>\n')


class Item(C.Structure):
    _fields_ = [('hash', C.c_uint32), ('variant', C.c_uint32)]


class Outfit(C.Structure):
    _fields_ = [('model', C.c_uint64), ('items', Item * ITEM_MAX), ('item_count', C.c_size_t),
                ('base', C.c_uint32), ('name', C.c_char * 32), ('author', C.c_char * 32),
                ('has_base', C.c_bool), ('has_name', C.c_bool), ('has_author', C.c_bool)]


def outfit(model=1, items=(), **fields):
    preset = Outfit(model=model, item_count=len(items))
    preset.items[:len(items)] = [Item(hash, variant) for hash, variant in items]
    for field, value in fields.items():
        setattr(preset, field, value)
    return preset


class CommunityOutfitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        library = Path(tmp.name) / 'outfit.so'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c17', '-pedantic', '-Wall', '-Wextra',
                        '-Werror', '-ffreestanding', '-fno-builtin', '-O2', '-shared', '-fPIC',
                        str(SRC / 'community_outfit.c'), '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.parse = cls.lib.community_outfit_parse
        cls.parse.argtypes = [C.c_void_p, C.c_size_t, C.POINTER(Outfit)]
        cls.parse.restype = C.c_bool
        cls.write = cls.lib.community_outfit_write
        cls.write.argtypes = [C.POINTER(Outfit), C.c_void_p, C.c_size_t]
        cls.write.restype = C.c_size_t

    def decode(self, src):
        # Pass exactly the supplied span (no required terminating NUL).
        buf = (C.c_char * len(src)).from_buffer_copy(src)
        result = Outfit()
        self.assertTrue(self.parse(buf, len(buf), C.byref(result)), src[:160])
        return result

    def encode(self, preset, cap=16384):  # 255 items of the documented format alone take about 12.7 KB
        buf = C.create_string_buffer(cap)
        n = self.write(C.byref(preset), buf, cap)
        self.assertGreater(n, 0)
        self.assertEqual(buf.raw[n], 0)
        return buf.raw[:n]

    def assert_rejected(self, src):
        buf = (C.c_char * len(src)).from_buffer_copy(src)
        result = Outfit()
        C.memset(C.byref(result), 0xA5, C.sizeof(result))
        before = bytes(result)
        self.assertFalse(self.parse(buf, len(buf), C.byref(result)), src[:160])
        self.assertEqual(bytes(result), before)

    def test_layout_matches_the_header(self):
        self.assertEqual(C.sizeof(Outfit), 2128)

    def test_documented_example_round_trip(self):
        preset = self.decode(DOCUMENTED)
        self.assertEqual((preset.model, preset.has_base, preset.base), (0x3907B800D6180FB1, True, 0x1A2B3C4D))
        self.assertEqual((preset.has_name, preset.name, preset.has_author, preset.author),
                         (True, b'Beach day', True, b'AlexZero'))
        self.assertEqual([(i.hash, i.variant) for i in preset.items[:preset.item_count]],
                         [(0x12345678, 0x9ABCDEF0), (0x0BADF00D, 0)])
        self.assertEqual(self.encode(preset), DOCUMENTED)
        self.assertEqual(self.encode(self.decode(self.encode(preset))), DOCUMENTED)

    def test_base_and_version_are_optional(self):
        for attributes in (b'', b' version="0x1"', b' version="01"', b' version="001"'):
            with self.subTest(attributes=attributes):
                preset = self.decode(b'<Outfit' + attributes + b' model="1"/>')
                self.assertEqual((preset.model, preset.item_count, preset.base, preset.has_base,
                                  preset.has_name, preset.has_author), (1, 0, 0, False, False, False))
                self.assertNotIn(b'base=', self.encode(preset))
                self.assertNotIn(b'name=', self.encode(preset))
        # base 0 is kept as given: whether a base is one of the model's outfits is the game's check.
        preset = self.decode(b'<Outfit model="1" base="0"></Outfit>')
        self.assertEqual((preset.has_base, preset.base), (True, 0))
        self.assertIn(b'base="0x00000000"', self.encode(preset))
        for version in (b'2', b'0', b'', b'junk', b'1.0', b' 1', b'1 '):
            with self.subTest(version=version):
                self.assert_rejected(b'<Outfit version="' + version + b'" model="1"/>')
        self.assert_rejected(b'<Outfit version="1" version="1" model="1"/>')

    def test_ignores_comments_other_attributes_and_other_elements(self):
        preset = self.decode(b'\xef\xbb\xbf<?xml version="1.0" encoding="UTF-8"?>\n'
                             b'<!-- <Item hash="0"/> --><Outfit other="/ >" model = \'0012\' base="4">'
                             b'<extra note="a>b">text<inner /></extra><!-- c -->'
                             b'<Item hash="0x000C" x="y"/><Item hash=\'4294967295\' variant=\'3\'/>'
                             b'<other><Item hash="99" variant="1"/></other></Outfit ><!-- end -->')
        self.assertEqual((preset.model, preset.has_base, preset.base), (12, True, 4))
        self.assertFalse(preset.has_name or preset.has_author)
        self.assertEqual([(i.hash, i.variant) for i in preset.items[:preset.item_count]],
                         [(12, 0), (0xFFFFFFFF, 3)])
        self.assertEqual(self.decode(b'<?xml version="1.0" standalone="yes"?><Outfit model="1"/>').model, 1)
        self.assertEqual(self.decode(b'<Outfit model="1"><Item hash="5"/>\n</Outfit>').item_count, 1)

    def test_malformed_documents_are_rejected(self):
        for malformed in (b'', b'<Car model="1"/>', b'<Outfit/>', b'<Outfit model="0"/>',
                          b'<Outfit model="1">', b'<Outfit model="1"></OutfitX>', b'<Outfit model="1"/>tail',
                          b'<Outfit model="1"/><Outfit model="2"/>', b'<Outfit model="1"model="2"/>',
                          b'<Outfit model="1" model="2"/>', b'<Outfit model="1"><Item hash="1" hash="2"/></Outfit>',
                          b'<Outfit model="1"><Item hash="1" variant="1" variant="2"/></Outfit>',
                          b'<Outfit model="1><Item/>', b'<Outfit model="1" base="4" base="5"/>',
                          b'<Outfit model="1">\0</Outfit>', b'<Outfit model="1"><Item hash="1"/>\0</Outfit>',
                          b'<Outfit model="1"><Item hash="42"></Item></Outfit>',
                          b'<Outfit model="1"><Item hash="42" / ></Outfit>',
                          b'<Outfit model="1"><Item hash="42">x</Item></Outfit>',
                          b'<Outfit model="1"><Item hash="42"/></Item></Outfit>',
                          b'<Outfit model="1"><ext><x></ext></Outfit>',
                          b'<Outfit model="1"><ext></ext extra="3"></Outfit>',
                          b'<Outfit model="1"><!-- a--b --></Outfit>',
                          b'<Outfit model="1"><!-- no end</Outfit>',
                          b'<?xml rubbish?><Outfit model="1"/>',
                          b'<?xml version="1.0" encoding="ISO-8859-1"?><Outfit model="1"/>',
                          b'<?xml encoding="UTF-8" version="1.0"?><Outfit model="1"/>',
                          b'<!DOCTYPE Outfit><Outfit model="1"/>',
                          b'<Outfit model="1"><![CDATA[data]]></Outfit>',
                          b'<Outfit model="1"><?pi?></Outfit>', b'<?pi?><Outfit model="1"/>',
                          b'<Outfit model="1"><ext></Outfit>',
                          b'<Item hash="1"/><Outfit model="1"/>',
                          b'<Outfit model="1"><ext>]]></Outfit>',
                          b'<Outfit model="1"><ext>\x01</ext></Outfit>',
                          b'<Outfit model="1" other="a\x01b"/>'):
            with self.subTest(xml=malformed):
                self.assert_rejected(malformed)
        self.assertFalse(self.parse(None, 0, C.byref(Outfit())))
        self.assertFalse(self.parse(None, 0, None))

    def test_number_grammar(self):
        for value, expected in ((b'0012', 12), (b'0X7', 7), (b'18446744073709551615', 2**64 - 1),
                                (b'0xFFFFFFFFFFFFFFFF', 2**64 - 1), (b'0x0000000000000001', 1)):
            with self.subTest(model=value):
                self.assertEqual(self.decode(b'<Outfit model="' + value + b'"/>').model, expected)
        for value in (b'', b'0', b'0x', b'0X', b'0x0', b'0xg', b'-1', b'+1', b'1.5', b'1e3', b'08f', b'1junk',
                      b' 2', b'2 ', b'18446744073709551616', b'0x10000000000000000'):
            with self.subTest(model=value):
                self.assert_rejected(b'<Outfit model="' + value + b'"/>')
        for value in (b'', b'0', b'0x', b'4294967296', b'0x100000000', b'1junk', b'-1', b' 1'):
            with self.subTest(hash=value):
                self.assert_rejected(b'<Outfit model="1"><Item hash="' + value + b'"/></Outfit>')
        for value, expected in ((b'0', 0), (b'4294967295', 2**32 - 1), (b'0xFFFFFFFF', 2**32 - 1), (b'0012', 12)):
            with self.subTest(variant=value):
                preset = self.decode(b'<Outfit model="1"><Item hash="7" variant="' + value + b'"/></Outfit>')
                self.assertEqual(preset.items[0].variant, expected)
        for value in (b'', b'0x', b'4294967296', b'0x100000000', b'-1', b'+1', b'1.5', b'1junk', b' 1', b'1 '):
            with self.subTest(variant=value):
                self.assert_rejected(b'<Outfit model="1"><Item hash="7" variant="' + value + b'"/></Outfit>')
        for value, expected in ((b'0', 0), (b'4294967295', 2**32 - 1), (b'0x1A2B3C4D', 0x1A2B3C4D)):
            with self.subTest(base=value):
                preset = self.decode(b'<Outfit model="1" base="' + value + b'"/>')
                self.assertEqual((preset.has_base, preset.base), (True, expected))
        for value in (b'', b'0x', b'4294967296', b'0x100000000', b'red', b'-1', b'1junk'):
            with self.subTest(base=value):
                self.assert_rejected(b'<Outfit model="1" base="' + value + b'"/>')

    def test_item_entry_and_size_limits(self):
        item = b'<Item hash="42"/>'
        preset = self.decode(b'<Outfit model="1">' + item * ITEM_MAX + b'</Outfit>')
        self.assertEqual([(i.hash, i.variant) for i in preset.items[:preset.item_count]], [(42, 0)] * ITEM_MAX)
        self.assertEqual(self.decode(self.encode(preset)).item_count, ITEM_MAX)
        self.assert_rejected(b'<Outfit model="1">' + item * (ITEM_MAX + 1) + b'</Outfit>')
        document = b'<Outfit model="1"/>'
        self.assertEqual(self.decode(document.ljust(XML_MAX)).model, 1)
        self.assert_rejected(document.ljust(XML_MAX + 1))
        nested = lambda n: b'<Outfit model="1">' + b'<a>' * n + b'</a>' * n + b'</Outfit>'
        self.assertEqual(self.decode(nested(63)).item_count, 0)
        self.assert_rejected(nested(64))

    def test_tag_map_records_are_kept_as_items_in_file_order(self):
        tag_map = (b'<Item hash="0xF0F10001" variant="0x00000005"/>'
                   b'<Item hash="0xF0F103FF" variant="4294967295"/>')
        preset = self.decode(b'<Outfit model="1" base="7"><Item hash="0x12345678" variant="3"/>' + tag_map +
                             b'<Item hash="0xF0F103FF"/></Outfit>')
        self.assertEqual([(i.hash, i.variant) for i in preset.items[:preset.item_count]],
                         [(0x12345678, 3), (0xF0F10001, 5), (0xF0F103FF, 0xFFFFFFFF), (0xF0F103FF, 0)])
        xml = self.encode(preset)
        self.assertEqual(self.encode(self.decode(xml)), xml)
        self.assertIn(b'<Item hash="0xF0F10001" variant="0x00000005"/>', xml)
        # Tag map records count towards the item limit, like any <Item>.
        clothing = b'<Item hash="7"/>'
        self.assertEqual(self.decode(b'<Outfit model="1">' + clothing * 200 + tag_map * 27 +
                                     b'<Item hash="0xF0F10002"/>' + b'</Outfit>').item_count, ITEM_MAX)
        self.assert_rejected(b'<Outfit model="1">' + clothing * 200 + tag_map * 28 + b'</Outfit>')

    def test_labels_follow_the_documented_escapes_and_limits(self):
        preset = self.decode(b'<Outfit model="1" name="A&amp;B&lt;C&quot;D" author="&lt;AlexZero>">'
                             b'<Item hash="1"/></Outfit>')
        self.assertEqual((preset.name, preset.author), (b'A&B<C"D', b'<AlexZero>'))

    def test_labels_are_cut_to_31_bytes_on_a_character_boundary(self):
        e = 'é'.encode()
        cases = ((e * 20, e * 15), (b'x' * 30 + e + b'y', b'x' * 30), (b'x' * 31 + b'y', b'x' * 31),
                 (b'x' * 32, b'x' * 31), (b'x' * 31, b'x' * 31), (b'', b''))
        for raw, cut in cases:
            with self.subTest(raw=raw):
                self.assertEqual(self.decode(b'<Outfit model="1" name="' + raw + b'"/>').name, cut)
        self.assertEqual(self.decode(b'<Outfit model="1" author="' + b'y' * 40 + b'"/>').author, b'y' * 31)
        self.assertIn(b'name="' + b'x' * 31 + b'"', self.encode(self.decode(b'<Outfit model="1" name="' + b'x' * 40 + b'"/>')))

    def test_invalid_utf8_bytes_show_as_question_marks(self):
        preset = self.decode(b'<Outfit model="1" name="bad\xff\xed\xa0\x80!' + 'é'.encode() + b'" author="a\xc3"/>')
        self.assertEqual((preset.name, preset.author), (b'bad????!' + 'é'.encode(), b'a?'))

    def test_undocumented_label_syntax_is_rejected_not_guessed(self):
        # Only the three escapes the menu writes are documented; numeric references and the
        # other XML entities are not, so the file is one the helper cannot read.
        for value in (b'&unknown;', b'&amp', b'raw&text', b'<', b'\x01', b'\x00', b'&#65;',
                      b'&#x41;', b'&gt;', b'&apos;', b'x' * 31 + b'&broken;', b'x' * 40 + b'\xff' * 9 + b'&broken;'):
            with self.subTest(value=value):
                self.assert_rejected(b'<Outfit model="1" name="' + value + b'"/>')
                self.assert_rejected(b'<Outfit model="1" author="' + value + b'"/>')

    def test_writer_escapes_only_the_documented_characters(self):
        preset = outfit(1, [(1, 0), (2, 0xFFFFFFFF)], name=b'&<>\"\'>' + 'é'.encode(), author=b'bad\xff', has_name=True, has_author=True)
        xml = self.encode(preset)
        self.assertIn(b'name="&amp;&lt;>&quot;\'>' + 'é'.encode() + b'"', xml)
        self.assertIn(b'author="bad?"', xml)
        root = ET.fromstring(xml)
        self.assertEqual(root.tag, 'Outfit')
        self.assertEqual(root.attrib, {'version': '1', 'name': '&<>"\'>' + 'é', 'author': 'bad?', 'model': '0x0000000000000001'})
        self.assertEqual([(n.tag, n.attrib) for n in root],
                         [('Item', {'hash': '0x00000001', 'variant': '0x00000000'}),
                          ('Item', {'hash': '0x00000002', 'variant': '0xFFFFFFFF'})])
        reread = self.decode(xml)
        self.assertEqual([(i.hash, i.variant) for i in reread.items[:reread.item_count]], [(1, 0), (2, 0xFFFFFFFF)])
        self.assertEqual((reread.name, reread.author), (b'&<>"\'>' + 'é'.encode(), b'bad?'))

    def test_writer_emits_numbers_like_the_documented_example(self):
        xml = self.encode(outfit(2**64 - 1, [(1, 0)], base=2**32 - 1, has_base=True, name=b'', has_name=True))
        self.assertTrue(xml.startswith(b'<?xml version="1.0" encoding="UTF-8"?>\n<!-- Leonida Outfit (XML_COMMUNITY.md).'))
        self.assertIn(b'<Outfit version="1" name="" model="0xFFFFFFFFFFFFFFFF" base="0xFFFFFFFF">', xml)
        self.assertIn(b'  <Item hash="0x00000001" variant="0x00000000"/>\n</Outfit>\n', xml)
        # A missing variant and variant 0 are the same thing: both are written out.
        self.assertEqual(self.encode(self.decode(b'<Outfit model="1"><Item hash="5"/></Outfit>')),
                         self.encode(outfit(1, [(5, 0)])))

    def test_writer_respects_capacity_and_invalid_input(self):
        preset = outfit(1, [(7, 3)] * ITEM_MAX, name=b'"' * 31, author=b'&' * 31, base=9, has_base=True,
                         has_name=True, has_author=True)
        xml = self.encode(preset, 16384)
        buf = C.create_string_buffer(b'!' * (len(xml) + 2), len(xml) + 2)
        before = buf.raw
        self.assertEqual(self.write(C.byref(preset), buf, len(xml)), 0)
        self.assertEqual(buf.raw, before)
        self.assertEqual(self.write(C.byref(preset), buf, len(xml) + 1), len(xml))
        self.assertEqual(buf.raw, xml + b'\0!')
        self.assertEqual(self.write(C.byref(preset), None, len(xml) + 1), 0)
        self.assertEqual(self.write(None, buf, len(buf)), 0)
        buf = C.create_string_buffer(b'stale', 512)
        # A flag turned off omits only its own attribute. (model 0 and a count over the limit are
        # invalid input, which the loop below covers.)
        for field, absent in (('has_name', b'name='), ('has_base', b'base=')):
            previous = getattr(preset, field)
            setattr(preset, field, 0)
            xml = self.encode(preset)
            self.assertNotIn(absent, xml)
            setattr(preset, field, previous)
        for bad in (outfit(0), outfit(1, [(0, 1)]), outfit(1, [(1, 0)], name=b'x' * 32, has_name=True),
                    outfit(1, name=b'a\x01b', has_name=True), outfit(1, author=b'a\x01b', has_author=True),
                    outfit(1, [(1, 0)], item_count=ITEM_MAX + 1)):
            with self.subTest(count=bad.item_count, name=bad.name):
                self.assertEqual(self.write(C.byref(bad), buf, len(buf)), 0)
                self.assertEqual(buf.value, b'stale')


if __name__ == '__main__':
    unittest.main()
