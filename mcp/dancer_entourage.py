"""Offline inventory and adapter contract for non-explicit dancer choreography."""
from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Protocol

if __package__:
    from .menu_index import _fields, _numbers, _text_blob, _uint
else:
    from menu_index import _fields, _numbers, _text_blob, _uint


_SOURCE = 'LeonidaMenu/src/tables/decoded.c'
_CATEGORY = 'Workers: Shops and Venues'
_NIGHTCLUB_EVIDENCE = ('Female dancer employed at Nine1Nine, listed under Nightclubs in '
                       'kPlaces; young is the source label for this worker variant.')
# Deliberately reviewed rows, not a keyword rule or a guess from opaque fields.
_REVIEWED = (
    (953, 'Dancer Nine1Nine (F, young)', 'NINE1NINE', _NIGHTCLUB_EVIDENCE),
    (954, 'Dancer Nine1Nine Cuban (F, young)', 'NINE1NINE', _NIGHTCLUB_EVIDENCE),
    (1093, 'Strip Club Dancers PG (F)', None, 'Explicit female strip-club dancer role.'),
)


@dataclass(frozen=True)
class DancerVariant:
    """Catalog identity only: not a runtime model identifier or spawn guarantee."""

    row_index: int
    label: str
    evidence: str


@dataclass(frozen=True)
class DancerInventory:
    source: str
    confirmed: tuple[DancerVariant, ...]
    complete: bool = field(default=False, init=False)
    coverage_note: str = field(default=(
        'Local role-based matches only, not a count of all game variants or outfits. '
        'Unreviewed or ambiguous rows (e.g. Bar Dancer) are not confirmed. '
        'The catalog has no explicit age field; adult classification is based on the '
        'venue-worker roles. Runtime availability and appearance are not verified.'
    ), init=False)


def _nightclub_names(source: str) -> set[str]:
    text = _text_blob(source, 'kPlaceText')
    rows = list(_fields(source, 'kPlaces', 8))
    nightclubs = [(first, first + count)
                  for offset, first, count, _ in _numbers(source, 'kPlaceCats', 4)
                  if text(offset) == 'Nightclubs']
    if not nightclubs:
        return set()
    if len(nightclubs) != 1 or nightclubs[0][1] > len(rows):
        raise ValueError('invalid Nightclubs category in kPlaceCats')
    first, end = nightclubs[0]
    return {text(_uint(row[4])) for row in rows[first:end]}


def load_dancer_inventory() -> DancerInventory:
    """Read reviewed matches in the local generated C tables; never infer new ones."""
    source = (Path(__file__).resolve().parents[1] / _SOURCE).read_text(encoding='utf-8')
    label = _text_blob(source, 'kModelText')
    rows = _numbers(source, 'kModels', 6)
    categories = _numbers(source, 'kModelCats', 4)
    nightclubs = _nightclub_names(source)
    confirmed = tuple(
        DancerVariant(index, name, evidence)
        for index, name, venue, evidence in _REVIEWED
        if index < len(rows) and label(rows[index][0]) == name
        and [label(offset) for offset, first, count, _ in categories
             if first <= index < first + count] == [_CATEGORY]
        and (venue is None or venue in nightclubs)
    )
    return DancerInventory(
        f'{_SOURCE}:kModels/kModelText/kModelCats; kPlaces/kPlaceText/kPlaceCats', confirmed,
    )


MAX_FOLLOWERS = 4


class CapacityError(RuntimeError):
    """No additional NPC can be tracked within the configured limit."""


class AdapterContractError(RuntimeError):
    """An adapter broke its spawn or command-result contract."""


class Mode(Enum):
    IDLE = auto()
    FOLLOWING = auto()
    DANCING = auto()


class Command(Enum):
    FOLLOW = auto()
    DANCE_IN_FRONT = auto()
    STOP = auto()
    DISMISS = auto()


class ApplyResult(Enum):
    APPLIED = auto()
    STALE = auto()      # This exact entity is definitively no longer owned; no write.
    REJECTED = auto()   # Could not safely apply the command; no write; retry is allowed.


@dataclass(frozen=True)
class OwnedNpc:
    """Adapter identity: handle + non-reused incarnation + catalog row."""

    handle: str
    generation: str
    row_index: int


@dataclass(frozen=True)
class Member:
    npc: OwnedNpc
    mode: Mode


class DancerAdapter(Protocol):
    """Abstract contract only; requires a verified live implementation.

    Commands only affect the new NPC identified by (owner, handle, generation,
    row_index). The player is only a spatial reference. Do not recruit existing
    NPCs, touch bystanders, or emulate atomic ownership with a check-then-write.
    """

    def spawn_owned(self, owner: object, variant: DancerVariant) -> OwnedNpc:
        """Create one new idle NPC for this owner or raise leaving no live NPC behind."""
        ...

    def apply_if_owned(self, owner: object, npc: OwnedNpc, command: Command) -> ApplyResult:
        """Atomically compare ownership/identity and apply a task to that NPC.

        FOLLOW supersedes previous choreography. DANCE_IN_FRONT uses safe space
        in front of the player and non-explicit dancing only. STOP clears the
        entourage task without releasing the NPC; DISMISS clears and releases it.
        If safety or identity cannot be verified, reject without effect. Raise
        only if no action took effect. STALE is for definite loss of ownership,
        not unavailable telemetry.
        """
        ...


class DancerEntourage:
    """Synchronous state machine; callers serialize calls and adapters don't reenter.

    Members reflect acknowledged commands, not observed pose or navigation.
    Each instance scopes ownership separately even when adapters are shared.
    """

    def __init__(self, adapter: DancerAdapter, *, limit: int = MAX_FOLLOWERS) -> None:
        if type(limit) is not int or not 1 <= limit <= MAX_FOLLOWERS:
            raise ValueError(f'limit must be an integer from 1 to {MAX_FOLLOWERS}')
        self._adapter = adapter
        self._limit = limit
        self._owner = object()
        self._variants = {v.row_index: v for v in load_dancer_inventory().confirmed}
        self._members: dict[str, Member] = {}
        self._spawn_fault = False

    @property
    def members(self) -> tuple[Member, ...]:
        return tuple(self._members.values())

    def add_follower(self, row_index: int) -> Member | None:
        """Spawn a confirmed variant and request follow; keep it idle if rejected."""
        if type(row_index) is not int or row_index not in self._variants:
            raise ValueError('not a confirmed adult female dancer catalog row')
        if self._spawn_fault:
            raise AdapterContractError('spawning disabled after an invalid adapter receipt')
        if len(self._members) >= self._limit:
            raise CapacityError('entourage is at capacity')
        npc = self._adapter.spawn_owned(self._owner, self._variants[row_index])
        if (type(npc) is not OwnedNpc or type(npc.handle) is not str or not npc.handle
                or type(npc.generation) is not str or not npc.generation
                or type(npc.row_index) is not int or npc.row_index != row_index
                or npc.handle in self._members):
            self._spawn_fault = True
            raise AdapterContractError('adapter returned an invalid or duplicate NPC identity')
        member = Member(npc, Mode.IDLE)
        self._members[npc.handle] = member
        self._apply(member, Command.FOLLOW, Mode.FOLLOWING)
        return self._members.get(npc.handle)

    def dance_in_front(self) -> tuple[Member, ...]:
        """Request non-explicit dancing in front of the player for tracked dancers."""
        return self._group(Command.DANCE_IN_FRONT, Mode.DANCING)

    def resume_follow(self) -> tuple[Member, ...]:
        """Request following after dancing, stopping, or a rejected initial follow."""
        return self._group(Command.FOLLOW, Mode.FOLLOWING)

    def stop(self) -> tuple[Member, ...]:
        """Clear active tasks but retain ownership and capacity for these dancers."""
        return self._group(Command.STOP, Mode.IDLE)

    def dismiss(self) -> tuple[Member, ...]:
        """Clear tasks and release ownership; rejected members remain tracked."""
        return self._group(Command.DISMISS, None)

    def _group(self, command: Command, next_mode: Mode | None) -> tuple[Member, ...]:
        # Per-member acknowledgement; group calls are intentionally not transactions.
        for member in self.members:
            if member.mode is not next_mode:
                self._apply(member, command, next_mode)
        return self.members

    def _apply(self, member: Member, command: Command, next_mode: Mode | None) -> None:
        result = self._adapter.apply_if_owned(self._owner, member.npc, command)
        handle = member.npc.handle
        if result is ApplyResult.STALE or (result is ApplyResult.APPLIED and next_mode is None):
            del self._members[handle]
        elif result is ApplyResult.APPLIED:
            assert next_mode is not None
            self._members[handle] = Member(member.npc, next_mode)
        elif result is not ApplyResult.REJECTED:
            raise AdapterContractError('adapter returned an invalid command result')
