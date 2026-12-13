"""Host-side orchestration for a game-provided walk-to task. No game I/O."""

from __future__ import annotations

from dataclasses import dataclass
from math import hypot, isfinite
from typing import Iterable, Literal, Sequence

_XY_TOLERANCE = 0.5
_Z_TOLERANCE = 0.25
_MAX_SAMPLE_AGE = 0.25
_STALL_TIME = 1.5
_MIN_DISPLACEMENT = 0.1

Point = tuple[float, float, float]


def _finite(value: object) -> bool:
    if not isinstance(value, (int, float)) or isinstance(value, bool):
        return False
    try:
        return isfinite(value)
    except OverflowError:
        return False


@dataclass(frozen=True)
class WalkFeedback:
    """Optional game status correlated to an enqueue in this plan/run."""

    waypoint_index: int
    status: Literal['walking', 'arrived', 'stuck', 'no_route']


@dataclass(frozen=True)
class Telemetry:
    """Snapshot in the waypoint coordinate frame and the step() monotonic clock."""

    position: Point | None
    sampled_at: float | None
    grounded: bool | None
    feedback: WalkFeedback | None = None


@dataclass(frozen=True)
class Decision:
    """Adapter contract: enqueue replaces the previous plan-owned walk task;
    monitor renews its lease without re-enqueueing; stop cancels only plan-owned
    work. The adapter must cancel at valid_until if no renewal arrives.
    """

    kind: Literal['enqueue', 'monitor', 'stop']
    reason: str
    waypoint_index: int | None
    target: Point | None = None
    valid_until: float | None = None


class WalkPlan:
    """One run over caller-chosen, ordered points. Stops are terminal."""

    def __init__(self, waypoints: Iterable[Sequence[float]]):
        points: list[Point] = []
        for point in waypoints:
            if len(point) != 3 or not all(map(_finite, point)):
                raise ValueError('each waypoint must contain three finite coordinates')
            x, y, z = point
            points.append((float(x), float(y), float(z)))
        self._waypoints = tuple(points)
        self._index = 0
        self._anchor: Point | None = None
        self._stall_at = float('inf')
        self._terminal: Decision | None = None
        self._last_now = float('-inf')
        self._last_sample = float('-inf')

    def _stop(self, reason: str) -> Decision:
        index = self._index if self._index < len(self._waypoints) else None
        self._terminal = Decision('stop', reason, index)
        return self._terminal

    def step(self, telemetry: Telemetry | None, *, now: float, cancel: bool = False,
             manual_override: bool = False) -> Decision:
        if self._terminal is not None:
            return self._terminal
        if cancel:
            return self._stop('cancelled')
        if manual_override:
            return self._stop('manual_override')
        if not self._waypoints:
            return self._stop('complete')
        if telemetry is None:
            return self._stop('missing_telemetry')
        position, sampled, grounded = telemetry.position, telemetry.sampled_at, telemetry.grounded
        if position is None or sampled is None or grounded is None:
            return self._stop('missing_telemetry')
        if (not _finite(now) or not _finite(sampled)
                or not isinstance(position, (tuple, list)) or len(position) != 3
                or not all(map(_finite, position)) or type(grounded) is not bool
                or now < self._last_now or sampled < self._last_sample or sampled > now):
            return self._stop('invalid_telemetry')
        fresh_until = sampled + _MAX_SAMPLE_AGE
        anchor = self._anchor
        if now >= fresh_until or (anchor is not None and now >= self._last_sample + _MAX_SAMPLE_AGE):
            return self._stop('stale_telemetry')
        if not grounded:
            return self._stop('airborne')
        x, y, z = position
        if anchor is not None:
            feedback = telemetry.feedback
            if (feedback is not None and feedback.waypoint_index == self._index
                    and feedback.status in ('stuck', 'no_route')):
                return self._stop(feedback.status)
            if now >= self._stall_at:
                return self._stop('no_progress')
            # Game routes can detour. Measure displacement, not distance-to-target.
            if sampled > self._last_sample:
                displacement = hypot(*(p - q for p, q in zip(position, anchor)))
                if displacement >= _MIN_DISPLACEMENT:
                    self._anchor = (x, y, z)
                    self._stall_at = now + _STALL_TIME
        self._last_now, self._last_sample = now, sampled

        while self._index < len(self._waypoints):
            target = self._waypoints[self._index]
            wx, wy, wz = target
            if hypot(wx - x, wy - y) > _XY_TOLERANCE or abs(wz - z) > _Z_TOLERANCE:
                if self._anchor is not None:
                    return Decision('monitor', 'awaiting_arrival', self._index,
                                    valid_until=min(fresh_until, self._stall_at))
                self._anchor = (x, y, z)
                self._stall_at = now + _STALL_TIME
                return Decision('enqueue', 'target_pending', self._index, target,
                                min(fresh_until, self._stall_at))
            self._index += 1
            self._anchor = None
        return self._stop('complete')
