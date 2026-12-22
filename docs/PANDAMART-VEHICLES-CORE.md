# PandaMart v7 · personal vehicles (host only)

[Slice 4a](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [vehicles](../compat/pandamart/vehicles/). It owns a [test wallet](PANDAMART-WALLET-CORE.md) and consumes normalized observations. **No production adapter is installed.** The library neither reads a game inventory nor writes to a vehicle, phone, title save or controller. The offline [full-cycle test](../compat/pandamart/vehicles/tests/steady.rs) shows the call order.

## Inventory and checkout

- Create one `Garage` per loaded `(profile, generation, actor pair, inventory)`. Supply a fresh generation on **every** load or player change. Monotonic `Frame.ms` is supplied by the host. A changed owner or backwards tick is stale. Drop the instance on unload. Never reopen an uncertain operation by retrying it.
- `Container::player` filters ambient holders and unknown garage types. Supply only verified descendants of the current player's property collections. The host bounds storage at 32 garages with one, two or three bays each. Count external occupants even with duplicate slot IDs. Use `reserve` once per verified remote `(property, slot)` claim, in addition to the car's physical space. Do not include the same PMV1 purchase in the external mask. This fixture keeps a delivered car's home bay reserved until it is parked again or permanently removed.
- `plan` selects the first free slot in inventory order. `Purchase::added` binds the newly observed GUID, spec, type descriptor and destination. `buy` requires an independent post-move `Record` matching that grant and the original owner, ledger revision and fresh quote. The adapter must first establish that Add produced a **new** item and that Equip and Move ended; a disappearing request is not a receipt. The host commits the test charge only after the simulated move readback. This is not a live payment protocol.
- Inventory identity is a unit item with the full GUID, nonzero type, exact spec, garage/property/holder and slot, nonzero `guid[3] XOR 0x5bd1e995` serial and parked flags `0x60`. Personal storage requires an independent personal observation and `0x860`. A world tie may differ in its first two words only. Require the owner's inventory, both trailing words and full 64-bit model; `firetruk2` is an allowed Pumper alias only for `firetruk`. Distinct copies are allowed, ambiguous ties are not. A model or bay alone cannot identify a purchase.

### Prices

Use `Config` over the [bundled catalogue](../compat/pandamart/src/vehicles.tsv). An explicit `[vehicles]` override, including zero, wins. Keep the two yacht settings and the known $5,250,000 submersible. Use `unsold_vehicle` ($5,400 by default) for helicopters, planes and the v7 phone service group, or an explicitly unsold spec. Aircraft prices are visible, but aircraft cannot use the road garage or valet. Northern Airfield is slice 4b.

For other specs `PriceReader` must return the game's price. Missing is **not** free or a default $5,400. The [public price example](../compat/pandamart/tests/page_prices.tsv#L2) says $34,750 for the green sports car but gives **no model**. `TitlePrice::GreenSportsCar` requires an explicit provider identification; no catalogue entry has been guessed. The [price test](../compat/pandamart/vehicles/tests/prices.rs) uses a synthetic identification only.

## Adapter contract

| Flow | Inputs and outputs |
| --- | --- |
| Valet | `valet` requires the phone home screen and an owned parked copy. `MyVehicles` is a navigation intent with a low-word model hint, **not** a fee or spawn. `request` consumes a later stock Request confirmation once. The game handles any fee and driver. `delivered` needs the selected copy in personal storage and a matching new live tie, not the pre-existing handle. Windows: 120 s from opening and 30 s from Request. `park` requires the exact home readback. |
| Registration | `legacy` emits only the replacement flag for `0/0x20` parked or `0x800/0x820` personal, once per copy per load. Preserve all unrelated fields. `register` returns same-tick `Actions` for a verified handle. Mark owned on first sight or a new stolen indication, clear stolen only if observed. Never create another inventory item. |
| Tracker | Supply the exact installed item, zero only for an observed empty slot. The six allowed items are basic, integrated, advanced, tier four (`0x2147f71c`), military and aircraft. Unknown IDs and the slot hash are not removal targets. Retry the same pending item after 3 s, doubling to 60 s; an empty read resets the watch. |
| Delivery repair | Only matching personal D10 (`coquette4`) and Furia builds. `Parts::fingerprint` sorts up to 256 component IDs in caller scratch. Require two exact broken signatures at least 1.5 s apart and the matching available preset. One preset intent per watch. Only a restored Furia within 12 s of the first sample, both seats empty, speed 0–0.1, can produce a single settle intent. No charge or inventory change. |
| Permanent removal | `review` captures the selected parked record and no children or one verified empty trunk. `cancel` means Keep or page exit before submission. A separate `confirm` at 1,500–14,999 ms rechecks the page, item, contents, siblings and complete 100 m nearby scan (maximum 128). Refuse a live match or unreadable same-model tie. `RemoveOne` targets the GUID, never the world entity. A rejected submission consumes the review. |
| Verification | `poll` never resubmits. Require two independent reads at least 150 ms apart: same garage and holder, selected item and trunk gone, exact remaining GUID set. A missing request needs 1.5 s grace plus the reads. Explicit refusal keeps the order. Timeout after 10 s freezes the session for reconciliation, as does a lost delivery after Request. Only verified removal retires the exact wallet copy. **No refund.** |

A provider must validate item ancestry, descriptor identity (a stable fixture ID, not a pointer), independent flags, complete child and trunk snapshots, same-tick live handles, nearby coverage, stock confirmation and request outcomes. Return no observation when evidence is unavailable. Revalidate before applying any intent and read back its effect. No host assertion proves a PS5 ABI or effect.

## Profiles and bounds

`Garage::encode` produces a checksummed `PMV1` string at idle only. Pair it with `garage.wallet().save(...)` at the same revision. `Garage::restore` accepts at most 32 KiB and checks the profile, current site layout, wallet transaction number and **every** model and original funding split in purchase order before publishing. Handles, tickets, tracker retries and repair watches are transient. Active identity survives; no new delivery is inferred. The checksum detects accidental damage, not tampering. The host does not provide an atomic two-file save service.

The wallet's test-only `buy_vehicle` accepts the resolved quote. `retire_vehicle` records a zero-delta `retire` transaction carrying the original split and copy ordinal, so backwards receipt validation still works for two differently priced copies. Ordinary `sell` remains a newest-copy refund. Older wallet readers cannot parse a log containing the new action. Unmatched wallet orders cannot be silently imported as personal vehicles.

The host reserves storage on initialization. Checkpoint text and file I/O are outside the tick. The allocation meter checks **4,000 complete purchase → valet → registration → repark → verified removal cycles**, including 8,000 wallet entries through a bounded log, with zero allocation requests after setup.

## Console candidates, not bindings

These are **v7 aliases**, linked by the fourth `modsig` argument to the exact [native-table](../tools/romp/sdk-native-table/data/native_table.tsv) rows. See also the [binding index](PANDAMART-V7-BEHAVIOUR-PORT.md#binding-index), [wallet prerequisites](PANDAMART-WALLET-CORE.md) and [offline audit](../compat/pandamart/native/audit.py). `IS_PERSONAL`, `REQUEST_OUTCOME` and `OPEN_SCREEN` in particular have conflicting meanings in the table. The live inventory tie in `shoplotcopy::tie_of` uses private title data, **not** `_SET_ITEM_FOR_ENTITY`. A read provider for it, the stock page observer, cost records, registration structures, task lifetimes and independent fee/grant readbacks remain unproved. No direct delivery native is assumed.

| Stage | v7 alias · hash → candidate PS5 handler |
| --- | --- |
| Player and vehicle | [`PLAYER_PED_ID`](../tools/romp/sdk-native-table/data/native_table.tsv#L2687) `0x6471F11FF69D8A77` → `0x707c1d0`<br>[`DOES_ENTITY_EXIST`](../tools/romp/sdk-native-table/data/native_table.tsv#L5598) `0xD1F0E9882BD42914` → `0x6f5d230`<br>[`GET_ENTITY_COORDS`](../tools/romp/sdk-native-table/data/native_table.tsv#L2887) `0x6C660BB25792A0F9` → `0x6f5d2e0`<br>[`GET_ENTITY_MODEL`](../tools/romp/sdk-native-table/data/native_table.tsv#L2929) `0x6DEF2C9A2589560C` → `0x6f5c1a0` |
| Current item tree | [`_INVENTORY_GET_INVENTORY_ID_FROM_PED`](../tools/romp/sdk-native-table/data/native_table.tsv#L2466) `0x5C09919CEC2DCB5D` → `0x6fe1040`<br>[`INVENTORY_GET_INVENTORY_ITEM`](../tools/romp/sdk-native-table/data/native_table.tsv#L1582) `0x3B546F7668FF1710` → `0x6fe48d0`<br>[`_INVENTORY_GET_INVENTORY_ITEM_CHILD`](../tools/romp/sdk-native-table/data/native_table.tsv#L5670) `0xD4C7C4BB3265B7A0` → `0x6feae50`<br>[`_INVENTORY_GET_FULL_INVENTORY_ITEM_DATA`](../tools/romp/sdk-native-table/data/native_table.tsv#L2122) `0x4FC0409EFDA5E4E0` → `0x6fe5700`<br>[`_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID`](../tools/romp/sdk-native-table/data/native_table.tsv#L81) `0x0368842118780FA2` → `0x6fe8950`<br>[`IS_PERSONAL`](../tools/romp/sdk-native-table/data/native_table.tsv#L295) `0x0AAC99DD4E228B5E` → `0x6fe5910` |
| Grant, park, dispose | [`ADD_REQUEST`](../tools/romp/sdk-native-table/data/native_table.tsv#L6797) `0xFE42D314AE5BFD32` → `0x6feb6a0`<br>[`EQUIP_REQUEST`](../tools/romp/sdk-native-table/data/native_table.tsv#L591) `0x14CF9C31606769B5` → `0x6fdf150`<br>[`MOVE_REQUEST`](../tools/romp/sdk-native-table/data/native_table.tsv#L2851) `0x6B17F62D4AAF7658` → `0x6fdeb60`<br>[`REMOVE_REQUEST`](../tools/romp/sdk-native-table/data/native_table.tsv#L2320) `0x57630A15EAAA0AC4` → `0x6fde900`<br>[`REQUEST_OUTCOME`](../tools/romp/sdk-native-table/data/native_table.tsv#L4674) `0xB16211843394CBCF` → `0x6fe3ee0` |
| Stock page observer | [`OPEN_SCREEN`](../tools/romp/sdk-native-table/data/native_table.tsv#L4403) `0xA6F162820AC173A1` → `0x7160b50`<br>[`CLOSE_VIEW`](../tools/romp/sdk-native-table/data/native_table.tsv#L3114) `0x74EC2C525D399F5C` → `0x7160cc0`<br>[`EVENTS_UI_PEEK_MESSAGE`](../tools/romp/sdk-native-table/data/native_table.tsv#L373) `0x0D8086C86FDC8EFC` → `0x7156760` |
| Registration | [`IS_VEHICLE_STOLEN`](../tools/romp/sdk-native-table/data/native_table.tsv#L597) `0x14E9193CDDCCA2CF` → `0x7194a10`<br>[`SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER`](../tools/romp/sdk-native-table/data/native_table.tsv#L526) `0x12C6863A44A5C057` → `0x71bd0e0`<br>[`SET_VEHICLE_IS_STOLEN`](../tools/romp/sdk-native-table/data/native_table.tsv#L872) `0x200DA36593CD037E` → `0x719ae40` |
| Tracker | [`_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE`](../tools/romp/sdk-native-table/data/native_table.tsv#L2567) `0x5F92584040AFFA8B` → `0x71b7e20`<br>[`_REMOVE_MOD_ITEM_FROM_VEHICLE`](../tools/romp/sdk-native-table/data/native_table.tsv#L4953) `0xBAF45734DD937C4E` → `0x71a0790` |
| Factory repair | [`_GET_MOD_ITEMS_ON_VEHICLE`](../tools/romp/sdk-native-table/data/native_table.tsv#L4462) `0xA94B764BC661FD57` → `0x719c8a0`<br>[`_GET_POSSIBLE_PRESETS_FOR_VEHICLE`](../tools/romp/sdk-native-table/data/native_table.tsv#L5145) `0xC16C62D9131B10A7` → `0x71aecf0`<br>[`_APPLY_VEHICLE_PRESET_BY_HASH`](../tools/romp/sdk-native-table/data/native_table.tsv#L2728) `0x6641A3E95C5A9BCF` → `0x71b2df0`<br>[`GET_ENTITY_SPEED`](../tools/romp/sdk-native-table/data/native_table.tsv#L2427) `0x5ACC207E04945AEF` → `0x6f5c270`<br>[`IS_VEHICLE_SEAT_FREE`](../tools/romp/sdk-native-table/data/native_table.tsv#L1415) `0x355B131B1FAD3E4E` → `0x7197c60`<br>[`SET_VEHICLE_ON_GROUND_PROPERLY`](../tools/romp/sdk-native-table/data/native_table.tsv#L6791) `0xFE1F80AD8D9CCCDA` → `0x71b2690` |

## Reproduction

From `compat/pandamart`, on an Apple Silicon host with the pinned toolchains and x86-64 target:

```sh
./test.sh
cargo fmt --manifest-path vehicles/Cargo.toml -- --check
cargo clippy --locked --offline --manifest-path vehicles/Cargo.toml --all-targets -- -D warnings
cargo test --locked --offline --release --manifest-path vehicles/Cargo.toml
for crate in vehicles wallet; do
  RUSTFLAGS=-Zsanitizer=address cargo +nightly-2026-10-08 test --manifest-path "$crate/Cargo.toml" --locked --offline --target aarch64-apple-darwin --tests
done
sh native/test.sh
CC=clang sh native/test.sh -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
```

Source: [PandaMart v7 `e1732d8`](https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src), [MIT notice](../compat/pandamart/LICENSE-PandaMart-MIT.txt). See `shop.rs:310–328,385–491,1393–1433,1577–1630,1970–2025`, `shopphone.rs:49–66,170–190`, `shoprooms.rs:3009–3052`, `shopregistration.rs:6–198,318–404`, `shopvalet.rs:17–75,124–139,166–215`, `shopdelivery.rs:16–66,281–473`, `shopgarageui.rs:101–173`, `shopremoval.rs:66–98,155–266` and `shoplotcopy.rs:1214–1235`.
