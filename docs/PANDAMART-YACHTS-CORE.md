# PandaMart v7 · yachts (host only)

[Slice 5](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [yachts](../compat/pandamart/yachts/). It borrows the [personal vehicles](PANDAMART-VEHICLES-CORE.md) identities (`Entity`, `Frame`, `Guid`, `Owner`, `model_key`), pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table. **No production adapter is installed.** The library neither reads a game inventory nor moves a hull, creates a ped, attaches a prop or draws a prompt. Every effect is an `Intent` for the host's single script-tick owner. The offline [full-cycle test](../compat/pandamart/yachts/tests/steady.rs) shows the call order over 4,000 hire → Request → correction → crew → decor → drink cycles.

## Rows, prices and keys

- The Yakuruna (`0xd7be_a08e`, $7,500,000) and the Dibnah (`0x20be_ddd0`, $6,000,000) are garage purchases of slice 4a; nothing here sells a hull. Their crew rows live under the v7 key scheme `0x5943_0000 | yacht << 8 | low`: a Crew page (`0xff`) with Deckhand, Bartender and Steward, a Deck page (`0xfe`) with Sun deck, Dining table and Lounge table (`0x10..`). The Dibnah has no dining table; on the Yakuruna the dining and lounge table share one spot, so buying one takes the other out ([test](../compat/pandamart/yachts/tests/hire.rs)).
- Crew and packs quote the bundled settings (`yacht_deckhand` $40,000, `yacht_bartender` $60,000, `yacht_steward` $50,000, `yacht_sun_deck` $30,000, `yacht_dining_table` $20,000, `yacht_lounge_table` $15,000). An explicit INI override, including zero, wins ([test](../compat/pandamart/yachts/tests/yacht.rs)).
- `Hired` hides every crew and deck row of a yacht whose catalogue key is not among the player's owned keys. `ask` refuses an unowned yacht, a role already hired, a pack already in place and a second purchase while one is asked or paying. `pay` charges the wallet once; `settle` on a later tick of the same owner sets the bit. A changed owner or backwards tick is stale and hires nothing.

## Wallet `charge`

`Wallet::charge` is a new ledger action for v7's `Ask::Charge`: the quoted setting is paid once per call and is never owned, sold or refunded through the ledger, because the yacht keeps the crew and deck ownership per hull (modsave tag `y`). The debit takes BuckMe first and keeps the ledger's reserve ($2, or $1 above the native stack) like every other charge. The save log writes `tx <n> charge <key> <before> <after>`; the loader accepts it only as a consistent debit of a known setting and never turns it into an order. **Older wallet readers cannot parse a log containing the new action** ([checkout](../compat/pandamart/wallet/tests/checkout.rs), [profile](../compat/pandamart/wallet/tests/profiles.rs), [decoder](../compat/pandamart/wallet/src/profile/decode.rs)).

## Delivery correction and recall (`shopwater.rs`)

My Vehicles owns the purchase, fee, driver and spawn. Nothing here spawns a craft or moves the player.

| Flow | Inputs and outputs |
| --- | --- |
| Arming | `Watch::refresh` runs under the frame's save generation with every `(guid, spec, personal)` boat of the player's inventory; a new generation or player inventory drops the watch first. A Request's first appearance of an order that was absent while browsing arms one correction; the game's own delivery population type (8) is required. Personal storage already holding the craft, an ordinary close or a reload never arms a boat the player parked ([test](../compat/pandamart/yachts/tests/water.rs)). |
| Polling | `Polling` is one verified live handle per tick: positions, seats, passengers, speed, attached, wet, pavement and the host's water-depth and footprint probe. A delivery already in water is **left** and associated without a move. A dry delivery needs two dry samples of the same handle at least 1 s apart within 0.6 m and within 4 s; a different handle, an occupied or moving craft, a wet sample or a later beaching never re-arms. |
| Correction | At most one `Move` of the existing handle to a landing in clear water, read back within 2 m; only that readback associates the hull. No clear water nearby gives "Request your boat near a marina." and forces nothing. The hull clears the pontoon broadside to the pier tip; a busy or shallow berth is never a reason to move ([test](../compat/pandamart/yachts/tests/yacht.rs)). |
| Recall | `recall` serves only the owner's explicit Call valet action: a catalogue boat spec, the Panda Key dock owned, no Request in the last 30 s, the player on the island or its pier and not in a vehicle, the active purchase's GUID words, and for a yacht no crew, decor, settle or held hull. It needs exactly one unattended live hull within 25 km whose inventory id and trailing tie words match; an ambiguous tie, a garage entry alone or an unstreamed boat leaves the normal Request intact. |
| Test-only | v7's `LARP_YACHT_TEST` switches (`to_berth`, board, held) are not ported: a normal correction never moves the player. |

## The yacht in the world (`shopyacht.rs`)

| Flow | Inputs and outputs |
| --- | --- |
| His yacht | The hull of a model he owns whose driver's seat he is in, or a verified delivery associated above. A matching model alone never moves anything. After our own move, a settle window re-acquires a yacht of that model near a berth (checks at 5, 15 and 30 s; a vanished hull is kept 15 s), because the game gives a moved yacht a new pool entry ([test](../compat/pandamart/yachts/tests/world.rs)). |
| Crew | Within 80 m of his yacht each hired role is asked of the rooms' maker at its deck spot (per-yacht tables from `design\yacht-decks.txt`), attached to the hull with collision off, blocking events, keeping its task, flee attributes and invincible. Beyond 160 m the crew is let go and made again on return. A creation older than 30 s is dropped and tried again after the next scan (1 s); a new maker takes the crew over. Nothing is saved except the hired bits. |
| Deck packs | Bought packs are asked of the rooms' maker at their places with no collision, then attached with collision; a pack that is removed or superseded releases its props. |
| Drink | The bartender's "Hold Y" line is offered within 2 m (the deck may rock 2.5 m) only beside a made bartender and only while the key is held; the drink itself is an intent (shophome's fridge line). A notice runs 6 s from its first tick, a drink's 4 s. |
| Bounds | Nothing ticks while the save is unready; a new generation drops everything the world holds. The host validates every intent again before applying it and reads its effect back. |

A provider must supply same-tick handle identities, the inventory tie words, the water depth and footprint probe, the ped task type and the script entity table's room, and the outcome of every creation. Return no observation when evidence is unavailable. No host assertion proves a PS5 ABI or effect.

## Console candidates, not bindings

These are **v7 aliases**, linked by the fourth `modsig` argument to the exact [native-table](../tools/romp/sdk-native-table/data/native_table.tsv) rows. The [audit test](../compat/pandamart/yachts/tests/native.rs) finds a handler for 26 of the 27 IDs the crate names and refuses to dispatch any of them. `_CREATE_PED_OUTFIT`, `CREATE_OBJECT_NO_OFFSET` and `IS_PERSONAL` carry conflicting meanings in the table; a name proves no behaviour.

| Stage | v7 alias · hash → candidate PS5 handler |
| --- | --- |
| Pose and hull | [`GET_ENTITY_COORDS`](../tools/romp/sdk-native-table/data/native_table.tsv#L2887) `0x6C660BB25792A0F9` → `0x6f5d2e0`<br>[`GET_ENTITY_HEADING`](../tools/romp/sdk-native-table/data/native_table.tsv#L3853) `0x91D0AAF83DCF226A` → `0x6f5eaf0`<br>[`DOES_ENTITY_EXIST`](../tools/romp/sdk-native-table/data/native_table.tsv#L5598) `0xD1F0E9882BD42914` → `0x6f5d230`<br>[`GET_ENTITY_SPEED`](../tools/romp/sdk-native-table/data/native_table.tsv#L2427) `0x5ACC207E04945AEF` → `0x6f5c270`<br>[`IS_ENTITY_IN_WATER`](../tools/romp/sdk-native-table/data/native_table.tsv#L2223) `0x53BB98DC221A3EDA` → `0x6f5e260`<br>[`IS_ENTITY_ATTACHED`](../tools/romp/sdk-native-table/data/native_table.tsv#L1728) `0x40A63F48119529C5` → `0x6f5f230`<br>[`IS_ENTITY_A_MISSION_ENTITY`](../tools/romp/sdk-native-table/data/native_table.tsv#L4699) `0xB24B442EEC7E6F09` → `0x6f675e0`<br>[`GET_ENTITY_POPULATION_TYPE`](../tools/romp/sdk-native-table/data/native_table.tsv#L1971) `0x492847A4521D779D` → `0x6f68f00` |
| Seats | [`GET_PED_IN_VEHICLE_SEAT`](../tools/romp/sdk-native-table/data/native_table.tsv#L3780) `0x8F49AC9944BF22DD` → `0x719caf0`<br>[`GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS`](../tools/romp/sdk-native-table/data/native_table.tsv#L6230) `0xEA19D1F9563AA0E3` → `0x71ab1d0` |
| Move | [`SET_ENTITY_COORDS`](../tools/romp/sdk-native-table/data/native_table.tsv#L6676) `0xF9F5FD94F97BC258` → `0x6f5e540`<br>[`SET_ENTITY_ROTATION`](../tools/romp/sdk-native-table/data/native_table.tsv#L26) `0x0121BBE16337CEB2` → `0x6f61090`<br>[`FREEZE_ENTITY_POSITION`](../tools/romp/sdk-native-table/data/native_table.tsv#L1108) `0x294E68AB82610485` → `0x6f641e0`<br>[`REQUEST_COLLISION_AT_COORD`](../tools/romp/sdk-native-table/data/native_table.tsv#L4156) `0x9D5FCC36F5C8DF0E` → `0x70d23b0` |
| Water | [`GET_WATER_HEIGHT`](../tools/romp/sdk-native-table/data/native_table.tsv#L5756) `0xD77EC09603574DC0` → `0x71731e0`<br>[`START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE`](../tools/romp/sdk-native-table/data/native_table.tsv#L2497) `0x5CE1AA79C886F927` → `0x70d06f0`<br>[`GET_SHAPE_TEST_RESULT`](../tools/romp/sdk-native-table/data/native_table.tsv#L4615) `0xAEF704E212175383` → `0x70cf0a0` |
| Crew and decor | [`_CREATE_PED_OUTFIT`](../tools/romp/sdk-native-table/data/native_table.tsv#L5214) `0xC3A8018F37C83A00` → `0x703a540`<br>[`CREATE_OBJECT_NO_OFFSET`](../tools/romp/sdk-native-table/data/native_table.tsv#L4802) `0xB5D931480F975EE7` → `0x7018150`<br>[`DELETE_PED`](../tools/romp/sdk-native-table/data/native_table.tsv#L173) `0x066C9A3A33F10EBF` → `0x7033b20`<br>[`SET_ENTITY_AS_MISSION_ENTITY`](../tools/romp/sdk-native-table/data/native_table.tsv#L6616) `0xF7D1A79123E63D77` → `0x6f6b500`<br>[`ATTACH_ENTITY_TO_ENTITY`](../tools/romp/sdk-native-table/data/native_table.tsv#L2257) `0x54F86920946442C7` → `0x6f63bb0` (v7 passes 14 cells)<br>[`SET_BLOCKING_OF_NON_TEMPORARY_EVENTS`](../tools/romp/sdk-native-table/data/native_table.tsv#L3874) `0x9268240B607556B2` → `0x7064320`<br>[`SET_PED_KEEP_TASK`](../tools/romp/sdk-native-table/data/native_table.tsv#L6421) `0xF043FD1068E2C789` → `0x703b950`<br>[`SET_PED_FLEE_ATTRIBUTES`](../tools/romp/sdk-native-table/data/native_table.tsv#L3477) `0x837128368F5D2EEC` → `0x7049640`<br>[`SET_ENTITY_INVINCIBLE`](../tools/romp/sdk-native-table/data/native_table.tsv#L1596) `0x3BD903475A3C78C9` → `0x6f63a70` |

`GET_GAME_TIMER` (`0x582C0998B0981713`) has no PS5 handler; the host supplies the monotonic `Frame.ms` instead. The maker thread, the rooms' script ownership, the water depth behind `GET_WATER_HEIGHT` and the attach ABI remain unproved; see the [binding index](PANDAMART-V7-BEHAVIOUR-PORT.md#binding-index).

## Reproduction

From `compat/pandamart`, on an Apple Silicon host with the pinned toolchains and x86-64 target:

```sh
./test.sh
cargo fmt --manifest-path yachts/Cargo.toml -- --check
cargo clippy --locked --offline --manifest-path yachts/Cargo.toml --all-targets -- -D warnings
cargo test --locked --offline --release --manifest-path yachts/Cargo.toml
sh native/test.sh
CC=clang sh native/test.sh -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
```

Source: [PandaMart v7 `e1732d8`](https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src), [MIT notice](../compat/pandamart/LICENSE-PandaMart-MIT.txt). See `shopyacht.rs:120–276,330–482,547–667,863–1011,1059–1285` and `shopwater.rs:12–345,463–583`.
