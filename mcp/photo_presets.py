"""Versioned photo presets and dry-run planning; no adapter or game I/O.

V1 stores position in world units, camera pitch/yaw/roll in degrees, a 24-hour
clock, and a case-sensitive weather identifier. Adapters normalize their own
units and weather names to this format before constructing a readback.
"""

from __future__ import annotations

import json
import math
import re
from dataclasses import asdict, dataclass
from enum import Enum
from typing import Any, Callable, Optional, TypeVar, Union

SCHEMA_VERSION = 1
POSITION_LIMIT = 1_000_000  # Wire-format sanity limit, not a game-map boundary.
_WEATHER = re.compile(r'[A-Za-z0-9][A-Za-z0-9_-]{0,63}')


def _number(field: str, value: float, low: float, high: float) -> None:
    # Range comparison rejects NaN and infinity without coercing huge integers.
    if type(value) not in (int, float) or not low <= value <= high:
        raise ValueError(f'{field} must be a finite number in [{low}, {high}]')


def _integer(field: str, value: int, low: int, high: int) -> None:
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f'{field} must be an integer in [{low}, {high}]')


def _weather(value: object) -> None:
    if not isinstance(value, str) or not _WEATHER.fullmatch(value):
        raise ValueError('weather must be a 1–64 character ASCII identifier')


def _validate_state(state: Union[PhotoPreset, PhotoReadback], *, partial: bool) -> None:
    for field, expected in (('position', Position), ('camera', CameraOrientation), ('time', TimeOfDay)):
        value = getattr(state, field)
        if (value is not None or not partial) and not isinstance(value, expected):
            raise ValueError(f'{field} must be a {expected.__name__}')
    if state.weather is not None or not partial:
        _weather(state.weather)


def _object(label: str, value: Any, *keys: str) -> dict[str, Any]:
    if not isinstance(value, dict) or value.keys() != set(keys):
        raise ValueError(f'{label} must contain exactly: {", ".join(keys)}')
    return value


def _unique_pairs(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate key: {key}')
        result[key] = value
    return result


@dataclass(frozen=True)
class Position:
    """Position in world units on each axis."""

    x: float
    y: float
    z: float

    def __post_init__(self) -> None:
        for field in ('x', 'y', 'z'):
            _number(field, getattr(self, field), -POSITION_LIMIT, POSITION_LIMIT)


@dataclass(frozen=True)
class CameraOrientation:
    """Euler angles in degrees; yaw and roll are periodic."""

    pitch: float
    yaw: float
    roll: float

    def __post_init__(self) -> None:
        _number('pitch', self.pitch, -90, 90)
        _number('yaw', self.yaw, -180, 180)
        _number('roll', self.roll, -180, 180)


@dataclass(frozen=True)
class TimeOfDay:
    hour: int
    minute: int
    second: int

    def __post_init__(self) -> None:
        _integer('hour', self.hour, 0, 23)
        _integer('minute', self.minute, 0, 59)
        _integer('second', self.second, 0, 59)


@dataclass(frozen=True)
class PhotoPreset:
    position: Position
    camera: CameraOrientation
    time: TimeOfDay
    weather: str
    version: int = SCHEMA_VERSION

    def __post_init__(self) -> None:
        _integer('version', self.version, SCHEMA_VERSION, SCHEMA_VERSION)
        _validate_state(self, partial=False)

    def to_json(self) -> str:
        return json.dumps(asdict(self), sort_keys=True, allow_nan=False)

    @classmethod
    def from_json(cls, text: str) -> PhotoPreset:
        """Decode the strict v1 schema; malformed and unsupported input raises ValueError."""
        if not isinstance(text, str):
            raise ValueError('preset JSON must be text')
        data = _object('preset', json.loads(text, object_pairs_hook=_unique_pairs),
                       'version', 'position', 'camera', 'time', 'weather')
        _integer('version', data['version'], SCHEMA_VERSION, SCHEMA_VERSION)
        return cls(position=Position(**_object('position', data['position'], 'x', 'y', 'z')),
                   camera=CameraOrientation(**_object('camera', data['camera'], 'pitch', 'yaw', 'roll')),
                   time=TimeOfDay(**_object('time', data['time'], 'hour', 'minute', 'second')),
                   weather=data['weather'], version=data['version'])


class PresetField(Enum):
    POSITION = 'position'
    TIME = 'time'
    WEATHER = 'weather'
    CAMERA = 'camera'


@dataclass(frozen=True)
class Capabilities:
    """Authoritative adapter capabilities, supplied separately for reads and writes."""

    writable: frozenset[PresetField]
    readable: frozenset[PresetField]

    def __post_init__(self) -> None:
        for name in ('writable', 'readable'):
            fields = getattr(self, name)
            if not isinstance(fields, frozenset) or not all(isinstance(f, PresetField) for f in fields):
                raise ValueError(f'{name} must be a frozenset of PresetField values')


PresetValue = Union[Position, TimeOfDay, str, CameraOrientation]


@dataclass(frozen=True)
class ApplyStep:
    field: PresetField
    target: PresetValue


@dataclass(frozen=True)
class ApplyPlan:
    preset: PhotoPreset
    steps: tuple[ApplyStep, ...]
    unsupported_writes: tuple[PresetField, ...]
    unverifiable: tuple[PresetField, ...]


def build_apply_plan(preset: PhotoPreset, capabilities: Capabilities) -> ApplyPlan:
    """Describe supported writes, placing camera orientation after relocation and world settings."""
    targets = (
        ApplyStep(PresetField.POSITION, preset.position),
        ApplyStep(PresetField.TIME, preset.time),
        ApplyStep(PresetField.WEATHER, preset.weather),
        ApplyStep(PresetField.CAMERA, preset.camera),
    )
    return ApplyPlan(
        preset=preset,
        steps=tuple(step for step in targets if step.field in capabilities.writable),
        unsupported_writes=tuple(step.field for step in targets if step.field not in capabilities.writable),
        unverifiable=tuple(step.field for step in targets if step.field not in capabilities.readable),
    )


@dataclass(frozen=True)
class PhotoReadback:
    """Observed state normalized to v1 units and ranges; None means no sample."""

    position: Optional[Position] = None
    camera: Optional[CameraOrientation] = None
    time: Optional[TimeOfDay] = None
    weather: Optional[str] = None

    def __post_init__(self) -> None:
        _validate_state(self, partial=True)


@dataclass(frozen=True)
class ReadbackTolerances:
    """Inclusive limits: Euclidean world units, degrees per component, seconds."""

    position: float = 0.1
    orientation: float = 0.5
    time: float = 2

    def __post_init__(self) -> None:
        _number('position tolerance', self.position, 0, 2 * POSITION_LIMIT * math.sqrt(3))
        _number('orientation tolerance', self.orientation, 0, 180)
        _number('time tolerance', self.time, 0, 43_200)


class ReadbackStatus(Enum):
    MATCH = 'match'
    MISMATCH = 'mismatch'
    MISSING = 'missing'
    UNSUPPORTED = 'unsupported'


@dataclass(frozen=True)
class FieldCheck:
    field: PresetField
    status: ReadbackStatus


@dataclass(frozen=True)
class ReadbackReport:
    checks: tuple[FieldCheck, ...]
    unsupported_writes: tuple[PresetField, ...]

    @property
    def full_match(self) -> bool:
        """All fields were writable and matched within tolerance, not proof of exact restoration."""
        return (not self.unsupported_writes
                and {check.field for check in self.checks} == set(PresetField)
                and all(check.status is ReadbackStatus.MATCH for check in self.checks))


def _circular_distance(a: float, b: float, period: float) -> float:
    difference = abs(a - b)
    return min(difference, period - difference)


def _seconds(time: TimeOfDay) -> int:
    return time.hour * 3600 + time.minute * 60 + time.second


_Observed = TypeVar('_Observed')


def compare_readback(
    plan: ApplyPlan, observed: PhotoReadback, *, tolerances: ReadbackTolerances = ReadbackTolerances(),
) -> ReadbackReport:
    """Compare a snapshot against the requested preset using the plan's read capabilities."""
    target = plan.preset

    def check(field: PresetField, value: Optional[_Observed],
              matches: Callable[[_Observed], bool]) -> FieldCheck:
        if field in plan.unverifiable:
            status = ReadbackStatus.UNSUPPORTED
        elif value is None:
            status = ReadbackStatus.MISSING
        else:
            status = ReadbackStatus.MATCH if matches(value) else ReadbackStatus.MISMATCH
        return FieldCheck(field, status)

    def position_matches(value: Position) -> bool:
        p = target.position
        return math.dist((p.x, p.y, p.z), (value.x, value.y, value.z)) <= tolerances.position

    def camera_matches(value: CameraOrientation) -> bool:
        c = target.camera
        return max(abs(c.pitch - value.pitch),
                   _circular_distance(c.yaw, value.yaw, 360),
                   _circular_distance(c.roll, value.roll, 360)) <= tolerances.orientation

    return ReadbackReport((
        check(PresetField.POSITION, observed.position, position_matches),
        check(PresetField.TIME, observed.time,
              lambda time: _circular_distance(_seconds(target.time), _seconds(time), 86_400) <= tolerances.time),
        check(PresetField.WEATHER, observed.weather, lambda weather: weather == target.weather),
        check(PresetField.CAMERA, observed.camera, camera_matches),
    ), plan.unsupported_writes)
