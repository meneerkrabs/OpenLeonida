"""Exercise the bound route adapter at the decoded JSON boundary."""

import json
import re
import unittest
from typing import Any

from route_feature_tools import route_compare


def arguments() -> dict[str, Any]:
    pose = dict(xyz=[0, 0, 3], heading=90, scene_version='synthetic scene', noclip=False)
    checkpoints = [dict(name='entry', xyz=[0, 0, 3], radius=0.1),
                   dict(name='exit', xyz=[2, 0, 3], radius=0.1)]
    result: dict[str, Any] = dict(preset=dict(pose, version=1), checkpoints=checkpoints,
                                  rules=dict(max_speed=9))
    for side, start, end in [('a', 10, [0, 0, 0]), ('b', 20, [2, 0, 3])]:
        identity = dict(version=f'build-{side}', telemetry_source=f'fixture-{side}')
        flags = dict(authoritative=True, noclip=False, teleported=False)
        result[side] = dict(identity, samples=[dict(flags, timestamp=start, xyz=[0, 0, 3]),
                                              dict(flags, timestamp=start + .5, xyz=end)])
        result[f'start_{side}'] = dict(identity, baseline=dict(pose, timestamp=start - 1),
                                      observed=dict(pose, timestamp=start), reposition_count=0)
    result['start_a'].update(baseline=dict(pose, timestamp=9, xyz=[0, 0, 0]), reposition_count=1,
                             repositions=[dict(timestamp=9.5, xyz=[0, 0, 3], heading=90)])
    result['a']['navigation'] = dict(source='fixture walk plan', waypoints=[[0, 0, 3], [2, 0, 3]],
                                     stop=dict(kind='stop', reason='no_route', waypoint_index=1))
    return result


def call(args: object) -> Any:
    from bound_route_feature_tool import HANDLERS

    return HANDLERS['route_compare_bound'](args)


class BoundRouteFeatureToolTest(unittest.TestCase):
    def test_exact_bound_report_preserves_comparison_and_separate_starts(self):
        args = arguments()
        report = call(json.loads(json.dumps(args)))
        comparison: Any = route_compare({key: args[key] for key in ('checkpoints', 'a', 'b', 'rules')})
        self.assertEqual(comparison['first_divergence']['traversal'], ['fall', 'reached'])
        self.assertEqual(report, {
            'comparison': comparison,
            'a_start': {'evidence_started_at': 10, 'evidence_start': args['start_a']['observed'],
                        'setup_repositions': args['start_a']['repositions']},
            'b_start': {'evidence_started_at': 20, 'evidence_start': args['start_b']['observed'],
                        'setup_repositions': []},
            'provenance': 'externally_supplied',
            'hardware_proven': False,
        })
        self.assertIs(report['hardware_proven'], False)
        self.assertEqual(report, json.loads(json.dumps(report, allow_nan=False)))

    def test_invalid_start_binding_reports_side_and_reason(self):
        for path, value, reason in (
            (('start_a', 'version'), 'wrong-build', 'a: start_identity_mismatch'),
            (('start_b', 'telemetry_source'), 'wrong-source', 'b: start_identity_mismatch'),
            (('start_b', 'observed', 'timestamp'), 19, 'b: stale_telemetry'),
            (('start_b', 'observed', 'heading'), 91, 'b: pose_mismatch'),
            (('start_b', 'observed', 'scene_version'), 'wrong-scene', 'b: scene_version_mismatch'),
            (('a', 'samples', 0, 'xyz'), [0, 0, 3.01], 'a: first_sample_pose_mismatch'),
            (('a', 'samples', 0, 'timestamp'), 9.5, 'a: first_sample_timestamp_mismatch'),
            (('a', 'samples', 0, 'authoritative'), False, 'a: invalid_first_sample_flags'),
            (('b', 'samples'), [], 'b: missing_first_sample'),
            (('start_a', 'reposition_count'), 0, 'a: reposition_count_mismatch'),
        ):
            with self.subTest(path=path):
                args = arguments()
                replace_at(args, path, value)
                with self.assertRaises(ValueError) as error:
                    call(args)
                self.assertEqual(str(error.exception), f'route_compare_bound: {reason}')

    def test_rejects_claimed_provenance_and_preverified_tokens(self):
        for path, value in (
            (('provenance',), 'live'),
            (('a', 'hardware_proven'), True),
            (('start_a', 'evidence_started_at'), 10),
            (('start_b', 'observed', 'authoritative'), True),
        ):
            with self.subTest(path=path):
                args = arguments()
                replace_at(args, path, value)
                location = '.'.join(('route_compare_bound', *path[:-1]))
                with self.assertRaises(ValueError) as error:
                    call(args)
                self.assertEqual(str(error.exception), f'{location}: unexpected fields')

    def test_rejects_malformed_numbers_and_missing_reposition_count(self):
        for path, value, location in (
            (('start_a', 'observed', 'xyz'), [0, False, 3], '.start_a.observed.xyz[1]'),
            (('start_b', 'baseline', 'timestamp'), float('nan'), '.start_b.baseline.timestamp'),
            (('start_a', 'reposition_count'), True, '.start_a.reposition_count'),
            (('preset', 'heading'), 360, ': preset'),
        ):
            with self.subTest(path=path):
                args = arguments()
                replace_at(args, path, value)
                with self.assertRaisesRegex(ValueError, '^' + re.escape('route_compare_bound' + location)):
                    call(args)
        args = arguments()
        del args['start_b']['reposition_count']
        with self.assertRaises(ValueError) as error:
            call(args)
        self.assertEqual(str(error.exception),
                         'route_compare_bound.start_b: missing required fields: reposition_count')

    def test_schema_advertises_enforced_size_limits(self):
        from bound_route_feature_tool import HANDLERS, TOOL_SPECS
        from route_feature_tools import MAX_CHECKPOINTS, MAX_REPOSITIONS, MAX_SAMPLES

        spec, = json.loads(json.dumps(TOOL_SPECS))
        self.assertEqual(set(HANDLERS), {spec['name']})
        self.assertEqual(spec['annotations'], dict(readOnlyHint=True, destructiveHint=False, openWorldHint=False))
        schema = spec['inputSchema']
        self.assertIs(schema['additionalProperties'], False)
        self.assertEqual(set(schema['required']), {'a', 'b', 'checkpoints', 'preset', 'start_a', 'start_b'})
        props = schema['properties']
        bounds = (
            (('checkpoints',), 1, props['checkpoints']['maxItems'], MAX_CHECKPOINTS, arguments()['checkpoints'][0]),
            (('a', 'samples'), 0, props['a']['properties']['samples']['maxItems'], MAX_SAMPLES, None),
            (('start_b', 'repositions'), 0, props['start_b']['properties']['repositions']['maxItems'],
             MAX_REPOSITIONS, arguments()['start_a']['repositions'][0]),
        )
        for path, lower, limit, expected, item in bounds:
            with self.subTest(path=path):
                self.assertEqual(limit, expected)
                args = arguments()
                replace_at(args, path, [item] * (limit + 1))
                location = '.'.join(('route_compare_bound', *path))
                with self.assertRaises(ValueError) as error:
                    call(args)
                self.assertEqual(str(error.exception),
                                 f'{location}: expected an array with {lower} to {limit} items')

    def test_missing_later_sample_is_a_comparison_result_not_a_binding_error(self):
        args = arguments()
        args['a']['samples'][1] = None
        del args['rules']
        report = call(args)
        self.assertIsNone(report['comparison']['first_divergence'])
        self.assertEqual(report['comparison']['a']['traversal_fault'], {
            'reason': 'missing_telemetry', 'checkpoint': 'exit',
            'point': {'sample_index': 1, 'timestamp': None, 'xyz': None},
        })


def replace_at(args, path, value):
    for key in path[:-1]:
        args = args[key]
    args[path[-1]] = value
