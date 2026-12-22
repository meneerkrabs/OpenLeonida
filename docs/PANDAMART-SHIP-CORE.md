# PandaMart v7: offline cruise ship

[The Rust crate](../compat/pandamart/ship) runs a voyage on the host. It does **not** spawn a ship, call a handler, touch a save, charge game money or register anything in the menu. It depends only on the existing `pandamart-core` catalogue. The dependency points **from** this `std` simulator **to** the `no_std` library, not the other way round.

## Owner and passenger

`Ship::new(test_balance)` starts unowned. `buy` reads `Config` at purchase time and subtracts the exact whole-dollar price once. A failed charge, a duplicate purchase or buying an upgrade before the ship changes nothing. A zero price is valid. `has` reports ownership; `offers` reports entitlements, not spawned props or actors.

| v7 INI key in `[cruise_ship]` | Default | Effect |
| --- | ---: | --- |
| `cruise_ship` | $15,000,000 | Captain included. Waits south of Fisher Island at `(1500, -2600)`, heading 0°. |
| `cruise_owners_terrace` | $1,500,000 | `ship:suite`: sun deck bed, sofa, sunbeds, minibar and hot tub. |
| `cruise_crew` | $750,000 | `ship:crew`: bartender, cabin steward and deck 4 receptionist. The terrace housekeeper needs **both** crew and terrace. |
| `cruise_sun_deck_gym` | $100,000 | `ship:gym`: treadmill, bench press and kettlebells. Independent of terrace. `set_gym_ready(false)` disables purchase and exercise, not ownership. |

There are two independent states. The owner action changes from `Buy` to `GoAboard` to `GoAshore`. `board()` moves the passenger from `Away` to `Deck`. From there `move_to` allows `Below` or, while stopped, `Helm`. Return via `Deck`. The captain accepts orders on deck and below, never ashore or at the wheel. The ship transitions from `Waiting` to `UnderWay`, optionally `HarbourPilot`, then `Arrived`. Going below does not stop the clock. `ashore()` cancels the voyage, retains the ship's last pose for reboarding and returns the Dalton Island jetty target `[-1104.19, -2297.34, 2.4, 30°]` for the **passenger**. Z is v7's fallback, not measured ground. Boarding is free.

In v7 the owner pose is saved as `c x y heading` and upgrades are separate fixtures. This slice keeps them in memory only. `Below` abstracts the cabins, deck 4, sun deck and other stops. It does not simulate lifts or free driving. Security, Party Boat (7.5 m/s) and shared cash stashes require moving-deck support in v7 and are outside this slice.

## Captain orders

`Ship::sail` uses the actual ordered waypoints from `shopcruise.rs:634-675`. Coordinates are XY metres, not GPS. `HOME` is the waiting position above.

| Destination | Waypoints in order |
| --- | --- |
| South of Fisher Island | HOME |
| The open sea | (2100, -2950), (2600, -3300) |
| East of Fisher Island | (2200, -2300), (2400, -1800) |
| Off Dalton Island | HOME, (-250, -3050), (-400, -3050), east of the causeway |
| Off the Keys | HOME, (900, -3600), (-200, -4600), (-1400, -5500), (-2050, -5900) |
| Port Vice City harbour | HOME, (2200, -2300), (2400, -1800), bank (2390, -1650), basin (150, -100) |

Within 500 m of a route point, prefer the requested route. Otherwise retrace the nearest route before joining the new one. Deduplicate adjacent stops within 40 m. Selecting the active fixed destination again skips to a checked landing. The pilot alone transfers between bank and basin in either direction, never sailing across the intervening land. Jump at 900 ms, allow another 700 ms for fade release and 2500 ms to settle. Inbound heading is 90°; outbound faces the next leg. New orders are locked during transfer.

`Ship::waypoint` consumes one optional marker. It does **not** set GPS like `shopwaypoint.rs`. The [v7 planner](../compat/pandamart/ship/src/chart.rs) uses the [original survey](../compat/pandamart/ship/src/shopseamap.rs), a 141 × 171 grid with 50 m spacing. It preserves open-water marks, moves coastal stops at most 300 m, rejects missing, non-finite, inland, out-of-bounds or unreachable marks and never substitutes the harbour pilot. A* and path straightening check both sides of diagonal crossings. A new marker replans from the current pose; rejection leaves the old order and ETA intact.

**Simulation boundary.** The chart describes ocean connectivity, not depth. `sail`, `waypoint` and `tick` take a separate caller-supplied sounding function. Supply `Water::Land` for dry or obstructed points, `Unknown` for a failed probe, or `Depth(m)` for measured clearance. Only finite depths of at least 3 m pass. The host checks a proposed route before committing, samples at 30 m intervals, checks up to 60 m ahead on each sailing tick and covers longer steps through the landing. A new obstruction stops the ship at the last accepted pose. This is a conservative refusal policy, **not** v7's live detour, bridge-ray or stall controller. Discrete samples do not certify every metre or the hull footprint.

`tick(Duration, water)` uses elapsed time on the original leg, not repeated rounded displacements. `pose()` reports GTA heading (`atan2(-dx, dy)`, north 0°, west 90°); `stop()` and `eta()` expose the active target and remaining time. Estimate: sailing distance / **12 m/s** plus pilot time. Points already near at planning time (40 m fixed, 18 m marker) need no travel. Otherwise the simulator reaches the exact endpoint, not the first frame inside v7's arrival radius. No acceleration, turn dynamics or frame-rate assumptions. Planning allocates, including A* scratch. The [allocation test](../compat/pandamart/ship/tests/ticks.rs) counts requests on the test thread through 4,000 moving ticks and compares with one 400 s advance. The caller's probe must also avoid allocating.

## Native boundary and next console gate

[`Effect::requires` and `Call`](../compat/pandamart/ship/src/native.rs) list the v7 native IDs for pose and waypoint reads, water/LOS, position, heading, rotation, vehicle, hull and actor creation, attachment, steering, door rotation, teleport, attached scenario animation, camera, fade and cleanup. These are dependencies, not an ABI or a complete rig. `NativeTable` is the only `NativeAdapter`: it inspects metadata and **always refuses** execution. Malformed/duplicate rows, unknown hashes, missing handlers, over-wide calls, non-native platform helpers and disconnected effects have distinct `Unsupported` reasons.

The [test](../compat/pandamart/ship/tests/native.rs) joins by the fourth `native(...)` argument in `crates/modsig/src/table.rs` against the [PS5 TSV](../tools/romp/sdk-native-table/data/native_table.tsv), never by spelling, legacy key or Xbox RVA. Of **49 distinct IDs** in this contract, **45 have a handler**. Only `PLAYER_PED_ID`, `GET_ENTITY_COORDS` and `FREEZE_ENTITY_POSITION` have prior table observations. Only `PLAYER_PED_ID` and `SET_ENTITY_COORDS_NO_OFFSET` overlap the [menu table](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c). Neither observation nor linkage proves a ship effect.

| Missing PS5 handler | v7 ID | Boundary |
| --- | --- | --- |
| `GET_FRAME_COUNT` | `0x030EFF3E882056A7` | Deck/rig frame sampling |
| `GET_FRAME_TIME` | `0xEB31C3C7A18DFDD6` | Movement timing |
| `GET_GAME_TIMER` | `0x582C0998B0981713` | Rig clock |
| `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` | `0x9CE61954D5D63565` | Wider shop ground service, not required for offline navigation. A LOS hit is not a verified floor. |

For example, the vehicle setup uses 14 v7 cells and a platform-specific task owner; player placement uses nine. The VISE backend allows eight. Neither truncating nor swapping in `SET_ENTITY_COORDS_NO_OFFSET` is valid. The optional attachment example is from `shopyacht.rs`, **not** an instruction to rigidly attach the deck. v7 moves a cosmetic hull above a hidden `speeder700gt`, with separate level contact plates. Its walking surveys, moving supports, door angles, lifts, lighting, cameras, actor lifecycles and cleanup are not reproduced here.

**Next step, separately authorised:** first verify the script-thread tick cadence and read-only player position, water height and completed downward LOS at known wet and dry points. Check failures stop the proposed motion. Then qualify model residency, a single stationary support and cleanup before testing a moving rig. No money or save writes. Budget the chart and planner separately before attempting a freestanding port. See [WP5](PANDAMART-WP5.md) and [native evidence](native-table-status.md).

## Reproduction and sources

```sh
cd compat/pandamart
./test.sh                         # parent suite and ship on x86-64
cd ship
cargo test --locked --offline
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
# Optional, with this nightly and its native target installed (Apple Silicon):
RUSTFLAGS=-Zsanitizer=address cargo +nightly-2026-10-08 test --locked --offline --target aarch64-apple-darwin --tests
```

[PandaMart v7, `e1732d8`](https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src): `shopcruise.rs` (ownership, packs, `plan`, `voyage`, `clear_water`, `put`), `shopstaff.rs:156-159,473` (crew gates), `shoprooms.rs` and `shoprooms.txt` (gym and fixtures), `shopsearoute.rs` and `shopseamap.rs` (planner, five tests and survey), `shopstretch.rs`, `shopcruise*.rs` and `ship*.rs` (rig and walking). The [release notice](https://github.com/Leering/PandaMart/releases/tag/v7) covers these sources and `crates/modsig` under [MIT, © 2026 Leering](../compat/pandamart/LICENSE-PandaMart-MIT.txt). No title assets or Windows runtime are included.
