# PandaMart v7 · Panda Key (host only)

[Slice 9](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [island](../compat/pandamart/island/), adapted from PandaMart v7 `e1732d8` (MIT): `shopisland*`, `shopvaultpay` and the island order of `shopempire`. Fictional gameplay for the single-player story mode. It sells the stock of the [empire core](PANDAMART-EMPIRE-CORE.md), takes the villa's default furniture from the [furniture core](PANDAMART-FURNISH-CORE.md), pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here creates a ped or prop, hides scenery, sets a waypoint or pays game money. The host fills a `Sight` or `CollectSight`, implements `PedMaker` and `Bank`, and applies the `Intent`s. The tests use a fake world; they prove the state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `deed` | `shopisland` | The land, five additions, phone rows, landing marker |
| `scenery` | `shopislandvilla`, `shopislandport`, `shopislandclear` (pad) | Where every villa, dock, pad and vault piece stands |
| `clear` | `shopislandclear` | Reversible scenery hides and restoration |
| `gym` | `shopislandgym` | Outdoor gym, only on measured low ground |
| `guards` | `shopislandsecurity` | Three posts and their walking circuits |
| `couriers` | `shopislandcouriers` | Transit per operation and the porter's last walk into the vault |
| `piles` | `shopislandpiles` | Cash bundles shown for the safe's balance |
| `collect` | `shopislandcollect` | The hold in the vault that collects |
| `pay` | `shopvaultpay`, `shopbuckme` | The transfer receipt and its outcome |
| `island` | `shopisland`, `shopempire` | One state: ledger, saved lines, ticks and intents |

## Rules

- **Deeds.** Additions need the land. Mansion, helipad, dock and security unlock the vault and the sale; the gym does not count.
- **Sale.** All operation stock at 80 %, never what is in the Stash Bag. Refused while a delivery is on its way, a money or bag job is in flight, the player stands at a pile or the safe cannot take it.
- **Delivery.** Money reaches the safe only when a bag is inside: two seconds of transit per kilometre, then a real walk, one porter at a time, while the owner is in the hall. Only the expected amount clears an order.
- **Collection.** A hold inside the vault, with Y released first. The amount shown when the hold starts is the most that moves. An empty or full account keeps the cash in the safe.
- **Receipts.** An unanswered or unclear transfer holds the vault; a held receipt is accepted only in full. A damaged `e transfer` line loads as held.
- **Cleanup.** Another save, a load screen or leaving the island ends trips and releases what the mod made. The order stays in the save.

## Differences from v7

- The bank is a trait. The provided wallet implementation pays at once or refuses; it cannot ask the game to create a missing BuckMe stack, so v7's refill path is only reachable with a host `Bank` that sends a receipt.
- The sale lives in the empire core (`sell_for_island`); the safe and pending amounts are the island's.
- Model hashes, request records and pointers are replaced by intents and readings the host provides.

## Native IDs

`native.rs` lists the IDs. The [audit test](../compat/pandamart/island/tests/native.rs) checks each against the native table and that nothing is dispatched. Two have no PS5 handler: `GET_FRAME_COUNT` (frame deduplication of the carried bag) and `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD`. Without the ground query the gym and the patrol circuits never start.

## Not proven

- Nothing has run on a console. Positions, model names, piece counts, timings, the floor under the dock and pad, hand bone placement and scenery hashes are v7's observations on its author's PC.
- The slice's required observation (dock and landing access, the last walk, delivered vs displayed vs collected totals, one credit, cleanup after unload) is still open.
- Rust sanitizers were not run: the local toolchain has no ASan runtime.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path island/Cargo.toml
./test.sh
```
