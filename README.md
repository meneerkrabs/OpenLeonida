# Vicewave

**A mod platform that lives inside GTA VI on the PlayStation 5.**

Vicewave drops a full in-game menu, a native-call layer and an embedded Luau script VM into a running, jailbroken PS5 copy of GTA VI. No PC loader, no emulator, no streaming, no cloud: the console loads the code, the console runs the scripts, and the console talks to the outside world through its own file bridge.

The name is the idea: *Vice* for the city, *wave* for the signal that keeps the mod layer alive inside the game process.

## Why this is different

Most "console mods" are PC tools with a console in the loop. Vicewave is the opposite:

- **In-process, not remote.** A loader injected with ps5debug allocates the menu image plus a 512 KiB heap inside the game process, writes a 2.6 MB freestanding ELF, places hook slots directly on the game's pad and script hooks, and keeps a watchdog on the tick. On the console, the menu *is* the game's script hook.
- **A real script runtime on the PS5.** An embedded Luau VM with its own bytecode loader, sandbox and libc arena executes `.luauc` scripts read from `/data/leonida/scripts/`. Mods are not compiled into the menu; they are data the console loads at runtime.
- **Natives that really call the game.** The native table maps names and hashes to the PS5 handler addresses, so menu actions and scripts invoke the same game functions the game's own scripts call.
- **A file RPC and an MCP bridge.** The loader hosts a mailbox plus a file-based relay; an MCP server exposes menu status, native calls, file service and measurements to external tools — including AI agents that drive and verify the console programmatically.
- **Measured, not assumed.** Every claim about the console is backed by a log line or a measurement taken on the device. A host test proves the code is sound, never that the console works.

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

The open failure is in front of us, not hidden: loading the first Luau script in the embedded VM takes the game down after `script_manager_init` succeeds — the crash is being narrowed down with stage codes published into the control page (`vise ticks/code`).

Honest status: a research and development build. No release, no fully working mod yet. Binaries, dumps, private configuration, databases, personal test data and external SDKs are deliberately absent; network addresses in the source are examples.

## The rules we build by

- **The console is the instrument.** A change counts when a console log or measurement says so.
- **Stage codes on every risky path.** The loader logs the last stage the menu reached, so a crash names its own location instead of being guessed.
- **Explicit initialisation.** The menu has no C runtime startup: nothing may depend on static constructors, and the build checks for them.
- **Deterministic builds.** Fixed `SOURCE_DATE_EPOCH`, pinned `MENU_SHA`/`LOADER_SHA`, blobcheck on every rebuild.
- **CI for everything that can run without the console.** Host tests, sanitizers, a randomized input test, native-table validation and the cross-build all run on GitHub Actions.

## Provenance

Based on [bizkut/OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader) at `b546503`; the original Leonida loader is by AlexZero. Vicewave carries extensive local changes: the bridge, the VISE/Luau integration, the native-table tooling, the build chain and the measurement workflow.
