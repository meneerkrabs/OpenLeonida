"""Offline construction geometry; no game state or collision queries.

Points are (x, y, z) in a right-handed Cartesian frame: XY is horizontal
and +Z is up. Angles are degrees; positive yaw rotates +X toward +Y
(counterclockwise as seen from +Z looking toward the origin). This is a
construction convention, not a conversion from any game's heading API.
"""

import math
from dataclasses import dataclass, replace
from typing import Iterable, List, Tuple, Union


Point = Tuple[float, float, float]
PointInput = Union[Point, List[float], List[int]]


def _number(value, name):
    if type(value) not in (int, float):
        raise ValueError(f'{name} must be a finite number')
    try:
        value = float(value)
    except OverflowError:
        raise ValueError(f'{name} must be a finite number') from None
    if not math.isfinite(value):
        raise ValueError(f'{name} must be a finite number')
    return value


def _point(value, name):
    if not isinstance(value, (tuple, list)) or len(value) != 3:
        raise ValueError(f'{name} must be an (x, y, z) tuple or list')
    x, y, z = value
    return _number(x, name), _number(y, name), _number(z, name)


def _positive_step(step):
    step = _number(step, 'snap step')
    if step <= 0:
        raise ValueError('snap step must be positive')
    return step


def _snap(value, step):
    magnitude = _number(abs(value) / step, 'grid index')
    whole, fraction = divmod(magnitude, 1.0)
    result = math.copysign((whole + (fraction >= 0.5)) * step, value)
    return _number(result, 'snap result')


@dataclass(frozen=True)
class Anchor:
    """3D translation and yaw only: no pitch, roll, scale, or skew."""

    origin: PointInput
    yaw_degrees: float = 0.0

    def __post_init__(self):
        object.__setattr__(self, 'origin', _point(self.origin, 'origin'))
        object.__setattr__(self, 'yaw_degrees', _number(self.yaw_degrees, 'yaw_degrees'))

    def _basis(self):
        angle = math.radians(math.remainder(self.yaw_degrees, 360.0))
        return math.cos(angle), math.sin(angle)

    def local_to_world(self, point: PointInput) -> Point:
        """Rotate local XY, then add the anchor's XYZ origin; never snap."""
        x, y, z = _point(point, 'local point')
        ox, oy, oz = self.origin
        c, s = self._basis()
        return _point((ox + (c*x - s*y), oy + (s*x + c*y), oz + z), 'world result')

    def world_to_local(self, point: PointInput) -> Point:
        """Subtract the origin, then undo the yaw; never snap."""
        wx, wy, wz = _point(point, 'world point')
        ox, oy, oz = self.origin
        x, y, z = wx - ox, wy - oy, wz - oz
        c, s = self._basis()
        return _point((c*x + s*y, -s*x + c*y, z), 'local result')

    def snap_local(self, point: PointInput, grid_step: float) -> Point:
        """Snap local XYZ to the grid through local zero; ties round away from zero."""
        step = _positive_step(grid_step)
        x, y, z = _point(point, 'local point')
        return _snap(x, step), _snap(y, step), _snap(z, step)

    def snap_world(self, point: PointInput, grid_step: float) -> Point:
        """Snap to the anchor's rotated grid, returning a world point."""
        return self.local_to_world(self.snap_local(self.world_to_local(point), grid_step))

    def with_snapped_yaw(self, step_degrees: float) -> 'Anchor':
        """Return a new anchor with its unwrapped yaw snapped to multiples of the step."""
        return replace(self, yaw_degrees=_snap(self.yaw_degrees, _positive_step(step_degrees)))


@dataclass(frozen=True)
class PointMeasurement:
    """Signed XYZ offset, 3D distance, and XY distance in input units."""

    delta: Point
    distance: float
    horizontal_distance: float


def measure_between(start: PointInput, end: PointInput) -> PointMeasurement:
    """Measure from start to end; both points must use the same frame and units."""
    ax, ay, az = _point(start, 'start')
    bx, by, bz = _point(end, 'end')
    dx, dy, dz = delta = _point((bx - ax, by - ay, bz - az), 'delta')
    return PointMeasurement(
        delta=delta,
        distance=_number(math.hypot(dx, dy, dz), 'distance'),
        horizontal_distance=math.hypot(dx, dy),
    )


def _boundary(points, name):
    try:
        iterator = iter(points)
        first = next(iterator)
    except (TypeError, StopIteration):
        raise ValueError(f'{name} must supply at least one (x, y, z) point') from None
    return _point(first, name), iterator


def projected_clear_width(start_boundary: Iterable[PointInput],
                          end_boundary: Iterable[PointInput], axis: PointInput) -> float:
    """Return max(0, min(end projections) - max(start projections)).

    Supply nonempty boundary samples in one frame and a nonzero 3D axis
    pointing from start toward end. The axis is normalized, so the result
    uses the input distance units. This only measures the supplied samples'
    projections: neither positive nor zero width establishes collision,
    passage, or clearance in the scene.
    """
    x, y, z = _point(axis, 'axis')
    scale = max(abs(x), abs(y), abs(z))
    if scale == 0:
        raise ValueError('axis must be nonzero')
    x, y, z = x / scale, y / scale, z / scale
    length = math.hypot(x, y, z)
    unit = (x / length, y / length, z / length)

    origin, rest_start = _boundary(start_boundary, 'start boundary')
    first_end, rest_end = _boundary(end_boundary, 'end boundary')

    def project(point):
        try:
            projection = math.fsum((coord - base) * weight
                                   for coord, base, weight in zip(point, origin, unit) if weight)
        except (OverflowError, ValueError):
            raise ValueError('projection must be finite') from None
        return _number(projection, 'projection')

    start_max = 0.0  # The first start sample is the common projection origin.
    for point in rest_start:
        start_max = max(start_max, project(_point(point, 'start boundary')))
    end_min = project(first_end)
    for point in rest_end:
        end_min = min(end_min, project(_point(point, 'end boundary')))
    return _number(max(0.0, end_min - start_max), 'projected width')
