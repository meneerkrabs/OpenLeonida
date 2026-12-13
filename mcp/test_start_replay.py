"""Deterministic trial starts; pure data validation with no game or adapter I/O.

A caller supplies a baseline, independently observed setup receipts (if any),
and a fresh readback on the same monotonic clock. Verification checks numerical
and temporal consistency, not source authenticity or what happens after start.
"""

from __future__ import annotations

import json
from dataclasses import asdict, dataclass
from math import isfinite

SCHEMA_VERSION = 1
Position = tuple[float, float, float]


def _finite(value: object) -> bool:
    if type(value) is not int and type(value) is not float:
        return False
    try:
        return isfinite(value)
    except OverflowError:
        return False


def _xyz(value: object) -> bool:
    return type(value) is tuple and len(value) == 3 and all(map(_finite, value))


def _heading(value: object) -> bool:
    return isinstance(value, (int, float)) and _finite(value) and 0 <= value < 360


def _scene(value: object) -> bool:
    return type(value) is str and bool(value.strip())


def _number(value: float) -> float:
    return float(value) if value else 0.0  # Canonicalize signed zero as well as ints.


def _unique_pairs(pairs: list[tuple[str, object]]) -> dict[str, object]:
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError(f'duplicate key: {key}')
        obj[key] = value
    return obj


@dataclass(frozen=True)
class StartPreset:
    """V1 target: XYZ in world units, heading in degrees [0, 360), noclip off."""

    xyz: Position
    heading: float
    scene_version: str
    noclip: bool = False
    version: int = SCHEMA_VERSION

    def __post_init__(self) -> None:
        if type(self.version) is not int or self.version != SCHEMA_VERSION:
            raise ValueError('unsupported preset version')
        if not _xyz(self.xyz) or not _heading(self.heading):
            raise ValueError('preset requires finite xyz and heading in [0, 360)')
        if not _scene(self.scene_version):
            raise ValueError('scene_version must be a nonblank string')
        if self.noclip is not False:
            raise ValueError('preset requires noclip off')
        object.__setattr__(self, 'xyz', tuple(map(_number, self.xyz)))
        object.__setattr__(self, 'heading', _number(self.heading))

    def to_json(self) -> str:
        return json.dumps(asdict(self), sort_keys=True, separators=(',', ':'), allow_nan=False)

    @classmethod
    def from_json(cls, text: str) -> StartPreset:
        """Read only the exact v1 schema; never fill missing fields with defaults."""
        if not isinstance(text, str):
            raise ValueError('preset JSON must be text')
        data = json.loads(text, object_pairs_hook=_unique_pairs)
        if (type(data) is not dict
                or data.keys() != {'xyz', 'heading', 'scene_version', 'noclip', 'version'}
                or type(data['xyz']) is not list):
            raise ValueError('invalid preset schema')
        data['xyz'] = tuple(data['xyz'])
        return cls(**data)


@dataclass(frozen=True)
class StartTelemetry:
    """Externally supplied observation in the preset's units and heading range."""

    timestamp: float | None = None
    xyz: Position | None = None
    heading: float | None = None
    scene_version: str | None = None
    noclip: bool | None = None


@dataclass(frozen=True)
class StartPreparation:
    """A comparison only; not a command, authorization, or evidence marker."""

    preset: StartPreset
    baseline: StartTelemetry

    @property
    def requires_reposition(self) -> bool:
        return not _pose_matches(self.preset, self.baseline)


class PreflightError(ValueError):
    """A failed check; its message is a stable reason code."""


def _pose_matches(preset: StartPreset, sample: StartTelemetry) -> bool:
    return preset.xyz == sample.xyz and preset.heading == sample.heading


def _check_sample(preset: StartPreset, sample: StartTelemetry | None) -> None:
    if sample is None:
        raise PreflightError('missing_telemetry')
    if not isinstance(sample, StartTelemetry):
        raise PreflightError('invalid_telemetry')
    if any(field is None for field in
           (sample.timestamp, sample.xyz, sample.heading, sample.scene_version, sample.noclip)):
        raise PreflightError('missing_telemetry')
    if (not _finite(sample.timestamp) or not _xyz(sample.xyz) or not _heading(sample.heading)
            or not _scene(sample.scene_version) or type(sample.noclip) is not bool):
        raise PreflightError('invalid_telemetry')
    if sample.scene_version != preset.scene_version:
        raise PreflightError('scene_version_mismatch')
    if sample.noclip:
        raise PreflightError('noclip_enabled')


def prepare_start(preset: StartPreset, baseline: StartTelemetry | None) -> StartPreparation:
    """Fail closed before setup; compare exact XYZ/heading within a matching scene."""
    if not isinstance(preset, StartPreset):
        raise PreflightError('invalid_preset')
    _check_sample(preset, baseline)
    assert baseline is not None  # _check_sample rejects missing baseline.
    return StartPreparation(preset, baseline)


@dataclass(frozen=True)
class SetupReposition:
    """One observed setup reposition, with the resulting XYZ and heading."""

    timestamp: float
    xyz: Position
    heading: float


@dataclass(frozen=True)
class VerifiedStart:
    """First evidence observation and setup log, kept in separate fields."""

    evidence_started_at: float
    evidence_start: StartTelemetry
    setup_repositions: tuple[SetupReposition, ...]


def verify_start(
    preparation: StartPreparation,
    observed: StartTelemetry | None,
    *,
    reposition_count: int | None = None,
    repositions: tuple[SetupReposition, ...] = (),
) -> VerifiedStart:
    """Mark the fresh readback as evidence start only after all checks pass.

    ``reposition_count`` is adapter telemetry covering the period after the
    baseline through the readback; pass explicit zero if none were observed.
    Every receipt must be strictly after baseline and before readback, in
    receipt order. Setup receipts are not evidence of trial movement.
    """
    if not isinstance(preparation, StartPreparation):
        raise PreflightError('invalid_preparation')
    preset, baseline = preparation.preset, preparation.baseline
    preparation = prepare_start(preset, baseline)
    _check_sample(preset, observed)
    assert baseline.timestamp is not None and observed is not None and observed.timestamp is not None
    if observed.timestamp <= baseline.timestamp:
        raise PreflightError('stale_telemetry')
    if not _pose_matches(preset, observed):
        raise PreflightError('pose_mismatch')
    if reposition_count is None:
        raise PreflightError('missing_telemetry')
    if type(reposition_count) is not int or reposition_count < 0:
        raise PreflightError('invalid_telemetry')
    if type(repositions) is not tuple:
        raise PreflightError('invalid_reposition')
    if reposition_count != len(repositions):
        raise PreflightError('reposition_count_mismatch')
    if preparation.requires_reposition and not repositions:
        raise PreflightError('missing_reposition')
    previous = baseline.timestamp
    for event in repositions:
        if (not isinstance(event, SetupReposition) or not _finite(event.timestamp)
                or not _xyz(event.xyz) or not _heading(event.heading)):
            raise PreflightError('invalid_reposition')
        if not previous < event.timestamp < observed.timestamp:
            raise PreflightError('reposition_outside_setup')
        previous = event.timestamp
    if repositions and (repositions[-1].xyz, repositions[-1].heading) != (preset.xyz, preset.heading):
        raise PreflightError('reposition_pose_mismatch')
    return VerifiedStart(observed.timestamp, observed, repositions)
