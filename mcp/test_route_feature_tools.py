"""Exercise the offline adapter at its decoded-JSON boundary."""

import json
import unittest
from typing import Any


def sample(t, xyz):
    return dict(timestamp=t, xyz=xyz, authoritative=True, noclip=False, teleported=False)


def comparison() -> dict[str, Any]:
    return {
        'checkpoints': [{'name': 'entry', 'xyz': [0, 0, 3], 'radius': 0.1},
                        {'name': 'exit', 'xyz': [2, 0, 3], 'radius': 0.1}],
        'a': {'version': 'before', 'telemetry_source': 'caller trace A',
              'samples': [sample(0, [0, 0, 3]), sample(.5, [0, 0, 0])]},
        'b': {'version': 'after', 'telemetry_source': 'caller trace B',
              'samples': [sample(0, [0, 0, 3]), sample(.5, [2, 0, 3])]},
    }


def start() -> dict[str, Any]:
    pose = dict(xyz=[1, 2, 3], heading=90, scene_version='build-a', noclip=False)
    return {'preset': {**pose, 'version': 1},
            'baseline': {**pose, 'timestamp': 5, 'xyz': [0, 0, 0]}}


def readback() -> dict[str, Any]:
    args = start()
    args['observed'] = {key: value for key, value in args['preset'].items() if key != 'version'}
    args['observed']['timestamp'] = 7
    args['reposition_count'] = 1
    args['repositions'] = [dict(timestamp=6, xyz=[1, 2, 3], heading=90)]
    return args


def call(name: str, args: object) -> Any:
    from route_feature_tools import HANDLERS

    result = HANDLERS[name](json.loads(json.dumps(args)))
    assert result == json.loads(json.dumps(result, allow_nan=False))
    return result


class RouteFeatureToolsTest(unittest.TestCase):
    def test_comparison_reports_observed_fall_at_trace_point_not_checkpoint_center(self):
        report = call('route_compare', comparison())
        self.assertEqual(report['provenance'], 'externally_supplied')
        self.assertIs(report['hardware_proven'], False)
        self.assertEqual(report['first_divergence']['traversal'], ['fall', 'reached'])
        self.assertEqual(report['a']['telemetry_source'], 'caller trace A')
        self.assertEqual(report['a']['traversal_fault'], {
            'reason': 'fall', 'checkpoint': 'exit',
            'point': {'sample_index': 1, 'timestamp': .5, 'xyz': [0, 0, 0]},
        })
        self.assertEqual(report['a']['last_stable']['sample_index'], 0)
        self.assertIsNone(report['a']['navigation_fault'])

    def test_independent_navigation_stop_does_not_inherit_traversal_fault_point(self):
        args = comparison()
        for side, reason, pending in [('a', 'no_route', 1), ('b', 'complete', None)]:
            args[side]['navigation'] = {
                'source': 'separate walk plan', 'waypoints': [[0, 0, 3], [2, 0, 3]],
                'stop': {'kind': 'stop', 'reason': reason, 'waypoint_index': pending},
            }
        report = call('route_compare', args)
        self.assertEqual(report['first_divergence']['navigation'], ['no_route', 'reached'])
        self.assertEqual(report['a']['navigation']['source'], 'separate walk plan')
        self.assertEqual(report['a']['navigation_fault'], {
            'reason': 'no_route', 'checkpoint': 'exit', 'point': None,
        })
        args['a']['navigation']['sample_index'] = 1
        linked = call('route_compare', args)['a']
        self.assertEqual(linked['navigation_fault']['point'], linked['traversal_fault']['point'])

    def test_prepare_reports_pose_difference_without_starting_evidence(self):
        report = call('route_start_prepare', start())
        self.assertIs(report['ok'], True)
        self.assertIs(report['requires_reposition'], True)
        self.assertEqual(report['provenance'], 'externally_supplied')
        self.assertIs(report['hardware_proven'], False)
        self.assertNotIn('evidence_start', report)

    def test_prepare_does_not_assume_noclip_is_off_when_unobserved(self):
        args = start()
        del args['baseline']['noclip']
        self.assertEqual(call('route_start_prepare', args), {
            'ok': False, 'reason': 'missing_telemetry',
            'provenance': 'externally_supplied', 'hardware_proven': False,
        })

    def test_verify_uses_only_fresh_readback_as_start_and_keeps_setup_receipts_separate(self):
        args = readback()
        report = call('route_start_verify', args)
        self.assertIs(report['ok'], True)
        self.assertEqual(report['evidence_started_at'], 7)
        self.assertEqual(report['evidence_start'], args['observed'])
        self.assertEqual(report['setup_repositions'], args['repositions'])
        self.assertEqual(report['provenance'], 'externally_supplied')
        self.assertIs(report['hardware_proven'], False)

    def test_verify_failures_never_emit_an_evidence_start(self):
        for reason, changes in (
            ('stale_telemetry', {'observed': {**readback()['observed'], 'timestamp': 5}}),
            ('reposition_count_mismatch', {'reposition_count': 0}),
            ('missing_telemetry', {'reposition_count': None}),
            ('reposition_outside_setup', {'repositions': [{**readback()['repositions'][0], 'timestamp': 7}]}),
        ):
            with self.subTest(reason=reason):
                self.assertEqual(call('route_start_verify', {**readback(), **changes}), {
                    'ok': False, 'reason': reason, 'provenance': 'externally_supplied', 'hardware_proven': False,
                })

    def test_explicit_zero_repositions_allows_a_matching_baseline(self):
        args = readback()
        args['baseline']['xyz'] = args['preset']['xyz']
        del args['repositions']
        args['reposition_count'] = 0
        report = call('route_start_verify', args)
        self.assertIs(report['ok'], True)
        self.assertEqual(report['setup_repositions'], [])

    def test_missing_trace_data_stays_unknown_at_its_original_index(self):
        args = comparison()
        args['a']['samples'][1] = None
        report = call('route_compare', args)
        self.assertIsNone(report['first_divergence'])
        self.assertEqual(report['a']['traversal_fault']['point'],
                         {'sample_index': 1, 'timestamp': None, 'xyz': None})

    def test_rejects_unknown_nested_fields_and_nonfinite_or_boolean_numbers(self):
        for field in ('path', 'teleported', 'timestamp', 'xyz'):
            args = comparison()
            value = {'path': '/tmp/trace', 'teleported': 0, 'timestamp': float('nan'), 'xyz': [0, False, 3]}[field]
            args['a']['samples'][0][field] = value
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, 'route_compare'):
                call('route_compare', args)

    def test_registry_advertises_the_bounds_enforced_by_handlers(self):
        from route_feature_tools import HANDLERS, TOOL_SPECS

        specs = {row['name']: row for row in json.loads(json.dumps(TOOL_SPECS))}
        self.assertEqual(len(specs), len(TOOL_SPECS))
        self.assertEqual(set(specs), set(HANDLERS))
        for row in specs.values():
            self.assertTrue(row['annotations']['readOnlyHint'])
            self.assertFalse(row['annotations']['openWorldHint'])
            self.assertFalse(row['inputSchema']['additionalProperties'])

        props = specs['route_compare']['inputSchema']['properties']
        samples = props['a']['properties']['samples']['maxItems']
        args = comparison()
        args['a']['samples'] = [None] * samples
        self.assertEqual(call('route_compare', args)['a']['traversal']['failure'], 'missing_telemetry')
        args['a']['samples'].append(None)
        with self.assertRaisesRegex(ValueError, r'route_compare\.a\.samples'):
            call('route_compare', args)

        props = specs['route_start_verify']['inputSchema']['properties']
        args = readback()
        args['repositions'] *= props['repositions']['maxItems'] + 1
        with self.assertRaisesRegex(ValueError, r'route_start_verify\.repositions'):
            call('route_start_verify', args)

    def test_domain_configuration_errors_are_namespaced_for_the_server(self):
        args = comparison()
        args['checkpoints'][1]['name'] = 'entry'
        with self.assertRaisesRegex(ValueError, 'route_compare: checkpoints'):
            call('route_compare', args)

        args = start()
        args['preset']['heading'] = 360
        with self.assertRaisesRegex(ValueError, 'route_start_prepare: preset'):
            call('route_start_prepare', args)
