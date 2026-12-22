# PandaMart v7 on PS5: port the shop rules, not the DLL

**Partly feasible.** Start with a text catalogue and a test balance. Vicewave's script loader
accepts `.luauc`, not Windows DLLs. The PS5 table lacks one required ground query, and checkout
relies on game-specific inventory structures.[1][5] This offline review compares PandaMart `v7`
(`e1732d8`) with Vicewave `4a8a9a2`. It does not establish console compatibility.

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
accepts at most eight inputs and returns four cells. Only two of its [three linked entries](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c)
overlap: `PLAYER_PED_ID` (required) and `SET_ENTITY_COORDS_NO_OFFSET` (a different operation).

## Progress: offline shop core

[`compat/pandamart`](../compat/pandamart) is a dependency-free `no_std` library. It ports
all 999 settings and the 16 `shopconfig.rs` tests from v7 [4]. The tests regenerate the
shipped INI from the tables and compare it with an independent fixture. Five more tests
cover TSV validation, price lookup, parse limits and test purchases.

```sh
cd compat/pandamart                    # rustup reads rust-toolchain.toml (1.100.0)
# On Apple Silicon install Rosetta and run: rustup target add x86_64-apple-darwin
./test.sh                              # x86-64 Linux or macOS
./build.sh                             # x86_64-unknown-none release rlib, not a menu link
printf 'price cat\nbuy cat\nbuy dog\nsell cat\n' | cargo run --locked --offline --example shop
```

`Catalog::parse` borrows model names from a TSV (up to 147 unique vehicles); `bundled()`
uses the v7 list. The 171 dealer orders come from `shopdealerstock.rs` and
`shopdealerluxury.rs`. `Config::parse` resets fixed arrays before each INI, streams faults
and skips numbers longer than 512 bytes after stripping separators and currency signs.
`Config::price` distinguishes unknown keys from zero. Without a title price, models fall
back to `unsold_vehicle`, except for the two yachts. `default` clears an override.

`Shop::execute` accepts `price`, `buy` and `sell` followed by a dollar key, model or
`dealer_` ID. The host example starts with $3,000. It tracks one order per key and refunds
the purchase price. Only the host examples and tests use `std`. Nothing connects to the phone,
game, console or story saves. The v7 release notice [2] covers the imported shop sources,
TSV and INI under [MIT](../compat/pandamart/LICENSE-PandaMart-MIT.txt); see also the
[dealer data credits](../compat/pandamart/WARDROBE-NOTICE.txt).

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
The host supplies `gamepad` and `pad.is_down`; [menu glue](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c)
still needs to supply them. Host memory checks do not prove shared arena headroom on PS5.

## WP4a: text shop on the host

Run `./menu/test.sh` from `compat/pandamart` with CMake, Clang and the pinned Rust
host toolchain. It compiles [shop.luau](../compat/pandamart/menu/shop.luau) to bytecode
with the bundled compiler, then runs the real VISE bindings and Luau VM. To instrument
C code, append `-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all`.

The [host](../compat/pandamart/menu/host.c) supplies `g_padButtons` and a process-local
transport between the menu's `fs_client.c` / `tick_rpc.c` and the loader's `bridge.c`.
A fresh directory under `target/` is the loader root and is removed on exit. Only this
trusted, single-VM fixture registers the [C adapter](../compat/pandamart/menu/shop.c):

- `vise.on_tick` opens the shop, then polls the mailbox and samples button edges.
  Up/down select `cat`, `dog`, `bmx` or `dealer_743d4f54`. Left/right select buy/sell.
  Cross trades after a quote is visible. Circle takes priority and closes the shop.
  `vise.log` reports changes, e.g. `PandaMart | buy cat $23 | $2977 | owned`.
- The [Rust host adapter](../compat/pandamart/menu/core.rs) parses the read-only
  `/data/leonida/pandamart/pandamart.ini` (up to 128 KiB) and runs `Shop::execute`.
  It restores purchases against $3,000, not a balance read from disk. Private
  `test-state.bin` in that directory stores `PM01` and four little-endian `u32` values
  in the order above: zero for absent, otherwise price plus one. Only a missing file
  starts fresh. Bad state, changed purchase prices or INI faults stop the shop.
- Busy posts retry on later ticks. Reads resume at the received offset, rejecting stalls,
  size changes and overflow. A trade becomes visible only after a full write receipt.
  Closing drops unposted work, not a write already posted. Cancellation, errors and
  `vise.on_unload` release host focus. Late replies cannot call the old VM.

## Work packages and acceptance tests

1. **Host reference (tested).** Rust 1.100.0 on macOS (`rustc --test --edition=2024`): all 16
   upstream `shopconfig.rs` tests passed, including bad input, duplicates and INI round trips.[4]
   The harness used `larp-core/src/given.rs`, `shopmoney.rs:150-160`, `shopdealer.rs:14-92`,
   both dealer tables and all 147 `vehicles.tsv` rows, not production file I/O.[1][4]
2. **Price lookup (offline).** Parsing and lookup now run in the same `no_std` core above.
   A future menu adapter needs a bounded `extern "C"` interface with caller-owned buffers
   and error codes. Measure parser stack use before running it on a script thread.
3. **Menu link.** Repeat `tools/rust-probe/run.sh --menu` from `70a604f`. Both
   `x86_64-unknown-none` and `x86_64-unknown-freebsd` linked an integer function only.[3]
   Prefer the former (System V ELF), PIC, no red zone, `panic=abort`. Check unresolved symbols,
   stack and image size. Only add `alloc` with a capped allocator and measured arena headroom.
4. **Text shop. WP4a tested offline** (above): purchase, refund, insufficient funds, cancel,
   focus release, busy mailbox, short reads and private file round trips. **WP4b pending:**
   replace host `std` / heap use with measured bounded storage, link the real core, and
   register the capability in the script manager. Wire the MDSL entry, [script tick](ARCHITECTURE.md),
   [pad focus](../LeonidaMenu/src/pad.h) and status display. Verify input isolation, unload
   and recovery from interrupted [file-service](../LeonidaMenu/src/fs_client.h) writes.
   The host flag does not mask game input; a truncating write is not crash-atomic.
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
