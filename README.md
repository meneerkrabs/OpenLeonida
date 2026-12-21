# Vicewave

[![CI](https://github.com/meneerkrabs/Vicewave/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/ci.yml)
[![Native DB](https://github.com/meneerkrabs/Vicewave/actions/workflows/nativedb.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/nativedb.yml)
[![Sanitizers](https://github.com/meneerkrabs/Vicewave/actions/workflows/sanitize.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/sanitize.yml)
[![Menu E2E](https://github.com/meneerkrabs/Vicewave/actions/workflows/e2e.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/e2e.yml)
[![v0.6 menu parity](https://github.com/meneerkrabs/Vicewave/actions/workflows/v06-parity.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/v06-parity.yml)
[CI guide](docs/CI.md)

**A mod platform that lives inside GTA VI on the PlayStation 5.**

Vicewave drops a full in-game menu, a native-call layer and an embedded Luau script VM into a running, jailbroken PS5 copy of GTA VI. No PC loader, no emulator, no streaming, no cloud: the console loads the code, the console runs the scripts, and the console talks to the outside world through its own file bridge.

The name is the idea: *Vice* for the city, *wave* for the signal that keeps the mod layer alive inside the game process.

## Why this is different

Most "console mods" are PC tools with a console in the loop. Vicewave is the opposite:

- **In-process, not remote.** A loader injected with ps5debug allocates the menu image plus a shared libc heap inside the game process, writes a 2.6 MB freestanding ELF, places hook slots directly on the game's pad and script hooks, and keeps a watchdog on the tick. On the console, the menu *is* the game's script hook.
- **A real script runtime on the PS5.** An embedded Luau VM with its own bytecode loader, sandbox and libc arena executes `.luauc` scripts read from `/data/leonida/scripts/`. Mods are not compiled into the menu; they are data the console loads at runtime.
- **Natives that really call the game.** The native table maps names and hashes to the PS5 handler addresses, so menu actions and scripts invoke the same game functions the game's own scripts call.
- **A file RPC and an MCP bridge.** The loader hosts a mailbox plus a file-based relay; an MCP server exposes menu status, native calls, file service and measurements to external tools — including AI agents that drive and verify the console programmatically.
- **Measured, not assumed.** Every claim about the console is backed by a log line or a measurement taken on the device. A host test only proves what it exercises on the host.

## How it fits together

| Layer | What it does |
|---|---|
| `LeonidaLoader` | Runs in the game process via ps5debug. Allocates image + heap, writes the ELF, installs hook slots (pad, acquisition, lock), supervises the tick, restores slots, hosts the file service and the bridge. |
| `LeonidaMenu` | The in-game menu: pages, widgets, teleports, world and vehicle functions, the native table, and the VISE glue with script manager and Luau host. |
| `tools/romp` | The VISE integration: bytecode loader and script manager, Luau host, plugin SDK, libc arena, menu link, build and test scripts. |
| `mcp` | The stdio MCP server: menu status, state, native calls, file service tools. |
| `tools/` + `docs/` | Console file inspection, native-table tooling, measurement plans and test reports. |

The portable ship core and the cruise ship mod live in [CruiseShip](https://github.com/meneerkrabs/CruiseShip); the measurement environment in [PS5-TestLab](https://github.com/meneerkrabs/PS5-TestLab).

## Where it stands

On a jailbroken PS5 the chain is measured **alive**:

- loader starts, the menu installs, the game keeps running;
- the mailbox bridge answers, the tick runs by the thousands;
- `native_call` through the bridge returns valid values (`PLAYER_PED_ID`, `GET_ENTITY_COORDS`);
- menu status, the file service (teleports, scripts) and the VISE start are proven on the console.

The first-script crash exposed a difference between the host and the menu ELF: the menu has no CRT startup to run Luau's static constructors. The script manager now checks and initializes the allocator's size classes before creating a VM. The console log `vise ticks/code 0 0x23 0` confirms manager initialization, not script execution.

Honest status: a research and development build. No release, no fully working mod yet. Binaries, dumps, private configuration, databases, personal test data and external SDKs are deliberately absent; network addresses in the source are examples.

## The rules we build by

- **The console is the instrument.** A change counts when a console log or measurement says so.
- **Stage codes on every risky path.** The loader samples stage codes. The last observed code narrows the search but cannot identify the cause alone.
- **Explicit initialisation.** The menu has no C runtime startup: nothing may depend on static constructors.
- **Deterministic builds.** Fixed `SOURCE_DATE_EPOCH`, pinned `MENU_SHA`/`LOADER_SHA`, blobcheck on every rebuild.
- **CI for everything that can run without the console.** GitHub Actions runs host tests, sanitizers, native-table validation and the cross-build.

## Verification roadmap

- **Passed offline:** the [host fixture](tools/romp/vise-luau/BUILD.md#build-en-uitkomst) passed 136 checks in both normal and ASan/UBSan runs. [Native DB CI run 50879896020](https://github.com/meneerkrabs/Vicewave/actions/runs/50879896020) verified the snapshot, regenerated the tables and tested the generators. Neither proves script execution on PS5.
- **Before boot:** use build-time guards to catch new constructor dependencies and stack growth. Pair host sanitizers with fuzzing of the bytecode input checks.
- **On PS5:** turn the arena and Luau readiness checks into a boot self-check that stops script startup on failure. Keep crash breadcrumbs around each phase and verify the script's effect, not just the last code. See the [engineering checklist](docs/ENGINEERING-CHECKLIST.md).

## Provenance

Based on [bizkut/OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader) at `b546503`; the original Leonida loader is by AlexZero. Vicewave carries extensive local changes: the bridge, the VISE/Luau integration, the native-table tooling, the build chain and the measurement workflow.
