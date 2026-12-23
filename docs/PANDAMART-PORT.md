# PandaMart v7 on PS5: port the shop rules, not the DLL

**Partly feasible.** Start with a text catalogue and a test balance. Vicewave's script loader
accepts `.luauc`, not Windows DLLs. The PS5 table lacks one required ground query, and checkout
relies on game-specific inventory structures.[1][5] This offline review compares PandaMart `v7`
(`e1732d8`) with Vicewave `4a8a9a2`. It does not establish console compatibility.

For gameplay beyond quotes and test purchases, see the [v7 behaviour roadmap](PANDAMART-V7-BEHAVIOUR-PORT.md), starting with the cruise ship.
The [wallet and save-profile core](PANDAMART-WALLET-CORE.md) tests checkout, BuckMe and daily income separately on the host.
The [app and navigation core](PANDAMART-APP-CORE.md) replays phone pages, wallet-dependent actions and explicit GPS requests offline.
The [yachts core](PANDAMART-YACHTS-CORE.md) replays crew and deck-pack charges, the one-time delivery correction and the owner's berth recall on the [personal vehicles](PANDAMART-VEHICLES-CORE.md) identities; no hull is moved or crew made outside the host tests.
The [lot and hangar core](PANDAMART-LOT-CORE.md) replays parking and taking out street cars at Vice Dock, the airfield deed, aircraft pickup and airport access of slice 4b offline; nothing is spawned, moved or saved outside the host tests.
The [homes core](PANDAMART-HOMES-CORE.md) replays ways in, rooms, fixtures, staff, sleeping and eating and the cash stash of slice 6a offline; nothing is spawned or moved outside the host tests.
The [furniture core](PANDAMART-FURNISH-CORE.md) replays the Pandakea preview, buy on place, move, store and reset half of slice 6b offline; it spawns, charges and saves nothing outside the host tests.
The [living core](PANDAMART-LIVING-CORE.md) replays the daily stamina gain, the pinned weight, the protagonist wardrobe and the per-home pets of slice 6b offline; no stat, item, ped or prop is changed outside the host tests.
The [businesses core](PANDAMART-BUSINESSES-CORE.md) replays deeds, tiers, elapsed in-game days, payouts and storefront collection of slice 7 offline; no game money moves.
The [drugs and empire core](PANDAMART-EMPIRE-CORE.md) replays the business gate, timed stock, the Stash Bag, sales, loss and unpaid proceeds of slice 8 offline; no inventory is touched.
The [Panda Key core](PANDAMART-ISLAND-CORE.md) replays the island deeds, bulk sale, couriers, vault collection and patrol of slice 9 offline; nothing is spawned or paid in the title.
The [bribes core](PANDAMART-BRIBES-CORE.md) replays the paid wanted clear, the timed police look-away, the cleared road with its police vans across the side roads, the deck hold, the airport warning and the ceiling restore of slice 10 offline; no wanted level, police, entity or traffic is changed.
The [guards core](PANDAMART-GUARDS-CORE.md) replays hiring, wages, following, seats, combat, duty and release of slice 11 offline; no ped, group or game money is touched.
The [services core](PANDAMART-SERVICES-CORE.md) replays the chauffeur and helicopter booking, PandaMed and the dealer truck of slice 12 offline; nothing is spawned or granted outside the host tests.

## Workspace and platform split

`cargo metadata --offline --no-deps --format-version 1`: 21 root members, 527 `.rs` files,
430,480 physical lines (tests and comments included, counted once by directory).[1] Including
`larp-launcher` (11,630 lines, separate), all 542 Rust files matched `source.zip` ignoring CRLF.[2]

| Directory / role | Package and approximate Rust lines |
| --- | --- |
| `apps/` | `larp` 105,962; `phonemod` 804; `phonemod-setup` 168 |
| DLL adapters in `crates/` | `phonemod-loader` 1,462; `phonemod-hle` 3,523; `phonemod-gpu` 471 |
| Resolver and shared utilities | `modsig` 1,877; `larp-core` 878; `larp-i18n` 1,157 |
| Runtime | `larp-loader` 6,908; `larp-pe` 601; `larp-game` 9,354; `larp-hle` 50,764 |
| Rendering | `larp-gpu` 164,619; `larp-shader` 68,599; `larp-pipeline` 301; `larp-ultrawide` 2,553 |
| Formats and tooling | `larp-formats` 9,558; `larp-deflate` 134; `larp-opus` 271; `larp-tracy` 516 |

`cargo build --locked --release -p phonemod` builds the `cdylib` shipped as `phonemod-v7.dll`.[2]
`apps/phonemod/src/lib.rs` includes the shop, business and save modules from `apps/larp/src` by path.
The three adapters replace `larp_loader`, `larp_hle` and `larp_gpu`.[1] Unlike `linux/` (Wine/Proton),
`pengvin/Cargo.toml` reuses the four mod packages for `libphonemod.so`. Its `pengvin_mod_entry` offers
start/tick/stop, key, pad and overlay callbacks. It still needs title resolution and shop hooks;
Linux gameplay is unverified.[1][2][6]

## VODKA boundary

- **Loading:** `apps/larp/src/mods.rs` calls `LoadLibraryW` before title startup. VODKA passes
  no API table for hooks, memory, natives, input or saves. `DllMain` calls `front::attach`, which
  creates a Win32 mutex and starts a worker that waits for the title. The seven XInput proxy
  exports are unused in `mods/`.[1][6]
- **Tick:** normally a detour runs the shop after `PLAYER_PED_ID`. Standalone ViceHook instead
  supplies `scriptRegister`/`scriptWait` for updates and `nativeInit`/`nativeCall` for the player
  handle only (`vicehook.rs`). `phonemod-loader` implements `detour_found` and `patch` using
  `VirtualProtect`; `shop::lend_costs` replaces the live cost table.[1]
- **Input and display:** `phonemod-hle` wraps GameInput pad and keyboard reads, filters them
  while the phone owns focus and draws via a Win32/GDI window or a D3D12 barrier hook.
  `visephone.rs` optionally uses `vise_core_get_gameui_api` (Game UI v1 C ABI) for phone apps,
  pictures and events. This is neither a Luau script nor VISE plugin registration.[1][6]
- **Files:** environment and optional `phonemod.ini` set paths and switches; `pandamart.ini`
  holds prices and `catalog/` holds pictures. `modsave.rs` uses XGameSave load and commit events
  to match cash snapshots to separate `phonemod-saves/state-<container>.txt` files.[1][4][6]

## Native coverage is not call compatibility

`crates/modsig/src/table.rs` has 519 entries: 439 distinct `native(...)` IDs and 80 other
entries (59 masked signatures, 21 pinned to build `1794606036`). Two extra `Scope::Native`
IDs are search anchors only.[5] `front.rs` refuses to start the mod if `modaddr.rs` cannot
resolve all 11 `CORE` groups: 66 IDs **plus 28 other entries**, nine for `lot_layout` alone.[1][6]

Join the fourth `native(...)` argument as a `u64` (three literals have 15 hex digits) to `natives.hash`
in `gta6_natives.db` and column two of [native_handlers.tsv](../tools/game/native_handlers.tsv), never by name or Xbox address.[5]

| Declared IDs | SQLite rows | SQLite with address | PS5 TSV | Linked VISE `kEntries` |
| --- | ---: | ---: | ---: | ---: |
| All 439 | 439 | 433 | 433 | 2 |
| Required 66 | 66 | 65 | 65 | 1 |
| Other 373 | 373 | 368 | 368 | 1 |

All IDs exist in SQLite. These six lack both a database address and a TSV handler:

| Hash | PandaMart name | Group |
| --- | --- | --- |
| `0x9CE61954D5D63565` | `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` | **entry (required)** |
| `0xEB31C3C7A18DFDD6` | `GET_FRAME_TIME` | cruise_reads |
| `0x030EFF3E882056A7` | `GET_FRAME_COUNT` | cruisedeck |
| `0x582C0998B0981713` | `GET_GAME_TIMER` | cruisedeck |
| `0xD3CF049D2B06083D` | `_CREATE_INTERACTION_PROMPT_WITH_PARAMS` | hud |
| `0x27059BE8B91651C9` | `IS_THREAD_ACTIVE` | rooms |

`modsig` resolves IDs against the title; `modaddr` maps legacy keys to handlers. `shop::call`
uses an `extern "win64"` handler with 32 input cells and four results. `shopentry.rs:736`
passes nine cells to `SET_ENTITY_COORDS`.[1] The [Vicewave backend](../tools/romp/sdk-integratie/include/ps5_vise_backend_openleonida.h)
accepts at most 16 inputs and returns four cells. Only two of its [three linked entries](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c)
overlap: `PLAYER_PED_ID` (required) and `SET_ENTITY_COORDS_NO_OFFSET` (a different operation).

## Progress: offline shop core

[`compat/pandamart`](../compat/pandamart) is a dependency-free `no_std` library. It ports
all 999 settings and the 16 `shopconfig.rs` tests from v7 [4]. The tests regenerate the
shipped INI from the tables and compare it with an independent fixture. Additional tests
cover TSV validation, price lookup, parse limits, test purchases and the public price lists.

```sh
cd compat/pandamart                    # rustup reads rust-toolchain.toml (1.100.0)
# On Apple Silicon install Rosetta and run: rustup target add x86_64-apple-darwin
./test.sh                              # x86-64 Linux or macOS
./build.sh                             # freestanding rlib, C ABI staticlib and frame checks
printf 'price cat\nbuy cat\nbuy dog\nsell cat\n' | cargo run --locked --offline --example shop
```

`Catalog::parse` borrows model names from a TSV (up to 147 unique vehicles); `bundled()`
uses the v7 list. The 171 dealer orders come from `shopdealerstock.rs` and
`shopdealerluxury.rs`. `Config::parse` resets fixed arrays before each INI, streams faults
and skips numbers longer than 512 bytes after stripping separators and currency signs.
`Config::price` distinguishes unknown keys from zero. `default` clears a model override;
the two yachts use their settings, the Submersible its known title price and other models
the offline `unsold_vehicle` fallback. There is no live price lookup.

`Shop::execute` accepts `price`, `buy` and `sell` followed by a dollar key, model, `garage_poster`
or `dealer_` ID. The host example starts with $3,000. It tracks one order per key and refunds
the purchase price. Only the host examples and tests use `std`. Nothing connects to the phone,
game, console or story saves. The v7 release notice [2] covers the imported shop sources,
TSV and INI under [MIT](../compat/pandamart/LICENSE-PandaMart-MIT.txt); see also the
[dealer data credits](../compat/pandamart/WARDROBE-NOTICE.txt).

The [offline cruise ship](PANDAMART-SHIP-CORE.md) is a separate host crate under
`compat/pandamart/ship`. It uses this catalogue for ownership and upgrades, runs the
six captain routes and the v7 waypoint planner, and does not link into the menu.
`./test.sh` also runs its tests.

### v7 price comparison

The [crosswalk](../compat/pandamart/tests/page_prices.tsv) covers all 73 rows from ten price
lists and three rate cards: 68 numeric rows (84 dollar figures including range endpoints,
daily amounts and rounding), a free poster, two inclusions (captain and bed), no staff wage
and one title-price rule.[7] Count each row once, not each SKU. The tests check both built-ins
and the shipped INI, including the eight formerly unpriced garages, 35 lb kettlebell, bribe
examples and combined guard fees and wages.[9][10][12]

- **65 to 67 full matches out of 69 priced rows** (including free). `submersible = default`
  now quotes the recorded $5,250,000 instead of $5,400. The host shop accepts `garage_poster`
  as free decor. It is not an INI key or a row in the menu's INI browser. No override or shipped
  default changed.[9][11]
- **One partial match, one unknown.** The page groups condo and beach-house housekeeping at
  $30,000. v7 places Vice Seven Condo in `housekeeper_mid` ($20,000), the beach house in
  `housekeeper_upper` ($30,000). Keep v7. The $34,750 green sports car has no model name in
  the Markdown; do not assign its price to an arbitrary vehicle.[7][9]
- **Extras.** The lists omit 840 whole-dollar settings, eight daily and 14 per-unit rates
  (vehicle and dealer overrides excluded). `cruise_security` ($2M), `cruise_party` ($500k)
  and `cruise_stash` ($250k) are real v7 upgrades in both `shopconfig.rs` and `shopcruise.rs`.[4][8]

From `compat/pandamart`, run `python3 tests/check_price_lists.py PAGE.md` on a saved Markdown
extract and `cargo test --locked --offline --test page_prices unlisted_dollar_settings -- --nocapture`
to list the extras. The free switch and exact shortfall message are UI behaviour, not prices.[7]

## Luau shop core

The standalone [shop.luau](../tools/romp/vise-luau/tests/scripts/shop.luau) needs no Rust
adapter. It embeds the 915 whole-dollar keys, 147 models and 171 dealer orders from the
v7 fixture and TSV. Up/down select a row, left/right change page, Cross buys and Circle
sells. `vise.input.pad_just_pressed` prevents repeats. `vise.log` shows the first quote
and each action, e.g. `buy $1500 bal=$1500 cat`. Reloading resets ownership and the
$3,000 test balance. No INI parser, non-price settings, game calls or persistence.

From `tools/romp/vise-luau`, run `bash scripts/run_all_host.sh` to check the embedded
data, compile `build/vm/shop.luauc` (`luau-compile --binary -O0 -g0`) and exercise both
[command tests](../tools/romp/vise-luau/tests/shop_test.luau) and [pad input](../tools/romp/vise-luau/tests/shop_fixture.c)
through the menu script manager on the host. The fixture visits every page using the
menu's incremental GC. Regenerate data with `python3 scripts/shop_catalog.py`.
For this standalone chunk, [console evidence](PANDAMART-CONSOLE.md#earlier-standalone-luau-script-930-rows)
covers the first quote, not controller input.
The following built-in is a separate script with four tradable test items. It does **not** give file-loaded
scripts a pad provider or a PandaMart API.

## WP4b: built-in test shop (offline)

From the repository root, with the pinned Rust toolchain, LLVM, Clang and CMake:

```sh
compat/pandamart/menu/test.sh
compat/pandamart/menu/test.sh -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
python3 -B tools/menudsl/generate.py --pandamart --out build/pm
# With the same SDK, LLVM and unpatched Makefile as the VISE build:
PANDAMART=1 WORK="$PWD/build/pm-vise" bash tools/romp/vise-luau/build/build.sh
```

The [build](../tools/romp/vise-luau/build/build.sh) checks a separate pair of ELF pins,
exactly one embedded menu definition and one compiled [shop script](../compat/pandamart/menu/shop.luau),
then compares the loader's menu blob. An ordinary build keeps all 930 release rows and its
original binaries. `--pandamart` appends two reviewed rows to **Lua/Luau Plugins Menu**
(932 rows, 101 pages). Use the matching definition: an authorized 930-row file override
can omit the shop. No new opcode, script path or handler address is read from the blob.

- **Registration.** The VISE manager installs `@builtin/pandamart` from compiled-in bytes.
  Only this slot gets the private [adapter](../compat/pandamart/menu/shop.c). A file or CTRL
  provider cannot claim its name or replace it. Loading is idle. `PandaMart (test)` requests
  focus; `PandaMart status` immediately below is read-only. Missing VM, disabled scripts or
  a missing adjacent status row make the action unavailable rather than starting a blind trade.
- **Controls and display.** The menu must be open on the action, with no competing game UI
  or keyboard. The pad hook masks L1/R1, the D-pad, Cross and Circle before normal menu
  handling and game delivery. Short taps survive until the script tick; held presses do
  not repeat. Circle wins and closes. Losing focus cancels even between ticks. Opening
  scrolls the quote into view even at six rows. Only the displayed action label changes:
  the underlying action and RPC key remain `PandaMart (test)`.
- **Test inventory.** Start in `test` with `cat`, `dog`, `bmx`, `dealer_743d4f54` in that
  order. Up/down choose an item, left/right choose buy/sell. Cross trades only after a
  quote and only here. The second row shows e.g. `buy cat $23 | $2977 | owned`.
- **Bounds.** The [freestanding ABI](../compat/pandamart/menu/core.rs) takes a fixed-address,
  zeroed, 8-byte aligned 32 KiB workspace from C and a separate read-only INI (128 KiB max).
  No Rust heap, file pointers retained or VM pointers returned. Errors: invalid state (1),
  insufficient funds (2), already owned (3), not owned (4), bad arguments (5), invalid INI
  (6), prices unavailable (7). Rejected INI content invalidates the previous prices.
  `build.sh` checks x86-64 stack reservations for `pm_load` and `pm_execute` (152 and 1,656
  bytes respectively, 2 KiB limit per entry, **not** transitive stack depth). Parser rules
  and order prices are derived at compile time, leaving writer-only metadata out of the ELF.
- **Persistence.** The script tick reads `/data/leonida/pandamart/pandamart.ini` through the
  file service. Busy posts retry; stalled or inconsistent reads and invalid INI fail closed.
  `test-state.bin` in that directory is `PM01` plus four little-endian `u32` words in the
  order above (zero = absent, otherwise paid dollars + 1). Replay against $3,000, never a
  saved balance. Missing file means new inventory. A wrong length, version, impossible order
  or changed paid price resets **in memory** with `inventory reset`. A transport error is
  not corruption. Only the next explicit trade replaces the file, and the UI commits only
  after a full receipt. Writes truncate; recovery is validation on open, not atomic rollback.
  Closing drops unposted work, not a posted write. Late replies cannot call the old VM.

### Catalog and cruise ship (opt-in build, host tested)

**L1/R1** cycle categories, resetting to the first row in buy/quote mode. **Up/down**
wrap through the current category. Outside `test`, **left/right** jump to the first row
of the previous/next 12-item page, including a short last page. Only the current item's
INI key and whole-dollar price are rendered. The heading shows the category, row/total
and `owned` for a held test item, `insufficient` above the remaining test balance or
`quote` otherwise. These categories are **read-only**, including the four test aliases.
Cross does nothing; the C and Rust adapters also reject trades outside `test`.

On the matching **932-row catalog build**, open **Menu DSL → Plugin Loader Menu →
Lua/Luau Plugins Menu → PandaMart (test)**. Wait for the cat quote, then tap **R1 five
times**, releasing between taps: `vehicles` → `homes` → `garages` → `yachts` →
`cruise_ship`. With the [default INI](../compat/pandamart/tests/pandamart.ini), expect
`cruise_ship 1/7 | insufficient` above `cruise_ship $15000000`. Down visits the terrace,
gym, crew, security, party and stash. Circle exits. Older 932-row four-item builds do
not have this navigation. No game purchase or ownership is implied; see [WP5b-1](PANDAMART-WP5.md#wp5b-1-managed-shop-probes-host-only).

The [compile-time index](../compat/pandamart/src/config/browse.rs) covers 1,233 distinct
keys in 17 priced categories: 915 `dollars` settings, 147 models in `vehicles` and 171
`dealer` orders. The four `test` shortcuts are not extra SKUs. Non-price settings such
as wages and durations do not become offers. A readable INI is still required: an empty
or partial file keeps omitted keys at bundled defaults. An override such as
`cruise_ship = 1234` changes the quote on next open, **not** the checkout restriction.
The embedded script receives counts, never lists or per-item strings.

### WP4a host fixture

The [host fixture](../compat/pandamart/menu/host.c) now drives generated MDSL, the
actual script manager and bindings, Luau VM, `Shop::execute`, `fs_client.c` / `tick_rpc.c`
and the loader's `bridge.c` under a disposable root. It tests unavailable and foreign scripts,
modal input, a narrow window, failed I/O and every truncated prefix (0–19 bytes), oversized,
wrong-version and invalid-price records, followed by a clean save and reopen. It supplies
pad samples at the filter boundary; it does not run console hooks or render a screen.

The offline build gates the mapped image below `0x300000`. With the 576 KiB heap the
second v0.6 host batch maps `0x2fc000` (`0x38c000` including heap), below the earlier
failed `0x390000` allocation but above the standalone build's `0x354000` including heap. This does not establish console headroom. The
[PS5 retest of `28d8bd8`](PANDAMART-CONSOLE.md#retest-on-28d8bd8-loader-allocation-failed-before-menu-startup)
failed at loader allocation in three fresh sessions, before the VM ran. The earlier
working pair had the same rounded allocation size. The owned-quote fix below still
needs a console test.

### Owned quotes under memory pressure

In the [earlier console run](PANDAMART-CONSOLE.md#wp4b-remote-play-on-the-opt-in-build), `saving` and a previous item could
survive a failed refresh. The old script changed row or mode **before** concatenating the
quote and its `PandaMart | ` log prefix. A host trace of the first owned quote reached
`luaV_concat` → `newlstr` → `newclasspage` twice. Each request was 16,360 bytes, not
just the length of the string. The manager reports `memory limit` both for a per-VM
limit and for an allocator refusal. A successful idle tick reset its consecutive-error
counter, so isolated failures did not disarm Cross. The Rust price lookup used no heap.

A separate host replay used the [freestanding allocator](../tools/romp/vise-luau/libc/src/ol_freestanding_luau_libc.c)
with a 576 KiB arena and the menu's 1 MiB per-VM limit. Reservations brought live payload
to the logged 562,048 bytes just before the first owned quote. The old shop got one page
and failed on the next (`@builtin/pandamart: memory limit`). With the fix, payload stayed
at 562,048 through 4,000 item/mode changes and returned to zero after releasing the
reservations and shutting down. This models pressure, not the exact console heap layout.

The adapter formats into reusable C buffers, checks the 42-character heading and
48-character quote budgets, then logs and redraws only changed content. A failed
built-in tick disables only this slot immediately, drops focus and marks both rows
`Unavailable` until the manager restarts. A posted write can still complete; never infer
rollback from a missing quote. Neither the loader heap nor the generic watchdog changed.

`menu/test.sh` applies a stricter gate: it rejects **all** VM allocation requests from
the buy receipt through a repeat of the same quote, 1,000 sell/down/buy/up cycles
and four complete catalog walks (4,936 more changes including returns to `test`).
It checks text and caption limits, redraws, stable peak, no growth and zero requests,
then sells the cat. A separate forced allocation failure after a selection change checks
that Cross cannot trade. These tests do not verify a new build on the console.

## Work packages and acceptance tests

1. **Host reference (tested).** Rust 1.100.0 on macOS (`rustc --test --edition=2024`): all 16
   upstream `shopconfig.rs` tests passed, including bad input, duplicates and INI round trips.[4]
   The harness used `larp-core/src/given.rs`, `shopmoney.rs:150-160`, `shopdealer.rs:14-92`,
   both dealer tables and all 147 `vehicles.tsv` rows, not production file I/O.[1][4]
2. **Price lookup (offline).** All 999 v7 settings and 171 dealer quotes are checked
   against the source tables, including the distinction between unpriced and free.
3. **Menu link (offline).** The integer-only probe [3] is now followed by a full
   `x86_64-unknown-none` static library link (PIC, no red zone, `panic=abort`).
4. **Text shop (WP4a + WP4b).** The host tests cover registration, input ownership,
   display, checkout, refund, persistence and recovery. The [earlier PS5 trial](PANDAMART-CONSOLE.md#wp4b-remote-play-on-the-opt-in-build)
   confirmed controller input, both trades and a reopen with empty inventory. The
   status row went stale; the subsequent fix still needs a console retest.
5. **Game integration.** [WP5a](PANDAMART-WP5.md) maps v7 services and tests a typed,
   read-only `PLAYER_PED_ID` wrapper over `invoke_native` on the host. Keep per-feature
   requirements instead of the all-or-nothing `CORE` check.
   A handler address proves neither layout nor behavior. Verify handles, vectors, output buffers
   and effects per feature. Reject oversized calls. No raw writes, PC patches or Xbox offsets.
   Defer ground placement, real payments, slot matching and phone rendering until independently
   verified. Before reuse, check `NOTICE.txt` for MIT files, GPL-3.0-or-later code and asset rights.[2]

## Sources

[1] https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c — PandaMart v7: source tree

[2] https://github.com/Leering/PandaMart/releases/tag/v7 — PandaMart v7: release and build assets

[3] https://github.com/meneerkrabs/Vicewave/blob/70a604ff6def0c13466815fe4626d742bc64ad43/docs/RUST-FEASIBILITY.md — Vicewave: freestanding Rust link probe

[4] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shopconfig.rs — Price parser and upstream tests

[5] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/crates/modsig/src/table.rs — Resolver entries

[6] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/phonemod/src/front.rs — Windows and PengVIn startup

[7] https://leering.github.io/PandaMart — PandaMart public price lists and rate cards

[8] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shopcruise.rs — PandaMart v7: cruise upgrade packs

[9] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shoppacks.rs — PandaMart v7: home classes, staff and garage decor

[10] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shop.rs — PandaMart v7: garage defaults and title prices

[11] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shopyacht.rs — PandaMart v7: yacht and Submersible prices

[12] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shopbribes.rs — PandaMart v7: bribe pricing
