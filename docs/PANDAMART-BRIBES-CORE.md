# PandaMart v7 · bribes (host only)

[Slice 10](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [bribes](../compat/pandamart/bribes/), adapted from PandaMart v7 `e1732d8` (MIT): `shopbribes`. Fictional gameplay for the single-player story mode. It takes prices and times from the [shop core](PANDAMART-PORT.md) settings, pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here reads or changes a wanted level, a police flag, traffic or game money. The host fills a `Sight` and implements `TrafficAdapter`; the core returns `Intent`s. The tests use a fake host; they prove the state machine, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `rules` | `shopbribes` | Clear price, road price and deadline, arrival distance |
| `traffic` | `shopbribes` | The stretch ahead and which driven vehicles may be removed |
| `run` | `shopbribes` | Refusals, one charge, grace, look-away, road, ceiling restore, load and unload |

## Rules

- **Clear.** $5,000 for one star, doubling per star. The police then leave him alone for 30 real seconds; a level coming back is cleared.
- **Police look away.** $25,000 for five real minutes. Not while wanted or while a road runs.
- **Clear the road.** $5,000 plus $10 a metre, rounded to $500, at most $60,000; the marker at least 100 m away. Ends within 40 m of the marker, when the marker is removed, or after 60 s plus 1 s per 10 m (at most 10 minutes). Moving the marker does not move the paid destination.
- **Mission.** Nothing can be bought while the title shows its own objective. As in v7, a mission that starts later does not end what already runs.
- **Ceiling.** The wanted ceiling read before the first hold is kept once and put back when the last hold ends. Unreadable or outside 0 to 6: the purchase is refused.
- **Load.** Nothing is saved. A load or new session ends everything on the next ready tick.
- **Money.** Charged once, after all checks. A refused or unconfirmed payment starts nothing.
- **Real time.** `Frame::ms` must be a monotonic real-time clock that runs through pauses, as v7's `Instant` does.

## Differences from v7

- **Stuck ceiling.** v7 hands the grace's ceiling to a look-away or road bought inside it. If that one ends first (a short drive), v7 restores the ceiling and the still running grace sets it to 0 again without restoring it. Here there is one ceiling, put back when the last hold ends.
- A restore is repeated until the ceiling reads back and is reported once after 5 s. A non-zero ceiling other than the old one counts as the game's own and is left. v7 writes it once.
- **Roadblocks are not ported.** v7 also places police vehicles and officers across side roads while the road runs (most of `shopbribes.rs`: posts, camera visibility, junction survey, patrol borrowing, looks and lights). Only the traffic removal ahead is here.
- The cruise ship deck hold (`ship_hold`), the airport warning (`shopairport`) and all test switches are not ported.
- Payment is a synchronous wallet `withdraw`; v7 waits for a game order. Phone texts stay with the future host; `row` returns price, block reason and time left, using the press order for the reason.

## Native IDs

`native.rs` lists the player, wanted level, law record, police flag, waypoint, density and vehicle IDs. The [audit test](../compat/pandamart/bribes/tests/native.rs) finds a handler for each and checks that every read and apply is refused. The native table names two of them differently from v7: the level write is `SET_PLAYER_WANTED_LEVEL`, and v7's `_SET_DISABLE_PLAYER_WANTED_LEVEL` is `_SET_WANTED_ACTION_IGNORED_FOR_PED` (one of the open name conflicts). The mission objective and the vehicle pool walk are not single natives: the host has to supply them.

## Not proven

- Nothing has run on a console. A handler address is not a signature or an effect.
- Whether ignoring the player, the ceiling of 0, the record calls and the density multipliers do on PS5 what v7 observed on its author's PC; the vehicle heading unit (taken as radians, as v7 uses it).
- v7 itself notes a red star and red map that can stay after a clear; this port does not solve that.
- The required console observation (stars, pursuit, traffic and the exact prior ceiling before, during and after arrival, timeout and cancel) is still open. There is no player-facing cancel for a road other than removing the marker, and none for a look-away, as in v7.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path bribes/Cargo.toml
./test.sh
```
