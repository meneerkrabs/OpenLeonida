"""Bind externally supplied setup evidence to route traces, entirely offline."""

from __future__ import annotations

from dataclasses import dataclass, field

from route_comparison import ComparisonReport, RouteRun, compare_routes
from route_evidence import RouteRules, Telemetry
from test_start_replay import (
    PreflightError, SetupReposition, StartPreset, StartTelemetry, VerifiedStart,
    prepare_start, verify_start,
)


@dataclass(frozen=True)
class StartEvidence:
    """Raw setup evidence labelled with the corresponding run's identity."""

    version: str
    telemetry_source: str
    baseline: StartTelemetry | None
    observed: StartTelemetry | None
    reposition_count: int | None
    repositions: tuple[SetupReposition, ...] = ()


@dataclass(frozen=True)
class BoundComparison:
    """Comparison plus its verified readbacks; setup receipts stay outside the traces."""

    comparison: ComparisonReport
    a_start: VerifiedStart
    b_start: VerifiedStart
    provenance: str = field(init=False, default='externally_supplied')
    hardware_proven: bool = field(init=False, default=False)


def _bind(preset: StartPreset, run: RouteRun, start: StartEvidence) -> VerifiedStart:
    if not isinstance(start, StartEvidence):
        raise PreflightError('invalid_start_evidence')
    labels = (start.version, start.telemetry_source, run.version, run.telemetry_source)
    if (any(type(label) is not str or not label.strip() for label in labels)
            or labels[:2] != labels[2:]):
        raise PreflightError('start_identity_mismatch')
    verified = verify_start(prepare_start(preset, start.baseline), start.observed,
                            reposition_count=start.reposition_count, repositions=start.repositions)
    samples = run.samples
    if samples is None or (type(samples) is tuple and (not samples or samples[0] is None)):
        raise PreflightError('missing_first_sample')
    if type(samples) is not tuple or not isinstance(samples[0], Telemetry):
        raise PreflightError('invalid_first_sample')
    first = samples[0]
    if type(first.timestamp) not in (int, float) or first.timestamp != verified.evidence_started_at:
        raise PreflightError('first_sample_timestamp_mismatch')
    if (type(first.xyz) is not tuple or any(type(axis) not in (int, float) for axis in first.xyz)
            or first.xyz != verified.evidence_start.xyz):
        raise PreflightError('first_sample_pose_mismatch')
    if (first.authoritative is not True or first.noclip is not verified.evidence_start.noclip
            or first.teleported is not False):
        raise PreflightError('invalid_first_sample_flags')
    return verified


def compare_routes_from_start(
    preset: StartPreset, a: RouteRun, b: RouteRun, *,
    start_a: StartEvidence, start_b: StartEvidence, rules: RouteRules = RouteRules(),
) -> BoundComparison:
    """Verify both setups against one preset, then compare the unmodified traces.

    Each setup's build version and source label must match its run. Times
    are supplied on one monotonic clock per run, with an exact readback/sample
    zero timestamp and XYZ match. The existing trace format has no heading or
    scene field; those are checked on both readbacks against the shared preset.

    Start failures raise ``ValueError('a: <reason>')`` or ``'b: <reason>'``
    before comparison. Later trace faults remain ordinary comparison results.
    Labels and flags aren't authentication. This checks relative freshness,
    not wall-clock freshness or replay of an entire coherent set of inputs.
    """
    starts = []
    for side, run, start in (('a', a, start_a), ('b', b, start_b)):
        try:
            starts.append(_bind(preset, run, start))
        except PreflightError as exc:
            raise ValueError(f'{side}: {exc}') from exc
    return BoundComparison(compare_routes(a, b, rules=rules), starts[0], starts[1])
