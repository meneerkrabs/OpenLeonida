"""Simulated WalkPlan/task-owner lifecycles; no live movement or clock."""

from dataclasses import dataclass, replace
import unittest

if __package__:
    from .autowalk_plan import Telemetry, WalkPlan
else:
    from autowalk_plan import Telemetry, WalkPlan


@dataclass(frozen=True)
class SimulatedTask:
    index: int
    target: tuple
    valid_until: float


class SimulatedWalkAdapter:
    """Consume planner decisions and expire leases even while the planner is idle."""

    def __init__(self):
        self.now = 0
        self.active = {}
        self.enqueues = []
        self.cancellations = []

    def advance_to(self, now):
        assert now >= self.now
        self.now = now
        for owner, task in tuple(self.active.items()):
            if now >= task.valid_until:
                self._cancel(owner, 'expired')

    def apply(self, owner, decision):
        if decision.kind == 'stop':
            self._cancel(owner, decision.reason)
        elif decision.kind == 'enqueue':
            assert decision.target is not None and decision.valid_until > self.now
            self._cancel(owner, 'replaced')
            task = SimulatedTask(decision.waypoint_index, decision.target, decision.valid_until)
            self.active[owner] = task
            self.enqueues.append((owner, task))
        elif decision.kind == 'monitor':
            task = self.active[owner]  # A renewal cannot resurrect a missing task.
            assert task.index == decision.waypoint_index and decision.valid_until > self.now
            self.active[owner] = replace(task, valid_until=decision.valid_until)
        else:
            raise AssertionError(f'unexpected decision: {decision}')

    def _cancel(self, owner, reason):
        if owner in self.active:
            self.cancellations.append((owner, self.active.pop(owner).index, reason))


class SimulatedAutowalkLifecycleTests(unittest.TestCase):
    def setUp(self):
        self.adapter = SimulatedWalkAdapter()
        self.plan = WalkPlan([(5, 0, 0), (10, 0, 2)])
        self.owner, self.other = object(), object()
        self.other_task = SimulatedTask(0, (25, 0, 0), 10)
        self.adapter.active[self.other] = self.other_task

    def tick(self, now, position, *, sampled_at=None, **flags):
        self.adapter.advance_to(now)
        sample = (None if position is None else
                  Telemetry(position, now if sampled_at is None else sampled_at, True))
        decision = self.plan.step(sample, now=self.adapter.now, **flags)
        self.adapter.apply(self.owner, decision)
        self.assertIs(self.adapter.active[self.other], self.other_task)
        return decision

    def test_renewal_keeps_task_past_original_deadline_then_replaces_once_per_point(self):
        self.tick(0, (0, 0, 0))
        self.assertEqual(self.adapter.active[self.owner], SimulatedTask(0, (5, 0, 0), 0.25))
        self.tick(0.125, (1, 0, 0))
        self.adapter.advance_to(0.25)  # No planner tick at the original deadline.
        self.assertEqual(self.adapter.active[self.owner], SimulatedTask(0, (5, 0, 0), 0.375))
        self.assertEqual(len(self.adapter.enqueues), 1)

        self.tick(0.25, (5, 0, 0))
        self.assertEqual(self.adapter.active[self.owner], SimulatedTask(1, (10, 0, 2), 0.5))
        self.tick(0.375, (9, 0, 2))
        self.assertEqual(self.tick(0.5, (10, 0, 2)).reason, 'complete')
        self.assertEqual(self.tick(0.625, (0, 0, 0)).reason, 'complete')
        self.assertEqual(self.adapter.enqueues, [
            (self.owner, SimulatedTask(0, (5, 0, 0), 0.25)),
            (self.owner, SimulatedTask(1, (10, 0, 2), 0.5)),
        ])
        self.assertEqual(self.adapter.cancellations, [
            (self.owner, 0, 'replaced'), (self.owner, 1, 'complete'),
        ])
        self.assertEqual(self.adapter.active, {self.other: self.other_task})

    def test_silent_lease_expiry_cancels_only_its_owner_before_any_new_tick(self):
        self.tick(0, (0, 0, 0))
        self.tick(0.125, (1, 0, 0))
        # Replay the last sample just before the renewed deadline: no extension.
        self.tick(0.3125, (1, 0, 0), sampled_at=0.125)
        self.assertIn(self.owner, self.adapter.active)
        self.adapter.advance_to(0.375)
        self.assertEqual(self.adapter.active, {self.other: self.other_task})
        self.assertEqual(self.adapter.cancellations, [(self.owner, 0, 'expired')])

        self.assertEqual(self.tick(0.5, (2, 0, 0)).reason, 'stale_telemetry')
        self.assertEqual(self.tick(0.625, (3, 0, 0)).reason, 'stale_telemetry')
        self.assertEqual(self.adapter.active, {self.other: self.other_task})
        self.assertEqual(self.adapter.cancellations, [(self.owner, 0, 'expired')])
        self.assertEqual(len(self.adapter.enqueues), 1)

    def assert_terminal_cancellation(self, flag, reason):
        self.tick(0, (0, 0, 0))
        self.assertEqual(self.tick(0.125, None, **{flag: True}).reason, reason)
        self.assertEqual(self.adapter.active, {self.other: self.other_task})
        self.assertEqual(self.tick(0.1875, (1, 0, 0)).reason, reason)
        self.adapter.advance_to(0.25)
        self.assertEqual(self.adapter.active, {self.other: self.other_task})
        self.assertEqual(self.adapter.cancellations, [(self.owner, 0, reason)])
        self.assertEqual(len(self.adapter.enqueues), 1)

    def test_explicit_cancel_clears_live_task_without_waiting_for_expiry(self):
        self.assert_terminal_cancellation('cancel', 'cancelled')

    def test_manual_override_clears_live_task_without_waiting_for_expiry(self):
        self.assert_terminal_cancellation('manual_override', 'manual_override')
