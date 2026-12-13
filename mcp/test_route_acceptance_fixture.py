"""Replay synthetic route acceptance inputs through the local stdio MCP server."""

import json
from pathlib import Path
import subprocess
import sys
import unittest

from test_offline_feature_tools import OFFLINE_RUNNER


MCP_DIR = Path(__file__).resolve().parent
FIXTURE = MCP_DIR / 'fixtures' / 'acceptance-route.json'
ROUTE_TOOLS = {'route_compare', 'route_start_prepare', 'route_start_verify'}


class RouteAcceptanceFixtureTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fixture = json.loads(FIXTURE.read_text(encoding='utf-8'))

    def test_fixture_is_explicitly_synthetic(self):
        self.assertEqual(self.fixture['schema_version'], 1)
        self.assertEqual(self.fixture['provenance'], 'synthetic_simulation')
        self.assertEqual(set(self.fixture['comparisons']), {
            'same_start_ab', 'skipped_height', 'late_interval',
            'unknown_interval', 'navigation_only',
        })

    def stdio(self, *calls):
        requests = [
            ('initialize', {'protocolVersion': '2025-06-18', 'capabilities': {},
                            'clientInfo': {'name': 'synthetic-route-fixture', 'version': '1'}}),
            ('notifications/initialized', {}),
            ('tools/list', {}),
        ]
        for name, arguments in calls:
            self.assertIn(name, ROUTE_TOOLS)  # Do not dispatch any live tool.
            requests.append(('tools/call', {'name': name, 'arguments': arguments}))
        messages = [dict(jsonrpc='2.0', method=method, params=params,
                         **({} if method.startswith('notifications/') else {'id': index}))
                    for index, (method, params) in enumerate(requests)]
        completed = subprocess.run(
            [sys.executable, '-I', '-B', '-c', OFFLINE_RUNNER, str(MCP_DIR / 'server.py')],
            cwd=MCP_DIR, text=True, encoding='utf-8', capture_output=True, timeout=10,
            input=''.join(json.dumps(message, allow_nan=False) + '\n' for message in messages),
        )
        self.assertEqual(completed.returncode, 0, completed.stderr)
        self.assertEqual(completed.stderr, '')
        replies = [json.loads(line) for line in completed.stdout.splitlines()]
        self.assertEqual([reply['id'] for reply in replies],
                         [message['id'] for message in messages if 'id' in message])
        for reply in replies:
            self.assertEqual(reply['jsonrpc'], '2.0')
            self.assertNotIn('error', reply)
        init, listing, *results = (reply['result'] for reply in replies)
        self.assertEqual(init['serverInfo']['name'], 'openleonida')
        self.assertIn('tools', init['capabilities'])
        tools = [tool for tool in listing['tools'] if tool['name'] in ROUTE_TOOLS]
        self.assertCountEqual([tool['name'] for tool in tools], ROUTE_TOOLS)
        for tool in tools:
            self.assertIs(tool['annotations']['readOnlyHint'], True)
            self.assertIs(tool['annotations']['openWorldHint'], False)
        decoded = []
        for result in results:
            self.assertFalse(result.get('isError', False), result)
            content, = result['content']
            self.assertEqual(content['type'], 'text')
            payload = json.loads(content['text'])
            self.assert_supplied_only(payload)
            decoded.append(payload)
        return decoded

    def assert_supplied_only(self, payload):
        self.assertEqual(payload['provenance'], 'externally_supplied')
        self.assertIs(payload['hardware_proven'], False)

    def start_args(self, side):
        trial = self.fixture['trials'][side]
        prepare = {'preset': self.fixture['preset'], 'baseline': trial['baseline']}
        verify = {**prepare, **{key: trial[key] for key in (
            'observed', 'reposition_count', 'repositions',
        )}}
        return prepare, verify

    def compare_args(self, case_name):
        case = self.fixture['comparisons'][case_name]
        args = {key: self.fixture[key] for key in ('checkpoints', 'rules')}
        for side in ('a', 'b'):
            args[side] = {
                'version': self.fixture['trials'][side]['version'],
                'telemetry_source': f'synthetic route {case[side]}',
                'samples': self.fixture['samples'][case[side]],
            }
            if case_name == 'navigation_only':
                args[side]['navigation'] = self.fixture['navigation'][side]
        return args

    @staticmethod
    def trace_point(samples, index):
        sample = samples[index]
        return {'sample_index': index, 'timestamp': sample['timestamp'], 'xyz': sample['xyz']}

    def assert_traversal(self, report, trace, checkpoints, hit_indices,
                         failure=None, sample_index=None, pending=None):
        self.assertEqual(report['version'], trace['version'])
        self.assertEqual(report['telemetry_source'], trace['telemetry_source'])
        samples = trace['samples']
        traversal = report['traversal']
        self.assert_supplied_only(traversal)
        self.assertIs(traversal['valid'], failure is None)
        self.assertEqual(traversal['failure'], failure)
        self.assertEqual(traversal['sample_index'], sample_index)
        self.assertEqual(traversal['hits'], [
            {'name': checkpoint['name'], 'sample_index': index,
             'timestamp': samples[index]['timestamp']}
            for checkpoint, index in zip(checkpoints, hit_indices)
        ])
        self.assertEqual(report['last_stable'], self.trace_point(
            samples, (len(samples) if sample_index is None else sample_index) - 1))
        self.assertEqual(report['traversal_fault'], None if failure is None else {
            'reason': failure, 'checkpoint': pending, 'point': self.trace_point(samples, sample_index),
        })

    def assert_comparison(self, name, args, report):
        case = self.fixture['comparisons'][name]
        self.assertEqual(report['checkpoints'], args['checkpoints'])
        self.assertEqual(report['rules'], args['rules'])
        self.assertEqual(report['first_divergence'], case['first_divergence'])
        self.assert_traversal(report['a'], args['a'], args['checkpoints'], **case['expected_a'])
        self.assert_traversal(report['b'], args['b'], args['checkpoints'], [0, 1, 2])
        for side in ('a', 'b'):
            observed = self.fixture['trials'][side]['observed']
            first = args[side]['samples'][0]
            self.assertEqual(first, {key: observed[key] for key in ('timestamp', 'xyz', 'noclip')}
                             | {'authoritative': True, 'teleported': False})
            if name != 'navigation_only':
                self.assertIsNone(report[side]['navigation'])
                self.assertIsNone(report[side]['navigation_fault'])

    def test_same_start_ab_keeps_setup_outside_trace_and_reports_first_fall(self):
        name = 'same_start_ab'
        args = self.compare_args(name)
        prep_a, verify_a = self.start_args('a')
        prep_b, verify_b = self.start_args('b')
        prepared_a, start_a, prepared_b, start_b, report = self.stdio(
            ('route_start_prepare', prep_a), ('route_start_verify', verify_a),
            ('route_start_prepare', prep_b), ('route_start_verify', verify_b),
            ('route_compare', args),
        )
        self.assertEqual([verify_a['reposition_count'], verify_b['reposition_count']], [1, 0])
        for side, prepared, start, verify, needs_setup in (
            ('a', prepared_a, start_a, verify_a, True),
            ('b', prepared_b, start_b, verify_b, False),
        ):
            with self.subTest(side=side):
                self.assertIs(prepared['ok'], True)
                self.assertIs(prepared['requires_reposition'], needs_setup)
                self.assertTrue({'evidence_start', 'evidence_started_at', 'setup_repositions'}
                                .isdisjoint(prepared))
                self.assertIs(start['ok'], True)
                self.assertEqual(start['evidence_start'], verify['observed'])
                self.assertEqual(start['setup_repositions'], verify['repositions'])
                first, *rest = args[side]['samples']
                self.assertEqual(start['evidence_started_at'], first['timestamp'])
                for receipt in start['setup_repositions']:
                    self.assertLess(verify['baseline']['timestamp'], receipt['timestamp'])
                    self.assertLess(receipt['timestamp'], first['timestamp'])
                self.assertTrue(all(sample['timestamp'] > first['timestamp'] for sample in rest))
        pose_keys = ('xyz', 'heading', 'scene_version', 'noclip')
        for key in pose_keys:
            self.assertEqual(start_a['evidence_start'][key], start_b['evidence_start'][key])
            self.assertEqual(start_a['evidence_start'][key], prep_a['preset'][key])
        self.assert_comparison(name, args, report)

    def test_skipped_height_is_not_an_xy_hit(self):
        name = 'skipped_height'
        args = self.compare_args(name)
        landing = args['checkpoints'][1]
        approach = args['a']['samples'][1]['xyz']
        self.assertEqual(approach[:2], landing['xyz'][:2])
        self.assertGreater(abs(approach[2] - landing['xyz'][2]), landing['radius'])
        self.assertEqual(args['a']['samples'][2]['xyz'], args['checkpoints'][2]['xyz'])
        report, = self.stdio(('route_compare', args))
        self.assert_comparison(name, args, report)

    def test_late_and_unknown_intervals_fail_without_fabricating_divergence(self):
        late = self.compare_args('late_interval')
        unknown = self.compare_args('unknown_interval')
        samples = late['a']['samples']
        self.assertGreater(samples[-1]['timestamp'] - samples[-2]['timestamp'], late['rules']['max_gap'])
        self.assertIsNone(unknown['a']['samples'][-1]['teleported'])
        self.assertEqual(unknown['a']['samples'][-1]['xyz'], unknown['checkpoints'][-1]['xyz'])
        reports = self.stdio(('route_compare', late), ('route_compare', unknown))
        for name, args, report in zip(('late_interval', 'unknown_interval'), (late, unknown), reports):
            with self.subTest(case=name):
                self.assert_comparison(name, args, report)

    def test_stale_replay_of_a_readback_against_b_baseline_is_rejected(self):
        replay = self.fixture['stale_replay']
        _, verify_a = self.start_args(replay['observed_from'])
        _, verify_b = self.start_args(replay['verify_against'])
        old, fresh, replayed = self.stdio(
            ('route_start_verify', verify_a), ('route_start_verify', verify_b),
            ('route_start_verify', {**verify_b, 'observed': verify_a['observed']}),
        )
        self.assertIs(old['ok'], True)
        self.assertIs(fresh['ok'], True)
        self.assertLess(old['evidence_started_at'], verify_b['baseline']['timestamp'])
        self.assertEqual(replayed, {
            'ok': False, 'reason': replay['reason'],
            'provenance': 'externally_supplied', 'hardware_proven': False,
        })

    def test_navigation_only_divergence_does_not_change_traversal_or_invent_location(self):
        name = 'navigation_only'
        args = self.compare_args(name)
        report, = self.stdio(('route_compare', args))
        self.assert_comparison(name, args, report)
        for side in ('a', 'b'):
            navigation = report[side]['navigation']
            supplied = args[side]['navigation']
            for key in ('source', 'waypoints'):
                self.assertEqual(navigation[key], supplied[key])
            for key, value in supplied['stop'].items():
                self.assertEqual(navigation['stop'][key], value)
            self.assertIsNone(navigation['sample_index'])
        self.assertEqual(report['a']['navigation_fault'], {
            'reason': 'no_route', 'checkpoint': 'upper_landing', 'point': None,
        })
        self.assertIsNone(report['b']['navigation_fault'])


if __name__ == '__main__':
    unittest.main()
