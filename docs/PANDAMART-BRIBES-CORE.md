# PandaMart v7 · bribes (host only)

[Slice 10](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [bribes](../compat/pandamart/bribes/), adapted from PandaMart v7 `e1732d8` (MIT): `shopbribes` and `shopairport`. Fictional gameplay for the single-player story mode. It takes prices and times from the [shop core](PANDAMART-PORT.md) settings, pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here reads or changes a wanted level, a police flag, traffic or game money, and nothing is made, moved or deleted in the title. The host fills a `Sight`, implements `TrafficAdapter`, fills a `Fleet` of readings and implements `Maker`; the core returns `Intent`s. The tests use a fake host; they prove the state machine, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `rules` | `shopbribes` | Clear price, road price and deadline, arrival distance |
| `traffic` | `shopbribes` | The stretch ahead and which driven vehicles may be removed |
| `run` | `shopbribes` | Refusals, one charge, grace, look-away, road, ceiling restore, load and unload; the deck hold; the one tick |
| `blocks` | `shopbribes` | The junction survey, the posts across the side roads, camera visibility, patrol borrowing, displacement, making and removal |
| `airport` | `shopairport` | The warning's readings and state in the bribes tick; the ground bounds and decline rule are the [lot core](PANDAMART-LOT-CORE.md)'s |

## Rules

- **Clear.** $5,000 for one star, doubling per star. The police then leave him alone for 30 real seconds; a level coming back is cleared.
- **Police look away.** $25,000 for five real minutes. Not while wanted or while a road runs.
- **Clear the road.** $5,000 plus $10 a metre, rounded to $500, at most $60,000; the marker at least 100 m away. Ends within 40 m of the marker, when the marker is removed, or after 60 s plus 1 s per 10 m (at most 10 minutes). Moving the marker does not move the paid destination.
- **Roadblocks.** While the road runs, every 500 ms sweep surveys the driven stretch (`drive_path`: up to 760 m along the direction driven) through the host's road nodes: crossings on both sides of the line, one more pair 24 m and 48 m further out on each arm where a continuous road continues, then reserves on feeder streets beside and behind him. At most 20 posts. Each gets a police van ("riot") and an officer ("s_m_x_pg_policeambient_00") through the maker, the game's own law road cars within 800 m nearest first moved onto the first spots with their crew taken out. Lights on, siren muted, frozen and locked; the officer armed with the officer loadout, standing guard, the player's ally. A complete pair rolls forward with him: one out of the lane and out of sight is reused on a new junction before any is made, one that a turn put into his lane is moved or taken away. A displaced pair is put back once both actors were unseen for three sweeps; in sight it is left alone, except a van lying in his lane within 90 m, which leaves at once. A van is asked for only while the script entity table leaves two entries beyond the game's reserve (120), an officer while it leaves the reserve, and nothing onto a spot where the pool walk finds a vehicle or while the pool cannot be read.
- **The end.** Arrived, marker gone, time, a load or an unload: every pair is taken off the road at once. Out of the camera's sight (and the 100 m near zone) the van and the officer are deleted after the host reads both back; a pair in sight, or one that exists but cannot be placed, is handed back to traffic (unfrozen, unlocked, lights off, released) so it does not pop; a van somebody sits in is let go, never deleted. A creation still in flight is waited for, even once the road has ended, and its result taken away the same way. Nothing stays on the books: `drained()` holds only when no post, request or borrowed patrol remains, so keep ticking after a load or an unload until it does.
- **Deck hold.** `deck_hold(true)` is what `shopcruise` tells v7: he owns the moored cruise ship and is on her decks. A star that begins aboard while he was not wanted is cleared; a level he brought aboard is left alone, however it grows. A level back in the very tick he steps aboard is cleared first during a road or a clear's grace, and counts as brought aboard during a look-away alone, which is v7's order.
- **Airport warning.** When he owns the airfield deed, stands airside (the ground bounds of `shopairport.rs`), is completely clean (no star, no wanted score, no incident) and the game shows its restricted-area warning with the airport's dispatch, the warning is declined with CLEAR_PLAYER_WANTED_LEVEL alone. No ceiling, ignore flag, record edit or grace; an existing star or an active response is never touched.
- **Mission.** Nothing can be bought while the title shows its own objective. As in v7, a mission that starts later does not end what already runs.
- **Ceiling.** The wanted ceiling read before the first hold is kept once and put back when the last hold ends. Unreadable or outside 0 to 6: the purchase is refused.
- **Load.** Nothing is saved. A load or new session ends everything on the next ready tick.
- **Money.** Charged once, after all checks. A refused or unconfirmed payment starts nothing.
- **Real time.** `Frame::ms` must be a monotonic real-time clock that runs through pauses, as v7's `Instant` does.

## Differences from v7

- **Stuck ceiling.** v7 hands the grace's ceiling to a look-away or road bought inside it. If that one ends first (a short drive), v7 restores the ceiling and the still running grace sets it to 0 again without restoring it. Here there is one ceiling, put back when the last hold ends.
- A restore is repeated until the ceiling reads back and is reported once after 5 s. Another ceiling from 1 to 6 counts as the game's own and is left; a reading outside 0 to 6 is unreadable and the restore goes on. v7 writes it once.
- **One airport rule, two callers.** The [lot core](PANDAMART-LOT-CORE.md) also offers `Police::decline`. The bribes core calls that rule from its tick, as v7 calls `shopairport` from `shopbribes`; a future host should wire one of the two, not both.
- **Two threads in one tick.** v7 surveys on the shop's hook and makes on the room maker's own thread; here `tick` surveys in its sweep and `Blocks::step` follows in the same call, so a plan is always followed before the next is made. Without a maker thread (`Maker::maker` is `None`) nothing is made and nothing is retired, as v7 leaves every entity to the maker thread alone.
- **Ground read.** v7's `ground` unfreezes a van, reads it on the ground and freezes it again in one call. Here `Intent::Settle` is that sequence and the host reports the reading through `Fleet::grounded`; the core consults it when the driver comes within 120 m of a van not yet seen on the ground, and settles it again only if it is not.
- **Intent order at a sweep.** A pair released in a sweep is deleted after the pairs moved in the same sweep; v7 interleaves them. The entities are distinct, so no effect depends on the order.
- **Handoff mark.** v7 marks the room maker's handoff check (`AfterRun::Road`) when the fleet is taken away; here `Blocks::drained` is the host's signal.
- **Not ported from v7's roadblocks:** the "lowline" test model with its presets, mod items and variations, the law models seen in turn, and every `LARP_BRIBES_*` switch. v7's production model is the riot van, which is what is asked for.
- Payment is a synchronous wallet `withdraw`; v7 waits for a game order. Phone texts stay with the future host; `row` returns price, block reason and time left, using the press order for the reason. The airport warning has no text in v7 either: `Intent::DeclineWarning` and `Airport::last` are what the host gets.

## Dependency on the lot core

The airport rule (`airside`, `WARNING`, `Police::decline`) is called from [the lot core](PANDAMART-LOT-CORE.md) instead of being copied. It is a pure function, the lot core depends on nothing of this crate, and its own dependencies are already used here, so there is no cycle. v7 keeps `shopairport.rs` as a module of `shopbribes`; if a change ever makes the lot core need this crate, the rule should move to the shared core.

## Native IDs

`native.rs` lists the player, wanted level, law record, police flag, waypoint, density and vehicle IDs, the entity reads and writes of the posts, the two async creations, the road node and camera reads and the airport's four. The [audit test](../compat/pandamart/bribes/tests/native.rs) finds a handler for each and checks that every read and apply is refused. The native table names four of them differently from v7: the level write is `SET_PLAYER_WANTED_LEVEL`, v7's `_SET_DISABLE_PLAYER_WANTED_LEVEL` is `_SET_WANTED_ACTION_IGNORED_FOR_PED` (one of the open name conflicts), v7's `VI_CREATE_VEHICLE_ASYNC` and `VI_CREATE_PED_FROM_MODEL_ASYNC` are `_CREATE_VEHICLE_FROM_SETUP_ASYNC` and `_CREATE_PED_OUTFIT`, and v7's `ON_GROUND` address is the table's `SET_VEHICLE_ON_GROUND_PROPERLY`, which v7 reads as a boolean. The mission objective, the vehicle pool walk (`vehicle_within`, the patrols within 800 m), the script entity table and the creation tasks are not single natives: the host supplies them.

## Not proven

- Nothing has run on a console. A handler address is not a signature or an effect.
- Whether ignoring the player, the ceiling of 0, the record calls and the density multipliers do on PS5 what v7 observed on its author's PC; the vehicle heading unit (taken as radians, as v7 uses it).
- Whether the camera yaw, the road node reads, the entity handles and the script entity table read on PS5 as the host reports them, and whether a made van stands where v7 places it (0.6 m above the node, the rotation in radians). v7's runs 783 to 861 shaped the survey on its author's PC; none of them is repeated here.
- Whether CLEAR_PLAYER_WANTED_LEVEL declines the airport warning on PS5 before the incident starts, as v7 saw on the north strip.
- v7 itself notes a red star and red map that can stay after a clear; this port does not solve that.
- The required console observation (stars, pursuit, traffic and the exact prior ceiling before, during and after arrival, timeout and cancel) is still open, as is the roadblocks': vans and officers seen across side roads and never ahead of the camera, none left after the road ends, a load or a new session. There is no player-facing cancel for a road other than removing the marker, and none for a look-away, as in v7.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path bribes/Cargo.toml
./test.sh
```
