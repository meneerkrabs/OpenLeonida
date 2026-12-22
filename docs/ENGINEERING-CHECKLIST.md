# Engineering checklist: PS5 menu and Luau

Before changing a component or accepting a console run, check the
[ownership boundaries](ARCHITECTURE.md) and compare the
[assumptions](ASSUMPTIONS.tsv) against the exact build. `verified` covers only
the statement in that row. Source and host checks do not prove PS5 behavior.

## Before boot

- [ ] **Reproducible build.** Run
  [`bash build/build.sh`](../tools/romp/vise-luau/build/build.sh) from
  `tools/romp/vise-luau` twice with the same SDK, compiler and fixed `SOURCE_DATE_EPOCH`
  (check the `MENU_SOURCE_DATE_EPOCH` and `LOADER_SOURCE_DATE_EPOCH` overrides). Require
  the embedded menu to match and both `MENU_SHA` and `LOADER_SHA` checks to pass. Explain
  any change before updating the pins.
- [ ] **LeonidaLoader.** Use `llvm-readelf -lW` on the menu ELF. Round the maximum
  `PT_LOAD` end (`p_vaddr + p_memsz`, including BSS) up to **16 KiB** (`0x4000`), not the
  host page size. Compare the result with `heap - image` in the loader's `IMAGE` log.
  Check the actual arena size separately.
- [ ] **LeonidaMenu.** [`menu_entry`](../LeonidaMenu/src/runtime.c) runs without CRT
  startup. Do not rely on C++ static constructors. Inspect `.init_array` and `.ctors` in
  objects and the final ELF (`llvm-readelf -SW`); require explicit initialization before
  first use for every dependency. A clean link alone cannot prove this.
- [ ] **Stack.** Last reported frames: `luau_load` **1224 B**, `install` **8768 B**; load
  path **~15.9 KB**. These are a comparison point, not a budget. Rebuild with target flags
  and `-fstack-usage`, retain the `.su` files and sum simultaneously live frames. Measure
  stack headroom on the actual tick thread before claiming it fits. The PS5 stack limit is
  **unknown**.

## First script on a cold boot

- [ ] **VISE glue / Luau host.** Keep VM work on one serialized menu tick, with no worker
  threads. Trace thread ID and entry depth; reject overlap or re-entry. After
  `OL_CTRL_VISE_GO`, check `0x20` (arena accepted), not `0x21` (rejected). Before
  `lua_newstate`, verify `SizeClassConfig`: `0xE0` means explicit
  `luaM_init_sizeclass_config()` was needed, `0xE1` means ready, `0xE2` fails the check.
- [ ] **Script manager.** Save `vise ticks/code` around load. `0x23` means manager
  initialized, `0x39` precedes bytecode load, `0x33` means it returned successfully.
  `0x25` precedes the first dispatch. Require increasing script ticks **and** the expected
  script result. A sampled code can miss intermediate steps; it does not identify a crash
  cause by itself. See the
  [code map](../tools/romp/vise-luau/menu-link/src-vise/vise_script_manager.c) and
  [glue](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c).
- [ ] **Script output.** In `/data/leonida_loader.log`, start at the new `loader build`
  line. With only [example.luauc](../tools/romp/vise-luau/tests/scripts/example.luauc)
  on a clean start, expect increasing `vise ticks/code <ticks> 37 0` **and** these
  lines in order (other loader messages may appear between them):

  ```text
  vise log 1 deck-plugin loaded
  vise log 2 1
  vise log 3 2
  vise log 4 3
  ```

  The first number is the shared host-log sequence (uint32, wrapping through zero),
  not the tick count. The plugin banner alone does not prove a script ran. The last
  field is the script's own counter here; other scripts and host diagnostics can
  shift the sequence. A gap means incomplete evidence, not necessarily a missed tick.
  The [CTRL ring](../LeonidaMenu/src/vise_log.h) uses `+0x1c4` for `VLG1`, `+0x1c8`
  for the published sequence and `+0x1cc` for the latest write started. At `+0x220` it
  retains the newest eight messages (one per callback, first 48 bytes). The
  [loader](../LeonidaLoader/source/vise_log_reader.h) samples every bridge turn
  (~50 ms), skips overwritten records and renders non-printable or non-ASCII bytes
  as `?` so script text cannot forge a second log line. Run the
  [offline E2E](E2E-CI.md) separately; it is not console evidence.
- [ ] **libc arena.** The
  [allocator](../tools/romp/vise-luau/libc/src/ol_freestanding_luau_libc.c) is not
  thread-safe. Install the loader arena before allocations; only an empty fallback can be
  replaced. Since `1642cf5` the [loader](../LeonidaLoader/source/main.c#L105-L112)
  has requested **576 KiB shared** after the variable-size image because
  [`shop.luauc` hit the old limit](PANDAMART-CONSOLE.md#earlier-standalone-luau-script-930-rows).
  The 512 KiB arena at `4b2d27b` and 1 MiB arena at `ee280ba` are historical. The glue
  sets a separate **1 MiB `memory_limit` per VM** (manager default: 4 MiB). A cap reserves
  nothing. Record `vise arena cur/peak/size` during startup and reload. On `0x51` (denied)
  or `0x52` (VM out of memory), compare the VM peak with total usage, including menu
  buffers, bytecode copies and overlapping VMs.

## Regression and handoff

- [ ] Check the `host-tests` and `cross-build` jobs in [CI](../.github/workflows/ci.yml).
  From `tools/romp/vise-luau`, run `bash scripts/run_all_host.sh` and
  `bash libc/tests/run.sh` on macOS. Check normal and ASan/UBSan results, including bad
  input and script isolation. The fixture uses `loader/src`, not `menu-link/src-vise`; the
  VM objects are not sanitizer-instrumented. For table changes check
  [Native DB CI](../.github/workflows/nativedb.yml).
- [ ] One writer per file. Stage only owned paths, `git pull --rebase` before push and
  repeat affected checks. Attach commit, build hashes, test command and log line to each
  claim. For PS5 claims include a console measurement or log from that build; otherwise
  mark **unknown**.
