"""Offline comparison of labelled route runs, not proof of game behavior."""

from __future__ import annotations

from dataclasses import dataclass, field
from math import isfinite

from autowalk_plan import Decision
from route_evidence import Checkpoint, Position, RouteResult, RouteRules, Telemetry, validate_route


@dataclass(frozen=True)
class NavigationEvidence:
    """An external plan stop, separate from the position trace.

    Supply the plan's actual ordered waypoints. A sample_index is a caller
    assertion linking the stop to an observation in this run's position trace;
    leave it unset for an independent walk trial or an unlocated stop.
    """

    source: str
    waypoints: tuple[Position, ...]
    stop: Decision
    sample_index: int | None = None


@dataclass(frozen=True)
class RouteRun:
    """One version of a build and its externally supplied position trace."""

    version: str
    telemetry_source: str
    checkpoints: tuple[Checkpoint, ...]
    samples: tuple[Telemetry | None, ...] | None
    navigation: NavigationEvidence | None = None


@dataclass(frozen=True)
class ObservationPoint:
    """A trace index with any usable observed fields, even at a rejected sample."""

    sample_index: int
    timestamp: float | None
    xyz: Position | None


@dataclass(frozen=True)
class FaultMarker:
    reason: str
    checkpoint: str | None  # pending when the run stopped, not the fault location
    point: ObservationPoint | None


@dataclass(frozen=True)
class RunReport:
    version: str
    telemetry_source: str
    traversal: RouteResult
    last_stable: ObservationPoint | None  # accepted prefix; not a grounded-state assertion
    traversal_fault: FaultMarker | None
    navigation: NavigationEvidence | None
    navigation_fault: FaultMarker | None


@dataclass(frozen=True)
class Divergence:
    checkpoint_index: int
    checkpoint: str
    traversal: tuple[str, str] | None
    navigation: tuple[str, str] | None = None


@dataclass(frozen=True)
class ComparisonReport:
    a: RunReport
    b: RunReport
    checkpoints: tuple[Checkpoint, ...]
    rules: RouteRules
    first_divergence: Divergence | None
    provenance: str = field(init=False, default='externally_supplied')
    hardware_proven: bool = field(init=False, default=False)


def _finite(value: object) -> bool:
    if not isinstance(value, (int, float)) or isinstance(value, bool):
        return False
    try:
        return isfinite(value)
    except OverflowError:
        return False


def _point(samples: tuple[Telemetry | None, ...], index: int | None) -> ObservationPoint | None:
    if index is None:
        return None
    sample = samples[index]
    if not isinstance(sample, Telemetry) or sample.authoritative is not True:
        return ObservationPoint(index, None, None)
    xyz = sample.xyz
    if not isinstance(xyz, tuple) or len(xyz) != 3 or not all(map(_finite, xyz)):
        xyz = None
    return ObservationPoint(index, sample.timestamp if _finite(sample.timestamp) else None, xyz)


def _navigation_fault(
    evidence: NavigationEvidence, checkpoints: tuple[Checkpoint, ...],
    samples: tuple[Telemetry | None, ...],
) -> FaultMarker | None:
    if not isinstance(evidence.source, str) or not evidence.source.strip():
        raise ValueError('navigation needs a nonblank source')
    if evidence.waypoints != tuple(checkpoint.xyz for checkpoint in checkpoints):
        raise ValueError('navigation waypoints must match the ordered checkpoint centers')
    sample_index = evidence.sample_index
    if sample_index is not None and (
            type(sample_index) is not int or not 0 <= sample_index < len(samples)):
        raise ValueError('navigation sample_index must identify a sample in this run')
    stop = evidence.stop
    if (not isinstance(stop, Decision) or stop.kind != 'stop'
            or not isinstance(stop.reason, str) or not stop.reason.strip()):
        raise ValueError('navigation evidence needs a terminal walk decision')
    waypoint = stop.waypoint_index
    if stop.reason == 'complete':
        if waypoint is not None:
            raise ValueError('a complete navigation stop cannot have a pending waypoint')
        return None
    if type(waypoint) is not int or not 0 <= waypoint < len(checkpoints):
        raise ValueError('navigation fault must identify a pending waypoint in this run')
    return FaultMarker(stop.reason, checkpoints[waypoint].name, _point(samples, sample_index))


def _summarize(run: RouteRun, rules: RouteRules) -> RunReport:
    if any(not isinstance(value, str) or not value.strip()
           for value in (run.version, run.telemetry_source)):
        raise ValueError('each run needs a nonblank version and telemetry_source')
    samples = () if run.samples is None else tuple(run.samples)
    result = validate_route(run.checkpoints, None if run.samples is None else samples, rules=rules)
    stop = len(samples) if result.sample_index is None else result.sample_index
    last_stable = _point(samples, stop - 1) if stop else None
    fault = None
    if result.failure is not None:
        pending = len(result.hits)
        checkpoint = run.checkpoints[pending].name if pending < len(run.checkpoints) else None
        fault = FaultMarker(result.failure, checkpoint, _point(samples, result.sample_index))
    navigation = run.navigation
    nav_fault = _navigation_fault(navigation, run.checkpoints, samples) if navigation is not None else None
    return RunReport(run.version, run.telemetry_source, result, last_stable, fault, navigation, nav_fault)


def _traversal_status(result: RouteResult, index: int) -> str | None:
    if index < len(result.hits):
        return 'reached'
    if index == len(result.hits) and result.failure in ('fall', 'checkpoint_skip'):
        return result.failure
    return None


def _navigation_status(evidence: NavigationEvidence | None, index: int) -> str | None:
    if evidence is None:
        return None
    stop = evidence.stop
    if stop.reason == 'complete' or (stop.waypoint_index is not None and index < stop.waypoint_index):
        return 'reached'
    if index == stop.waypoint_index and stop.reason in ('no_route', 'stuck'):
        return stop.reason
    return None


def _difference(a: str | None, b: str | None) -> tuple[str, str] | None:
    return (a, b) if a is not None and b is not None and a != b else None


def compare_routes(a: RouteRun, b: RouteRun, *, rules: RouteRules = RouteRules()) -> ComparisonReport:
    """Compare the first differing, known checkpoint outcomes in route order.

    Compare only like channels: traversal hits vs observed falls/skips and
    plan arrivals vs reported no-route/stuck. Measurement faults, interrupted
    runs and unobserved segments stay unknown, not failed checkpoints. A fall
    is a telemetry heuristic, not evidence identifying a collision cause.
    No divergence means none was comparable and different, not equivalence.
    """
    if a.checkpoints != b.checkpoints:
        raise ValueError('runs must use identical ordered checkpoint definitions')
    left, right = _summarize(a, rules), _summarize(b, rules)
    divergence = None
    for index, checkpoint in enumerate(a.checkpoints):
        traversal = _difference(_traversal_status(left.traversal, index),
                                _traversal_status(right.traversal, index))
        navigation = _difference(_navigation_status(left.navigation, index),
                                 _navigation_status(right.navigation, index))
        if traversal is not None or navigation is not None:
            divergence = Divergence(index, checkpoint.name, traversal, navigation)
            break
    return ComparisonReport(left, right, tuple(a.checkpoints), rules, divergence)
