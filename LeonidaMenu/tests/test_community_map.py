import ctypes as C
from decimal import Decimal
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


MENU = Path(__file__).resolve().parents[1]
UNIT = 10**14
OK, INVALID, UNSUPPORTED_TYPE, UNSUPPORTED_ATTACHMENT, UNSUPPORTED_FIELD, LIMIT = range(6)
RAMP = b'''<SpoonerPlacements version="1" name="Ramp &amp; park" author="AlexZero">
  <ReferenceCoords><X>-1155.7462</X><Y>-127.0007</Y><Z>2.0410</Z></ReferenceCoords>
  <Placement>
    <ModelHash>0x54FB846B4B7D7821</ModelHash><Type>3</Type>
    <HashName>Bike_ramp</HashName><InitialHandle>2</InitialHandle>
    <FrozenPos>true</FrozenPos><IsVisible>false</IsVisible>
    <IsInvincible>true</IsInvincible><IsCollisionProof>true</IsCollisionProof>
    <Scale>1.50</Scale>
    <PositionRotation><X>-1150.2</X><Y>-130.0</Y><Z>1.1</Z><Pitch>-5</Pitch><Roll>8</Roll><Yaw>90</Yaw></PositionRotation>
    <Attachment isAttached="false"/>
  </Placement>
</SpoonerPlacements>'''
PROP = (b'<Placement><ModelHash>18446744073709551615</ModelHash><Type>3</Type>'
        b'<PositionRotation><Z>-200</Z><Roll>-360</Roll><X>-12000</X>'
        b'<Yaw>360</Yaw><Y>12000</Y><Pitch>0</Pitch></PositionRotation></Placement>')


def document(*placements):
    return b'<SpoonerPlacements>' + b''.join(placements) + b'</SpoonerPlacements>'


class Prop(C.Structure):
    _fields_ = [('model_hash', C.c_uint64), ('initial_handle', C.c_uint64),
                ('position', C.c_int64 * 3), ('rotation', C.c_int64 * 3),
                ('scale', C.c_int64), ('hash_name', C.c_char * 64),
                ('has_initial_handle', C.c_bool), ('handle_negative', C.c_bool),
                ('has_hash_name', C.c_bool), ('frozen', C.c_bool),
                ('visible', C.c_bool), ('invincible', C.c_bool),
                ('collision_proof', C.c_bool)]


class Map(C.Structure):
    _fields_ = [('prop_count', C.c_size_t), ('reference', C.c_int64 * 3),
                ('props', Prop * 32), ('name', C.c_char * 32), ('author', C.c_char * 32),
                ('has_reference', C.c_bool), ('has_name', C.c_bool), ('has_author', C.c_bool)]


class CommunityMapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        library = Path(tmp.name) / 'map.so'
        subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=c11', '-pedantic', '-Wall',
                        '-Wextra', '-Werror', '-ffreestanding', '-fno-builtin', '-O2',
                        '-shared', '-fPIC', str(MENU / 'src/community_map.c'),
                        '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.parse = cls.lib.community_map_parse
        cls.parse.argtypes = [C.c_void_p, C.c_size_t, C.POINTER(Map)]
        cls.parse.restype = C.c_int
        cls.write = cls.lib.community_map_write
        cls.write.argtypes = [C.POINTER(Map), C.c_void_p, C.c_size_t]
        cls.write.restype = C.c_size_t

    def decode(self, src):
        buf = (C.c_char * len(src)).from_buffer_copy(src)
        result = Map()
        self.assertEqual(self.parse(buf, len(buf), C.byref(result)), OK)
        return result

    def encode(self, result):
        buf = C.create_string_buffer(32768)
        n = self.write(C.byref(result), buf, len(buf))
        self.assertGreater(n, 0)
        self.assertEqual(buf.raw[n], 0)
        return buf.raw[:n]

    def test_documented_static_ramp_round_trip(self):
        result = self.decode(RAMP)
        self.assertEqual((result.name, result.author), (b'Ramp & park', b'AlexZero'))
        self.assertTrue(result.has_reference)
        self.assertEqual(list(result.reference), [int(Decimal(x) * UNIT) for x in ('-1155.7462', '-127.0007', '2.041')])
        self.assertEqual(result.prop_count, 1)
        prop = result.props[0]
        self.assertEqual((prop.model_hash, prop.hash_name, prop.initial_handle), (0x54FB846B4B7D7821, b'Bike_ramp', 2))
        self.assertTrue(prop.has_hash_name and prop.has_initial_handle)
        self.assertEqual((prop.frozen, prop.visible, prop.invincible, prop.collision_proof), (True, False, True, True))
        self.assertEqual(prop.scale, UNIT * 3 // 2)
        self.assertEqual(list(prop.position), [int(Decimal(x) * UNIT) for x in ('-1150.2', '-130.0', '1.1')])
        self.assertEqual(list(prop.rotation), [-5 * UNIT, 8 * UNIT, 90 * UNIT])
        written = self.encode(result)
        self.assertEqual(ET.fromstring(written).findtext('./Placement/Type'), '3')
        self.assertEqual(bytes(result), bytes(self.decode(written)))

    def reject(self, src, status):
        out = self.decode(RAMP)
        before = bytes(out)
        buf = (C.c_char * len(src)).from_buffer_copy(src)
        self.assertEqual(self.parse(buf, len(buf), C.byref(out)), status, src[:250])
        self.assertEqual(bytes(out), before, 'failed parse changed caller state')

    def test_existing_prop_map_fixture_round_trips_without_label_truncation(self):
        fixture = MENU.parent / 'mcp/fixtures/bridge.xml'
        original = ET.parse(fixture).getroot()
        result = self.decode(fixture.read_bytes())
        written = self.encode(result)
        self.assertEqual(bytes(result), bytes(self.decode(written)))
        expected = [p.findtext('HashName') for p in original.findall('Placement')]
        self.assertTrue(any(name is not None and len(name) > 23 for name in expected))
        self.assertEqual([p.findtext('HashName') for p in ET.fromstring(written).findall('Placement')], expected)

    def test_missing_optional_values_use_defaults_and_keep_ids_absent(self):
        result = self.decode(document(PROP))
        self.assertFalse(result.has_reference or result.has_author or result.has_name)
        prop = result.props[0]
        self.assertEqual(prop.model_hash, 2**64 - 1)
        self.assertEqual(list(prop.position), [-12000 * UNIT, 12000 * UNIT, -200 * UNIT])
        self.assertEqual(list(prop.rotation), [0, -360 * UNIT, 360 * UNIT])
        self.assertFalse(prop.has_initial_handle or prop.has_hash_name or prop.frozen or prop.invincible or prop.collision_proof)
        self.assertEqual((prop.visible, prop.scale), (True, UNIT))
        root = ET.fromstring(self.encode(result))
        for absent in ('ReferenceCoords', './Placement/InitialHandle', './Placement/HashName'):
            self.assertIsNone(root.find(absent))

    def test_explicit_zero_reference_and_ids_are_not_absence(self):
        def identified(field):
            return PROP.replace(b'<Type>3</Type>', b'<Type>3</Type><InitialHandle>' + field + b'</InitialHandle>')

        result = self.decode(document(identified(b'-0'), identified(b'-0xFFFFFFFFFFFFFFFF'),
                                      identified(b'+0012'), identified(b'0xFFFFFFFFFFFFFFFF'),
                                      b'<ReferenceCoords><X>0</X><Y>0</Y><Z>0</Z></ReferenceCoords>'))
        self.assertTrue(result.has_reference)
        self.assertEqual(list(result.reference), [0, 0, 0])
        self.assertEqual([(p.has_initial_handle, p.handle_negative, p.initial_handle)
                          for p in result.props[:result.prop_count]],
                         [(True, False, 0), (True, True, 2**64 - 1), (True, False, 12), (True, False, 2**64 - 1)])
        self.assertEqual(bytes(result), bytes(self.decode(self.encode(result))))
        self.reject(document(identified(b'0012'), identified(b'0xC')), INVALID)
        self.reject(document(identified(b'-0'), identified(b'+0')), INVALID)

    def test_exact_decimal_values_with_exponents(self):
        result = self.decode(document(PROP.replace(b'-12000', b' -00012.0000123456789e+2 ')
                                      .replace(b'12000</Y>', b'12000.0000000000000000000</Y>')
                                      .replace(b'<Pitch>0', b'<Pitch>100000e-19')))
        prop = result.props[0]
        self.assertEqual(prop.position[0], int(Decimal('-1200.00123456789') * UNIT))
        self.assertEqual(prop.rotation[0], 1)
        self.assertEqual(bytes(result), bytes(self.decode(self.encode(result))))
        self.reject(document(PROP.replace(b'<Pitch>0', b'<Pitch>1e-15')), LIMIT)

    def test_entity_normalization_comments_and_utf8_labels(self):
        src = (b'\xef\xbb\xbf<?xml version = "1.0" encoding = \'utf-8\' standalone="yes"?>\r\n'
               b'<!-- leading --><SpoonerPlacements name="A\r\nB&#x9;\xc3\xa9&#x1F680;&quot;&apos;&lt;&gt;&amp;" author="">'
               + PROP.replace(b'<Type>3', b'<Type><!-- prop -->&#x33;') + b'</SpoonerPlacements><!-- EOF -->')
        result = self.decode(src)
        self.assertEqual(result.name.decode(), 'A B\té🚀"\'<>&')
        self.assertTrue(result.has_author)
        self.assertEqual(result.author, b'')
        written = self.encode(result)
        self.assertEqual(ET.fromstring(written).attrib['name'], result.name.decode())
        self.assertEqual(bytes(result), bytes(self.decode(written)))

    def test_rejects_non_object_placements_and_attachments_as_whole_map(self):
        for kind in (b'1', b'2', b'4', b'-1', b'0'):
            with self.subTest(kind=kind):
                self.reject(document(PROP, PROP.replace(b'<Type>3', b'<Type>' + kind)), UNSUPPORTED_TYPE)
        self.reject(b'<Vehicle version="1"/>', UNSUPPORTED_TYPE)
        self.reject(RAMP.replace(b'<Attachment isAttached="false"/>',
                                 b'<Attachment isAttached="true"><AttachedTo>2</AttachedTo></Attachment>'),
                    UNSUPPORTED_ATTACHMENT)
        self.reject(RAMP.replace(b'<Attachment isAttached="false"/>',
                                 b'<Attachment isAttached="false"><AttachedTo>2</AttachedTo></Attachment>'),
                    UNSUPPORTED_ATTACHMENT)
        self.decode(RAMP.replace(b'<Attachment isAttached="false"/>', b'<Attachment isAttached="0"> <!-- no parent --> </Attachment>'))

    def test_rejects_unknown_content_instead_of_dropping_data(self):
        for src in (RAMP.replace(b'version="1"', b'version="2"'),
                    RAMP.replace(b'version="1"', b'version="1" unknown="true"'),
                    RAMP.replace(b'<Placement>', b'<Placement unknown="true">'),
                    RAMP.replace(b'<Placement>', b'<Placement><OpacityLevel>23</OpacityLevel>'),
                    RAMP.replace(b'<Roll>8</Roll>', b'<Heading>8</Heading>'),
                    RAMP.replace(b'</ReferenceCoords>', b'<Roll>0</Roll></ReferenceCoords>')):
            with self.subTest(source=src):
                self.reject(src, UNSUPPORTED_FIELD)

    def test_rejects_bad_schema_and_untrusted_xml(self):
        for src in (PROP, RAMP + RAMP, RAMP.replace(b'version="1"', b'version="1" version="1"'),
                    RAMP.replace(b'</Placement>', b'</Placement2>'), RAMP.replace(b'<Yaw>90</Yaw>', b''),
                    RAMP.replace(b'<X>-1150.2</X>', b'<X>1</X><X>2</X>'),
                    RAMP.replace(b'<Scale>1.50</Scale>', b'<Scale>true</Scale>'),
                    RAMP.replace(b'<Type>3</Type>', b'<Type>three</Type>'),
                    RAMP.replace(b'<HashName>Bike_ramp', b'<HashName>Bike/ramp'),
                    RAMP.replace(b'Ramp &amp;', b'Ramp &unknown;'), RAMP.replace(b'Ramp &amp;', b'Ramp &#xD800;'),
                    RAMP.replace(b'Ramp &amp;', b'Ramp \xed\xa0\x80'), RAMP + b'\x00',
                    RAMP.replace(b'<Scale>1.50</Scale>', b'<Scale><![CDATA[1.50]]></Scale>'),
                    b'<!DOCTYPE SpoonerPlacements SYSTEM "file:///outside">' + RAMP,
                    b'<?other x?>' + RAMP, b'<!-- broken -- comment -->' + RAMP,
                    RAMP.split(b'<Attachment')[0] + b'<Attachment isAttached="false">'):
            with self.subTest(source=src):
                self.reject(src, INVALID)

    def test_checks_coordinate_scale_and_hash_ranges(self):
        for tag, old, bad in ((b'X', b'-1150.2', b'-12000.00001'), (b'Y', b'-130.0', b'12001'),
                              (b'Z', b'1.1', b'3000.00001'), (b'Pitch', b'-5', b'-361'),
                              (b'Roll', b'8', b'NaN'), (b'Yaw', b'90', b'Inf'),
                              (b'Scale', b'1.50', b'0.0999'), (b'Scale', b'1.50', b'10.00001'),
                              (b'ModelHash', b'0x54FB846B4B7D7821', b'18446744073709551616'),
                              (b'ModelHash', b'0x54FB846B4B7D7821', b'0')):
            with self.subTest(tag=tag, bad=bad):
                self.reject(RAMP.replace(b'<' + tag + b'>' + old, b'<' + tag + b'>' + bad), INVALID)

    def test_input_and_record_limits_do_not_truncate(self):
        maximum = 384 * 1024
        self.assertEqual(self.decode(RAMP.ljust(maximum, b' ')).prop_count, 1)
        self.reject(RAMP.ljust(maximum + 1, b' '), LIMIT)
        self.assertEqual(self.decode(document(*([PROP] * 32))).prop_count, 32)
        self.reject(document(*([PROP] * 33)), LIMIT)
        for size in (31, 32):
            src = RAMP.replace(b'AlexZero', b'a' * size)
            if size == 31:
                self.assertEqual(self.decode(src).author, b'a' * size)
            else:
                self.reject(src, LIMIT)
        self.reject(RAMP.replace(b'Bike_ramp', b'p' * 64), LIMIT)

    def test_truncation_at_every_byte_never_returns_a_partial_map(self):
        out = self.decode(RAMP)
        before = bytes(out)
        for n in range(len(RAMP)):
            truncated = (C.c_char * n).from_buffer_copy(RAMP[:n])
            self.assertNotEqual(self.parse(truncated, n, C.byref(out)), OK, n)
            self.assertEqual(bytes(out), before, n)

    def test_writer_capacity_and_validation_are_atomic(self):
        result = self.decode(RAMP)
        n = len(self.encode(result))
        buf = C.create_string_buffer(b'!' * (n + 1), n + 1)
        before = buf.raw
        self.assertEqual(self.write(C.byref(result), buf, n), 0)
        self.assertEqual(buf.raw, before)
        self.assertEqual(self.write(C.byref(result), buf, n + 1), n)
        self.assertEqual(buf.raw[n], 0)
        for field, value in (('prop_count', 33), ('name', b'a' * 32), ('name', b'\xff')):
            result = self.decode(RAMP)
            setattr(result, field, value)
            before = buf.raw
            self.assertEqual(self.write(C.byref(result), buf, len(buf)), 0)
            self.assertEqual(buf.raw, before)
        for field, value in (('scale', UNIT * 11), ('model_hash', 0), ('hash_name', b'x' * 64)):
            result = self.decode(RAMP)
            setattr(result.props[0], field, value)
            before = buf.raw
            self.assertEqual(self.write(C.byref(result), buf, len(buf)), 0)
            self.assertEqual(buf.raw, before)
