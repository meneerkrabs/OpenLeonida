"""Pure host-side recording and validation of externally supplied route evidence.

A passing trace establishes consistency with the configured rules, not source
authenticity, physical traversal, or absence of events between observations.
"""

from collections import deque
from dataclasses import dataclass, field
from math import dist, isfinite
from typing import Iterable, Optional


Position = tuple[float, float, float]


@dataclass(frozen=True)
class Checkpoint:
    """An inclusive 3-D sphere with a unique, nonblank name."""

    name: str
    xyz: Position
    radius: float


@dataclass(frozen=True)
class RouteRules:
    """Continuity bounds in seconds, world units, and world units/second.

    Reject a fall when a sample is at least ``fall_drop`` units below the
    highest earlier observed Z within ``fall_window`` seconds (inclusive).
    This position-only heuristic can also flag intentional descents; drops
    too slow or missed between samples may escape detection. Tune the limits
    for the route and sampling cadence. Continuity failures take precedence.
    """

    max_gap: float = 0.75
    max_step: float = 5.0
    max_speed: float = 8.0
    fall_drop: float = 2.5
    fall_window: float = 1.0


@dataclass(frozen=True)
class Telemetry:
    """One observation, in seconds and world distance units (+Z up).

    Authoritative is a caller assertion, not source authentication. Noclip and
    teleported are interval flags: report True if used at any point since the
    previous sample (including at this sample). For the first sample, report
    the starting state/events. None means unknown, never False.
    """

    timestamp: Optional[float] = None
    xyz: Optional[Position] = None
    authoritative: Optional[bool] = None
    noclip: Optional[bool] = None
    teleported: Optional[bool] = None


@dataclass(frozen=True)
class CheckpointHit:
    name: str
    sample_index: int
    timestamp: float


@dataclass(frozen=True)
class RouteResult:
    valid: bool
    hits: tuple[CheckpointHit, ...]
    failure: Optional[str] = None
    sample_index: Optional[int] = None
    provenance: str = field(init=False, default='externally_supplied')
    hardware_proven: bool = field(init=False, default=False)


class RouteRecorder:
    """Append observations in receipt order; never sort, filter or fill gaps."""

    def __init__(self):
        self._samples: list[Optional[Telemetry]] = []

    def record(self, sample: Optional[Telemetry]) -> None:
        self._samples.append(sample)

    def snapshot(self) -> tuple[Optional[Telemetry], ...]:
        return tuple(self._samples)


def _finite(value: object) -> bool:
    if not isinstance(value, (int, float)) or isinstance(value, bool):
        return False
    try:
        return isfinite(value)
    except OverflowError:
        return False


def _position(value: object) -> bool:
    return isinstance(value, tuple) and len(value) == 3 and all(map(_finite, value))


def _check_configuration(route: tuple[Checkpoint, ...], rules: RouteRules) -> None:
    if not route:
        raise ValueError('route must contain at least one checkpoint')
    names: set[str] = set()
    for checkpoint in route:
        if (not isinstance(checkpoint, Checkpoint) or not isinstance(checkpoint.name, str)
                or not checkpoint.name.strip() or checkpoint.name in names
                or not _position(checkpoint.xyz) or not _finite(checkpoint.radius)
                or checkpoint.radius < 0):
            raise ValueError('checkpoints need unique names, finite xyz and nonnegative radii')
        names.add(checkpoint.name)
    if not isinstance(rules, RouteRules):
        raise ValueError('rules must be a RouteRules instance')
    limits = (rules.max_gap, rules.max_step, rules.max_speed, rules.fall_drop, rules.fall_window)
    if not all(_finite(limit) and limit > 0 for limit in limits):
        raise ValueError('route rule limits must be finite and positive')


def validate_route(
    checkpoints: Iterable[Checkpoint], samples: Optional[Iterable[Optional[Telemetry]]],
    *, rules: RouteRules = RouteRules(),
) -> RouteResult:
    """Validate the entire trace in receipt order, requiring at least two samples.

    Only observed positions count (no interpolation). A hit on any later
    checkpoint while waiting for the next one is a skip, including overlap on
    the same sample. Revisited checkpoints already credited are ignored.
    Bad configuration raises ValueError; bad evidence returns a failed result
    with the first offending zero-based sample index, if there is one.
    Errors raised by a sample iterator during iteration propagate; a partial
    stream that raises is never accepted.
    """
    try:
        route = tuple(checkpoints)
    except TypeError as error:
        raise ValueError('checkpoints must be an ordered iterable') from error
    _check_configuration(route, rules)
    hits: list[CheckpointHit] = []

    def fail(reason: str, index: Optional[int] = None) -> RouteResult:
        return RouteResult(False, tuple(hits), reason, index)

    if samples is None:
        return fail('no_telemetry')
    try:
        observations = enumerate(samples)
    except TypeError:
        return fail('invalid_telemetry')
    previous: Optional[tuple[float, Position]] = None
    z_peaks: deque[tuple[float, float]] = deque()
    index = -1
    for index, sample in observations:
        if sample is None:
            return fail('missing_telemetry', index)
        if not isinstance(sample, Telemetry):
            return fail('invalid_telemetry', index)
        timestamp, xyz = sample.timestamp, sample.xyz
        if (timestamp is None or xyz is None or sample.authoritative is None
                or sample.noclip is None or sample.teleported is None):
            return fail('missing_telemetry', index)
        if (not _finite(timestamp) or not _position(xyz)
                or any(type(flag) is not bool for flag in
                       (sample.authoritative, sample.noclip, sample.teleported))):
            return fail('invalid_telemetry', index)
        if not sample.authoritative:
            return fail('missing_telemetry', index)
        if sample.noclip:
            return fail('noclip', index)
        if sample.teleported:
            return fail('teleport', index)
        if previous is not None:
            elapsed = timestamp - previous[0]
            if elapsed <= 0:
                return fail('non_increasing_time', index)
            if elapsed > rules.max_gap:
                return fail('telemetry_gap', index)
            step = dist(xyz, previous[1])
            if step > rules.max_step or step / elapsed > rules.max_speed:
                return fail('movement_jump', index)
        previous = timestamp, xyz

        z = xyz[2]
        # Keep only candidate maxima, ordered by time and decreasing Z.
        while z_peaks and timestamp - z_peaks[0][0] > rules.fall_window:
            z_peaks.popleft()
        if z_peaks and z_peaks[0][1] - z >= rules.fall_drop:
            return fail('fall', index)
        while z_peaks and z_peaks[-1][1] <= z:
            z_peaks.pop()
        z_peaks.append((timestamp, z))

        if len(hits) < len(route):
            next_index = len(hits)
            for future_index in range(next_index + 1, len(route)):
                future = route[future_index]
                if dist(xyz, future.xyz) <= future.radius:
                    return fail('checkpoint_skip', index)
            target = route[next_index]
            if dist(xyz, target.xyz) <= target.radius:
                hits.append(CheckpointHit(target.name, index, timestamp))
    if index < 0:
        return fail('no_telemetry')
    if index == 0:
        return fail('insufficient_telemetry')
    if len(hits) != len(route):
        return fail('incomplete_route')
    return RouteResult(True, tuple(hits))
