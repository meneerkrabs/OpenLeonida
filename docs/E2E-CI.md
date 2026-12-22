# Offline menu E2E

Run from the repository root with Python 3.9+, GNU Make, Clang and Clang++
(C++17). The VM sources and example bytecode are in the repository. No SDK,
network service, console, secrets or Python packages are needed.

```sh
python3 -B tests/e2e/menu_e2e.py
python3 -B tests/e2e/menu_e2e.py MenuE2E.test_script_file_to_three_ticks
```

[Menu E2E](../.github/workflows/e2e.yml) runs Linux and macOS in parallel on
relevant pushes to `main` and pull requests. To start it asynchronously and
inspect a particular run:

```sh
gh workflow run e2e.yml --ref main
gh run list --workflow e2e.yml --branch main --json databaseId,headSha,status,conclusion
gh run view RUN_ID --log
```

## Repository pytest suite

Run the separate host tests from the repository root with Python, pytest,
Clang (also used for the v0.6 AST dump) and a C compiler. Install `rustc`
with C string literal support (tested with 1.85.1) for the two Rust probes.
Without `rustc` only those probes skip; the C dispatch checks still run.

```sh
python3 -m pytest -q tests           # system cc (GCC on Ubuntu 24.04)
CC=clang python3 -m pytest -q tests
```

In new host probes, honor `CC`, put `-lm` after sources or objects that use
math builtins, and call state-changing functions before printing their results.
C does not specify the evaluation order of `printf` arguments.

## What the boundary covers

[The Python driver](../tests/e2e/menu_e2e.py) builds a host executable once
via [the E2E Makefile](../tools/e2e/Makefile) and the existing `VM.mk` rules.
Each scenario starts a fresh process in its own temporary directory. The
executable lives in `tools/romp/vise-luau/build/e2e/`. The directory is safe
to remove for a clean rebuild.

`submit()` writes JSON-RPC to `request`. `receive()` advances the actual
loader `ol_bridge_step`, the menu `ol_menu_tick_completed` with `OL_TICK_RPC`,
then the bridge again. Only that last turn may publish `response`. The driver
checks the mailbox states, request ID and result with `mcp/menu_rpc.py`.
File requests travel in the opposite direction: a menu tick posts one, the
loader performs host file I/O, and a later tick runs the callback. Turns are
explicit, not sleeps or a race between threads.

| Scenario | What a pass proves |
| --- | --- |
| `test_open_switch_and_close` | Not ready before tick one; nonce and first tick reported. `menu_state` opens, jumps from the root to Teleport (11) and Saved locations (47), rejects an invalid page without leaving 47 and closes. |
| `test_saved_teleport_via_file_service` | `save_location` queues a v0.6 XML write, refuses a second pending save, then lists and reads the folder. The test changes Z on disk before reload, parses `saved_locations` with the real client parser and sends that point to `teleport`. The recording stub must receive the updated XYZ exactly once. |
| `test_native_round_trip` | `native_call` converts decimal, float and hex arguments to slots, round-trips four result lanes through the bridge and rejects excess arguments without a second call. The handler ID is synthetic. |
| `test_script_file_to_three_ticks` | The menu-link VISE glue waits for GO, lists the scripts folder, reads `example.luauc`, then loads and ticks the real bytecode-only Luau VM. A menu RPC submitted during the read waits for the file callback. The script stays enabled with zero errors. The production backend callback writes to CTRL; the loader reader emits `vise log 1 deck-plugin loaded`, `vise log 2 1`, `vise log 3 2`, `vise log 4 3` exactly once while the menu opens and closes. |

**Simulated:** [menu_host.c](../tests/e2e/menu_host.c) copies only the local
`ol_rpc_box` and schedules turns. It links the existing `mcp_host_stub.c` and
`mcp_menu_stub.c` for game actions, UI globals and row providers. The test
uses the menu-state API, not controller navigation or the saved-row button.
[script_host.c](../tests/e2e/script_host.c) supplies a local control page,
clock, host libc and local file sink. Bridge turns copy CTRL bytes instead of using
remote reads. The test does not replace `cfg.log`. Unexpected gamepad entry, keyboard use or
script native calls abort the test.

This is not a full v0.6 parity check. It starts at the linked menu lifecycle,
not ELF loading or console `menu_entry`. It does not test the PS5 allocator,
rendering, physical movement, game handlers or timing under real concurrency.
No mock-console server is required. A future transport test can replace the
local mailbox adapter in a separate job; it should retain the same request,
response and game-effect assertions. See [CI.md](CI.md) for the separate
cross-build, host suites and sanitizers.

## Add a feature

1. Add an `async def test_...` method to `MenuE2E`. Use `await self.call(...)`
   for an RPC or split `self.submit(...)` and `await self.receive()` when
   testing contention. Put fixture files under `self.root`, never `/data`.
2. Link any new production module in `modules` and its source directory in
   `vpath`. Stub only the unavailable console edge. Expose a read-only
   observation through the host command loop if the reply alone cannot prove
   the effect. Do not generate the expected result in the driver.
3. Assert the effect, its timing and a rejection or retry case. Run the new
   method alone and the full command above. Include any new source paths in
   the workflow filters and document which boundary is still simulated.
