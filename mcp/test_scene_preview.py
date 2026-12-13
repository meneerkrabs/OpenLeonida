import unittest
from pathlib import Path


FIXTURE = Path(__file__).parent / 'fixtures' / 'bridge.xml'


def placement(handle='1', model='0x20', x='1', extra=''):
    return f'''<Placement>
      <ModelHash>{model}</ModelHash><Type>3</Type><HashName>sample</HashName>
      <InitialHandle>{handle}</InitialHandle><FrozenPos>true</FrozenPos>
      <IsVisible>false</IsVisible><Scale>1.5</Scale>
      <PositionRotation><X>{x}</X><Y>2</Y><Z>3</Z><Pitch>4</Pitch>
      <Roll>5</Roll><Yaw>6</Yaw></PositionRotation>
      <Attachment isAttached="false" />{extra}
    </Placement>'''


def document(*entries):
    return ('<SpoonerPlacements version="1">' + ''.join(entries)
            + '</SpoonerPlacements>').encode('utf-8')


class ScenePreviewTest(unittest.TestCase):
    def test_preview_distinguishes_known_unknown_and_invalid(self):
        from scene_preview import preview_scene

        blob = document(placement(), placement('2', '33'), placement('3', '0'))
        first = {
            'handle': 1, 'model': '0x20', 'label': 'sample',
            'transform': {'X': 1.0, 'Y': 2.0, 'Z': 3.0, 'Pitch': 4.0, 'Roll': 5.0, 'Yaw': 6.0},
            'scale': 1.5, 'frozen': True, 'visible': False,
        }
        self.assertEqual(preview_scene(blob, {32}), {
            'ready': False, 'unresolved_model_hashes': ['0x21'],
            'entries': [
                {'index': 0, 'id': 1, 'status': 'valid', 'errors': [], 'placement': first},
                {'index': 1, 'id': 2, 'status': 'unknown_model', 'errors': [],
                 'placement': {**first, 'handle': 2, 'model': '0x21'}},
                {'index': 2, 'id': 3, 'status': 'invalid', 'errors': ['invalid:ModelHash'],
                 'placement': None},
            ],
        })

    def test_duplicate_ids_invalidate_every_occurrence_even_when_a_row_is_invalid(self):
        from scene_preview import preview_scene

        result = preview_scene(document(placement('007'), placement('8'),
                                        placement('7', '55', x='1e999')), {32})
        self.assertFalse(result['ready'])
        self.assertEqual(result['unresolved_model_hashes'], ['0x37'])
        self.assertEqual([(r['id'], r['status'], r['errors']) for r in result['entries']], [
            (7, 'invalid', ['duplicate_id']),
            (8, 'valid', []),
            (7, 'invalid', ['invalid:PositionRotation', 'duplicate_id']),
        ])
        self.assertEqual([r['placement'] is None for r in result['entries']], [True, False, True])

    def test_ambiguous_id_fields_do_not_hide_a_cross_entry_duplicate(self):
        from scene_preview import preview_scene

        blob = document(placement('7'), placement('8', extra='<InitialHandle>07</InitialHandle>'))
        result = preview_scene(blob, {32})
        self.assertEqual([(r['id'], r['errors'], r['placement']) for r in result['entries']], [
            (7, ['duplicate_id'], None),
            (None, ['duplicate:InitialHandle', 'duplicate_id'], None),
        ])

    def test_bridge_fixture_matches_reference_decoder(self):
        from map_plan import decode
        from scene_preview import preview_scene

        blob = FIXTURE.read_bytes()
        rows = decode(blob)
        preview = preview_scene(blob, {int(row['model'], 16) for row in rows})
        self.assertEqual(preview, {
            'ready': True, 'unresolved_model_hashes': [],
            'entries': [{'index': i, 'id': row['handle'], 'status': 'valid', 'errors': [],
                         'placement': {**row, **({'collision_proof': False} if i >= 5 else {})}}
                        for i, row in enumerate(rows)],
        })

    def test_bad_envelopes_and_over_limit_inputs_are_rejected(self):
        from scene_preview import MAX_ENTRIES, MAX_XML_BYTES, preview_scene

        xml = document(placement())
        cases = (
            (b'x' * (MAX_XML_BYTES + 1), 'expected bounded nonempty XML bytes'),
            (xml.decode().encode('utf-16'), 'expected UTF-8 XML'),
            (b'<!DOCTYPE SpoonerPlacements [<!ENTITY x "a">]>' + xml, 'unsupported XML markup'),
            (b'<SpoonerPlacements', 'malformed scene XML'),
            (xml.replace(b'version="1"', b'version="2"'), 'not Spooner v1'),
            (document(), 'empty scene'),
            (document('<Other/>'), 'unexpected scene content'),
            (document(*(['<Placement/>'] * (MAX_ENTRIES + 1))), 'too many placements'),
        )
        for blob, error in cases:
            with self.subTest(error=error), self.assertRaisesRegex(ValueError, f'^{error}$'):
                preview_scene(blob, set())

    def test_unknown_hashes_are_unique_in_first_seen_order(self):
        from scene_preview import preview_scene

        blob = document(placement(model='0xFFFFFFFFFFFFFFFF'), placement('2', '1'),
                        placement('3', '18446744073709551615'))
        report = preview_scene(blob, frozenset())
        self.assertEqual(report['unresolved_model_hashes'], ['0xffffffffffffffff', '0x1'])
        self.assertEqual([row['status'] for row in report['entries']], ['unknown_model'] * 3)
        with self.assertRaisesRegex(ValueError, '^invalid model catalog$'):
            preview_scene(blob, {True})

    def test_entry_checks_reject_ambiguous_shape_and_do_not_stop_the_report(self):
        from scene_preview import preview_scene

        first = placement(extra='<Scale>2</Scale>').replace('<Type>3', '<Type>2')
        second = (placement('2').replace('isAttached="false"', 'isAttached="true"')
                  .replace('<FrozenPos>true</FrozenPos>', '<FrozenPos>yes</FrozenPos>')
                  .replace('<HashName>sample</HashName>', ''))
        result = preview_scene(document(first, second, placement('3')), {32})
        self.assertEqual([r['errors'] for r in result['entries']], [
            ['invalid:Type', 'duplicate:Scale'],
            ['missing:HashName', 'invalid:FrozenPos', 'invalid:Attachment'],
            [],
        ])


class SceneUndoTest(unittest.TestCase):
    def test_only_confirmed_current_incarnations_from_target_load_are_planned(self):
        from scene_preview import EntityIdentity, OwnedHandle, plan_undo

        a = EntityIdentity('target', 'generation-a')
        b = EntityIdentity('target', 'generation-b')
        other = EntityIdentity('other', 'generation-a')
        records = [OwnedHandle(10, a, True), OwnedHandle(11, a, False),
                   OwnedHandle(12, other, True), OwnedHandle(13, a, True),
                   OwnedHandle(14, a, True), OwnedHandle(15, a, True),
                   OwnedHandle(16, b, True), OwnedHandle(17, None, True)]
        current = {10: a, 11: a, 12: other, 14: b, 15: other, 16: b, 99: a}
        self.assertEqual(plan_undo('target', records, current), {
            'actions': [
                {'handle': 16, 'expected_load_id': 'target', 'expected_entity_id': 'generation-b'},
                {'handle': 10, 'expected_load_id': 'target', 'expected_entity_id': 'generation-a'},
            ],
            'skipped': [
                {'handle': 11, 'reason': 'ownership_unconfirmed'},
                {'handle': 12, 'reason': 'load_mismatch'},
                {'handle': 13, 'reason': 'current_identity_missing'},
                {'handle': 14, 'reason': 'current_identity_mismatch'},
                {'handle': 15, 'reason': 'current_identity_mismatch'},
                {'handle': 17, 'reason': 'receipt_identity_missing'},
            ],
        })
        self.assertEqual(current, {10: a, 11: a, 12: other, 14: b, 15: other, 16: b, 99: a})
        self.assertEqual(len(records), 8)

    def test_duplicate_receipts_never_authorize_an_action_for_that_handle(self):
        from scene_preview import EntityIdentity, OwnedHandle, plan_undo

        identity = EntityIdentity('target', 'generation-a')
        for last in (OwnedHandle(1, identity, True), OwnedHandle(1, None, False)):
            with self.subTest(last=last):
                receipts = (OwnedHandle(1, identity, True), OwnedHandle(2, identity, True), last)
                self.assertEqual(plan_undo('target', receipts, {1: identity, 2: identity}), {
                    'actions': [{'handle': 2, 'expected_load_id': 'target',
                                 'expected_entity_id': 'generation-a'}],
                    'skipped': [{'handle': 1, 'reason': 'duplicate_handle'},
                                {'handle': 1, 'reason': 'duplicate_handle'}],
                })

    def test_malformed_or_oversized_undo_evidence_fails_closed(self):
        from scene_preview import EntityIdentity, MAX_ENTRIES, OwnedHandle, plan_undo

        identity = EntityIdentity('target', 'generation-a')
        row = OwnedHandle(1, identity, True)
        cases = (
            ((), {True: identity}, 'invalid current snapshot'),
            ((row,), {1: EntityIdentity('target', '')}, 'invalid current snapshot'),
            ((OwnedHandle(True, identity, True),), {1: identity}, 'invalid load receipt'),
            ((OwnedHandle(1, identity, 1),), {1: identity}, 'invalid load receipt'),  # type: ignore[arg-type]
            ((row,) * (MAX_ENTRIES + 1), {}, 'invalid load receipts'),
        )
        for receipts, current, error in cases:
            with self.subTest(error=error), self.assertRaisesRegex(ValueError, f'^{error}$'):
                plan_undo('target', receipts, current)
        self.assertEqual(plan_undo('target', (), {}), {'actions': [], 'skipped': []})
