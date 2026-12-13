"""Exercise the construction tools over real MCP stdio with side effects blocked."""

import json
import subprocess
import sys
import unittest
from pathlib import Path

if __package__:
    from .test_offline_feature_tools import OFFLINE_RUNNER
else:
    from test_offline_feature_tools import OFFLINE_RUNNER

SERVER = Path(__file__).with_name('server.py').resolve()


def call(name, arguments):
    return 'tools/call', {'name': name, 'arguments': arguments}


def reject_constant(value):
    raise ValueError(f'not a JSON number: {value}')


def placement(handle, x: float = 0, **extra):
    return {'handle': handle, 'model': '0x2a', 'label': 'Placé 📐',
            'transform': {'X': x, 'Y': 0, 'Z': 0, 'Pitch': 0, 'Roll': 0, 'Yaw': 0},
            'scale': 1, 'frozen': True, 'visible': True, **extra}


class BuildFeatureToolsTest(unittest.TestCase):
    def exchange(self, wire):
        proc = subprocess.run([sys.executable, '-B', '-I', '-c', OFFLINE_RUNNER, str(SERVER)],
                              input=wire, text=True, capture_output=True, timeout=15)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stderr, '')
        return [json.loads(line, parse_constant=reject_constant) for line in proc.stdout.splitlines()]

    def request(self, *requests):
        messages = [('initialize', {}), *requests]
        wire = ''.join(json.dumps(dict(jsonrpc='2.0', id=i, method=method, params=params)) + '\n'
                       for i, (method, params) in enumerate(messages))
        replies = self.exchange(wire)
        self.assertEqual([reply['id'] for reply in replies], list(range(len(messages))))
        return [reply['result'] for reply in replies[1:]]

    def payload(self, result):
        self.assertFalse(result.get('isError'), result)
        return json.loads(result['content'][0]['text'], parse_constant=reject_constant)

    def assert_tool_error(self, name, result):
        self.assertTrue(result.get('isError'), result)
        self.assertIn(name, result['content'][0]['text'])
        return result['content'][0]['text']

    def test_measure_reports_signed_delta_and_distances_offline(self):
        listing, report = self.request(('tools/list', {}), call('build_measure', {
            'start': [4, -2, 1], 'end': [1, 2, 13],
        }))
        specs = [spec for spec in listing['tools'] if spec['name'] == 'build_measure']
        self.assertEqual(len(specs), 1)
        spec = specs[0]
        self.assertEqual(spec['annotations'], {'readOnlyHint': True, 'openWorldHint': False})
        self.assertFalse(spec['inputSchema']['additionalProperties'])
        self.assertEqual(self.payload(report), {
            'delta': [-3, 4, 12], 'distance': 13, 'horizontal_distance': 5,
        })

    def test_measure_rejects_nonfinite_overflow_and_invalid_arguments(self):
        name = 'build_measure'
        bad = [None, [], {}, {'start': [0, 0, 0], 'end': [1, 2]},
               {'start': [0, 0, 0], 'end': [True, 2, 3]},
               {'start': [0, 0, 0], 'end': [float('nan'), 2, 3]},
               {'start': [-1e308, 0, 0], 'end': [1e308, 0, 0]},
               {'start': [0, 0, 0], 'end': [1, 2, 3], 'path': '/tmp/input'}]
        *errors, ping = self.request(*(call(name, args) for args in bad), ('ping', {}))
        for args, result in zip(bad, errors):
            with self.subTest(arguments=args):
                self.assert_tool_error(name, result)
        self.assertEqual(ping, {})

    def test_projected_width_uses_bounded_boundary_samples(self):
        name = 'build_projected_width'
        args = {'start_boundary': [[-2, 0, 0], [1, 8, 0]],
                'end_boundary': [[6, -8, 2], [4, -4, 1]], 'axis': [2, 0, 0]}
        bad = [{'axis': [0, 0, 0]}, {'start_boundary': []},
               {'end_boundary': 'path.xml'}, {'end_boundary': [[0, 0, 0]] * 1025}]
        report, *errors = self.request(call(name, args),
                                      *(call(name, {**args, **patch}) for patch in bad))
        self.assertEqual(self.payload(report), {'projected_width': 3})
        for result in errors:
            self.assert_tool_error(name, result)

    def test_transform_converts_both_directions_and_snaps_the_local_grid(self):
        name = 'build_transform'
        anchor = {'origin': [10, 20, 30], 'yaw_degrees': 90}
        forward = {**anchor, 'operation': 'local_to_world', 'point': [2, 0, 3]}
        inverse = {**anchor, 'operation': 'world_to_local', 'point': [10, 22, 33]}
        snap = {**anchor, 'operation': 'snap_local', 'point': [0.5, -1.5, 0], 'grid_step': 1}
        world_snap = {**anchor, 'operation': 'snap_world', 'point': [10.1, 21.1, 30.9], 'grid_step': 1}
        bad = [{**forward, 'operation': []}, {**forward, 'yaw_degrees': False},
               {**forward, 'grid_step': 1}, {**snap, 'grid_step': 0},
               {key: value for key, value in snap.items() if key != 'grid_step'}]
        reports = self.request(*(call(name, args) for args in (forward, inverse, snap, world_snap, *bad)))
        for result, point in zip(reports[:4], ([10, 22, 33], [2, 0, 3], [1, -2, 0], [10, 21, 31])):
            actual = self.payload(result)['point']
            self.assertEqual(len(actual), 3)
            for value, expected in zip(actual, point):
                self.assertAlmostEqual(value, expected)
        for result in reports[4:]:
            self.assert_tool_error(name, result)

    def test_scene_diff_preserves_source_ids_unicode_and_extension_fields(self):
        changed_id = (1 << 64) - 1
        before = [placement(1), placement(2), placement(changed_id, metadata={'tag': 'a'})]
        after = [placement(3), placement(changed_id, metadata={'tag': 'b'}), placement(2, 4)]
        report, = self.request(call('scene_diff', {'before': before, 'after': after}))
        diff = self.payload(report)
        self.assertEqual({key: [row['handle'] for row in rows] for key, rows in diff.items()},
                         {'added': [3], 'removed': [1], 'moved': [2], 'changed': [changed_id]})
        self.assertEqual(diff['changed'][0]['after'], after[1])
        self.assertEqual(diff['changed'][0]['fields'], ['metadata'])

    def test_scene_diff_rejects_malformed_oversized_or_nonfinite_snapshots(self):
        name = 'scene_diff'
        bad = ['scene.json', [placement(True)], [placement(1)] * 2,
               [placement(1, float('inf'))], [placement(1, metadata={'x': 'a' * 4097})],
               [placement(1, metadata={'x': '\ud800'})],
               [placement(1, metadata={'x': [[[[[[[[[[[0]]]]]]]]]]]})],
               [placement(i) for i in range(1, 1026)]]
        *errors, ping = self.request(*(call(name, {'before': value, 'after': []}) for value in bad),
                                     ('ping', {}))
        for result in errors:
            self.assert_tool_error(name, result)
        self.assertEqual(ping, {})

    def test_stdio_recovers_from_scene_data_exceeding_parser_recursion_limit(self):
        deep = '[' * 2000 + '0' + ']' * 2000
        request = ('{"jsonrpc":"2.0","id":1,"method":"tools/call","params":'
                   '{"name":"scene_diff","arguments":{"before":' + deep + ',"after":[]}}}\n')
        error, ping = self.exchange(request + '{"jsonrpc":"2.0","id":2,"method":"ping"}\n')
        self.assertIsNone(error['id'])
        self.assertEqual(error['error']['code'], -32700)
        self.assertEqual(ping, {'jsonrpc': '2.0', 'id': 2, 'result': {}})

    def test_layer_export_returns_validated_xml_without_loading_it(self):
        from test_scene_layer_export import scene, prop, rows, REFERENCE
        source = scene(prop(9), REFERENCE, prop(2))
        deck, lights = rows(source)
        args = {'xml': source.decode(), 'layers': {'deck': [deck], 'lights': [lights]},
                'selected_layers': ['deck'], 'model_catalog': [42]}
        name = 'scene_layer_export'
        listing, report, incomplete, untrusted = self.request(
            ('tools/list', {}), call(name, args),
            call(name, {**args, 'layers': {'deck': [deck]}}),
            call(name, {**args, 'model_catalog': [True]}),
        )
        spec, = (spec for spec in listing['tools'] if spec['name'] == name)
        self.assertEqual(spec['annotations'], {'readOnlyHint': True, 'openWorldHint': False})
        result = self.payload(report)
        self.assertEqual(result['xml'].encode(), scene(prop(9), REFERENCE))
        self.assertIn('all source placement IDs', self.assert_tool_error(name, incomplete))
        self.assertIn('model_catalog', self.assert_tool_error(name, untrusted))

    def test_layer_plan_requires_exact_base_revision_and_preserves_unselected_layers(self):
        base = {'deck': [placement(1)], 'lights': [placement(2)], 'empty': []}
        desired = {'deck': [placement(1, 4)], 'lights': [placement(2, 8)], 'empty': []}
        revision_result, = self.request(call('scene_revision', {'scene': base}))
        revision = self.payload(revision_result)['revision']
        self.assertRegex(revision, '^[0-9a-f]{64}$')
        name = 'scene_layer_plan'
        args = {'base': base, 'desired': desired, 'selected_layers': ['deck'],
                'expected_base_revision': revision}
        listing, report, stale, crosses, duplicate, unknown = self.request(
            ('tools/list', {}), call(name, args),
            call(name, {**args, 'base': {**base, 'lights': [placement(2, 9)]}}),
            call(name, {**args, 'desired': {**desired, 'deck': [],
                                           'lights': [placement(1), placement(2)]}}),
            call(name, {**args, 'selected_layers': ['deck', 'deck']}),
            call(name, {**args, 'selected_layers': ['other']}),
        )
        specs = {spec['name']: spec for spec in listing['tools']}
        expected = {'build_measure', 'build_projected_width', 'build_transform',
                    'scene_diff', 'scene_revision', 'scene_layer_plan'}
        for tool_name in expected:
            self.assertEqual(specs[tool_name]['annotations'], {'readOnlyHint': True, 'openWorldHint': False})
            self.assertFalse(specs[tool_name]['inputSchema']['additionalProperties'])
        plan = self.payload(report)
        self.assertEqual(plan['base_revision'], revision)
        self.assertEqual(plan['selected_layers'], ['deck'])
        self.assertEqual(plan['result_layers'], {**base, 'deck': desired['deck']})
        self.assertEqual([row['handle'] for row in plan['diff']['moved']], [1])
        self.assertIn('stale base revision', self.assert_tool_error(name, stale))
        self.assertIn('crosses the selection boundary', self.assert_tool_error(name, crosses))
        self.assertIn('duplicate layer name', self.assert_tool_error(name, duplicate))
        self.assertIn('unknown selected layer', self.assert_tool_error(name, unknown))
        result, = self.request(call('scene_revision', {'scene': plan['result_layers']}))
        self.assertEqual(self.payload(result)['revision'], plan['result_revision'])
