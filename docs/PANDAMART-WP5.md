# PandaMart WP5: player and shop native bridges

**The catalogue needs no game natives.** Keep [WP4a](PANDAMART-PORT.md#wp4a-host-fixture) usable without a player, ground service or story save. WP5a adds one [typed C operation](../compat/pandamart/native/player.h), `pm_player_ped_id`, tested through the real VISE host and OpenLeonida backend with a local transport spy. It is not registered in the game or exposed to Luau. It does not access a console, game memory, story saves, real funds or the phone.

[WP5b-1](#wp5b-1-managed-shop-probes-host-only) adds host-only money, inventory and downward ray wrappers. No game action is enabled.

[WP5b console probes](PANDAMART-CONSOLE.md#wp5b-console-probes) tested the raw menu RPC separately. The HUD showed three balances; the ped returned zero. Inventory counts and a child record agreed, but the root parent was not usable. Neither split LOS call pair produced a completed sample. No setter or checkout ran.

## What the counts mean

This audit uses PandaMart v7 `e1732d8` and Vicewave `b73d510`. The fourth `native(...)` argument in `crates/modsig/src/table.rs` is the ID. Parse it as a 64-bit integer, including short literals. Use the second argument only to match v7's own `Addr(...)` keys. Neither that key, a name, a model/item ID, a name hash nor an Xbox RVA is a PS5 handler.[1][2][5]

| Overlapping sets, not additive | IDs | PS5 handlers | Prior console observations | Linked in menu VISE |
|---|---:|---:|---:|---:|
| [Full native table](../tools/romp/sdk-native-table/data/native_table.tsv) | 6,831 | 6,649 | 6 | 3 |
| v7 resolver | 439 | 433 | 5 | 2 |
| v7 startup requirement (`CORE`) | 66 | 65 | 3 | 1 |
| Literal native keys in the eight files below | 69 | 68 | 2 | 1 |

A [console observation](native-table-status.md) applies to that handler and observation only, not the entire signature or this wrapper. In CORE these are `PLAYER_PED_ID`, `GET_ENTITY_COORDS` and `GET_PLAYER_WANTED_LEVEL`; outside CORE, `GET_ENTITY_TYPE` and `FREEZE_ENTITY_POSITION`. The sixth, `DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS`, is not in v7. [Menu `kEntries`](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c#L23-L29) links only `PLAYER_PED_ID` and `SET_ENTITY_COORDS_NO_OFFSET` from v7, plus `IS_ENTITY_DEAD`. The [ViceHook loopback](VODKA-API.md#pandamart-v7) is a different interface: the standalone mod asks it for the player, not all 439 natives.

**Reproduce the full hash + handler inventory** from the repo root, with the unpacked v7 tree (no DLL, build or downloads):

```sh
python3 compat/pandamart/native/audit.py /path/to/PandaMart > wp5-local.tsv
PANDAMART_SOURCE=/path/to/PandaMart sh tests/vodka_api/run.sh
```

[The audit](../compat/pandamart/native/audit.py) prints all 439 joins, including numeric `ps5_handler` (empty means unmapped), `table_name`, `verification` and `linked`. Filter `core=yes` or nonempty `focus_sites` separately. The [index below](#source-to-handler-index) links directly to the canonical handler rows. The [pinned gta6.gg index](../.github/workflows/nativedb.yml) has 6,798 hashes, 6,618 with an address after the [handlers TSV](../tools/game/native_handlers.tsv) join. The local SQLite projection matched [check_snapshot](../tools/check_nativedb.py), including all 439 v7 address results. The index's parameter and return counts are script metadata, **not** a packing rule. A blank name can still have a signature. The VISE profile supplies candidate labels only.[4][5]

## Replace the startup gate with feature requirements

**Port rule:** a feature owns an explicit list of typed reads, writes and non-native prerequisites. Check the reviewed bindings for that feature, not the global resolver. A missing read makes only that value unavailable. Never substitute zero money, an empty garage or a default height. For multi-step operations require the entire set, including verification and recovery, **before** the first side effect. Never probe for a binding by calling a mutator.

| Feature | Minimum gate | Status in this change |
|---|---|---|
| List prices or trade with test funds | Local catalogue, bounded input, separate test state | Existing host implementation, no natives |
| Observe the player | One script owner, `script_tick`, `natives`, `PLAYER_PED_ID` | Host wrapper only |
| Observe position | Current player pair plus `GET_ENTITY_COORDS` and a verified decoder | No menu binding for coordinates |
| Read inventory | Current player, inventory ID, validated GUID, parent/child and item record layouts | Host probes only; no PS5 buffer contract |
| Read business income | Trusted generation, owned state, epoch and pause/mission guards | Use a fake clock and ledger only |
| Live checkout or registration | Stable owner, snapshot, prices, slots, request lifecycle, charge, grant, readback and recovery | Blocked by private data layouts and unverified effects |
| Delivery or placement | Maker task lifetime, streaming, collision, relevant ground/clearance services and cleanup | Missing ground service and oversized calls |
| Story persistence or phone | Independent slot/commit binding or independent UI, focus and unload binding | Neither provided by the native table |

`modaddr.rs:42–45,130–134` blocks startup for any unresolved CORE group. The 66 IDs split into `shop` 33, `entry` 10, `empire` 7, `clock` 6, `map` 6 and `names` 4. CORE also requires **28 non-native entries**: `lot_layout` 9 (build-specific paint/plate and component access), `money` 8 (locks, player, entity, item and bank lookups), `shop` 6 (inventory/request lookups, unlock/room checks, item DB), `names` 4 (text helpers and vtable), `map` 1 (blip pool). There are no separate resolver rows tagged `business`, `save` or `prompt`. That does not make them independent.[1][2]

Counts below are distinct literal keys in each file, including probes, not a call graph. Shared constants, passed handlers and helper calls are attributed to their declaring file. For example `shopdealer.rs:121,484` consumes two shop keys and `modsave.rs:515` calls a supplied player handler.[1]

| v7 source | Mapped / keys | Actual service boundary and decision |
|---|---:|---|
| `shopconfig.rs:1156–1195`, `shopdealerstock.rs`, `shopdealerluxury.rs` | 0/0 each | Overrides, fallback and catalogue data. Keep test trades local. Do not copy `shop.rs:1993–2015` wholesale: its in-game price path calls `lend_costs`, not a pure lookup. |
| `shop.rs:15–40,200–202,306–381,790–844,1410–1508,1596–1644,2359–2360,2609–2652,3046–3049,3481` | 33/33 | Separate player observation, inventory traversal, item info/cost/slot queries, unlock probes, vehicle classes, async requests, phone hooks and spawn. Player, money and selected inventory reads have host spies only. `GET_PED_MONEY` is a probe, not proof of spendable cash. |
| `shopdealer.rs:94–230,247–308,362–490` | 9/9 | Character + loaded inventory and save generation, weapon validity, possession/carry, ammo type/count/cap, or the correct character's closet (`shopwardrobe.rs:121–176`). Payment, delivery, verification and refund are distinct phases. `VI_GIVE_ITEM_TO_PED_ASYNC` is not a generic shop grant. |
| `shopdealertruck.rs:216–254,322–366,385–405,476–505,574–632` | 21/22 | The phone orders a visit, not a remote purchase. The maker needs model streaming, thread ownership, entity/model checks, LOS, creation, seats, driver AI, stop/window proximity and release. Task pin/unpin are not natives. The staging drill and the normal truck placement are different operations. |
| `business.rs:1–15,630–637,722–779,871–943,950–1036,1108–1152` | 13/14 | Ownership is mod state. Use an injected clock and test ledger for accrual; actual play uses `shopclock::epoch`, pause/cutscene checks, `shopmoney` charge/income, location, prompts and map. Cost probes and `ADD_TO_CLOCK_TIME` are not needed for accrual. |
| `modsave.rs:1–38,108,413–433,515–526,582–618` | 1/1 | Read player, inventory readiness, cash stacks and pending-job generation through helpers. XGameSave load/commit notifications identify a container, then cash selects a snapshot **within it**. Sidecars, owner records and BuckMe restoration are not a save native. Never infer a slot from balance or reuse WP4a's test file as story state. |

**Indirect calls matter.** `shopdealertruck.rs:3–6,216–254` imports constants from `shoprooms.rs:176–221`. The visit also needs `DOES_ENTITY_EXIST` [`0xD1F0E9882BD42914`](../tools/romp/sdk-native-table/data/native_table.tsv#L5598), `GET_ENTITY_MODEL` [`0x6DEF2C9A2589560C`](../tools/romp/sdk-native-table/data/native_table.tsv#L2929), `SET_ENTITY_AS_MISSION_ENTITY` [`0xF7D1A79123E63D77`](../tools/romp/sdk-native-table/data/native_table.tsv#L6616), thread ID, interior, coordinates and both LOS operations. Staging adds heading [`0x91D0AAF83DCF226A`](../tools/romp/sdk-native-table/data/native_table.tsv#L3853). `shopair::start_driver` uses [`0xC3A8018F37C83A00`](../tools/romp/sdk-native-table/data/native_table.tsv#L5214), v7's asynchronous ped creation but labelled `_CREATE_PED_OUTFIT` by VISE. None of these labels resolves task lifetime.[1][2][5]

`business.rs:342,619–637` calls [`0x5729033625EDA6F2`](../tools/romp/sdk-native-table/data/native_table.tsv#L2312) as `CUTSCENE`. VISE agrees on the role; gta6.gg shows an anonymous zero-input `BOOL`, not evidence of its meaning. Daily deposits also check the mission objective, loaded world, pending job and pause state.[1][4][5]

`shopclock.rs:20–50` reads `VI_GET_CLOCK_EPOCH_SECONDS` ([`0xED1BC94D87027417`](../tools/romp/sdk-native-table/data/native_table.tsv#L6321)); the table calls it `_GET_SECONDS_SINCE_BASE_YEAR`. Verify epoch, units, pause, rollover and backwards loads before accruing anything. Names need localization plus text objects; map markers need script identity, blip lifetime and cleanup. The empire group adds arrest, death, wanted and health operations, not a prerequisite for viewing businesses. Keep actual phone rendering, input ownership and VISE Game UI lifecycle separate from natives.[1][2][4]

## All missing handlers

All six hashes exist in the index and joined table. None has a PS5 address. The names here are v7's, not promises about equivalent services.[2][4]

| Group | v7 name | Hash | Effect |
|---|---|---|---|
| **entry (CORE)** | `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` | `0x9CE61954D5D63565` | Blocks upstream startup and floor queries, not a text shop or player read. |
| cruise_reads | `GET_FRAME_TIME` | `0xEB31C3C7A18DFDD6` | No frame delta via this native. |
| cruisedeck | `GET_FRAME_COUNT` | `0x030EFF3E882056A7` | No frame ID via this native. |
| cruisedeck | `GET_GAME_TIMER` | `0x582C0998B0981713` | Not the business clock. |
| hud | `_CREATE_INTERACTION_PROMPT_WITH_PARAMS` | `0xD3CF049D2B06083D` | No prompt creation via this ID; the table labels it `_REGISTER_INTERACTION_GROUP_FROM_STRUCT`. |
| rooms | `IS_THREAD_ACTIVE` | `0x27059BE8B91651C9` | Cannot assume maker liveness or safely reassign its entities (`shoprooms.rs:4706–4712`). |

## Ground: the required ID is not a general placement switch

`shopentry.rs:385–419,781–796` uses the query in `probe_door` under `LARP_SHOP_DOORPROBE`. Normal `find_door` (`447–463,755–759`) checks interiors. `business.rs:950–971,1013–1036` uses it for `LARP_BUSINESS_SPOTPROBE`, **not** ordinary income. `shopdealertruck.rs:476–505` requires it for the private staging drill. The parked truck instead uses `SET_VEHICLE_ON_GROUND_PROPERLY` (`577`), a mutator. It does not return the queried surface.[1]

Production dependencies include `shopair.rs:428–459,545–577,895–910` (landing and dry handoff), `shoprides.rs:599` and `shopconvoy.rs:269` via `handoff_clear`, `shophangar_pickup.rs:192–206`, `shopfurniture.rs:2020`, `shopislandgym.rs:103` and `shopislandsecurity.rs:50` via `air::ground`. Also exclude surveys in `shopphotos.rs:863–868` and `shoplottest.rs:1076`. Keep all placement off, including paths not using the missing ID.[1]

| Candidate (hash links to PS5 row) | Evidence and limit |
|---|---|
| `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` [`0x9CE61954D5D63565`](../tools/romp/sdk-native-table/data/native_table.tsv#L4144) | Exact v7 match. gta6.gg: 89 scripts, 370 calls, RDR3-derived `BOOL(Vector3, float*, Vector3*)`. v7 packs the point into two cells and supplies separate Z and normal buffers. **No handler**.[1][4] |
| `_GET_GROUND_Z_AND_MATERIAL_FOR_3D_COORD` [`0x004F7197441A49C1`](../tools/romp/sdk-native-table/data/native_table.tsv#L8) | 9 scripts, 32 calls, 7 inputs, no decoded signature, **no handler**. Material is not a normal.[4] |
| Synchronous LOS [`0x5CE1AA79C886F927`](../tools/romp/sdk-native-table/data/native_table.tsv#L2497) + `GET_SHAPE_TEST_RESULT` [`0xAEF704E212175383`](../tools/romp/sdk-native-table/data/native_table.tsv#L4615) | Best **research** lead. `shopair.rs:482–495` and [teleport.c](../LeonidaMenu/src/teleport.c#L323-L338) use 8 then 6 cells. The local ray is horizontal; a downward hit could supply Z and normal but might be a roof, vehicle or prop. `status == 2` and hit are separate. Verify output order, masks, distances and collision residency; no automatic fallback.[1][4] |
| Async LOS [`0xC22B06F181160A27`](../tools/romp/sdk-native-table/data/native_table.tsv#L5167), `GET_SAFE_COORD_FOR_PED` [`0x75BE663549E37178`](../tools/romp/sdk-native-table/data/native_table.tsv#L3135), `GET_ENTITY_HEIGHT_ABOVE_GROUND` [`0x5F709C16F2C4A451`](../tools/romp/sdk-native-table/data/native_table.tsv#L2565) | Alternatives for separate questions: pending ray, nearby safe position, relative height of an existing entity. None proves the exact requested floor + normal.[4] |
| `GAME_GROUND_PROBE` [`0xE1CEBD1DD4CBAE05`](../tools/romp/sdk-native-table/data/native_table.tsv#L6007) | [Local alias](../LeonidaMenu/src/offsets.h#L145) and [four-cell use](../LeonidaMenu/src/teleport_state.inc#L97-L101) suggest ground. Both external labels say `TEST_VERTICAL_PROBE_AGAINST_ALL_WATER` (`flags`, one height output). The flags cell is where v7 passes a Z pointer. It cannot replace the two-output query, even before distinguishing water from ground.[4][5] |
| `GET_WATER_HEIGHT` [`0xD77EC09603574DC0`](../tools/romp/sdk-native-table/data/native_table.tsv#L5756); vehicle [`0xFE1F80AD8D9CCCDA`](../tools/romp/sdk-native-table/data/native_table.tsv#L6791), object [`0x11DF055CA757AF15`](../tools/romp/sdk-native-table/data/native_table.tsv#L496) and entity [`0x6188D2D66A786EC4`](../tools/romp/sdk-native-table/data/native_table.tsv#L2601) ground setters | Water exclusion and placement effects are not read-only terrain queries.[4] |

## Inventory, vehicles and ownership

A linked address is still not authority to buy, sell or mark something owned. These are candidate services, not wrapper signatures. Hash links point to the exact PS5 table row. Some labels conflict with v7 usage.[1][2]
An unnamed gta6.gg row is not independent confirmation of a VISE name.[4][5]

| Operation | Exact IDs and confidence |
|---|---|
| Observe a player | `PLAYER_PED_ID` [`0x6471F11FF69D8A77`](../tools/romp/sdk-native-table/data/native_table.tsv#L2687) (zero inputs, two observed cells). `GET_ENTITY_COORDS` [`0x6C660BB25792A0F9`](../tools/romp/sdk-native-table/data/native_table.tsv#L2887) has prior evidence but is not in `kEntries`. `GET_PED_MONEY` [`0x45784518C096EBA4`](../tools/romp/sdk-native-table/data/native_table.tsv#L1858) is RDR3-derived, not the account tree. |
| Find the inventory | `_INVENTORY_GET_INVENTORY_ID_FROM_PED` [`0x5C09919CEC2DCB5D`](../tools/romp/sdk-native-table/data/native_table.tsv#L2466) is the first unverified read to investigate (95 scripts, 292 calls; hand-labelled). `INVENTORY_GET_GUID_FROM_ITEMID` [`0xE7A37576779202C1`](../tools/romp/sdk-native-table/data/native_table.tsv#L6156), `INVENTORY_GET_INVENTORY_ITEM` [`0x3B546F7668FF1710`](../tools/romp/sdk-native-table/data/native_table.tsv#L1582) and child [`0xD4C7C4BB3265B7A0`](../tools/romp/sdk-native-table/data/native_table.tsv#L5670) involve GUID and output layouts. Count by item [`0x0368842118780FA2`](../tools/romp/sdk-native-table/data/native_table.tsv#L81) and full data [`0x4FC0409EFDA5E4E0`](../tools/romp/sdk-native-table/data/native_table.tsv#L2122) have no decoded signature. Count by GUID [`0xFDC7DDEE3681F2DC`](../tools/romp/sdk-native-table/data/native_table.tsv#L6778) is a separate lead, not a v7 substitute. |
| Price and placement | `ITEMDATABASE_FILLOUT_ITEM_INFO` [`0x4023EC4D016F5443`](../tools/romp/sdk-native-table/data/native_table.tsv#L1713), cost count [`0x6D2FBEBBFE02252C`](../tools/romp/sdk-native-table/data/native_table.tsv#L2907) and indexed cost [`0x985DA88A988D57C3`](../tools/romp/sdk-native-table/data/native_table.tsv#L4030) need output validation where applicable. Fits/has-slot queries in the index below cannot verify a garage. `shopwardrobe.rs:136–158` optionally compares default slot [`0xA827E8BD9BAD4E2C`](../tools/romp/sdk-native-table/data/native_table.tsv#L4427) against a known garment. |
| Requests, not immediate success | `ADD_REQUEST` [`0xFE42D314AE5BFD32`](../tools/romp/sdk-native-table/data/native_table.tsv#L6797), `EQUIP_REQUEST` [`0x14CF9C31606769B5`](../tools/romp/sdk-native-table/data/native_table.tsv#L591), `MOVE_REQUEST` [`0x6B17F62D4AAF7658`](../tools/romp/sdk-native-table/data/native_table.tsv#L2851) and `REMOVE_REQUEST` [`0x57630A15EAAA0AC4`](../tools/romp/sdk-native-table/data/native_table.tsv#L2320) are unnamed two-input rows with no decoded signature. Table labels include *commit item change*, *unequip* and *use stackable item*. `REQUEST_OUTCOME` [`0xB16211843394CBCF`](../tools/romp/sdk-native-table/data/native_table.tsv#L4674) has an anonymous bool + output form, but VISE calls it *get all kit info*. Do not substitute the similarly named `_INVENTORY_COMMIT_ITEM_REQUEST` [`0xC9EDCC5CD8AED9FD`](../tools/romp/sdk-native-table/data/native_table.tsv#L5374). |
| Vehicle item versus entity | `IS_PERSONAL` [`0x0AAC99DD4E228B5E`](../tools/romp/sdk-native-table/data/native_table.tsv#L295) (leading zero significant in reports) is labelled `_INVENTORY_GET_ITEM_IS_NEW`; gta6.gg has an unnamed `BOOL(int, Any*)`, one script call. `_SET_ITEM_FOR_ENTITY` [`0x9B10D2F10DC7C11E`](../tools/romp/sdk-native-table/data/native_table.tsv#L4098) is a write. `IS_VEHICLE_STOLEN` [`0x14E9193CDDCCA2CF`](../tools/romp/sdk-native-table/data/native_table.tsv#L597), `SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER` [`0x12C6863A44A5C057`](../tools/romp/sdk-native-table/data/native_table.tsv#L526) and `SET_VEHICLE_IS_STOLEN` [`0x200DA36593CD037E`](../tools/romp/sdk-native-table/data/native_table.tsv#L872) describe a live vehicle, not durable registration. |
| Vehicle spawning and classes | `VI_CREATE_VEHICLE_ASYNC` [`0xE964952958DEF7B3`](../tools/romp/sdk-native-table/data/native_table.tsv#L6207) has no gta6.gg name or signature. v7 `IS_PLANE` [`0xB9874E62FB539C94`](../tools/romp/sdk-native-table/data/native_table.tsv#L4909) is VISE's jetski, not its plane [`0x535078529427C5E3`](../tools/romp/sdk-native-table/data/native_table.tsv#L2212). `PHONE_LIST` [`0x9226881282A84EA0`](../tools/romp/sdk-native-table/data/native_table.tsv#L3866) is labelled a vehicle make-text query. Do not map by English name. |
| Dealer and seating | `VI_GET_PLAYER_CHARACTER_HASH` [`0x6BB683FC651CCE47`](../tools/romp/sdk-native-table/data/native_table.tsv#L2869) is not the ped handle. `SET_PED_AMMO_BY_TYPE` [`0xEE189281A02E1E0F`](../tools/romp/sdk-native-table/data/native_table.tsv#L6357) is called `_SET_INVENTORY_ITEM_COUNT` in [local code](../LeonidaMenu/src/consumables_effects.c#L28-L29), not a wallet setter. Distinguish v7 seat occupant [`0x8F49AC9944BF22DD`](../tools/romp/sdk-native-table/data/native_table.tsv#L3780) from last occupant [`0x011502588BA7C4E6`](../tools/romp/sdk-native-table/data/native_table.tsv#L25), and vehicle *using* [`0xE5D157829F6B52FE`](../tools/romp/sdk-native-table/data/native_table.tsv#L6103) from *in* ([conflicts](native-table-status.md)). |
| Other search hits, not v7 dependencies | VISE labels [`0xE4281958371DFEEC`](../tools/romp/sdk-native-table/data/native_table.tsv#L6069) as vehicle inventory ID, [`0x3BA6786D32DAC86E`](../tools/romp/sdk-native-table/data/native_table.tsv#L1591) as inventory eligibility and [`0x1AAE56AB524CF015`](../tools/romp/sdk-native-table/data/native_table.tsv#L741) as vehicle contents. None identifies the buyer. `_GET_PLAYER_OWNED_ITEMS` [`0x8F82310ED7195F38`](../tools/romp/sdk-native-table/data/native_table.tsv#L3785), `_GET_PERSCHAR_OWNED_ITEMS` [`0xB2D3D1F420EDAE03`](../tools/romp/sdk-native-table/data/native_table.tsv#L4714) and `_GET_ALL_OWNED_ESTATE_ITEMS` [`0xDD2D3F7F25C4288A`](../tools/romp/sdk-native-table/data/native_table.tsv#L5900) have no gta6.gg names or decoded signatures. They do not prove ownership of mod-created businesses. |

**Why checkout stays off.** `shop.rs:1305–1324,1339–1361,1410–1508,1596–1644` walks inventory, selects payer and bay, submits an add, identifies a **new GUID**, attaches vehicle data, moves the item, then checks item, parent and slot. The outcome probe is not the real completion path: `request_state` and `shopmoney.rs:1287–1299` depend on private inventory and request records. `shopmoney.rs:1–64,292–341,1223` also relies on cash stacks (`0x7C407083` is an item key, not a native), lent prices, account checks and recovery. No price-table replacement or fallback memory edits are portable.[1]

`shopregistration.rs:98–134,318–338,390–401` separates a purchase serial, property and active/parked state from an entity's flags. `shoplot.rs:1360–1426,1617–1656` links or unlinks an item; `shopremoval.rs:59–117,221` checks the purchase before requesting removal. A matching model, a spawned vehicle, no stolen flag, or a request disappearing proves none of the other conditions.[1]

## WP5b-1: managed shop probes (host only)

**Every new feature is disabled in an ordinary build**, even with all request bits set. Nothing registers this bridge with the menu, MDSL, Luau, MCP or the phone.

The [catalog browser](PANDAMART-PORT.md#catalog-and-cruise-ship-opt-in-build-host-tested) quotes `cruise_ship` and its upgrades without game calls. Only four `test` shortcuts can spend or refund the local $3,000 PM01 budget. Even a free INI override cannot buy the ship. Real checkout remains open work: independently verify and gate the in-game payer, funds, payment, ownership and recovery paths first.

The [public API](../compat/pandamart/native/shop.h) takes typed inputs, never a caller-selected hash, address, argument vector or game pointer.

[Requirements](../compat/pandamart/native/shop.c) are per feature. `pm_shop_ready` checks one request without invoking a native. Only the test target defines `PM_SHOP_HOST_TEST=1` and supplies the identity of its VISE spy. It checks every required **hash and nonzero handler pair** against a sorted binding snapshot before the first call. The [runner](../compat/pandamart/native/test.sh) first compares the generated SDK table byte for byte with regeneration from the [canonical TSV](../tools/romp/sdk-native-table/data/native_table.tsv). Handlers are metadata, never function pointers. Neither a table match nor the spy implies a menu binding or PS5 proof.

| Feature (all off) | Required calls in addition to the stated owner | Host model, inputs → minimum result cells |
|---|---|---|
| `PM_READ_MONEY` | Current `PLAYER_PED_ID`, `GET_PED_MONEY` | `0 → 2`, then both ped cells `2 → 1`. Accept only a nonnegative `int32_t`. |
| `PM_WRITE_MONEY` | Both money bits, the complete read path and [`SET_PED_MONEY`](../tools/romp/sdk-native-table/data/native_table.tsv#L3234) (`0x797B3E4A563769F1`, `0x7036a10`) | Compare with expected balance first. If different from the target, send the pair and amount once (`3 → 0`), reacquire the same ped and re-read. No retry, blind refund or inference from a void reply. |
| `PM_INVENTORY_ID` | Current player, `_INVENTORY_GET_INVENTORY_ID_FROM_PED` | `2 → 1`, accept zero or sign extension of a 32-bit ID, pass the unsigned low word. Reject zero, the all-ones sentinel and noncanonical high bits. |
| `PM_COUNT_ITEM`, `PM_COUNT_GUID` | Each reacquires player and inventory, then its own count native | `3 → 1`: ID, item key or GUID buffer, zero. Nonnegative 64-bit count, including zero. The GUID count is a separate, non-v7 query.[4] |
| `PM_FIND_GUID`, `PM_GET_ITEM`, `PM_GET_CHILD` | Each reacquires player and inventory, then only its respective GUID, item or child native | `5 → 1`, `4 → 1`, `4 → 1`. Require the same inventory and a valid GUID. Check the returned item GUID or child parent, bound the child index to 0–1023. |
| `PM_GROUND_LA` | Synchronous LOS and shape result only, **no player or ground dependency** | `8 → 1` then `6 → 1`. Explicit downward ray only, never automatic fallback. |

**Money is not checkout.** `shop.rs:794–795,837–839` supplies the probe shapes; the setter is a separate RDR3-derived candidate in the index, **not** v7's payment route.[1][4] Test reads without requesting writes. A failed read is unavailable, not zero. After a setter attempt, even an error may mean an effect occurred. The host comparison is not atomic. First verify the read, character identity, units and relationship to displayed cash independently. A later write trial would require separate authorization, known recovery and independent before/after evidence. Never probe the binding by writing.

**Inventory is not ownership.** The spy models `shop.rs:219–249,869–874` with private 16-byte-aligned buffers (16 input and 64 output words of 32 bits), guarded on both sides. Check for input mutation, untouched fields and mismatched identities. The item model uses words 0–3 for the GUID, 4 for the ID, 5–8 for the parent, 9 for the slot and 12–13 for the count. These are hypotheses, not a PS5 buffer contract. Do not retain GUIDs across ticks. `0x4FC0409EFDA5E4E0` stays excluded: v7 reads through a returned title pointer (`shop.rs:1355–1369`). Establish PS5 layout, lifetime, world and save generation, loaded inventory and independent item/count evidence before any live traversal.[1]

**Ground LA is a read-only experiment.** `pm_shop_ground_la` packs XY and Z for both endpoints, mask `1 | 16`, no ignored entity and options zero (`shopair.rs:478–495`). It uses four separate guarded buffers of eight 32-bit words. Require a valid ray, completion `2`, hit `1`, a point on the requested vertical segment (XY tolerance 1 cm) and squared normal length in `[0.98, 1.02]`. A miss, pending status, malformed output or missing binding yields no usable sample. A hit can still be a roof or object. The exact ground hash remains unmapped; no water probe, collision request, placement or fallback height is used. Verify the mask, buffers and surface classification separately on the cases below.[1]

The [shop spy](../compat/pandamart/native/test_shop.c) runs inside a VISE tick, both with the default gates and with the host-only fixture. It checks failure before dispatch, lost capability between calls, malformed replies, stale outputs, canaries, uncertain writes and the exact slot contents. Use the same two commands below for both WP5 suites. A caller may use an output **only** on `VISE_OK`.

## Bridge contract and next tests

1. **WP5a: player read.** In the host test the owner calls [pm_player_ped_id](../compat/pandamart/native/player.c) from one active script tick. [Preflight](../compat/pandamart/native/checked.h) checks SDK compatibility, context, callbacks, `script_tick`, `natives` and transport capacity. Only the fixed hash is passed to `invoke_native`. The backend performs the real lookup; missing ID is a local feature failure. Copy the first two cells immediately, preserving both 64-bit halves. Reject a malformed or short/overlong reply, a zero pair or a sentinel cell and clear the caller's output on error. A nonzero pair is opaque, not proof of a valid current entity. Capability flags cannot establish thread identity. The [menu glue](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c#L293-L308) copies four lanes and reports transport success; that is not a validity check.
2. **Before wiring it in:** keep one owner, one registration, no work when idle, no calls from pad callbacks, no re-entry. Invalidate all handles on world/character change, stop or reload. Test duplicate ticks, stale generation, unregister and lost capabilities. Allow one read-only probe only after explicit console approval; repeat in-world and during transitions, check stability and independent player identity. Log build, hash, cell counts, status and readback. Do not enable a whole group on one success.
3. **Next reads, each separately gated:** add `GET_ENTITY_COORDS` only after a reviewed binding; host-spy two ped cells plus the alive flag and packed XYZ, reject nonfinite/implausible output. Verify against independent world coordinates. Then probe ped-to-inventory identity across character changes. Before any pointer result, establish size, alignment, ownership and lifetime independently; use bounded local buffers, sentinels, canaries and stale-output tests. Do not dereference a returned title pointer.
4. **No width adaptation.** `shop.rs:599–610` has 32 input and four result cells; the [backend](../tools/romp/sdk-integratie/src/ps5_vise_backend_openleonida.c#L50-L87) allows 16 inputs and returns four. Reject excess slots before dispatch, never truncate, split, or swap in `SET_ENTITY_COORDS_NO_OFFSET`. The following v7 calls now fit the transport, not necessarily the PS5 ABI: `SET_ENTITY_COORDS` 9 (`shopentry.rs:736`), dealer grant 10 (`shopdealer.rs:247–273`), drive 12 (`shopdealertruck.rs:390–405`), create driver 13 (`shopair.rs:27–39`), create vehicle 14 (`shoplottest.rs:398–410`). Task tokens and pinning remain unresolved.[1]
5. **Keep writes, placement, slot matching and phone off.** Require independent floor/normal observations on dry slopes, water, roofs, stacked floors, interiors and unloaded collision. For transactions test a host ledger first: insufficient funds, duplicate or late acknowledgement, partial failure, refund, timeout and reload. Require verified payer, identity, exact balance and ownership deltas, recovery and persistence before any real checkout. Require isolated per-profile slot identity and commit/load ordering, plus separate phone rendering, input focus and unload evidence. No Xbox offsets, detours or raw writes.

```sh
sh compat/pandamart/native/test.sh
CC=clang sh compat/pandamart/native/test.sh -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
```

[WP5a host tests](../compat/pandamart/native/test.c) supply only the player hash with an inert token. They exercise registration, a real host tick, lookup, zero padding, four-lane transport, unregister, missing binding, invalid API, missing capability, malformed replies, stale output and the 16/17-input and 4/5-output boundaries. They neither call a platform address nor verify an in-game result.

**Reuse boundary.** The v7 release `NOTICE.txt:3–54,57–64,91–110` lists `shop*.rs`, `business.rs`, `modsave.rs`, `modaddr.rs` and `crates/modsig` as Leering MIT. Retain the [MIT notice](../compat/pandamart/LICENSE-PandaMart-MIT.txt) and applicable [dealer credits](../compat/pandamart/WARDROBE-NOTICE.txt). VODKA files including the changed XGameSave module and the combined DLL are GPL-3.0-or-later. No DLL, source fragments, pictures, icon or game assets are imported here; check asset rights separately before redistribution.[3]

## Source-to-handler index

These are the **95 distinct IDs** in CORE or declared literally in a focus file. The 94 existing handlers are linked by exact row (column `ps5_handler`); the missing one has an empty cell. `Observed` means prior evidence for that specific operation, not a proven ABI. Only the player row is linked into this menu backend. The audit command above prints the numeric pairs and full source locations, including optional groups.[1][2]

An asterisk after a group denotes upstream CORE. Locations: **S** `shop.rs`, **D** `shopdealer.rs`, **T** `shopdealertruck.rs`, **B** `business.rs`, **M** `modsave.rs`. Blank means CORE only, no literal key in these files. The other three files declare none.

| Group | v7 name | Hash → handler row | PS5 | Literal source lines |
|---|---|---|---|---|
| `shop`\* | `ADD_REQUEST` | [`0xFE42D314AE5BFD32`](../tools/romp/sdk-native-table/data/native_table.tsv#L6797) | Candidate | S:22 |
| `shop`\* | `EQUIP_REQUEST` | [`0x14CF9C31606769B5`](../tools/romp/sdk-native-table/data/native_table.tsv#L591) | Candidate | S:360 |
| `shop`\* | `EVENTS_UI_PEEK_MESSAGE` | [`0x0D8086C86FDC8EFC`](../tools/romp/sdk-native-table/data/native_table.tsv#L373) | Candidate | S:2360 |
| `shop`\* | `GET_ENTITY_COORDS` | [`0x6C660BB25792A0F9`](../tools/romp/sdk-native-table/data/native_table.tsv#L2887) | Observed | S:16, B:279 |
| `shop`\* | `GET_PED_MONEY` | [`0x45784518C096EBA4`](../tools/romp/sdk-native-table/data/native_table.tsv#L1858) | Candidate | S:17 |
| `shop`\* | `INVENTORY_GET_GUID_FROM_ITEMID` | [`0xE7A37576779202C1`](../tools/romp/sdk-native-table/data/native_table.tsv#L6156) | Candidate | S:202 |
| `shop`\* | `INVENTORY_GET_INVENTORY_ITEM` | [`0x3B546F7668FF1710`](../tools/romp/sdk-native-table/data/native_table.tsv#L1582) | Candidate | S:200, B:288 |
| `shop`\* | `IS_HELI` | [`0x6241EB3F464A92E9`](../tools/romp/sdk-native-table/data/native_table.tsv#L2625) | Candidate | S:3244 |
| `shop`\* | `IS_PLANE` | [`0xB9874E62FB539C94`](../tools/romp/sdk-native-table/data/native_table.tsv#L4909) | Candidate | S:3244 |
| `shop`\* | `IS_THIS_MODEL_A_BOAT` | [`0xA48BC4EA86630383`](../tools/romp/sdk-native-table/data/native_table.tsv#L4342) | Candidate | S:3244 |
| `shop`\* | `ITEMDATABASE_FILLOUT_ITEM_INFO` | [`0x4023EC4D016F5443`](../tools/romp/sdk-native-table/data/native_table.tsv#L1713) | Candidate | S:2609, B:292 |
| `shop`\* | `MOVE_REQUEST` | [`0x6B17F62D4AAF7658`](../tools/romp/sdk-native-table/data/native_table.tsv#L2851) | Candidate | S:306 |
| `shop`\* | `PHONE_LIST` | [`0x9226881282A84EA0`](../tools/romp/sdk-native-table/data/native_table.tsv#L3866) | Candidate | S:2359 |
| `shop`\* | `PLAYER_PED_ID` | [`0x6471F11FF69D8A77`](../tools/romp/sdk-native-table/data/native_table.tsv#L2687) | Observed, linked | S:15 |
| `shop`\* | `REMOVE_REQUEST` | [`0x57630A15EAAA0AC4`](../tools/romp/sdk-native-table/data/native_table.tsv#L2320) | Candidate | S:179 |
| `shop`\* | `REQUEST_OUTCOME` | [`0xB16211843394CBCF`](../tools/romp/sdk-native-table/data/native_table.tsv#L4674) | Candidate | S:40 |
| `shop`\* | `UNLOCK_BIT8` | [`0xF79734D90E203BC7`](../tools/romp/sdk-native-table/data/native_table.tsv#L6606) | Candidate | S:3481 |
| `shop`\* | `UNLOCK_IS_UNLOCKED` | [`0x49FBF18A3B499F38`](../tools/romp/sdk-native-table/data/native_table.tsv#L1988) | Candidate | S:3481 |
| `shop`\* | `UNLOCK_IS_VISIBLE` | [`0x8A50F6947A775EB4`](../tools/romp/sdk-native-table/data/native_table.tsv#L3657) | Candidate | S:3481 |
| `shop`\* | `VI_CREATE_VEHICLE_ASYNC` | [`0xE964952958DEF7B3`](../tools/romp/sdk-native-table/data/native_table.tsv#L6207) | Candidate | S:503 |
| `shop`\* | `_0xA690DB2A8556E584` | [`0xA690DB2A8556E584`](../tools/romp/sdk-native-table/data/native_table.tsv#L4392) | Candidate | S:3481 |
| `shop`\* | `_INVENTORY_GET_FULL_INVENTORY_ITEM_DATA` | [`0x4FC0409EFDA5E4E0`](../tools/romp/sdk-native-table/data/native_table.tsv#L2122) | Candidate | S:381 |
| `shop`\* | `_INVENTORY_GET_INVENTORY_ID_FROM_PED` | [`0x5C09919CEC2DCB5D`](../tools/romp/sdk-native-table/data/native_table.tsv#L2466) | Candidate | S:18, B:278, M:52 |
| `shop`\* | `_INVENTORY_GET_INVENTORY_ITEM_CHILD` | [`0xD4C7C4BB3265B7A0`](../tools/romp/sdk-native-table/data/native_table.tsv#L5670) | Candidate | S:201 |
| `shop`\* | `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` | [`0x0368842118780FA2`](../tools/romp/sdk-native-table/data/native_table.tsv#L81) | Candidate | S:20, B:289 |
| `shop`\* | `_ITEMDATABASE_GET_ACQUIRE_COST` | [`0x985DA88A988D57C3`](../tools/romp/sdk-native-table/data/native_table.tsv#L4030) | Candidate | S:2619, B:291 |
| `shop`\* | `_ITEMDATABASE_GET_ACQUIRE_COSTS_COUNT` | [`0x6D2FBEBBFE02252C`](../tools/romp/sdk-native-table/data/native_table.tsv#L2907) | Candidate | S:2618, B:290 |
| `shop`\* | `_ITEMDATABASE_GET_FITS_SLOT_COUNT` | [`0x403064B9D68F2E29`](../tools/romp/sdk-native-table/data/native_table.tsv#L1714) | Candidate | S:3046 |
| `shop`\* | `_ITEMDATABASE_GET_FITS_SLOT_INFO` | [`0x9312AD9E88DEF3EB`](../tools/romp/sdk-native-table/data/native_table.tsv#L3892) | Candidate | S:3047 |
| `shop`\* | `_ITEMDATABASE_GET_HAS_SLOT_COUNT` | [`0xA86288EFBB6EAF97`](../tools/romp/sdk-native-table/data/native_table.tsv#L4437) | Candidate | S:3048 |
| `shop`\* | `_ITEMDATABASE_GET_HAS_SLOT_INFO` | [`0x817C893075642F24`](../tools/romp/sdk-native-table/data/native_table.tsv#L3423) | Candidate | S:3049 |
| `shop`\* | `_UNLOCK_IS_LOOTABLE` | [`0xF99FAF219940E681`](../tools/romp/sdk-native-table/data/native_table.tsv#L6663) | Candidate | S:3481 |
| `shop`\* | `_UNLOCK_IS_NEW` | [`0x855B62159BBE9945`](../tools/romp/sdk-native-table/data/native_table.tsv#L3516) | Candidate | S:3481 |
| `clock`\* | `ADD_TO_CLOCK_TIME` | [`0x88FE2CC95483DAE3`](../tools/romp/sdk-native-table/data/native_table.tsv#L3620) | Candidate |  |
| `clock`\* | `GET_CLOCK_DAY_OF_MONTH` | [`0x3ABB7F5A20D02869`](../tools/romp/sdk-native-table/data/native_table.tsv#L1564) | Candidate |  |
| `clock`\* | `GET_CLOCK_HOURS` | [`0x3D4E6E6637D30DF7`](../tools/romp/sdk-native-table/data/native_table.tsv#L1640) | Candidate |  |
| `clock`\* | `GET_CLOCK_MINUTES` | [`0x47DC2440B1E9DDCE`](../tools/romp/sdk-native-table/data/native_table.tsv#L1930) | Candidate |  |
| `clock`\* | `GET_MILLISECONDS_PER_GAME_MINUTE` | [`0x9AFE13AD1B3472ED`](../tools/romp/sdk-native-table/data/native_table.tsv#L4096) | Candidate |  |
| `clock`\* | `VI_GET_CLOCK_EPOCH_SECONDS` | [`0xED1BC94D87027417`](../tools/romp/sdk-native-table/data/native_table.tsv#L6321) | Candidate |  |
| `empire`\* | `GET_PLAYER_WANTED_LEVEL` | [`0xF6740262543ACD06`](../tools/romp/sdk-native-table/data/native_table.tsv#L6571) | Observed |  |
| `empire`\* | `IS_PED_BEING_ARRESTED` | [`0xBA0129776F5F60C5`](../tools/romp/sdk-native-table/data/native_table.tsv#L4924) | Candidate |  |
| `empire`\* | `IS_PED_CUFFED` | [`0x436EF97A8B1AA64C`](../tools/romp/sdk-native-table/data/native_table.tsv#L1792) | Candidate |  |
| `empire`\* | `IS_PED_DEAD_OR_DYING` | [`0x7736AFC7CCE82124`](../tools/romp/sdk-native-table/data/native_table.tsv#L3177) | Candidate | T:33 |
| `empire`\* | `IS_PLAYER_BEING_ARRESTED` | [`0x9C3A7C8B37E7C516`](../tools/romp/sdk-native-table/data/native_table.tsv#L4127) | Candidate |  |
| `empire`\* | `SET_ENTITY_HEALTH` | [`0x742054EA53D89812`](../tools/romp/sdk-native-table/data/native_table.tsv#L3091) | Candidate |  |
| `empire`\* | `VI_RAISE_PLAYER_WANTED_LEVEL` | [`0x88C97E5E37D82C5F`](../tools/romp/sdk-native-table/data/native_table.tsv#L3615) | Candidate |  |
| `entry`\* | `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` | [`0x9CE61954D5D63565`](../tools/romp/sdk-native-table/data/native_table.tsv#L4144) | **Missing** | T:483, B:287 |
| `entry`\* | `GET_INTERIOR_AT_COORDS` | [`0xA3B96F8F322C9361`](../tools/romp/sdk-native-table/data/native_table.tsv#L4314) | Candidate | B:283 |
| `entry`\* | `GET_INTERIOR_FROM_ENTITY` | [`0xA89B909E4BE89767`](../tools/romp/sdk-native-table/data/native_table.tsv#L4447) | Candidate |  |
| `entry`\* | `IS_INTERIOR_READY` | [`0x2BA240376BEA9F2D`](../tools/romp/sdk-native-table/data/native_table.tsv#L1171) | Candidate |  |
| `entry`\* | `IS_PED_IN_ANY_VEHICLE` | [`0xE2DA35F466854298`](../tools/romp/sdk-native-table/data/native_table.tsv#L6028) | Candidate | T:29, B:285 |
| `entry`\* | `PIN_INTERIOR_IN_MEMORY` | [`0x4097FE9742C2CC15`](../tools/romp/sdk-native-table/data/native_table.tsv#L1725) | Candidate |  |
| `entry`\* | `REQUEST_COLLISION_AT_COORD` | [`0x9D5FCC36F5C8DF0E`](../tools/romp/sdk-native-table/data/native_table.tsv#L4156) | Candidate | B:282 |
| `entry`\* | `SET_ENTITY_COORDS` | [`0xF9F5FD94F97BC258`](../tools/romp/sdk-native-table/data/native_table.tsv#L6676) | Candidate | B:280 |
| `entry`\* | `SET_ENTITY_HEADING` | [`0xBA3B9AE430D463F9`](../tools/romp/sdk-native-table/data/native_table.tsv#L4930) | Candidate | B:281 |
| `entry`\* | `UNPIN_INTERIOR` | [`0x7EB09FAAF802E5F4`](../tools/romp/sdk-native-table/data/native_table.tsv#L3353) | Candidate |  |
| `map`\* | `BLIP_ADD_FOR_COORDS` | [`0x09692FFDAAB262AC`](../tools/romp/sdk-native-table/data/native_table.tsv#L260) | Candidate |  |
| `map`\* | `GET_HASH_OF_THIS_SCRIPT_NAME` | [`0xA3D9B69F43D36D80`](../tools/romp/sdk-native-table/data/native_table.tsv#L4318) | Candidate |  |
| `map`\* | `GET_ID_OF_THIS_THREAD` | [`0x9410969FAAADA3CB`](../tools/romp/sdk-native-table/data/native_table.tsv#L3924) | Candidate |  |
| `map`\* | `REMOVE_BLIP` | [`0xB8555AB50D3C3625`](../tools/romp/sdk-native-table/data/native_table.tsv#L4872) | Candidate |  |
| `map`\* | `SET_BLIP_SPRITE` | [`0xF812ADA38B08B2CD`](../tools/romp/sdk-native-table/data/native_table.tsv#L6620) | Candidate |  |
| `map`\* | `_SET_BLIP_LABEL_KEY` | [`0xDDBB343E2839E45E`](../tools/romp/sdk-native-table/data/native_table.tsv#L5913) | Candidate |  |
| `names`\* | `_ITEMDATABASE_LOCALIZATION_GET_NUM_LABEL_TYPES` | [`0x76EFB79531395BE1`](../tools/romp/sdk-native-table/data/native_table.tsv#L3161) | Candidate |  |
| `names`\* | `_ITEMDATABASE_LOCALIZATION_GET_NUM_VALUES` | [`0x5EC11515B677A27D`](../tools/romp/sdk-native-table/data/native_table.tsv#L2548) | Candidate |  |
| `names`\* | `_ITEMDATABASE_LOCALIZATION_GET_TYPE` | [`0x2FF8C2B53540A2BE`](../tools/romp/sdk-native-table/data/native_table.tsv#L1285) | Candidate |  |
| `names`\* | `_ITEMDATABASE_LOCALIZATION_GET_VALUE` | [`0x23129158651A9EF0`](../tools/romp/sdk-native-table/data/native_table.tsv#L960) | Candidate |  |
| `dealer` | `GET_MAX_AMMO` | [`0x85DF36CC23E9EDD3`](../tools/romp/sdk-native-table/data/native_table.tsv#L3539) | Candidate | D:96 |
| `dealer` | `GET_PED_AMMO_BY_TYPE` | [`0xAA86B93EC62DDFCE`](../tools/romp/sdk-native-table/data/native_table.tsv#L4486) | Candidate | D:97 |
| `dealer` | `GET_PED_AMMO_TYPE_FROM_WEAPON` | [`0xCD94608B80152C74`](../tools/romp/sdk-native-table/data/native_table.tsv#L5476) | Candidate | D:98 |
| `dealer` | `HAS_PED_GOT_WEAPON` | [`0x770BD74372134FD0`](../tools/romp/sdk-native-table/data/native_table.tsv#L3169) | Candidate | D:99 |
| `dealer` | `IS_PED_CARRYING_WEAPON` | [`0x2BD74AAD0D65E791`](../tools/romp/sdk-native-table/data/native_table.tsv#L1177) | Candidate | D:100 |
| `dealer` | `IS_WEAPON_VALID` | [`0xA30CCB4C6C838EE9`](../tools/romp/sdk-native-table/data/native_table.tsv#L4300) | Candidate | D:101 |
| `dealer` | `SET_PED_AMMO_BY_TYPE` | [`0xEE189281A02E1E0F`](../tools/romp/sdk-native-table/data/native_table.tsv#L6357) | Candidate | D:102 |
| `dealer` | `VI_GIVE_ITEM_TO_PED_ASYNC` | [`0xF6B90B9A3B4F8493`](../tools/romp/sdk-native-table/data/native_table.tsv#L6578) | Candidate | D:95 |
| `fitness` | `VI_GET_PLAYER_CHARACTER_HASH` | [`0x6BB683FC651CCE47`](../tools/romp/sdk-native-table/data/native_table.tsv#L2869) | Candidate | D:94 |
| `guards` | `CLEAR_PED_TASKS` | [`0xE9500D321E10C3ED`](../tools/romp/sdk-native-table/data/native_table.tsv#L6205) | Candidate | T:35 |
| `guards` | `IS_VEHICLE_SEAT_FREE` | [`0x355B131B1FAD3E4E`](../tools/romp/sdk-native-table/data/native_table.tsv#L1415) | Candidate | T:31 |
| `guards` | `SET_PED_AS_NO_LONGER_NEEDED` | [`0xC9AB631CDA6A22BD`](../tools/romp/sdk-native-table/data/native_table.tsv#L5368) | Candidate | T:41 |
| `guards` | `SET_PED_INTO_VEHICLE` | [`0x61E3F9C208A4F29D`](../tools/romp/sdk-native-table/data/native_table.tsv#L2617) | Candidate | T:28 |
| `guards` | `_0x5729033625EDA6F2` | [`0x5729033625EDA6F2`](../tools/romp/sdk-native-table/data/native_table.tsv#L2312) | Candidate | B:342 |
| `lot` | `IS_PED_IN_VEHICLE` | [`0xD86446245C11B5F8`](../tools/romp/sdk-native-table/data/native_table.tsv#L5789) | Candidate | T:30 |
| `lot` | `REQUEST_MODEL` | [`0x9DB903CF05D701C5`](../tools/romp/sdk-native-table/data/native_table.tsv#L4164) | Candidate | T:23 |
| `lot` | `SET_MODEL_AS_NO_LONGER_NEEDED` | [`0xD742B065B5269106`](../tools/romp/sdk-native-table/data/native_table.tsv#L5748) | Candidate | T:25 |
| `lot` | `SET_VEHICLE_AS_NO_LONGER_NEEDED` | [`0xBE729DC69D64058B`](../tools/romp/sdk-native-table/data/native_table.tsv#L5051) | Candidate | T:42 |
| `lot` | `SET_VEHICLE_ENGINE_ON` | [`0x3465D18749B305EB`](../tools/romp/sdk-native-table/data/native_table.tsv#L1396) | Candidate | T:37 |
| `photos` | `HAS_MODEL_LOADED` | [`0x622A2E49ED7C4747`](../tools/romp/sdk-native-table/data/native_table.tsv#L2623) | Candidate | T:24 |
| `probe` | `SET_VEHICLE_ON_GROUND_PROPERLY` | [`0xFE1F80AD8D9CCCDA`](../tools/romp/sdk-native-table/data/native_table.tsv#L6791) | Candidate | T:26 |
| `rides` | `BRING_VEHICLE_TO_HALT` | [`0x61CD95DFD9F4170F`](../tools/romp/sdk-native-table/data/native_table.tsv#L2610) | Candidate | T:38 |
| `rides` | `SET_VEHICLE_HANDBRAKE` | [`0x3B1668EF6E41AE51`](../tools/romp/sdk-native-table/data/native_table.tsv#L1577) | Candidate | T:39 |
| `rides` | `STOP_BRINGING_VEHICLE_TO_HALT` | [`0x0225E7D183F9CCF4`](../tools/romp/sdk-native-table/data/native_table.tsv#L45) | Candidate | T:36 |
| `rides` | `TASK_VEHICLE_DRIVE_TO_COORD` | [`0x9A6288581D5D55D0`](../tools/romp/sdk-native-table/data/native_table.tsv#L4080) | Candidate | T:34 |
| `rooms` | `GET_GAMEPLAY_CAM_ROT` | [`0xA7D6A859FDAD2D4A`](../tools/romp/sdk-native-table/data/native_table.tsv#L4419) | Candidate | T:325 |
| `yacht` | `GET_ENTITY_SPEED` | [`0x5ACC207E04945AEF`](../tools/romp/sdk-native-table/data/native_table.tsv#L2427) | Candidate | T:40 |
| `yacht` | `GET_PED_IN_VEHICLE_SEAT` | [`0x8F49AC9944BF22DD`](../tools/romp/sdk-native-table/data/native_table.tsv#L3780) | Candidate | T:32 |
| `yacht` | `SET_BLOCKING_OF_NON_TEMPORARY_EVENTS` | [`0x9268240B607556B2`](../tools/romp/sdk-native-table/data/native_table.tsv#L3874) | Candidate | T:27 |

## Sources

[1] https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src

[2] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/crates/modsig/src/table.rs

[3] https://github.com/Leering/PandaMart/releases/tag/v7

[4] https://gta6.gg/wp-content/uploads/gta6gg-natives/index-20261129-0653901f-r2.json

[5] https://raw.githubusercontent.com/letilav0/VISE/f0e28445c64387e5fc266a31fc62cb4092ddb3ea/profiles/natives.1.0.2.1.json
