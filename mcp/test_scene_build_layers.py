import json
import unittest
from pathlib import Path
from typing import Any

from map_plan import decode
from scene_build_layers import diff_scenes, group_layers, plan_layer_reload, scene_revision
from scene_preview import MAX_ENTRIES, preview_scene


class GroupLayersTests(unittest.TestCase):
    def test_explicit_groups_keep_empty_layers_and_copy_metadata(self):
        rows = [placement(5, note={'text': ['draft']}), placement(3), placement(1)]
        groups = group_layers(rows, {5: 'deck', 3: 'walls', 1: 'deck'},
                              ['deck', 'walls', 'lights'])
        self.assertEqual(groups, {'deck': [rows[0], rows[2]], 'walls': [rows[1]], 'lights': []})
        groups['deck'][0]['note']['text'].append('revised')
        self.assertEqual(rows[0]['note']['text'], ['draft'])

    def test_rejects_missing_extra_and_unknown_assignments(self):
        for mapping in ({}, {1: 'deck', 2: 'deck'}, {1: 'typo'}, {True: 'deck'}):
            with self.subTest(mapping=mapping), self.assertRaises(ValueError):
                group_layers([placement(1)], mapping, ['deck'])

    def test_rejects_duplicate_layer_declarations(self):
        with self.assertRaisesRegex(ValueError, 'duplicate layer'):
            group_layers([], {}, ['deck', 'deck'])


def placement(handle, *, x=0, **fields) -> dict[str, Any]:
    return dict(handle=handle, model='0x2a', label='panel', scale=1.0,
                frozen=True, visible=True,
                transform=dict(X=x, Y=0, Z=0, Pitch=0, Roll=0, Yaw=0), **fields)


class SceneDiffTests(unittest.TestCase):
    def test_classifies_by_handle_not_label_model_or_list_position(self):
        base = [placement(5), placement(4), placement(3), placement(2)]
        target = [placement(2), placement(3, x=10), placement(6),
                  dict(placement(4, x=3), visible=False)]
        result = diff_scenes(base, target)
        self.assertEqual({key: [row['handle'] for row in rows] for key, rows in result.items()},
                         {'added': [6], 'removed': [5], 'moved': [3], 'changed': [4]})
        self.assertEqual(result['moved'][0]['fields'], ['transform'])
        self.assertEqual(result['changed'][0]['fields'], ['transform', 'visible'])
        self.assertEqual(result['removed'][0]['before'], base[0])
        self.assertIsNone(result['removed'][0]['after'])
        self.assertIsNone(result['added'][0]['before'])
        self.assertEqual(result['added'][0]['after'], target[2])

    def test_rejects_duplicate_ids_in_either_input(self):
        duplicate = [placement(1), placement(1, x=2)]
        for before, after in ((duplicate, []), ([], duplicate)):
            with self.subTest(before=before), self.assertRaisesRegex(ValueError, 'duplicate'):
                diff_scenes(before, after)

    def test_decoder_and_preview_placement_formats(self):
        fixture = Path(__file__).with_name('fixtures') / 'bridge.xml'
        blob = fixture.read_bytes()
        base = decode(blob)
        preview = preview_scene(blob, {int(row['model'], 16) for row in base})
        self.assertTrue(preview['ready'])
        rows = [entry['placement'] for entry in preview['entries']]
        diff = diff_scenes(base, rows)
        self.assertFalse(any(diff[key] for key in ('added', 'removed', 'moved')))
        self.assertEqual([entry['handle'] for entry in diff['changed']],
                         sorted(row['handle'] for row in rows if 'collision_proof' in row))
        self.assertTrue(all(entry['fields'] == ['collision_proof'] for entry in diff['changed']))


class LayerReloadTests(unittest.TestCase):
    def setUp(self):
        self.base = {'deck': [placement(1), placement(2)],
                     'lights': [placement(3, collision_proof=False, note={'author': 'build'})]}
        self.target = {'deck': [placement(1, x=42), placement(4)], 'lights': [placement(5)]}
        self.revision = scene_revision(self.base)

    def test_selected_diff_ignores_outside_additions_and_removals(self):
        plan = plan_layer_reload(self.base, self.target, ['deck'],
                                 expected_base_revision=self.revision)
        self.assertEqual(plan['base_revision'], self.revision)
        self.assertEqual(plan['selected_layers'], ['deck'])
        self.assertEqual(plan['result_layers'], {'deck': self.target['deck'],
                                                'lights': self.base['lights']})
        self.assertEqual(plan['result_revision'], scene_revision(plan['result_layers']))
        self.assertEqual({key: [row['handle'] for row in rows] for key, rows in plan['diff'].items()},
                         {'added': [4], 'removed': [2], 'moved': [1], 'changed': []})
        json.dumps(plan, allow_nan=False)
        plan['result_layers']['lights'][0]['note']['author'] = 'edited'
        self.assertEqual(self.base['lights'][0]['note']['author'], 'build')

    def test_stale_even_if_only_non_selected_content_changed(self):
        self.base['lights'][0]['note']['author'] = 'new base'
        with self.assertRaisesRegex(ValueError, 'stale'):
            plan_layer_reload(self.base, self.target, ['deck'], expected_base_revision=self.revision)

    def test_revision_depends_on_row_order_but_not_dict_key_order(self):
        reverse_keys = dict(reversed(list(self.base.items())))
        self.assertEqual(self.revision, scene_revision(reverse_keys))
        self.base['deck'].reverse()
        self.assertNotEqual(self.revision, scene_revision(self.base))

    def test_unknown_selected_or_snapshot_layers_fail_closed(self):
        for selected in (['typo'], ['deck', 'deck'], []):
            with self.subTest(selected=selected), self.assertRaises(ValueError):
                plan_layer_reload(self.base, self.target, selected, expected_base_revision=self.revision)
        self.target['typo'] = []
        with self.assertRaisesRegex(ValueError, 'layers'):
            plan_layer_reload(self.base, self.target, ['deck'], expected_base_revision=self.revision)

    def test_rejects_duplicate_ids_across_layers_even_outside_selection(self):
        self.target.update(extra=[])
        self.base.update(extra=[])
        revision = scene_revision(self.base)
        self.target['extra'] = self.target['lights'][:]
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            plan_layer_reload(self.base, self.target, ['deck'], expected_base_revision=revision)

    def test_rejects_transfer_across_selection_boundary_in_either_direction(self):
        for target in ({'deck': [], 'lights': [placement(1)]},
                       {'deck': [placement(3)], 'lights': []}):
            with self.subTest(target=target), self.assertRaisesRegex(ValueError, 'selection boundary'):
                plan_layer_reload(self.base, target, ['deck'], expected_base_revision=self.revision)

    def test_transfer_between_selected_layers_preserves_identity(self):
        target = {'deck': [placement(1)], 'lights': [placement(2), *self.base['lights']]}
        plan = plan_layer_reload(self.base, target, ['deck', 'lights'],
                                 expected_base_revision=self.revision)
        self.assertEqual(plan['diff']['changed'], [dict(handle=2, fields=[],
                         before_layer='deck', after_layer='lights',
                         before=placement(2), after=placement(2))])
        self.assertFalse(any(plan['diff'][key] for key in ('added', 'removed', 'moved')))

    def test_empty_selected_layer_removes_only_its_contents(self):
        self.target['deck'] = []
        plan = plan_layer_reload(self.base, self.target, ['deck'], expected_base_revision=self.revision)
        self.assertEqual([row['handle'] for row in plan['diff']['removed']], [1, 2])
        self.assertEqual(plan['result_layers']['lights'], self.base['lights'])

    def test_combined_result_respects_global_placement_limit(self):
        rows = [placement(index + 1) for index in range(MAX_ENTRIES)]
        base = {'deck': [], 'lights': rows}
        target = {'deck': [placement(MAX_ENTRIES + 1)], 'lights': []}
        with self.assertRaisesRegex(ValueError, 'too many placements'):
            plan_layer_reload(base, target, ['deck'], expected_base_revision=scene_revision(base))

    def test_nested_or_nonfinite_metadata_cannot_bypass_limits(self):
        circular = []
        circular.append(circular)
        for note in (circular, 'a' * 4097, float('nan'), {'list': [1] * 128}):
            with self.subTest(note=note), self.assertRaises(ValueError):
                scene_revision({'deck': [placement(1, note=note)]})

    def test_revision_rejects_surrogate_text_instead_of_aliasing_real_unicode(self):
        scene_revision({'deck': [placement(1, note='\U0001f600')]})
        with self.assertRaises(ValueError):
            scene_revision({'deck': [placement(1, note='\ud83d\ude00')]})
