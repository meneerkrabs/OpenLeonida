"""Simulated entourage lifecycles; catalog rows are not verified appearances."""

from __future__ import annotations

from dataclasses import dataclass, replace
import unittest

if __package__:
    from .dancer_entourage import ApplyResult, CapacityError, Command, DancerEntourage, Mode, OwnedNpc
    from .preset_feature_tools import dancer_inventory
else:
    from dancer_entourage import ApplyResult, CapacityError, Command, DancerEntourage, Mode, OwnedNpc
    from preset_feature_tools import dancer_inventory


@dataclass(frozen=True)
class SimulatedNpc:
    owner: object
    identity: OwnedNpc
    task: Command | str | None = None


class SimulatedDancerAdapter:
    """Local actor/task state; no choreography or runtime observations."""

    def __init__(self):
        self.world = {
            name: SimulatedNpc(object(), OwnedNpc(name, 'ambient', -1), 'unrelated-task')
            for name in ('player', 'bystander')
        }
        self.spawn_count = 0
        self.attempts = []
        self.reject = set()

    def spawn_owned(self, owner, variant):
        self.spawn_count += 1
        npc = OwnedNpc(f'spawn-{self.spawn_count}', f'gen-{self.spawn_count}', variant.row_index)
        self.world[npc.handle] = SimulatedNpc(owner, npc)
        return npc

    def apply_if_owned(self, owner, npc, command):
        self.attempts.append((owner, npc, command))
        entry = self.world.get(npc.handle)
        if entry is None or entry.owner is not owner or entry.identity != npc:
            return ApplyResult.STALE
        if (npc, command) in self.reject:
            return ApplyResult.REJECTED
        if command is Command.DISMISS:
            del self.world[npc.handle]
        else:
            task = None if command is Command.STOP else command
            self.world[npc.handle] = replace(entry, task=task)
        return ApplyResult.APPLIED


class SimulatedDancerLifecycleTests(unittest.TestCase):
    def setUp(self):
        self.adapter = SimulatedDancerAdapter()
        self.group = DancerEntourage(self.adapter)
        self.other = DancerEntourage(self.adapter)
        self.row = dancer_inventory({})['confirmed'][0]['row_index']
        self.other_member = self.add_follower(self.other)
        self.unrelated = dict(self.adapter.world)

    def add_follower(self, group):
        member = group.add_follower(self.row)
        assert member is not None, 'expected a newly tracked NPC'
        return member

    def assert_world(self, owned):
        self.assertEqual(self.adapter.world, {**self.unrelated, **owned})
        self.assertEqual(self.other.members, (self.other_member,))

    def test_full_group_keeps_slots_when_stopped_and_releases_only_its_own_tasks(self):
        members = [self.add_follower(self.group) for _ in range(4)]
        handles = [member.npc.handle for member in members]
        following = {handle: self.adapter.world[handle] for handle in handles}
        other_owner = self.unrelated[self.other_member.npc.handle].owner
        self.assertTrue(all(entry.owner is not other_owner for entry in following.values()))
        self.assertTrue(all(entry.task is Command.FOLLOW for entry in following.values()))
        self.assert_world(following)

        self.assertEqual([m.mode for m in self.group.dance_in_front()], [Mode.DANCING] * 4)
        self.assert_world({k: replace(v, task=Command.DANCE_IN_FRONT) for k, v in following.items()})
        self.assertEqual([m.mode for m in self.group.resume_follow()], [Mode.FOLLOWING] * 4)
        self.assert_world(following)
        self.assertEqual([m.mode for m in self.group.stop()], [Mode.IDLE] * 4)
        stopped = {k: replace(v, task=None) for k, v in following.items()}
        self.assert_world(stopped)

        # All four stopped NPCs still occupy their group's slots.
        with self.assertRaises(CapacityError):
            self.group.add_follower(self.row)
        self.assertEqual(self.adapter.spawn_count, 5)  # Four group NPCs and one other-owned NPC.
        self.assert_world(stopped)
        self.assertEqual(self.group.dismiss(), ())
        self.assert_world({})
        fresh = self.add_follower(self.group)
        self.assertNotIn(fresh.npc.handle, handles)
        self.assertIs(self.adapter.world[fresh.npc.handle].task, Command.FOLLOW)
        self.assertEqual(self.group.dismiss(), ())
        self.assert_world({})

    def test_mixed_dismiss_retries_rejected_member_but_never_touches_reused_handle(self):
        stale, rejected, released = [self.add_follower(self.group).npc for _ in range(3)]
        self.group.dance_in_front()
        old_entry = self.adapter.world[stale.handle]
        replacement = replace(old_entry, identity=replace(stale, generation='new'), task='replacement-task')
        self.adapter.world[stale.handle] = replacement  # Same owner, handle and row; different incarnation.
        rejected_entry = self.adapter.world[rejected.handle]
        self.adapter.reject.add((rejected, Command.DISMISS))
        start = len(self.adapter.attempts)

        remaining = self.group.dismiss()
        self.assertEqual([(m.npc, m.mode) for m in remaining], [(rejected, Mode.DANCING)])
        self.assert_world({stale.handle: replacement, rejected.handle: rejected_entry})
        self.assertEqual(self.adapter.attempts[start:], [
            (old_entry.owner, npc, Command.DISMISS) for npc in (stale, rejected, released)
        ])

        self.adapter.reject.clear()
        start = len(self.adapter.attempts)
        self.assertEqual(self.group.dismiss(), ())
        self.assertEqual(self.group.dismiss(), ())
        self.assertEqual(self.adapter.attempts[start:], [(old_entry.owner, rejected, Command.DISMISS)])
        self.assert_world({stale.handle: replacement})
