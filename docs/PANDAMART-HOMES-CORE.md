# PandaMart v7 · homes and garages (host only)

[Slice 6a](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [homes](../compat/pandamart/homes/), adapted from PandaMart v7 `e1732d8` (MIT): `shopentry`, `shopdoors`, `shoppalmer`, `shoprooms`, `shoppacks`, `shopstaff`, `shophome` and `shopstash`. It borrows the [personal vehicles](PANDAMART-VEHICLES-CORE.md) identities, pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here reads a game inventory, moves a ped, opens a door or creates a prop. The host fills a `Sight`, the core returns `Intent`s, and the host applies them through its single script-tick owner and reads each effect back. The tests use a fake host; they prove the state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `way`, `entry` | `shopentry` | Which doors are his (inventory items, or mod deeds in the save), enter and leave, the resumed visit after a load, home blips, pinned interiors |
| `doors` | `shopdoors` | Which streamed door panels may be unlocked or driven, one request a tick, and restoring only what the mod changed |
| `room` | `shoprooms` | Room and fixture props (one ask a tick under the entity-table guard), model hides, hidden shell objects, entity sets, the save that began inside a room |
| `fixture`, `packs` | `shoprooms`, `shoppacks` | Switchable fixtures, their saved `f` lines, Customize rows, prices, the charge and the settle |
| `staff` | `shopstaff` | Housekeeper, cook and butler posts, set-up, service lines, the butler's report |
| `life` | `shophome` | Bed, fridge, shower, weights, wake-time chooser, lie-down and fade, the save asked after sleeping |
| `stash`, `pile` | `shopstash` | Main home, stepping stash and take line, partial transfers, save lines, the cash pile's tiers |
| `palmer` | `shoppalmer` (homes part) | Removing ambient occupants of owned homes and making site guards friendly, then handing both back |

## Refusals the tests cover

- Unowned door, door in a vehicle, unready save, a room that never becomes ready (8 s, `HomeLoading`, he stays outside).
- A deed dropped from the save ends the claim at the next tick; nothing is moved.
- A door panel that does not match model and position, a refused lock, a broken or reused handle.
- A missing model, a full entity table, a refused or slow prop task, a failed staff task.
- A pack for a home that is not owned, already installed, missing its prerequisite, or short of money; a settle from an older save generation.
- A stash the accounts cannot pay, a press on arrival, a corner spot too small for the pile.
- A civilian on the public street, a scripted ped, a cutscene, a new world with old handles.

`tests/steady.rs` runs 4,000 steady ticks (furnished condo, housekeeper, stash, fridge, guard grounds, Belville's garage door) with no allocation. Transitions (entering a room, restoring a save) do allocate.

## Host duties

The core decides; the host reads and applies. Besides applying every `Intent` and reading each effect back on the next step (as a script tick's own native effect is), the host:

- Answers `palmer::Sight::ambient` with v7's whole `ambient_guest`: `palmer::ambient` (exists, of its model, no player, no mission entity, no script, no cop, not dead) **and** `unaccompanied_guest` (not in a vehicle; relationship not `rel_player`, `rel_player_ally` or the player's own; no member of the player's group; no protagonist or herring gull; none of the mod's own actors). A shortened predicate would delete the player's companions inside an owned home.
- Calls `Dock::compound_tick` on the script tick as well as `Dock::tick` on the maker thread. It clears the Watson compound script's own guards while the running script is that compound's.
- Passes every live door of the registry to `Access::tick` as `LiveDoor { id, handle, model, at }`; the core matches owner entrances itself. If the registry cannot be read, skip the call (v7's `listed() == None`).
- After the main home changed or a save was read, takes `Stash::take_vacated()` and clears that home's pile with `Rooms::set_extras(home, 0, &[])`.
- Calls `Life::reset(&mut out)` on a load and applies what it returns (the chooser is withdrawn).

## Differences from v7

- `Rooms::set_claim` (not in v7 as an API) lets the [furniture core](PANDAMART-FURNISH-CORE.md) take over the props its editor moves.
- A fixture prop that fails stays failed until it is no longer wanted. v7 queues it again every tick.
- The visit of a deed home is not resumed from the 4 s ownership list once the deed is gone from the save. v7 sets him outside and resumes him again on the cached bit for up to 4 s (its `inside_home` says None all the same).
- The hosts' readings are values and closures in `Sight`; v7 calls the game in place.
- The wallet has a new ledger action `withdraw` (the stash deposit and the $1 save request). The save log writes `tx <n> withdraw <amount> <before> <after>`. **Older wallet readers cannot parse a log containing it.**
- Rows of later slices are absent: cruise-ship crew and moving stash spot (slice 1), furniture editor, fitness and pets (6b), business sites (7 and up). `Intent::Train` is emitted for the 6b fitness core.

A read-only comparison of every module with upstream (after the first merge) found and fixed: the ambulance handoff timed from the start of the frame clock instead of the arrival; a gym group's hides applied from the raw flags; a failed staff creation asked again; a creation under way kept after its post was dropped; the meal line always claiming a restore; the heading after getting up lost; the compound guards never cleared; a rising overhead door dropped from the list; the old main home's pile left; a home bought again keeping its packs' flags.

## Native IDs

`native.rs` names the fourth `native(...)` argument of v7's `crates/modsig/src/table.rs`. The [audit test](../compat/pandamart/homes/tests/native.rs) finds a handler in the [native table](../tools/romp/sdk-native-table/data/native_table.tsv) for every ID except `GET_GAME_TIMER` (the host supplies `Frame.ms`), and every apply and read is refused. A handler address proves neither layout nor behaviour.

## Not proven

- No intent has been applied on a console. Door requests, object creation, model hides, teleports, staff tasks and money requests are all unverified there.
- Positions, radii and timings are v7's values, measured by its author on his setup.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path homes/Cargo.toml
./test.sh
```
