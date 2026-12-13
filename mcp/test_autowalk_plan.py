import unittest

from autowalk_plan import Telemetry, WalkFeedback, WalkPlan


class AutowalkPlanTest(unittest.TestCase):
    def test_enqueues_once_per_waypoint_in_route_order(self):
        plan = WalkPlan([(5, 0, 0), (0, 0, 2)])
        # Standing at point two cannot skip point one.
        first = plan.step(Telemetry((0, 0, 2), 0, True), now=0)
        self.assertEqual((first.kind, first.waypoint_index, first.target),
                         ('enqueue', 0, (5, 0, 0)))
        high = plan.step(Telemetry((4.75, 0, 1), 0.125, True), now=0.125)
        self.assertEqual((high.kind, high.waypoint_index, high.target), ('monitor', 0, None))
        near = plan.step(Telemetry((4.75, 0, 0.25), 0.25, True), now=0.25)
        self.assertEqual((near.kind, near.waypoint_index, near.target),
                         ('enqueue', 1, (0, 0, 2)))
        # XY proximity is radial, and both tolerances are inclusive.
        far = plan.step(Telemetry((0.4, 0.4, 2), 0.375, True), now=0.375)
        self.assertEqual((far.kind, far.waypoint_index, far.target), ('monitor', 1, None))
        done = plan.step(Telemetry((0.5, 0, 2.25), 0.5, True), now=0.5)
        self.assertEqual((done.kind, done.reason, done.waypoint_index, done.target),
                         ('stop', 'complete', None, None))
        self.assertEqual(plan.step(None, now=10), done)

    def test_new_route_does_not_enqueue_a_point_already_reached(self):
        plan = WalkPlan([(0, 0, 0), (0, 0, 5)])
        decision = plan.step(Telemetry((0, 0, 0), 0, True), now=0)
        self.assertEqual((decision.kind, decision.waypoint_index, decision.target),
                         ('enqueue', 1, (0, 0, 5)))

    def test_bad_telemetry_stops_and_does_not_auto_resume(self):
        cases = (
            (None, 'missing_telemetry'),
            (Telemetry(None, 0.125, True), 'missing_telemetry'),
            (Telemetry((0, 0, 0), None, True), 'missing_telemetry'),
            (Telemetry((0, 0, 0), 0.125, None), 'missing_telemetry'),
            (Telemetry((float('nan'), 0, 0), 0.125, True), 'invalid_telemetry'),
            (Telemetry((0, 0, 0), float('nan'), True), 'invalid_telemetry'),
            (Telemetry((0, 0, 0), 0.5, True), 'invalid_telemetry'),
            (Telemetry((0, 0, 0), 0.125, False), 'airborne'),
        )
        for sample, reason in cases:
            with self.subTest(sample=sample):
                plan = WalkPlan([(5, 0, 0)])
                plan.step(Telemetry((0, 0, 0), 0, True), now=0)
                stopped = plan.step(sample, now=0.125)
                self.assertEqual((stopped.kind, stopped.reason), ('stop', reason))
                self.assertEqual(plan.step(Telemetry((1, 0, 0), 0.25, True), now=0.25),
                                 stopped)

    def test_repeated_sample_does_not_extend_task_lease(self):
        plan = WalkPlan([(5, 0, 0)])
        sample = Telemetry((0, 0, 0), 0, True)
        self.assertEqual(plan.step(sample, now=0).valid_until, 0.25)
        self.assertEqual(plan.step(sample, now=0.125).valid_until, 0.25)
        stopped = plan.step(sample, now=0.25)
        self.assertEqual((stopped.kind, stopped.reason), ('stop', 'stale_telemetry'))

    def test_fresh_sample_after_expired_lease_does_not_resume_task(self):
        plan = WalkPlan([(5, 0, 0)])
        plan.step(Telemetry((0, 0, 0), 0, True), now=0)
        stopped = plan.step(Telemetry((1, 0, 0), 1, True), now=1)
        self.assertEqual((stopped.kind, stopped.reason), ('stop', 'stale_telemetry'))

    def test_cancel_and_manual_override_take_priority_and_latch(self):
        for flag, reason in (('cancel', 'cancelled'), ('manual_override', 'manual_override')):
            with self.subTest(flag=flag):
                plan = WalkPlan([(5, 0, 0)])
                plan.step(Telemetry((0, 0, 0), 0, True), now=0)
                stopped = plan.step(None, now=0.125, **{flag: True})
                self.assertEqual((stopped.kind, stopped.reason, stopped.target, stopped.valid_until),
                                 ('stop', reason, None, None))
                self.assertEqual(plan.step(Telemetry((1, 0, 0), 0.25, True), now=0.25), stopped)

    def test_malformed_waypoint_is_rejected(self):
        for point in ((0, 0), (0, 0, 0, 0), (False, 0, 0), (0, 0, float('inf'))):
            with self.subTest(point=point), self.assertRaises(ValueError):
                WalkPlan([point])

    def test_game_reported_stuck_or_no_route_is_terminal(self):
        for feedback in (WalkFeedback(0, 'stuck'), WalkFeedback(0, 'no_route')):
            with self.subTest(status=feedback.status):
                plan = WalkPlan([(5, 0, 0), (10, 0, 0)])
                plan.step(Telemetry((0, 0, 0), 0, True), now=0)
                failed = Telemetry((1, 0, 0), 0.125, True, feedback)
                stopped = plan.step(failed, now=0.125)
                self.assertEqual((stopped.kind, stopped.reason, stopped.waypoint_index),
                                 ('stop', feedback.status, 0))
                self.assertEqual(plan.step(Telemetry((5, 0, 0), 0.25, True), now=0.25), stopped)

    def test_feedback_for_prior_waypoint_cannot_stop_new_task(self):
        plan = WalkPlan([(5, 0, 0), (10, 0, 0)])
        plan.step(Telemetry((0, 0, 0), 0, True), now=0)
        plan.step(Telemetry((5, 0, 0), 0.125, True), now=0.125)
        delayed = Telemetry((6, 0, 0), 0.25, True, WalkFeedback(0, 'no_route'))
        intent = plan.step(delayed, now=0.25)
        self.assertEqual((intent.kind, intent.waypoint_index), ('monitor', 1))

    def test_game_reported_arrival_does_not_replace_position_check(self):
        plan = WalkPlan([(5, 0, 3)])
        plan.step(Telemetry((0, 0, 0), 0, True), now=0)
        sample = Telemetry((5, 0, 0), 0.125, True, WalkFeedback(0, 'arrived'))
        self.assertEqual(plan.step(sample, now=0.125).kind, 'monitor')
        self.assertEqual(plan.step(Telemetry((5, 0, 3), 0.25, True), now=0.25).reason,
                         'complete')

    def test_small_position_jitter_expires_watchdog(self):
        plan = WalkPlan([(5, 0, 0)])
        self.assertEqual(plan.step(Telemetry((0, 0, 0), 0, True), now=0).kind, 'enqueue')
        for tick in range(1, 11):
            now = tick / 8
            sample = Telemetry((tick % 2 * 0.01, 0, 0), now, True)
            self.assertEqual(plan.step(sample, now=now).kind, 'monitor')
        decision = plan.step(Telemetry((0.01, 0, 0), 1.375, True), now=1.375)
        self.assertEqual(decision.kind, 'monitor')
        self.assertEqual(decision.valid_until, 1.5)
        stopped = plan.step(Telemetry((0, 0, 0), 1.5, True), now=1.5)
        self.assertEqual((stopped.kind, stopped.reason), ('stop', 'no_progress'))

    def test_motion_away_from_target_can_be_progress_on_a_game_route(self):
        plan = WalkPlan([(5, 0, 0)])
        for tick in range(17):
            now = tick / 8
            decision = plan.step(Telemetry((-now, 0, 0), now, True), now=now)
            self.assertEqual(decision.kind, 'enqueue' if tick == 0 else 'monitor')

    def test_next_leg_gets_its_own_stall_window(self):
        plan = WalkPlan([(5, 0, 0), (10, 0, 0)])
        for tick in range(11):
            now = tick / 8
            plan.step(Telemetry((0, 0, 0), now, True), now=now)
        next_leg = plan.step(Telemetry((5, 0, 0), 1.375, True), now=1.375)
        self.assertEqual((next_leg.kind, next_leg.waypoint_index), ('enqueue', 1))
        for tick in range(12, 23):
            now = tick / 8
            self.assertEqual(plan.step(Telemetry((5, 0, 0), now, True), now=now).kind,
                             'monitor')
        self.assertEqual(plan.step(Telemetry((5, 0, 0), 2.875, True), now=2.875).reason,
                         'no_progress')


if __name__ == '__main__':
    unittest.main()
