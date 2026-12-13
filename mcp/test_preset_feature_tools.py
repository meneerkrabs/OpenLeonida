"""Host-only tests of the preset feature registry and JSON boundary."""

import json
from pathlib import Path
import subprocess
import sys
import unittest

if __package__:
    from . import preset_feature_tools as adapter
else:
    import preset_feature_tools as adapter


PRESET = {
    'version': 1,
    'position': {'x': 1, 'y': 2, 'z': 3},
    'camera': {'pitch': 0, 'yaw': 180, 'roll': 0},
    'time': {'hour': 23, 'minute': 59, 'second': 59},
    'weather': 'CLEAR',
}
ALL_FIELDS = ['position', 'camera', 'time', 'weather']


def photo_args(**changes):
    return {'preset': PRESET, 'readable': ALL_FIELDS, 'writable': ALL_FIELDS, **changes}


def call(name, arguments):
    result = adapter.invoke(name, json.loads(json.dumps(arguments)))
    return json.loads(json.dumps(result, allow_nan=False))


class PhotoToolsTests(unittest.TestCase):
    def test_plan_orders_supported_steps_and_does_not_apply(self):
        plan = call('photo_preset_plan', photo_args(writable=['camera', 'position'], readable=['camera']))
        self.assertEqual(plan['mode'], 'plan_only')
        self.assertIs(plan['applied'], False)
        self.assertEqual(plan['capability_source'], 'caller_provided')
        self.assertEqual(plan['steps'], [
            {'field': 'position', 'target': PRESET['position']},
            {'field': 'camera', 'target': PRESET['camera']},
        ])
        self.assertEqual(plan['unsupported_writes'], ['time', 'weather'])
        self.assertEqual(plan['unverifiable'], ['position', 'time', 'weather'])

    def test_plan_rejects_bad_json_shapes_and_capabilities(self):
        for args in (None, {}, photo_args(preset={**PRESET, 'version': True}),
                     photo_args(writable=['position'] * 2), photo_args(readable=['zoom']),
                     photo_args(writable=['position'] * 5), photo_args(apply=True),
                     photo_args(preset={**PRESET, 'weather': 'x' * 65}),
                     photo_args(preset={**PRESET, 'position': {'x': float('nan'), 'y': 0, 'z': 0}}),
                     photo_args(preset={**PRESET, 'camera': []})):
            with self.subTest(args=args), self.assertRaises(ValueError):
                call('photo_preset_plan', args)

    def test_comparison_wraps_angles_and_time_without_claiming_application(self):
        readback = {'position': PRESET['position'], 'weather': 'CLEAR',
                    'camera': {'pitch': 0, 'yaw': -180, 'roll': 0},
                    'time': {'hour': 0, 'minute': 0, 'second': 0}}
        result = call('photo_preset_compare', photo_args(readback=readback))
        self.assertEqual(result['mode'], 'comparison_only')
        self.assertIs(result['applied'], False)
        self.assertEqual(result['readback_source'], 'caller_provided')
        self.assertIs(result['full_match'], True)
        self.assertEqual([check['status'] for check in result['checks']], ['match'] * 4)
        exact = call('photo_preset_compare', photo_args(readback=readback, tolerances={'time': 0}))
        self.assertEqual(exact['checks'][1], {'field': 'time', 'status': 'mismatch'})

    def test_comparison_distinguishes_missing_unsupported_and_unwritable(self):
        result = call('photo_preset_compare', photo_args(
            readback={'time': None, 'weather': 'CLEAR', 'camera': PRESET['camera']},
            readable=['position', 'time', 'camera'], writable=['position', 'time', 'weather'],
        ))
        self.assertEqual({row['field']: row['status'] for row in result['checks']},
                         {'position': 'missing', 'time': 'missing', 'weather': 'unsupported',
                          'camera': 'match'})
        self.assertEqual(result['unsupported_writes'], ['camera'])
        self.assertIs(result['full_match'], False)

    def test_comparison_validates_partial_readbacks_and_tolerances(self):
        for args in (photo_args(), photo_args(readback=None), photo_args(readback={'weather': 3}),
                     photo_args(readback={'time': {'hour': 0}}), photo_args(readback={'zoom': 1}),
                     photo_args(readback={}, tolerances={'position': True}),
                     photo_args(readback={}, tolerances={'orientation': 181}),
                     photo_args(readback={}, tolerances={'time': float('inf')}),
                     photo_args(readback={}, tolerances={'weather': 0})):
            with self.subTest(args=args), self.assertRaisesRegex(ValueError, 'photo_preset_compare:'):
                call('photo_preset_compare', args)


def favorites(*ids):
    return {'version': 1, 'ids': list(ids)}


class FavoritesToolsTests(unittest.TestCase):
    def test_resolve_keeps_unknown_ids_in_order(self):
        if __package__:
            from .menu_index import load_menu_index
        else:
            from menu_index import load_menu_index
        known, = load_menu_index().search('salon perez', kind='location', limit=1)
        missing = 'location:Missing'
        document = favorites(missing, known.id)
        result = call('favorites_resolve', {'favorites': document})
        self.assertEqual(result['source'], 'compiled_in_menu_tables')
        self.assertEqual(result['favorites'], document)
        self.assertEqual(result['matches'], [
            {'id': missing, 'entry': None},
            {'id': known.id, 'entry': {'kind': known.kind, 'label': known.label, 'path': list(known.path)}},
        ])

    def test_add_and_remove_only_return_documents(self):
        document = favorites('location:One')
        args = {'favorites': document, 'id': 'location:Two'}
        added = adapter.invoke('favorites_add', args)
        self.assertIs(added['persisted'], False)
        self.assertTrue(added['changed'])
        self.assertEqual(added['favorites'], favorites('location:One', 'location:Two'))
        self.assertEqual(document, favorites('location:One'))
        self.assertFalse(call('favorites_add', {**args, 'favorites': added['favorites']})['changed'])
        self.assertFalse(call('favorites_remove', args)['changed'])
        removed = call('favorites_remove', {**args, 'favorites': added['favorites']})
        self.assertTrue(removed['changed'])
        self.assertIs(removed['persisted'], False)
        self.assertEqual(removed['favorites'], document)

    def test_favorites_reject_invalid_documents_and_input_overflow(self):
        ids = [f'location:{i}' for i in range(256)]
        for doc in (None, {}, {'version': True, 'ids': []}, {'version': 2, 'ids': []},
                    {'version': 1, 'ids': 'location:One'}, favorites('location:x', 'location:x'),
                    favorites([]), favorites('location:' + 'a' * 128), favorites(*ids, 'location:overflow')):
            with self.subTest(doc=doc), self.assertRaisesRegex(ValueError, 'favorites_resolve:'):
                call('favorites_resolve', {'favorites': doc})
        self.assertFalse(call('favorites_add', {'favorites': favorites(*ids), 'id': ids[-1]})['changed'])
        self.assertEqual(len(call('favorites_add', {
            'favorites': favorites(*ids[:-1]), 'id': ids[-1],
        })['favorites']['ids']), 256)
        with self.assertRaisesRegex(ValueError, 'favorites_add:'):
            call('favorites_add', {'favorites': favorites(*ids), 'id': 'location:overflow'})
        for tool in ('favorites_add', 'favorites_remove'):
            with self.assertRaisesRegex(ValueError, tool + ':'):
                call(tool, {'favorites': favorites(), 'id': 'location:One\n'})
        with self.assertRaisesRegex(ValueError, 'favorites_resolve:'):
            call('favorites_resolve', {'favorites': favorites(), 'path': '/tmp/favorites.json'})


class RegistryTests(unittest.TestCase):
    def test_registry_lists_only_bounded_offline_tools(self):
        specs = json.loads(json.dumps(adapter.TOOL_SPECS, allow_nan=False))
        names = [spec['name'] for spec in specs]
        self.assertEqual(len(names), len(set(names)))
        self.assertEqual(set(names), set(adapter.TOOL_HANDLERS))
        self.assertEqual(set(names), {'photo_preset_plan', 'photo_preset_compare',
                                     'favorites_resolve', 'favorites_add', 'favorites_remove',
                                     'dancer_inventory'})
        for spec in specs:
            self.assertEqual(spec['annotations'], {'readOnlyHint': True, 'openWorldHint': False})
            self.assertIs(spec['inputSchema']['additionalProperties'], False)
        schema = next(spec['inputSchema'] for spec in specs if spec['name'] == 'dancer_inventory')
        self.assertEqual(schema['properties'], {})
        self.assertEqual(schema['required'], [])
        for name in ('dancer_spawn', 'photo_preset_apply', 'native_call', None, []):
            with self.assertRaisesRegex(ValueError, 'unknown preset feature tool'):
                call(name, {})

    def test_dancer_inventory_preserves_provenance_without_live_claims(self):
        result = call('dancer_inventory', {})
        self.assertEqual(result['mode'], 'offline_inventory')
        self.assertIs(result['complete'], False)
        self.assertIs(result['runtime_verified'], False)
        self.assertIn('LeonidaMenu/src/tables/decoded.c', result['source'])
        self.assertIn('not a count of all game variants', result['coverage_note'])
        self.assertEqual([row['row_index'] for row in result['confirmed']], [953, 954, 1093])
        for row in result['confirmed']:
            self.assertEqual(set(row), {'row_index', 'label', 'evidence'})
            self.assertTrue(row['evidence'])

    def test_dancer_inventory_rejects_all_arguments(self):
        for args in (None, [], {'command': 'spawn'}, {'path': '/catalog'}):
            with self.assertRaisesRegex(ValueError, 'dancer_inventory:'):
                call('dancer_inventory', args)

    def test_registry_runs_without_writes_network_or_child_processes(self):
        # Audit in a separate interpreter to avoid leaving hooks in other tests.
        runner = '''
import json, os, sys

def block(event, args):
    writing = event == 'open' and args[2] & (os.O_WRONLY | os.O_RDWR | os.O_CREAT | os.O_TRUNC | os.O_APPEND)
    if writing or event.startswith(('socket.', 'subprocess.', 'os.pty')) or event in {
        'os.mkdir', 'os.rename', 'os.remove', 'os.system', 'os.exec', 'os.posix_spawn', 'os.fork',
    }:
        raise AssertionError('unexpected side effect: ' + event)

sys.path.insert(0, sys.argv[1])
sys.addaudithook(block)
from preset_feature_tools import invoke
from menu_index import load_menu_index
calls = json.loads(sys.stdin.read())
entry = load_menu_index().search('salon perez', kind='location', limit=1)[0]
calls['favorites_resolve']['favorites']['ids'].append(entry.id)
for name, arguments in calls.items():
    json.dumps(invoke(name, arguments), allow_nan=False)
'''
        calls = {
            'photo_preset_plan': photo_args(),
            'photo_preset_compare': photo_args(readback={}),
            'favorites_resolve': {'favorites': favorites()},
            'favorites_add': {'favorites': favorites(), 'id': 'location:One'},
            'favorites_remove': {'favorites': favorites('location:One'), 'id': 'location:One'},
            'dancer_inventory': {},
        }
        proc = subprocess.run([sys.executable, '-I', '-B', '-c', runner, str(Path(__file__).resolve().parent)],
                              input=json.dumps(calls), text=True, capture_output=True, timeout=15)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stderr, '')
