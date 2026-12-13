import unittest
from dataclasses import asdict, replace
from typing import Any, cast

from route_evidence import Checkpoint, RouteRecorder, RouteRules, Telemetry, validate_route


def sample(t: float, x: float, y: float = 0, z: float = 0) -> Telemetry:
    return Telemetry(t, (x, y, z), authoritative=True, noclip=False, teleported=False)


ROUTE = (Checkpoint('start', (0, 0, 0), 0.1),
         Checkpoint('middle', (2, 0, 0), 0.1),
         Checkpoint('finish', (4, 0, 0), 0.1))
TRACE = tuple(sample(x / 2, x) for x in range(5))
FALL_TRACE = (TRACE[0], sample(0.5, 1, z=1.75), TRACE[2], sample(1.5, 3, z=-0.75), TRACE[4])


class RouteEvidenceTests(unittest.TestCase):
    def test_records_in_ingest_order_and_replays_immutable_snapshot(self):
        recorder = RouteRecorder()
        for item in TRACE:
            recorder.record(item)
        snapshot = recorder.snapshot()
        recorder.record(sample(2.5, 5))
        self.assertEqual(snapshot, TRACE)
        self.assertEqual(len(recorder.snapshot()), 6)
        result = validate_route(ROUTE, snapshot)
        self.assertTrue(result.valid)
        self.assertEqual([(h.name, h.sample_index, h.timestamp) for h in result.hits],
                         [('start', 0, 0), ('middle', 2, 1), ('finish', 4, 2)])
        self.assertIsNone(result.failure)
        self.assertEqual(result.provenance, 'externally_supplied')
        self.assertFalse(result.hardware_proven)

    def assert_rejected(self, reason, index, samples, route=ROUTE, **options):
        result = validate_route(route, samples, **options)
        self.assertFalse(result.valid)
        self.assertEqual((result.failure, result.sample_index), (reason, index))
        self.assertFalse(result.hardware_proven)
        return result

    def test_absent_trace(self):
        self.assert_rejected('no_telemetry', None, ())
        self.assert_rejected('no_telemetry', None, None)

    def test_rejects_non_iterable_telemetry(self):
        self.assert_rejected('invalid_telemetry', None, 42)

    def test_serialized_reports_preserve_the_provenance_limit(self):
        for track in (TRACE, ()):
            with self.subTest(valid_trace=bool(track)):
                report = asdict(validate_route(ROUTE, track))
                self.assertEqual(report['provenance'], 'externally_supplied')
                self.assertIs(report['hardware_proven'], False)

    def test_missing_or_untrusted_telemetry_latches_failure_in_recording(self):
        for change in ({'xyz': None}, {'authoritative': None}, {'authoritative': False},
                       {'noclip': None}, {'teleported': None}, {'timestamp': None}):
            with self.subTest(change=change):
                recorder = RouteRecorder()
                for item in (TRACE[0], replace(TRACE[1], **change), *TRACE[2:]):
                    recorder.record(item)
                self.assert_rejected('missing_telemetry', 1, recorder.snapshot())

    def test_rejects_malformed_telemetry_without_raising(self):
        for change in ({'xyz': (1, 0)}, {'xyz': (float('nan'), 0, 0)},
                       {'xyz': (10**1000, 0, 0)}, {'xyz': (True, 0, 0)},
                       {'xyz': [1, 0, 0]}, {'timestamp': float('inf')},
                       {'timestamp': '0.5'}, {'timestamp': True}, {'noclip': 0},
                       {'teleported': 'false'}, {'authoritative': 1}):
            with self.subTest(change=change):
                self.assert_rejected('invalid_telemetry', 1,
                                     (TRACE[0], replace(TRACE[1], **change), *TRACE[2:]))
        self.assert_rejected('missing_telemetry', 1, (TRACE[0], None, *TRACE[2:]))
        self.assert_rejected('invalid_telemetry', 1, (TRACE[0], {}, *TRACE[2:]))

    def test_rejects_noclip_even_after_finish(self):
        result = self.assert_rejected('noclip', 5,
                                      (*TRACE, replace(sample(2.5, 5), noclip=True)))
        self.assertEqual([hit.name for hit in result.hits], ['start', 'middle', 'finish'])

    def test_rejects_duplicate_and_reversed_timestamps_in_ingest_order(self):
        for timestamp in (0, -0.5):
            with self.subTest(timestamp=timestamp):
                self.assert_rejected('non_increasing_time', 1,
                                     (TRACE[0], replace(TRACE[1], timestamp=timestamp), *TRACE[2:]))

    def test_rejects_gap_even_without_movement(self):
        self.assert_rejected('telemetry_gap', 1, (TRACE[0], sample(1, 0), *TRACE[1:]))

    def test_rejects_distance_jump_at_otherwise_allowed_speed(self):
        trace = (TRACE[0], sample(0.75, 0, 5.5))
        self.assert_rejected('movement_jump', 1, trace)

    def test_rejects_speed_jump_at_otherwise_allowed_distance(self):
        self.assert_rejected('movement_jump', 1, (TRACE[0], sample(0.1, 0, 0, 1)))

    def test_allows_exact_gap_distance_and_speed_limits_with_custom_rules(self):
        # Every step is exactly 1 second, 1 unit and 1 unit/second.
        rules = RouteRules(max_gap=1, max_step=1, max_speed=1)
        self.assertTrue(validate_route(ROUTE, (sample(x, x) for x in range(5)),
                                       rules=rules).valid)

    def test_incomplete_route_is_rejected(self):
        result = self.assert_rejected('incomplete_route', None, TRACE[:-1])
        self.assertEqual([hit.name for hit in result.hits], ['start', 'middle'])

    def test_later_checkpoint_before_expected_is_rejected_even_if_revisited(self):
        track = (sample(0, 0), sample(0.5, 4), sample(1, 2), sample(1.5, 4))
        result = self.assert_rejected('checkpoint_skip', 1, track)
        self.assertEqual([hit.name for hit in result.hits], ['start'])

    def test_does_not_interpolate_checkpoint_hits_between_samples(self):
        track = (TRACE[0], TRACE[1], sample(1, 3), sample(1.5, 4))
        self.assert_rejected('checkpoint_skip', 3, track)

    def test_checkpoint_radius_is_inclusive_and_three_dimensional(self):
        route = (*ROUTE[:2], replace(ROUTE[2], radius=0.25))
        self.assertTrue(validate_route(route, (*TRACE[:-1], sample(2, 4, z=0.25))).valid)
        self.assert_rejected('incomplete_route', None,
                             (*TRACE[:-1], sample(2, 4, z=0.30)), route=route)

    def test_one_sample_cannot_hit_overlapping_checkpoints(self):
        route = (ROUTE[0], replace(ROUTE[1], xyz=ROUTE[0].xyz))
        self.assert_rejected('checkpoint_skip', 0, TRACE, route=route)

    def test_one_sample_cannot_establish_continuity(self):
        self.assert_rejected('insufficient_telemetry', None, TRACE[:1], route=ROUTE[:1])

    def test_rejects_malformed_route_configuration(self):
        for route in (None, (), ({},), (ROUTE[0], ROUTE[0]), (replace(ROUTE[0], name=' '),),
                      (replace(ROUTE[0], radius=-1),), (replace(ROUTE[0], radius=float('nan')),),
                      (replace(ROUTE[0], xyz=(float('inf'), 0, 0)),)):
            with self.subTest(route=route), self.assertRaises(ValueError):
                validate_route(cast(Any, route), TRACE)

    def test_rejects_malformed_continuity_configuration(self):
        for rules in (None, RouteRules(max_gap=0), RouteRules(max_step=float('inf')),
                      RouteRules(max_speed=float('nan')), RouteRules(max_gap=True)):
            with self.subTest(rules=rules), self.assertRaises(ValueError):
                validate_route(ROUTE, TRACE, rules=cast(Any, rules))

    def test_detects_cumulative_drop_at_exact_threshold_and_window(self):
        result = self.assert_rejected('fall', 3, FALL_TRACE)
        self.assertEqual([hit.name for hit in result.hits], ['start', 'middle'])

    def test_fall_detection_remembers_the_peak_through_upward_jitter(self):
        track = (*TRACE, sample(2.25, 4, z=-1), sample(2.5, 4, z=-0.9),
                 sample(2.75, 4, z=-2), sample(3, 4, z=-2.5))
        self.assert_rejected('fall', 8, track)

    def test_fall_threshold_and_window_can_be_tuned(self):
        self.assertTrue(validate_route(ROUTE, FALL_TRACE, rules=RouteRules(fall_drop=2.51)).valid)
        self.assertTrue(validate_route(ROUTE, FALL_TRACE, rules=RouteRules(fall_window=0.75)).valid)

    def test_rejects_malformed_fall_configuration(self):
        for rules in (RouteRules(fall_drop=0), RouteRules(fall_window=float('inf'))):
            with self.subTest(rules=rules), self.assertRaises(ValueError):
                validate_route(ROUTE, TRACE, rules=rules)

    def test_rejects_reported_teleport_even_without_displacement(self):
        self.assert_rejected('teleport', 1,
                             (TRACE[0], replace(sample(0.5, 0), teleported=True), *TRACE[2:]))
