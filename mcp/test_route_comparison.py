import unittest
from dataclasses import replace

from autowalk_plan import Telemetry as WalkTelemetry, WalkFeedback, WalkPlan
from route_comparison import NavigationEvidence, RouteRun, compare_routes
from route_evidence import Checkpoint, RouteRules, Telemetry


CHECKPOINTS = (
    Checkpoint('start', (0, 0, 3), 0.1),
    Checkpoint('landing', (2, 0, 3), 0.1),
    Checkpoint('exit', (4, 0, 3), 0.1),
)
WAYPOINTS = tuple(checkpoint.xyz for checkpoint in CHECKPOINTS)


def sample(t, x, z=3):
    return Telemetry(t, (x, 0, z), True, False, False)


def run(version, samples, **kwargs):
    return RouteRun(version, f'trace:{version}', CHECKPOINTS, samples, **kwargs)


def walk_stop(reason):
    plan = WalkPlan(WAYPOINTS)
    plan.step(WalkTelemetry(WAYPOINTS[0], 0, True), now=0)
    if reason in ('no_route', 'stuck'):
        feedback = WalkFeedback(1, reason)
        return plan.step(WalkTelemetry((1, 0, 3), 0.125, True, feedback), now=0.125)
    if reason == 'cancelled':
        return plan.step(None, now=0.125, cancel=True)
    plan.step(WalkTelemetry(WAYPOINTS[1], 0.125, True), now=0.125)
    return plan.step(WalkTelemetry(WAYPOINTS[2], 0.25, True), now=0.25)


class RouteComparisonTests(unittest.TestCase):
    def test_first_measured_divergence_uses_ordered_checkpoint_and_observed_points(self):
        a = run('v1', (sample(0, 0), sample(0.5, 2), sample(1, 4)))
        b = run('v2', (sample(10, 0), sample(10.5, 1), sample(11, 1, 0)))
        report = compare_routes(a, b)
        assert report.first_divergence is not None and report.b.last_stable is not None
        assert report.b.traversal_fault is not None and report.b.traversal_fault.point is not None
        self.assertEqual(report.first_divergence.checkpoint, 'landing')
        self.assertEqual(report.first_divergence.checkpoint_index, 1)
        self.assertEqual(report.first_divergence.traversal, ('reached', 'fall'))
        self.assertIsNone(report.first_divergence.navigation)
        self.assertEqual(report.b.last_stable.sample_index, 1)
        self.assertEqual(report.b.last_stable.xyz, (1, 0, 3))
        self.assertEqual(report.b.traversal_fault.point.xyz, (1, 0, 0))
        self.assertEqual(report.b.traversal_fault.point.timestamp, 11)
        self.assertEqual(report.b.traversal_fault.checkpoint, 'landing')
        self.assertEqual((report.a.version, report.b.version), ('v1', 'v2'))
        self.assertEqual((report.a.telemetry_source, report.b.telemetry_source),
                         ('trace:v1', 'trace:v2'))
        self.assertEqual(report.provenance, 'externally_supplied')
        self.assertFalse(report.hardware_proven)

    def test_missing_or_untrusted_location_does_not_inherit_the_previous_point(self):
        a = run('v1', (sample(0, 0), sample(0.5, 2), sample(1, 4)))
        for missing in (None, Telemetry(0.5, (99, 99, 99), False, False, False),
                        Telemetry(float('nan'), (float('nan'), 0, 3), True, False, False)):
            with self.subTest(missing=missing):
                b = run('v2', (sample(0, 0), missing, sample(1, 4)))
                report = compare_routes(a, b)
                self.assertIsNone(report.first_divergence)
                assert report.b.last_stable is not None
                assert report.b.traversal_fault is not None and report.b.traversal_fault.point is not None
                self.assertEqual(report.b.last_stable.xyz, (0, 0, 3))
                self.assertEqual(report.b.traversal_fault.point.sample_index, 1)
                self.assertIsNone(report.b.traversal_fault.point.xyz)

    def test_trace_exhaustion_has_no_observed_fault_point(self):
        a = run('v1', (sample(0, 0), sample(0.5, 2), sample(1, 4)))
        b = run('v2', (sample(0, 0), sample(0.25, 1)))
        report = compare_routes(a, b)
        self.assertIsNone(report.first_divergence)
        assert report.b.last_stable is not None and report.b.traversal_fault is not None
        self.assertEqual(report.b.last_stable.xyz, (1, 0, 3))
        self.assertEqual(report.b.traversal_fault.reason, 'incomplete_route')
        self.assertIsNone(report.b.traversal_fault.point)

    def test_requires_full_checkpoint_definition_equality(self):
        a = run('v1', None)
        for changed in (CHECKPOINTS[::-1],
                        (replace(CHECKPOINTS[0], radius=0.2), *CHECKPOINTS[1:]),
                        (replace(CHECKPOINTS[0], xyz=(0, 0, 5)), *CHECKPOINTS[1:])):
            with self.subTest(changed=changed):
                with self.assertRaisesRegex(ValueError, 'identical ordered checkpoint'):
                    compare_routes(a, replace(run('v2', None), checkpoints=changed))

    def test_requires_explicit_version_and_source_for_each_run(self):
        for changes in ({'version': ''}, {'telemetry_source': '  '}):
            with self.subTest(changes=changes):
                with self.assertRaisesRegex(ValueError, 'version.*telemetry_source'):
                    compare_routes(run('v1', None), replace(run('v2', None), **changes))

    def test_game_no_route_can_coexist_with_a_passing_physical_trace(self):
        samples = (sample(0, 0), sample(0.5, 2), sample(1, 4))
        a = run('v1', samples, navigation=NavigationEvidence('plan:A', WAYPOINTS, walk_stop('complete')))
        b = run('v2', samples, navigation=NavigationEvidence('plan:B', WAYPOINTS, walk_stop('no_route')))
        report = compare_routes(a, b)
        assert report.first_divergence is not None and report.b.navigation_fault is not None
        self.assertEqual(report.first_divergence.checkpoint, 'landing')
        self.assertEqual(report.first_divergence.navigation, ('reached', 'no_route'))
        self.assertIsNone(report.first_divergence.traversal)
        self.assertTrue(report.b.traversal.valid)
        self.assertIsNone(report.b.traversal_fault)
        self.assertEqual(report.b.navigation, b.navigation)
        self.assertEqual(report.b.navigation_fault.reason, 'no_route')
        self.assertIsNone(report.b.navigation_fault.point)

    def test_navigation_fault_only_gets_coordinates_from_an_explicit_trace_link(self):
        samples = (sample(0, 0), sample(0.125, 1))
        evidence = NavigationEvidence('plan:B', WAYPOINTS, walk_stop('stuck'), sample_index=1)
        report = compare_routes(run('v1', None), run('v2', samples, navigation=evidence))
        assert report.b.navigation_fault is not None and report.b.navigation_fault.point is not None
        self.assertEqual(report.b.navigation_fault.point.xyz, (1, 0, 3))
        self.assertEqual(report.b.navigation_fault.point.sample_index, 1)
        self.assertIsNone(report.first_divergence)

    def test_cancelled_navigation_is_not_a_measured_navigation_disagreement(self):
        a = run('v1', None, navigation=NavigationEvidence('plan:A', WAYPOINTS, walk_stop('complete')))
        b = run('v2', None, navigation=NavigationEvidence('plan:B', WAYPOINTS, walk_stop('cancelled')))
        report = compare_routes(a, b)
        self.assertIsNone(report.first_divergence)
        assert report.b.navigation_fault is not None
        self.assertEqual(report.b.navigation_fault.reason, 'cancelled')

    def test_rejects_misaligned_navigation_and_missing_provenance(self):
        nav = NavigationEvidence('plan:B', WAYPOINTS, walk_stop('no_route'))
        for invalid in (replace(nav, waypoints=WAYPOINTS[::-1]), replace(nav, source=''),
                        replace(nav, sample_index=0),
                        replace(nav, stop=replace(nav.stop, kind='monitor')),
                        replace(nav, stop=replace(nav.stop, waypoint_index=3))):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                compare_routes(run('v1', None), run('v2', None, navigation=invalid))

    def test_retains_checkpoint_definitions_and_shared_rules_in_report(self):
        rules = RouteRules(fall_drop=4)
        a = run('v1', (sample(0, 0), sample(0.5, 2), sample(1, 4)))
        b = run('v2', (sample(0, 0), sample(0.5, 1), sample(1, 1, 0)))
        report = compare_routes(a, b, rules=rules)
        self.assertEqual(report.checkpoints, CHECKPOINTS)
        self.assertEqual(report.rules, rules)
        self.assertIsNone(report.first_divergence)

    def test_first_divergence_is_the_earliest_checkpoint_across_both_channels(self):
        a = run('v1', (sample(0, 0), sample(0.5, 2), sample(1, 4)),
                navigation=NavigationEvidence('plan:A', WAYPOINTS, walk_stop('complete')))
        b = run('v2', (sample(0, 0), sample(0.5, 2), sample(1, 2, 0)),
                navigation=NavigationEvidence('plan:B', WAYPOINTS, walk_stop('no_route')))
        report = compare_routes(a, b)
        assert report.first_divergence is not None and report.b.traversal_fault is not None
        self.assertEqual(report.first_divergence.checkpoint, 'landing')
        self.assertEqual(report.first_divergence.navigation, ('reached', 'no_route'))
        self.assertEqual(report.b.traversal_fault.checkpoint, 'exit')

    def test_post_finish_fault_keeps_observed_point_without_inventing_a_checkpoint(self):
        samples = (sample(0, 0), sample(0.5, 2), sample(1, 4))
        report = compare_routes(run('v1', samples), run('v2', (*samples, sample(1.5, 4, 0))))
        self.assertIsNone(report.first_divergence)
        fault = report.b.traversal_fault
        assert fault is not None and fault.point is not None
        self.assertIsNone(fault.checkpoint)
        self.assertEqual(fault.point.xyz, (4, 0, 0))
