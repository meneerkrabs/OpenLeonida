"""Exercise the bound host comparison with the synthetic acceptance fixture."""

from dataclasses import replace
import json
from pathlib import Path
import unittest

from autowalk_plan import Decision
from route_comparison import Divergence, NavigationEvidence, RouteRun, compare_routes
from route_evidence import Checkpoint, RouteRules, Telemetry
from route_start_binding import StartEvidence, compare_routes_from_start
from test_start_replay import SetupReposition, StartPreset, StartTelemetry, VerifiedStart


class RouteStartBindingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        fixture = Path(__file__).with_name('fixtures') / 'acceptance-route.json'
        cls.fixture = json.loads(fixture.read_text(encoding='utf-8'))

    @staticmethod
    def with_xyz(data):
        return {**data, 'xyz': tuple(data['xyz'])}

    def inputs(self, case_name='same_start_ab'):
        fixture = self.fixture
        case = fixture['comparisons'][case_name]
        preset = StartPreset(**self.with_xyz(fixture['preset']))
        checkpoints = tuple(Checkpoint(**self.with_xyz(c)) for c in fixture['checkpoints'])
        runs, starts = [], []
        for side in ('a', 'b'):
            trial = fixture['trials'][side]
            source = f'synthetic route {case[side]}'
            samples = tuple(Telemetry(**self.with_xyz(s)) for s in fixture['samples'][case[side]])
            nav = None
            if case_name == 'navigation_only':
                nav_data = fixture['navigation'][side]
                nav = NavigationEvidence(nav_data['source'], tuple(map(tuple, nav_data['waypoints'])),
                                         Decision(**nav_data['stop']))
            runs.append(RouteRun(trial['version'], source, checkpoints, samples, nav))
            starts.append(StartEvidence(
                version=trial['version'], telemetry_source=source,
                baseline=StartTelemetry(**self.with_xyz(trial['baseline'])),
                observed=StartTelemetry(**self.with_xyz(trial['observed'])),
                reposition_count=trial['reposition_count'],
                repositions=tuple(SetupReposition(**self.with_xyz(r)) for r in trial['repositions']),
            ))
        return preset, runs, starts, RouteRules(**fixture['rules'])

    def test_exact_fall_comparison_keeps_setup_outside_trace(self):
        inputs = self.inputs()
        _, (a, b), _, rules = inputs
        report = self.compare(inputs)
        self.assertEqual(report.comparison, compare_routes(a, b, rules=rules))
        self.assertEqual(report.comparison.first_divergence,
                         Divergence(2, 'exit', ('fall', 'reached')))
        self.assertEqual(report.a_start.evidence_started_at, 10)
        self.assertEqual(report.b_start.evidence_started_at, 20)
        self.assertEqual(report.a_start.setup_repositions,
                         (SetupReposition(9.5, (10, 20, 5), 90),))
        self.assertEqual(report.b_start.setup_repositions, ())
        self.assertEqual([hit.sample_index for hit in report.comparison.a.traversal.hits], [0, 1])
        self.assertEqual(report.provenance, 'externally_supplied')
        self.assertIs(report.hardware_proven, False)

    @staticmethod
    def compare(inputs):
        preset, (a, b), (start_a, start_b), rules = inputs
        return compare_routes_from_start(preset, a, b, start_a=start_a, start_b=start_b, rules=rules)

    def test_setup_identity_must_match_each_run(self):
        for field in ('version', 'telemetry_source'):
            with self.subTest(field=field):
                inputs = self.inputs()
                starts = inputs[2]
                starts[1] = replace(starts[1], **{field: getattr(starts[1], field) + '-other'})
                with self.assertRaisesRegex(ValueError, r'^b: start_identity_mismatch$'):
                    self.compare(inputs)

    def test_replayed_readback_against_the_current_baseline_is_stale(self):
        inputs = self.inputs()
        runs, starts = inputs[1:3]
        # Even if the trace starts at the replayed timestamp, the baseline is newer.
        runs[1] = replace(runs[1], samples=(runs[0].samples[0], *runs[1].samples[1:]))
        starts[1] = replace(starts[1], observed=starts[0].observed)
        with self.assertRaisesRegex(ValueError, r'^b: stale_telemetry$'):
            self.compare(inputs)

    def test_comparison_rechecks_setup_and_does_not_accept_a_preverified_token(self):
        for change, reason in (({'reposition_count': None}, 'missing_telemetry'),
                               ({'reposition_count': 0}, 'reposition_count_mismatch')):
            with self.subTest(change=change):
                inputs = self.inputs()
                starts = inputs[2]
                starts[0] = replace(starts[0], **change)
                with self.assertRaisesRegex(ValueError, rf'^a: {reason}$'):
                    self.compare(inputs)
        inputs = self.inputs()
        inputs[2][0] = VerifiedStart(10, inputs[2][0].observed, ())
        with self.assertRaisesRegex(ValueError, r'^a: invalid_start_evidence$'):
            self.compare(inputs)

    def test_only_the_first_sample_can_match_the_readback(self):
        for timestamp in (9.5, 10.00001):
            with self.subTest(timestamp=timestamp):
                inputs = self.inputs()
                a = inputs[1][0]
                first = replace(a.samples[0], timestamp=timestamp)
                inputs[1][0] = replace(a, samples=(first, *a.samples), checkpoints=())
                with self.assertRaisesRegex(ValueError, r'^a: first_sample_timestamp_mismatch$'):
                    self.compare(inputs)

    def test_first_sample_must_match_exact_xyz_not_checkpoint_radius(self):
        inputs = self.inputs()
        b = inputs[1][1]
        wrong_height = replace(b.samples[0], xyz=(10, 20, 5.01))
        inputs[1][1] = replace(b, samples=(wrong_height, *b.samples[1:]))
        with self.assertRaisesRegex(ValueError, r'^b: first_sample_pose_mismatch$'):
            self.compare(inputs)

    def test_shared_preset_checks_heading_and_scene_on_readback(self):
        for change, reason in (({'heading': 91}, 'pose_mismatch'),
                               ({'scene_version': 'different-scene'}, 'scene_version_mismatch')):
            with self.subTest(change=change):
                inputs = self.inputs()
                starts = inputs[2]
                starts[1] = replace(starts[1], observed=replace(starts[1].observed, **change))
                with self.assertRaisesRegex(ValueError, rf'^b: {reason}$'):
                    self.compare(inputs)

    def test_first_sample_flags_must_be_explicit_and_clean(self):
        for field, rejected in {'authoritative': (False, None, 1), 'noclip': (True, None, 0),
                                'teleported': (True, None, 0)}.items():
            for value in rejected:
                with self.subTest(field=field, value=value):
                    inputs = self.inputs()
                    a = inputs[1][0]
                    first = replace(a.samples[0], **{field: value})
                    inputs[1][0] = replace(a, samples=(first, *a.samples[1:]))
                    with self.assertRaisesRegex(ValueError, r'^a: invalid_first_sample_flags$'):
                        self.compare(inputs)

    def test_missing_first_sample_cannot_be_bound(self):
        for samples in (None, (), (None,)):
            with self.subTest(samples=samples):
                inputs = self.inputs()
                inputs[1][0] = replace(inputs[1][0], samples=samples)
                with self.assertRaisesRegex(ValueError, r'^a: missing_first_sample$'):
                    self.compare(inputs)

    def test_bound_comparison_preserves_other_acceptance_outcomes(self):
        for name in ('skipped_height', 'late_interval', 'unknown_interval', 'navigation_only'):
            with self.subTest(name=name):
                inputs = self.inputs(name)
                report = self.compare(inputs).comparison
                _, (a, b), _, rules = inputs
                self.assertEqual(report, compare_routes(a, b, rules=rules))
                expected = self.fixture['comparisons'][name]['expected_a']
                self.assertEqual(report.a.traversal.failure, expected['failure'])
                self.assertEqual(report.a.traversal.sample_index, expected['sample_index'])
                self.assertEqual([hit.sample_index for hit in report.a.traversal.hits],
                                 expected['hit_indices'])
