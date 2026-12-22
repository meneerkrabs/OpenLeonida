# Vicewave: who changes what

A menu command crosses two scheduling boundaries: the resident loader's bridge
loop and the game's menu tick. A reply can mean “queued”. Check the resulting
state separately. See the [project overview](../README.md) for the components.

## State ownership

| Owner | May change | Must not do |
| --- | --- | --- |
| [Loader](../LeonidaLoader/source/main.c) | Image allocation, control-page setup, hook slots, bridge and mailbox lifecycle, file I/O | Dispatch menu actions or run script callbacks |
| [Menu tick](../LeonidaMenu/src/menu_lifecycle.c) | Menu state, tick counters, its turn in the mailbox, file callbacks | Block waiting for a bridge turn |
| [VISE glue](../tools/romp/vise-luau/menu-link/src-vise/vise_glue.c) on that tick | Script manager, Luau states and shared allocator use | Start a second writer, worker or reentrant VM call |
| [MCP client](../mcp/menu_rpc.py) | Request file and client-side correlation of replies | Write the in-memory mailbox, menu state or VM directly |

## From ELF to tick

1. The [build](../tools/romp/vise-luau/build/build.sh) links the menu, embeds it
   in the loader and checks the pair. A matching loader hash alone is not a
   measurement of the running menu.
2. The loader rounds the highest `PT_LOAD` end (`p_vaddr + p_memsz`, including
   BSS) up to 16 KiB. This is `image_size`, not the ELF file length or a
   fixed arena size. One allocation holds `image_size + LIBC_HEAP_SIZE`.
3. The shared libc arena starts at `image + image_size`. The loader publishes
   its base and size on the separate control page. The current request is
   **576 KiB** for the arena (raised from 512 KiB so the shop script fits; see [BUILD.md](../tools/romp/vise-luau/BUILD.md)). The **1 MiB** request at `ee280ba` is historical.
4. The loader sets up the hook slots and watches tick progress. The menu
   handles callbacks; the watchdog does not run ticks on its behalf.
   [Menu entry](../LeonidaMenu/src/runtime.c) has no CRT constructor dispatch.
5. The loader checks the mailbox and signals `OL_CTRL_VISE_GO`. This permits
   VISE startup; it does not mean that a script has loaded or run.

## One mailbox, two directions

The [mailbox](../LeonidaMenu/src/rpc_box.h) carries one frame at a time.
The frame kind selects the buffers; the state tells each side when to act.
The loader owns the relay, not every transition of the shared frame.

- **Text RPC:** MCP submits `request`. The [bridge](../LeonidaLoader/source/bridge.c)
  delivers the text as `PENDING`. On a menu tick, `ol_rpc_tick` claims it as
  `HANDLING`, dispatches it and publishes `DONE`. A later bridge turn writes
  `response`. Match the request ID. The relay can also return a timeout error;
  read back the state before deciding whether to retry a write.
- **File service:** the menu posts `FS_REQ` when the mailbox is free. The loader
  performs I/O and publishes `FS_RESP`. Only a completed reply is ready to
  consume. On a later tick the [menu](../LeonidaMenu/src/tick_rpc.c) releases
  the slot and invokes the pending callback. The loader never invokes it.
- **Example:** a save can be accepted before its file exists. A second save
  while the first is pending must be refused. Verify the file after the bridge
  turn and the menu result after the callback, not just the first RPC reply.

## From script file to Luau

The [menu-link patch](../tools/romp/vise-luau/menu-link/patches/menu-vise.patch)
adds `ol_vise_tick` to the script hook. When enabled and given GO, the glue
tries to install the arena before plugin allocations and initializes the manager.
It can consume a control-page source and asynchronously list and read `.luauc`
files through the file service. The read callback hands bytecode to the
[menu script manager](../tools/romp/vise-luau/menu-link/src-vise/vise_script_manager.c).

The manager checks size classes before `lua_newstate`, sets up bindings and
the sandbox, loads bytecode and starts the script. The host dispatches enabled
scripts on subsequent ticks. All of this must stay serialized on the menu tick:
the [allocator](../tools/romp/vise-luau/libc/src/ol_freestanding_luau_libc.c) has no lock.
The menu's **1 MiB per-VM limit** is a cap, not a reservation. File buffers,
bytecode copies and live VMs compete for the same smaller arena.

## Evidence and limits

- [Assumptions](ASSUMPTIONS.tsv) distinguish `verified` statements from
  `historical` evidence and `unknown` properties. Run `python3 tools/check_assumptions.py`
  from the repository root. Start `how_verified` with a comma-separated list
  of repository-relative files, then `: ` and the evidence or measurement plan.
  Only `unknown` can leave it blank. CI checks the files, not the claim.
- [Offline E2E](E2E-CI.md) uses the menu manager; the host fixture uses
  [another manager](../tools/romp/vise-luau/loader/src/vise_script_manager.c).
  Test intermediate state, effect and refusal with explicit turns, not sleeps.
- The [checklist](ENGINEERING-CHECKLIST.md) requires measurements on the same
  build for stack headroom, tick overlap and peak arena usage. `0x23` shows
  manager initialization only. Require advancing script ticks **and** the
  intended effect before claiming PS5 execution.
