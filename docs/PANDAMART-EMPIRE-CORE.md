# PandaMart v7 · drugs and empire (host only)

[Slice 8](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [empire](../compat/pandamart/empire/), adapted from PandaMart v7 `e1732d8` (MIT): `shopempire`, `shopbag` and the operation half of `shopupgrades`. Fictional gameplay for the single-player story mode. It takes the gate from the [businesses core](PANDAMART-BUSINESSES-CORE.md), pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here reads or changes a game inventory, creates a prop, raises a wanted level or pays game money. The host fills a `Sight` and implements `BagAdapter`; the core returns `Intent`s. The tests use a fake inventory; they prove the state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `sites` | `shopempire`, `shopbag`, `shopupgrades` | Seven operations, six buyers, product items, piles, upgrade settings |
| `rules` | `shopempire`, `shopupgrades` | Rooms, rates, prices, distance bonus, production and raids |
| `bag` | `shopbag` | One Stash Bag job at a time: fetch or give the bag, add, remove stack by stack |
| `run` | `shopempire` | Purchases, loading, pile pickups, sales, loss, owed money, prompts, saved `e` and `u o` lines |

## Rules

- **Gate.** The first purchase of an operation needs a business (or PandaMart). Supplies, equipment, staff, security and upgrades need the operation.
- **Stock.** One supply becomes one unit over in-game time, up to the room. A stock full for 24 in-game hours loses a quarter to a raid unless there is security.
- **Carrying.** A load takes from stock only what the inventory count rose by; 99 of a kind at most. His own bag elsewhere is moved back, never replaced, and what it already held is not a load. Operations with a game pickup give the bag alone and count pickups at the pile.
- **Selling.** Everything carried, to a buyer (5 % a km from the operation, at most 50 %) or back at an owned operation for 60 %. Only what the count fell by is paid.
- **Money.** A short payment is owed and paid in on request. An unconfirmed deposit is kept apart as `e unconfirmed` and never paid again.
- **Loss.** Death or arrest while carrying removes what is left, after the respawn plus 3 s or 15 s after the arrest. The operation and its stock stay.
- **Loading a save.** For 20 s a bag the game moved off the player is moved back once.

## Differences from v7

- A request with no answer keeps the bag busy and reports `Unconfirmed` once; v7 gives up after ten seconds and reads the count. A removal that changes nothing is not repeated.
- v7's refill of a bag for saves from before the bag existed (`Restore`) is absent.
- Purchases are wallet `withdraw` entries, not orders. Sale money goes to one destination through the wallet's `receive`; v7 can split it over accounts. v7 has no `unconfirmed` figure.
- The Panda Key bulk sale is `sell_for_island`; couriers and the island safe are in the [Panda Key core](PANDAMART-ISLAND-CORE.md). The garage and vehicle-trunk search is behind `BagAdapter::stray_bag` and not implemented.
- Phone row texts, blip sprites, prompt wording and test switches stay with the future host. `RefreshMarkers` only says that markers changed.
- Upgrades are bits of the empire's own state (`u o`), as in v7, not wallet orders.

## Native IDs

`native.rs` lists the player, clock, law, inventory, request, wanted level, blip and object IDs. The [audit test](../compat/pandamart/empire/tests/native.rs) finds a handler for each and checks that every read and apply is refused. The native table names the wanted-level raise `SET_PLAYER_WANTED_LEVEL`, and its inventory names differ from v7's: cell layouts and semantics are unproven. The item cost records v7 lends to add free items have no counterpart here.

## Not proven

- Nothing has run on a console. Item hashes, bag placement, the carry maximum, pickup models, request states, positions and timings are v7's observations on its author's PC.
- The required console observation (per-character before and after stock, carried counts, buyer pin, proceeds, loss, no double sale on a late receipt) is still open.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path empire/Cargo.toml
./test.sh
```
