"""Pure host-side reducers for action evidence; no transport or game I/O."""

from __future__ import annotations

from dataclasses import dataclass
from enum import Enum
from math import dist, isfinite
from typing import Iterable, Optional, Union


Coordinates = tuple[float, float, float]


def _valid_tick(tick: object) -> bool:
    return type(tick) is int and tick >= 0


@dataclass(frozen=True)
class ActionKey:
    request_id: Union[int, str]
    session: str
    command: str


@dataclass(frozen=True)
class ActionRequest:
    key: ActionKey
    after_tick: int  # Last known tick before submission, in this session.

    def __post_init__(self) -> None:
        rid = self.key.request_id
        if type(rid) is not int and not (type(rid) is str and rid):
            raise ValueError('request_id must be an integer or nonempty string')
        for field in ('session', 'command'):
            value = getattr(self.key, field)
            if type(value) is not str or not value.strip():
                raise ValueError(f'{field} must be a nonempty string')
        if not _valid_tick(self.after_tick):
            raise ValueError('after_tick must be a nonnegative integer')


@dataclass(frozen=True)
class EvidenceStamp:
    key: ActionKey  # Identity of the action, not the ID of an evidence poll.
    tick: int


@dataclass(frozen=True)
class QueueAck:
    stamp: EvidenceStamp
    error: Optional[str] = None


@dataclass(frozen=True)
class PositionEvidence:
    """Position sampled after this action ran, not a generic position poll."""

    stamp: EvidenceStamp
    coordinates: Coordinates


class TeleportStatus(str, Enum):
    QUEUED = 'queued'
    UNKNOWN = 'unknown'
    COMPLETED = 'completed'
    WRONG_DESTINATION = 'wrong_destination'


@dataclass(frozen=True)
class TeleportReceipt:
    request: ActionRequest
    destination: Coordinates
    status: TeleportStatus
    observed: Optional[Coordinates] = None
    distance: Optional[float] = None
    error: Optional[str] = None


def _evidence_error(
    request: ActionRequest, stamp: EvidenceStamp, after_tick: int, label: str,
) -> Optional[str]:
    if not isinstance(stamp, EvidenceStamp) or not isinstance(stamp.key, ActionKey):
        return f'invalid {label} stamp'
    if type(stamp.key.request_id) is not type(request.key.request_id) or stamp.key != request.key:
        return f'uncorrelated {label}'
    if not _valid_tick(stamp.tick):
        return f'invalid {label} tick'
    if stamp.tick <= after_tick:
        return f'stale {label}'
    return None


def _finite_number(value: object) -> bool:
    if not isinstance(value, (int, float)) or isinstance(value, bool):
        return False
    try:
        return isfinite(value)
    except OverflowError:
        return False


def _valid_coordinates(coordinates: object) -> bool:
    return (
        isinstance(coordinates, tuple) and len(coordinates) == 3
        and all(_finite_number(value) for value in coordinates)
    )


def teleport_receipt(
    request: ActionRequest,
    destination: Coordinates,
    *,
    tolerance: float,
    ack: Optional[QueueAck] = None,
    position: Optional[PositionEvidence] = None,
) -> TeleportReceipt:
    """Require a correlated ack, then a later post-action sample in the same session.

    The producer must establish that the action ran before sampling the position;
    a newer tick alone does not establish that a queued command was executed.
    """
    if not _valid_coordinates(destination):
        raise ValueError('destination must contain three finite coordinates')
    if not _finite_number(tolerance) or tolerance < 0:
        raise ValueError('tolerance must be finite and nonnegative')

    def unknown(error: str) -> TeleportReceipt:
        return TeleportReceipt(request, destination, TeleportStatus.UNKNOWN, error=error)

    if ack is None:
        return unknown('missing queue acknowledgement')
    error = _evidence_error(request, ack.stamp, request.after_tick, 'queue acknowledgement')
    if error is not None:
        return unknown(error)
    if ack.error is not None:
        if not isinstance(ack.error, str):
            return unknown('invalid queue acknowledgement error')
        return unknown(ack.error or 'queue acknowledgement reported an error')
    if position is None:
        return TeleportReceipt(request, destination, TeleportStatus.QUEUED)

    error = _evidence_error(request, position.stamp, ack.stamp.tick, 'position evidence')
    if error is not None:
        return unknown(error)
    observed = position.coordinates
    if not _valid_coordinates(observed):
        return unknown('invalid position coordinates')
    distance = dist(destination, observed)
    if distance <= tolerance:
        return TeleportReceipt(request, destination, TeleportStatus.COMPLETED, observed, distance)
    return TeleportReceipt(
        request, destination, TeleportStatus.WRONG_DESTINATION, observed, distance,
        'observed position is outside tolerance',
    )


class ObjectStatus(str, Enum):
    CONFIRMED = 'confirmed'
    FAILED = 'failed'
    UNKNOWN = 'unknown'


@dataclass(frozen=True)
class ObjectEvidence:
    """Final verdict for an individual requested placement, not a queue ack."""

    stamp: EvidenceStamp
    handle: int  # InitialHandle in the requested scene, not a live entity handle.
    status: ObjectStatus
    error: Optional[str] = None


@dataclass(frozen=True)
class ObjectReceipt:
    handle: int
    status: ObjectStatus
    error: Optional[str] = None


@dataclass(frozen=True)
class SceneReceipt:
    request: ActionRequest
    objects: tuple[ObjectReceipt, ...]
    rejected_evidence: tuple[str, ...] = ()

    @property
    def requested(self) -> int:
        return len(self.objects)

    @property
    def confirmed(self) -> int:
        return sum(obj.status is ObjectStatus.CONFIRMED for obj in self.objects)

    @property
    def failed(self) -> int:
        return sum(obj.status is ObjectStatus.FAILED for obj in self.objects)

    @property
    def unknown(self) -> int:
        return sum(obj.status is ObjectStatus.UNKNOWN for obj in self.objects)

    @property
    def errors(self) -> tuple[str, ...]:
        return self.rejected_evidence + tuple(
            f'object {obj.handle}: {obj.error}' for obj in self.objects if obj.error is not None
        )

    @property
    def complete(self) -> bool:
        """Every placement was confirmed and the evidence contained no anomalies."""
        return self.requested > 0 and self.confirmed == self.requested and not self.errors


def scene_receipt(
    request: ActionRequest,
    requested_handles: Iterable[int],
    *,
    evidence: Iterable[ObjectEvidence] = (),
) -> SceneReceipt:
    """Require one fresh, final verdict per handle; return rows in plan order."""
    handles = tuple(requested_handles)
    if not handles or any(type(handle) is not int for handle in handles):
        raise ValueError('requested handles must be a nonempty collection of integers')
    rows: dict[int, list[ObjectEvidence]] = {handle: [] for handle in handles}
    if len(rows) != len(handles):
        raise ValueError('requested handles must be unique')

    rejected = []
    for row in evidence:
        if type(row.handle) is not int:
            rejected.append('invalid object evidence handle')
            continue
        if row.handle not in rows:
            rejected.append(f'object {row.handle}: unexpected object handle')
            continue
        error = _evidence_error(request, row.stamp, request.after_tick, 'object evidence')
        if error is not None:
            rejected.append(f'object {row.handle}: {error}')
        else:
            rows[row.handle].append(row)

    objects = tuple(_object_receipt(handle, rows[handle]) for handle in handles)
    return SceneReceipt(request, objects, tuple(rejected))


def _object_receipt(handle: int, rows: list[ObjectEvidence]) -> ObjectReceipt:
    unknown = ObjectStatus.UNKNOWN
    if not rows:
        return ObjectReceipt(handle, unknown, 'missing object evidence')
    if len(rows) > 1:
        return ObjectReceipt(handle, unknown, 'duplicate object evidence')

    row = rows[0]
    if row.error is not None and not isinstance(row.error, str):
        return ObjectReceipt(handle, unknown, 'invalid object error')
    if row.status is ObjectStatus.CONFIRMED:
        if row.error is not None:
            detail = f': {row.error}' if row.error else ''
            return ObjectReceipt(handle, unknown, f'contradictory confirmed result{detail}')
        return ObjectReceipt(handle, row.status)
    if row.status is ObjectStatus.FAILED:
        return ObjectReceipt(handle, row.status, row.error or 'object placement failed')
    if row.status is unknown:
        return ObjectReceipt(handle, unknown, row.error or 'object outcome unknown')
    return ObjectReceipt(handle, unknown, 'invalid object outcome')
