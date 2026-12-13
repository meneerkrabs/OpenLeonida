import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

from map_plan import decode
from scene_build_layers import group_layers
from scene_layer_export import export_scene_layers
from scene_preview import MAX_XML_BYTES, preview_scene


CATALOG = {0x2A}
DECLARATION = b'<?xml version="1.0" encoding="UTF-8"?>\n'
OPEN = b'<SpoonerPlacements version="1" name="Deck &amp; walls" author="Builder">'
CLOSE = b'</SpoonerPlacements>'
REFERENCE = b'<ReferenceCoords><X>-1.00</X><Y>+2</Y><Z>3e0</Z></ReferenceCoords>'


def prop(handle):
    return (b'<Placement>\r\n<InitialHandle>%04d</InitialHandle><ModelHash>0X002A</ModelHash>'
            b'<Type>3</Type><HashName>p&#228;nel &amp; rail</HashName><Scale>+1.00</Scale>'
            b'<FrozenPos>TRUE</FrozenPos><IsVisible>false</IsVisible>'
            b'<IsCollisionProof>false</IsCollisionProof>'
            b'<PositionRotation><X>-0.0</X><Y>2e0</Y><Z>3</Z><Pitch>4</Pitch>'
            b'<Roll>5</Roll><Yaw>6</Yaw></PositionRotation>'
            b"<Attachment isAttached='false'/></Placement>" % handle)


def scene(*children):
    return DECLARATION + OPEN + b'\n' + b'\n'.join(children) + b'\n' + CLOSE


def rows(blob):
    report = preview_scene(blob, CATALOG)
    assert report['ready'], report
    return [entry['placement'] for entry in report['entries']]


class SceneLayerExportTests(unittest.TestCase):
    def test_selected_layers_preserve_source_bytes_order_and_reference(self):
        source = scene(prop(9), prop(2), REFERENCE, prop(7), prop(5))
        layers = group_layers(rows(source), {9: 'deck', 2: 'walls', 7: 'lights', 5: 'deck'},
                              ['lights', 'walls', 'deck', 'empty'])
        output = export_scene_layers(source, layers, ['lights', 'empty', 'deck'], CATALOG)
        self.assertEqual(output, scene(prop(9), REFERENCE, prop(7), prop(5)))
        self.assertEqual([row['handle'] for row in rows(output)], [9, 7, 5])
        self.assertEqual(ET.fromstring(output).get('name'), 'Deck & walls')
        self.assertEqual(export_scene_layers(source, layers, tuple(layers), CATALOG), source)

    def test_existing_bridge_fixture_is_readable_by_local_map_decoder(self):
        source = (Path(__file__).with_name('fixtures') / 'bridge.xml').read_bytes()
        original = decode(source)
        catalog = {int(row['model'], 16) for row in original}
        parsed = [entry['placement'] for entry in preview_scene(source, catalog)['entries']]
        layers = group_layers(parsed, {row['handle']: 'odd' if row['handle'] % 2 else 'even'
                                       for row in parsed}, ['odd', 'even'])
        output = export_scene_layers(source, layers, ['odd'], catalog)
        self.assertEqual(decode(output), [row for row in original if row['handle'] % 2])

    def test_preserves_absent_reference_and_utf8_bom(self):
        source = b'\xef\xbb\xbf' + scene(prop(1), prop(2))
        deck, walls = rows(source)
        layers = dict(deck=[deck], walls=[walls])
        output = export_scene_layers(source, layers, ['walls'], CATALOG)
        self.assertEqual(output, b'\xef\xbb\xbf' + scene(prop(2)))
        self.assertIsNone(ET.fromstring(output).find('ReferenceCoords'))

    def test_rejects_empty_unknown_duplicate_and_implicit_selections(self):
        source = scene(prop(1))
        layers = dict(deck=rows(source), empty=[])
        for selected in ([], ['unknown'], ['deck', 'deck'], ['empty'], 'deck', {'deck'}):
            with self.subTest(selected=selected), self.assertRaises(ValueError):
                export_scene_layers(source, layers, selected, CATALOG)

    def test_requires_full_matching_snapshot_even_in_unselected_layers(self):
        source = scene(prop(1), prop(2))
        deck, walls = rows(source)
        for invalid, reason in (
                (dict(deck=[deck]), 'all source placement IDs'),
                (dict(deck=[deck], walls=[dict(walls, handle=3)]), 'all source placement IDs'),
                (dict(deck=[deck], walls=[deck]), 'duplicate placement ID'),
                (dict(deck=[deck], walls=[dict(walls, label='changed')]), 'does not match source'),
                (dict(deck=[dict(deck, note='no XML field')], walls=[walls]), 'does not match source'),
                (dict(deck=[{key: val for key, val in deck.items() if key != 'collision_proof'}],
                      walls=[walls]), 'does not match source')):
            with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, reason):
                export_scene_layers(source, invalid, ['deck'], CATALOG)

    def test_rejects_invalid_original_even_if_selected_placement_is_valid(self):
        deck, walls = rows(scene(prop(1), prop(2)))
        layers = dict(deck=[deck], walls=[walls])
        for source, reason in (
                (scene(prop(1), prop(1)), 'duplicate_id'),
                (scene(prop(1), prop(2).replace(b'0X002A', b'0x63')), 'unknown_model'),
                (scene(prop(1), prop(2).replace(b"isAttached='false'", b"isAttached='true'")),
                 'invalid:Attachment'),
                (scene(prop(1), prop(2), REFERENCE, REFERENCE), 'unexpected scene content'),
                (scene(prop(1), prop(2), REFERENCE.replace(b'<Y>+2</Y>', b'')),
                 'invalid ReferenceCoords'),
                (scene(prop(1), prop(2))[:-1], 'malformed scene XML'),
                (scene(prop(1), prop(2)) + b' ' * MAX_XML_BYTES, 'bounded nonempty XML')):
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                export_scene_layers(source, layers, ['deck'], CATALOG)

    def test_accepts_exact_xml_byte_budget_without_growing_output(self):
        source = scene(prop(1))
        source += b' ' * (MAX_XML_BYTES - len(source))
        self.assertEqual(export_scene_layers(source, dict(deck=rows(source)), ['deck'], CATALOG),
                         source)

    def test_rejects_encoding_declaration_incompatible_with_utf8_bytes(self):
        source = scene(prop(1).replace(b'&#228;', b'\xc3\xa4')).replace(b'UTF-8', b'ISO-8859-1')
        layers = dict(deck=rows(source))
        with self.assertRaisesRegex(ValueError, 'UTF-8 XML declaration'):
            export_scene_layers(source, layers, ['deck'], CATALOG)

    def test_rejects_model_literal_the_local_map_decoder_cannot_import(self):
        source = scene(prop(1), prop(2).replace(b'0X002A', b'00042'))
        deck, walls = rows(source)
        with self.assertRaisesRegex(ValueError, 'map decoder'):
            export_scene_layers(source, dict(deck=[deck], walls=[walls]), ['deck'], CATALOG)

    def test_rejects_namespace_declarations_and_processing_instructions(self):
        original = scene(prop(1))
        layers = dict(deck=rows(original))
        for source in (original.replace(b' version="1"', b' xmlns:x="urn:x" version="1"'),
                       original.replace(b'<Placement>', b'<Placement><?x ignored?>')):
            with self.subTest(source=source), self.assertRaisesRegex(ValueError, 'unsupported XML'):
                export_scene_layers(source, layers, ['deck'], CATALOG)
