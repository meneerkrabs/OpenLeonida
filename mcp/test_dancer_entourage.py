from __future__ import annotations

from pathlib import Path
import unittest
from unittest.mock import patch

if __package__:
    from . import dancer_entourage as dancer
else:
    import dancer_entourage as dancer


class InventoryTests(unittest.TestCase):
    def test_inventory_contains_only_reviewed_adult_female_venue_workers(self):
        inventory = dancer.load_dancer_inventory()
        self.assertEqual([(v.row_index, v.label) for v in inventory.confirmed], [
            (953, 'Dancer Nine1Nine (F, young)'),
            (954, 'Dancer Nine1Nine Cuban (F, young)'),
            (1093, 'Strip Club Dancers PG (F)'),
        ])
        self.assertFalse(inventory.complete)
        self.assertIn('kModels', inventory.source)
        self.assertTrue(all(v.evidence for v in inventory.confirmed))

    def test_nightclub_variants_require_local_venue_evidence(self):
        source = (Path(__file__).resolve().parents[1] /
                  'LeonidaMenu/src/tables/decoded.c').read_text(encoding='utf-8')
        changed = source.replace(r'\000NINE1NINE\000', r'\000OTHERCLUB\000')
        self.assertNotEqual(source, changed)
        with patch.object(Path, 'read_text', return_value=changed):
            inventory = dancer.load_dancer_inventory()
        self.assertEqual([v.row_index for v in inventory.confirmed], [1093])


class FakeAdapter:
    """In-memory world; deliberately reuses handles when a test replaces an NPC."""

    def __init__(self):
        self.world = {}
        self.spawned = []
        self.attempted = []
        self.writes = []
        self.next_id = 1
        self.reject = set()
        self.spawn_override: dancer.OwnedNpc | None = None

    def spawn_owned(self, owner: object, variant: dancer.DancerVariant) -> dancer.OwnedNpc:
        if self.spawn_override is not None:
            return self.spawn_override
        key = str(self.next_id)
        npc = dancer.OwnedNpc(key, 'generation-' + key, variant.row_index)
        self.next_id += 1
        self.world[key] = (owner, npc)
        self.spawned.append(npc)
        return npc

    def apply_if_owned(self, owner: object, npc: dancer.OwnedNpc,
                       command: dancer.Command) -> dancer.ApplyResult:
        self.attempted.append((npc, command))
        if self.world.get(npc.handle) != (owner, npc):
            return dancer.ApplyResult.STALE
        if (npc, command) in self.reject:
            return dancer.ApplyResult.REJECTED
        self.writes.append((npc, command))
        if command is dancer.Command.DISMISS:
            del self.world[npc.handle]
        return dancer.ApplyResult.APPLIED


class EntourageTests(unittest.TestCase):
    def setUp(self):
        self.adapter = FakeAdapter()
        self.entourage = dancer.DancerEntourage(self.adapter, limit=2)

    def add(self, row_index: int, group: dancer.DancerEntourage | None = None) -> dancer.Member:
        member = (group or self.entourage).add_follower(row_index)
        assert member is not None, 'expected a tracked member'
        return member

    def test_add_follower_spawns_confirmed_variant_and_follows(self):
        member = self.add(953)
        self.assertEqual(self.entourage.members, (member,))
        self.assertIs(member.mode, dancer.Mode.FOLLOWING)
        self.assertEqual(self.adapter.writes, [(member.npc, dancer.Command.FOLLOW)])

    def test_unknown_row_is_rejected_without_spawning(self):
        for row in (25, 217, 1092, 1094, 9999, 953.0):
            with self.subTest(row=row), self.assertRaises(ValueError):
                self.entourage.add_follower(row)  # type: ignore[arg-type]
        self.assertEqual(self.adapter.spawned, [])

    def test_capacity_is_checked_before_spawning(self):
        self.entourage.add_follower(953)
        self.entourage.add_follower(954)
        with self.assertRaises(dancer.CapacityError):
            self.entourage.add_follower(1093)
        self.assertEqual(len(self.adapter.spawned), 2)

    def test_limit_has_a_hard_upper_bound(self):
        for invalid in (False, 0, dancer.MAX_FOLLOWERS + 1, 1.0):
            with self.subTest(limit=invalid), self.assertRaises(ValueError):
                dancer.DancerEntourage(self.adapter, limit=invalid)  # type: ignore[arg-type]

    def test_follow_dance_resume_stop_and_dismiss(self):
        first = self.add(953).npc
        second = self.add(954).npc
        self.assertEqual(self.entourage.dance_in_front(), (
            dancer.Member(first, dancer.Mode.DANCING), dancer.Member(second, dancer.Mode.DANCING),
        ))
        self.assertEqual(self.entourage.resume_follow(), (
            dancer.Member(first, dancer.Mode.FOLLOWING), dancer.Member(second, dancer.Mode.FOLLOWING),
        ))
        self.assertEqual(self.entourage.stop(), (
            dancer.Member(first, dancer.Mode.IDLE), dancer.Member(second, dancer.Mode.IDLE),
        ))
        self.assertEqual(self.entourage.dismiss(), ())
        self.assertEqual(self.adapter.writes, [
            (npc, command)
            for command in (dancer.Command.FOLLOW, dancer.Command.DANCE_IN_FRONT,
                            dancer.Command.FOLLOW, dancer.Command.STOP, dancer.Command.DISMISS)
            for npc in (first, second)
        ])
        self.assertEqual(self.adapter.world, {})
        self.entourage.add_follower(1093)  # Dismiss freed capacity.

    def test_group_commands_skip_modes_already_requested(self):
        self.assertEqual(self.entourage.dismiss(), ())
        self.entourage.add_follower(953)
        self.entourage.resume_follow()
        self.entourage.dance_in_front()
        self.entourage.dance_in_front()
        self.entourage.stop()
        self.entourage.stop()
        self.assertEqual([cmd for _, cmd in self.adapter.attempted], [
            dancer.Command.FOLLOW, dancer.Command.DANCE_IN_FRONT, dancer.Command.STOP,
        ])

    def test_every_mutation_checks_full_identity_and_drops_stale_members(self):
        operations = (
            ('dance_in_front', None), ('resume_follow', 'dance_in_front'),
            ('stop', None), ('dismiss', None),
        )
        for operation, setup in operations:
            for changed in ('generation', 'row_index', 'owner', 'missing'):
                with self.subTest(operation=operation, changed=changed):
                    adapter = FakeAdapter()
                    group = dancer.DancerEntourage(adapter, limit=1)
                    npc = self.add(953, group).npc
                    if setup:
                        getattr(group, setup)()
                    owner, _ = adapter.world[npc.handle]
                    if changed == 'generation':
                        adapter.world[npc.handle] = (owner, dancer.OwnedNpc(npc.handle, 'new', 953))
                    elif changed == 'row_index':
                        adapter.world[npc.handle] = (owner, dancer.OwnedNpc(npc.handle, npc.generation, 954))
                    elif changed == 'owner':
                        adapter.world[npc.handle] = (object(), npc)
                    else:
                        del adapter.world[npc.handle]
                    bystander = dancer.OwnedNpc('ambient', 'unique', 953)
                    adapter.world[bystander.handle] = (object(), bystander)
                    before = dict(adapter.world), list(adapter.writes), len(adapter.attempted)
                    self.assertEqual(getattr(group, operation)(), ())
                    self.assertEqual((adapter.world, adapter.writes), before[:2])
                    self.assertEqual(adapter.attempted[before[2]][0], npc)
                    self.assertEqual(len(adapter.attempted), before[2] + 1)
                    self.assertIsNotNone(group.add_follower(954))

    def test_rejection_does_not_change_mode_or_lose_ownership(self):
        first = self.add(953).npc
        second = self.add(954).npc
        self.adapter.reject.add((first, dancer.Command.DANCE_IN_FRONT))
        self.assertEqual(self.entourage.dance_in_front(), (
            dancer.Member(first, dancer.Mode.FOLLOWING), dancer.Member(second, dancer.Mode.DANCING),
        ))
        self.adapter.reject.add((first, dancer.Command.DISMISS))
        self.assertEqual(self.entourage.dismiss(), (dancer.Member(first, dancer.Mode.FOLLOWING),))
        self.assertIn(first.handle, self.adapter.world)
        self.adapter.reject.clear()
        self.assertEqual(self.entourage.dismiss(), ())
        self.assertEqual(self.adapter.world, {})

    def test_bad_spawn_receipt_never_gets_a_task_or_allows_more_spawns(self):
        npc = self.add(953).npc
        self.adapter.spawn_override = dancer.OwnedNpc(npc.handle, 'duplicate-handle', 954)
        with self.assertRaises(dancer.AdapterContractError):
            self.entourage.add_follower(954)
        self.adapter.spawn_override = None
        with self.assertRaises(dancer.AdapterContractError):
            self.entourage.add_follower(954)
        self.assertEqual(self.adapter.spawned, [npc])
        self.assertEqual(self.adapter.attempted, [(npc, dancer.Command.FOLLOW)])
        self.assertEqual(self.entourage.dismiss(), ())

    def test_rejected_initial_follow_remains_owned_for_resume_or_cleanup(self):
        npc = dancer.OwnedNpc('1', 'generation-1', 953)
        self.adapter.reject.add((npc, dancer.Command.FOLLOW))
        self.assertEqual(self.add(953), dancer.Member(npc, dancer.Mode.IDLE))
        self.assertEqual(self.adapter.writes, [])
        self.adapter.reject.clear()
        self.assertEqual(self.entourage.resume_follow(), (dancer.Member(npc, dancer.Mode.FOLLOWING),))
        self.assertEqual(self.entourage.dismiss(), ())

    def test_shared_adapter_does_not_transfer_another_groups_npc(self):
        npc = self.add(953).npc
        other = dancer.DancerEntourage(self.adapter)
        # A faulty spawn submission gives group B another group's exact ref.
        self.adapter.spawn_override = npc
        self.assertIsNone(other.add_follower(953))
        self.assertEqual(other.dismiss(), ())
        self.assertEqual(self.adapter.writes, [(npc, dancer.Command.FOLLOW)])
        self.assertEqual(self.entourage.members, (dancer.Member(npc, dancer.Mode.FOLLOWING),))
