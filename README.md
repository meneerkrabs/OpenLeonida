# OpenLeonida

An attempt to bring the full OpenLeonida mod world to the **PlayStation 5**: a grafted build with its own loader, its own in-game menu and its own scripting layer, running on the console itself inside a jailbroken GTA VI.

This is not a PC port of a UI. It replaces the whole chain you "just get" on PC: injection into the running game, memory management in the console allocator, a 2.6 MB menu ELF running on the PS5, a file-based RPC bridge to the outside world, and an embedded Luau VM that can run mods as bytecode. All without a PC loader, without an emulator, without the cloud: the console does it on its own.

Based on [bizkut/OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader) at `b546503`, with extensive local changes. The original Leonida loader is by AlexZero.

## What it is meant to be

- **A complete game menu on the console.** The v0.6 menu with all its pages, teleports, vehicle and world functions and its native table, working on the PS5 as it does on PC.
- **Support for VODKA native mods.** Mods that exist as a native table plus scripts (like the well-known PC mods) must be able to run on the console: the natives call real game handlers through the menu, and the scripts run in their own Luau VM with bytecode (`.luauc`), read from the console storage.
- **A bridge to tooling.** A file RPC (bridge) and an MCP server (`openleonida-mcp`) through which external tools, AI assistants included, can drive the console menu, read state and take measurements.
- **Honest evidence.** Every claim about the console has to be provable with a measurement or a log line; host tests are useful, but they do not count as console evidence.

## The parts

| Part | What it does |
|---|---|
| `LeonidaLoader` | Runs inside the game process via ps5debug. Allocates the menu image plus heap, writes the bytes, places hook slots (pad, acq, lock) and starts the bridge. Watches the tick (watchdog), restores slots and hosts the file service. |
| `LeonidaMenu` | The in-game menu (C, about 2.6 MB ELF): pages, widgets, texts, the native table, and the VISE glue with script manager and Luau host. |
| `tools/romp` | The VISE integration: bytecode loader, script manager, Luau host, plugin SDK, libc arena, menu link, and the build and test scripts. |
| `mcp` | `openleonida-mcp`: the stdio MCP server with the menu and measurement tools. |
| `tools/` and `docs/` | Small tooling for inspecting console files and native tables, plus measurement plans and test reports. |

The portable ship core and the cruise ship mod are developed separately in [CruiseShip](https://github.com/meneerkrabs/CruiseShip). The measurement environment lives in [PS5-TestLab](https://github.com/meneerkrabs/PS5-TestLab).

## Where we are now

On a jailbroken PS5 the chain has been measured **alive**: loader starts, menu installs, the game keeps running, the mailbox bridge answers, the tick keeps going (thousands of ticks), and `native_call` measurements through the bridge return valid values (`PLAYER_PED_ID`, `GET_ENTITY_COORDS`). Menu status, the fs service (teleports, scripts) and the VISE start are proven on the console.

The last failure being investigated now: loading the first Luau script in the embedded VM brings the game down; the code path is proven up to script manager init (`vise ticks/code 0 0x23 0`) and the crash sits in the bytecode load path. Once that is solved, the scripting side is the last missing link for VODKA native mods.

No release or proven fully working mod: this is a research and development snapshot. Binaries, dumps, private configuration, databases, personal test data and external SDKs are deliberately absent. Network addresses in the source are examples. Do not use this snapshot as an automatic installation source.
