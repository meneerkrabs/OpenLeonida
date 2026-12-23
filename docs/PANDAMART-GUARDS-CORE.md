# PandaMart v7 · guards (host only)

[Slice 11](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [guards](../compat/pandamart/guards/), adapted from PandaMart v7 `shopguards` `e1732d8` (MIT). Fictional gameplay for the single-player story mode. It reads the prices from the [shop core](PANDAMART-PORT.md), pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here creates or deletes a ped, changes a group or relationship, or takes game money. The host answers the read-only `World` trait, fills a `Sight`, applies `Intent`s and reports each creation with `made`. The tests use a fake world; they prove the state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `lib` | `shopguards` tiers | Three tiers: models, loadouts, health, accuracy, price settings, the phone's weapon and page texts |
| `pay` | `ask`, `money_step`, `unpaid`, `save_lines`, `restore` | Hire, dismiss, wait or follow, wages, lines, saved `g` lines |
| `body` | `maker_tick`, `poll`, `slot_step`, `make`, `configure`, `behave`, `join`, `assist` | One body a slot: made, set up, kept, taken away; group, car, combat, release |
| `away` | `off_place`, `aboard_yacht`, `away_now` | Homes, yacht, cruise ship, business room, mission latch, streaming settle |

## Rules

- **Payroll.** Three slots. Doorman, Security detail and Private contractor use the `bodyguards` settings for fee and daily wage. A hire while a guard cannot come is still charged and says why he waits.
- **Wages.** Each in-game midnight, at most seven days at once; a clock behind the paid day owes nothing. When short, the highest wage leaves (the last slot of equals) and the rest is asked again.
- **Body.** At most one per slot. None while the player is in a home, on his yacht, on the cruise ship, in a business room, down, faded, switching, or for 6 s after a jump of 50 m. The script entity table keeps 120 free.
- **Missions.** A cutscene keeps them away 15 s, another companion in his group 30 s, the title's own objective 90 s.
- **Following.** The player's group, three join tries, then a follow task. A member drifting 8 to 60 m gets a short regroup task; 60 m for 4 s moves him; 250 m makes him again.
- **Car.** The group has 3 s to board him; then he is sent to a free seat no other guard asked for, and put in it after 15 s or when more than 30 m off. A car with no free seat makes nobody.
- **Combat.** Only a ped in combat with the player within 50 m is given to guards that are not fighting. No other target is ever named.
- **Death and dismissal.** A dead guard leaves the payroll and is handed to the game. A dismissed one (or one lost to unpaid wages) leaves the group, is deleted while still friendly, and his waiting place is forgotten: the slot's next hire is made near the player.
- **Release.** `release` names only peds the slots own and keeps the payroll. Call it until it returns `true`, stop ticking, and answer any creation still out through `made`, which deletes the ped.
- **Phone rows.** The data of v7's rows is here, the page is the host's: each tier's `weapon` and `about`, `SUMMARY_TEXT`, `Duty::line` for the roster, `daily` for the "Wages" line, `fee` for the chip, and `Delay::line` while a hire waits.

## Differences from v7

- A removal is asked again each step until the ped is gone; the slot keeps him until then. v7 does this only for a re-hired slot.
- A dead guard is also removed from the group. v7 only marks him no longer needed; whether the game drops a dead member by itself is not known.
- Group creation and joining are read back on the next group check (1 s), not inside the same call. A missing group counts as a failed join.
- Money is a synchronous wallet `withdraw`. An unconfirmed wage write counts those days as paid so they are never taken twice, and a frozen wallet leaves later days owed. An unconfirmed hire adds nobody.
- The creation timeout (30 s) and retry backoff (5 s a failure, at most 60 s) are v7's; the task pin, its `Task<Ped>` type check and the pointer handling stay with the host.
- A dismissal also clears the slot's waiting place and retires the body even when the same tier is hired again at once. v7 left the place on the slot, so a guard hired for a slot dismissed while its last body waited far off was never made until the player came back near that place, and a same-tier re-hire within one step kept the old body while the fee was taken.
- A guard following by task (three joins failed) gets the task again when told to follow after a wait. v7 cleared it with the wait and never gave it again, so he stood until made anew 250 m off.
- A load forgets the groups set up, so a group whose handle the title re-uses is set up again. v7 kept them for the session.
- Armour (zero in every tier), the recipe and test switches, the medic helpers, `post_tier` for posted staff and logging are not ported. Medics and posted security belong to other slices.
- At most eight waiting lines and eight remembered groups.

## Native IDs

`native.rs` lists the IDs by the fourth argument of v7's `native(...)` entries. The [audit test](../compat/pandamart/guards/tests/native.rs) finds a handler for each and checks that every read and apply is refused. The ped pool scan used by `assist`, the script entity table, the objective text and the task pin are not natives and are refused as `NotNative`. Some table names differ from v7's (behaviour tag, witness suppression, follower link): the semantics and cell layouts are unproven.

## Not proven

- Nothing has run on a console. Model keys, loadout hashes, group and buddy behaviour, relationship allegiance, combat attributes, seat handling, wait pose, distances and timings are v7's observations on its author's PC.
- That guards never turn on bystanders or police rests on v7 giving no other target. The game's own AI is not under this core's control.
- The required console observation for slice 11 (roster, distinct owned peds, group and seat, wages, duty transitions, full release without changing bystanders) is still open.
- No provider exists for any `World` or `Sight` answer. The objective text, the places (homes, yacht, ship, rooms) and the ped pool would need more than native calls.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path guards/Cargo.toml
./test.sh
```

AddressSanitizer was not run: no nightly toolchain was available. The crate forbids unsafe code; only the allocation test's counting allocator uses it.
