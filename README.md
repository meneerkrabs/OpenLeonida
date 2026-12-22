# Vicewave

Grand Theft Auto VI (GTA VI) is an open-world game. You can follow the story
or explore the city on your own. If you get into trouble, the stars on screen
show how hard the police are looking for you. This is your **wanted level**.

A **mod** is a change someone makes to a game. For example, a mod could let
you clear those stars without a chase. A **mod menu** puts choices like
"Clear wanted level" on screen while you play.

Vicewave is an experimental mod menu and scripting project for GTA VI on
PlayStation 5. The current **prerelease**,
[v0.2.0-alpha](https://github.com/meneerkrabs/Vicewave/releases/tag/v0.2.0-alpha),
includes two ELF files and `SHA256SUMS`. It isn't an installer and needs a
jailbroken PS5. This repository contains source code, tests and reports from
a real PS5.

## What you need to know about the PS5

Vicewave requires a **jailbroken PS5**. A jailbreak lets the console run code
it would normally refuse. Vicewave doesn't provide a jailbreak and won't run
on a standard PS5.

The **game process** is the running copy of GTA VI in the console's memory.
Vicewave loads its menu and script engine into that process. The PS5 runs them
without a PC mod loader or an emulator. Developers still use a computer to
build the software and check what happened on the console.

### A short glossary

| Term | What it means here |
| --- | --- |
| Native | A function built into GTA VI that the game's own scripts can call. One example reads the wanted level. |
| Script mod | A small program that adds behavior, like tracking the player's location. You can edit it without rebuilding the menu. |
| Lua and Luau | Lua is a programming language often used for game scripts. Vicewave uses Luau, a language based on Lua. |
| Tick | One update. On each tick the menu can handle input, answer a request or give a script a turn to run. |

## Install a prerelease

1. Download `LeonidaLoader.elf`, `LeonidaMenu.elf` and `SHA256SUMS` from the
   same [release](https://github.com/meneerkrabs/Vicewave/releases). Run
   `sha256sum -c SHA256SUMS` in that directory. Both files should report `OK`.
   The loader already contains the menu.
2. On a jailbroken PS5 with GTA VI running, send `LeonidaLoader.elf` to the
   payload port (`9021`) with your usual payload sender.
3. Open the menu with **L3 + Square**. See the
   [release process](docs/RELEASING.md) for what a prerelease includes and how
   it is built.

## Where to start

- **New to mods?** Follow [one menu action](#one-menu-action) or skip to
  [what worked on a PS5](#what-worked-on-a-ps5).
- **Reading the code?** [Architecture](docs/ARCHITECTURE.md) explains who
  handles each request. The [menu definition guide](docs/MENU-DSL.md) shows
  how a label on a page connects to an action. The [controller UX review](docs/UI-UX-REVIEW.md)
  covers the two roots, button hints, status rows and bulk-delete confirmation.
- **Checking a result?** The [engineering checklist](docs/ENGINEERING-CHECKLIST.md)
  covers console measurements. The [CI guide](docs/CI.md) covers the automated
  checks that run without a console.
- **Contributing with an AI assistant?** The [playbook](docs/VIBECODING-PLAYBOOK.md)
  (in Dutch) shows how to keep changes small and choose tests for them.

## One menu action

Suppose you choose **Clear wanted level**. Here's how a tester checks the result:

1. Set the wanted level to three stars.
2. Ask GTA VI for the current level using the native `GET_PLAYER_WANTED_LEVEL`.
3. Choose **Clear wanted level**, then ask the game for the level again.

In the [PS5 test](tools/romp/sdk-native-table/data/native_verification_evidence.tsv),
the game reported `3` before the action and `0` afterwards. That tells us the
game state changed, not just the number shown in the menu.

## How the parts work together

### The loader and the menu

The [loader](LeonidaLoader/) **injects** the menu into GTA VI. That means it
places the menu code in the game process and connects it to the game's input
and update routines. The loader stays there to watch for ticks and handle
file requests.

The [in-game menu](LeonidaMenu/) draws pages of buttons, switches and sliders.
There are pages for vehicles, the game world and teleporting (moving instantly
to another location). Some entries are visible even though their actions
don't work yet.

The **native table** is a directory of game functions. Where possible, it
matches a function name and number to its location in the PS5 game. The
[research table](docs/native-table-status.md) (in Dutch) lists 6,831 entries,
but only six of those matches have been checked on a console. The script
engine uses a much smaller selection.

### Scripts on the console

[VISE](tools/romp/vise-luau/menu-link/) connects the menu to the Luau
**virtual machine** (VM), the part that runs scripts. The VM runs inside
the menu. It doesn't simulate a PS5.

An author writes a `.luau` text file. A compiler turns it into instructions
called **bytecode** (`.luauc`). The menu's script manager reads those files
from the console through the loader. It can then give each enabled script a
turn on later ticks.

The [example script](tools/romp/vise-luau/tests/scripts/example.luau) adds one
to a counter and prints it every tick. That makes it easy to tell the difference
between loading a file and actually running it.

### A bridge for external tools

The loader and menu share a **mailbox**, a place in memory for one request
or reply at a time. The loader's **bridge** moves messages between this
mailbox and files that an outside tool can read or write.

The [Model Context Protocol (MCP) server](mcp/) lets tools such as AI
assistants use the bridge to inspect a page, request a change or read a game
value. The menu handles the request on the PS5. A reply can mean "queued",
so a tester still needs to check the result.

## What worked on a PS5

These results apply to the versions tested. They don't cover every menu item.

- GTA VI kept running after the loader installed the menu. The menu tick
  counter advanced by thousands. The bridge answered status requests and
  the file service handled saved locations and script files.
- Through the bridge, `PLAYER_PED_ID` returned a stable identifier for the
  player's character. `GET_ENTITY_COORDS` returned plausible coordinates for
  that character. See the [native measurements](docs/native-table-status.md).
- The console loaded the **930-row** menu definition: 930/930 rows classified
  (824 standard bindings, 103 disabled with a reason, 3 view-only), all 101
  pages reachable. In the [Effect slider test](docs/MDSL-EFFECT.md) Exposure
  went `0` → `20` → `0` and Saturation `50` → `65` → `50`; `Reset defaults`
  (`owner_action`) put both back. The game's own readback matched each step.
- The loader relays script output to its log (`vise log 2 1` …), see
  [script output](docs/SCRIPT-OUTPUT.md). The PandaMart Luau shop chunk loads
  and logs `price $1500 bal=$3000 cat` on the console
  ([shop evidence](docs/PANDAMART-CONSOLE.md)); pad input is still host-only.

## What's still open

### Script execution (verified)

After a crash on the first script, the team added a check that prepares
Luau's memory manager before use. The script manager runs the example script
(`example.luauc`) and the loader now relays its output to the console log:
`vise log 2 1` through `vise log 19 18` appear on a clean start while
`vise ticks/code` rises with code `37`. See
[script output](docs/SCRIPT-OUTPUT.md) for the measured lines. The
[checklist](docs/ENGINEERING-CHECKLIST.md) item for the expected script
result is met; the engineering checklist itself still lists its manual boxes.

### Connection stability (fixed)

The PS5 helper handles requests from the tester's computer. In December 2026
the connection dropped during almost every longer run. The
[connection report](docs/HELPER-STABILITY.md) found the cause: every new
control session replaced the previous one (6,105 `session-replaced` events
in 30 minutes), and a recovery call re-started the helper on any failed
request. The [code analysis](docs/HELPER-STABILITY-CODE.md) led to a fix in
the PS5Upload engine: recovery now only starts a helper when its absence is
confirmed, runs once per console, and is no longer triggered by transport
errors. Engine `13.1.55` runs with the fix; a 10-call smoke test passed with
no helper restart. The two-slider MDSL test that failed before now completes.

### Unfinished menu entries

The version numbers below refer to **Leonida menus used for comparison**,
not Vicewave releases. The two lists cover different work. Don't add them up.

- **v0.7.1:** The [menu definition format (MDSL)](docs/MENU-DSL.md) recognizes
  all 930 entries. Of these, 103 are disabled with reasons, 3 are browse-only
  and 22 show status text. All 101 pages are reachable through the installed
  menu. Neither figure counts working effects. The [offline tool](docs/PORTING-PIPELINE.md)
  records separate decisions; the console doesn't load its alternatives.
- **v0.6:** The [worklist](tests/data/v06_rows.csv) tracks 269 entries.
  Developers have ported 139 for testing on a computer. **130 remain blocked**
  (41 missing or incomplete handlers, 55 unknown behaviour, rest other).
  A port means someone adapted the code, not that it worked on a PS5.

## What you can check without a PS5

The [offline tests](docs/E2E-CI.md) use the real menu and Luau code but
substitute test code for the game. One test loads the example script and
checks that it counts `1`, `2`, `3` over three ticks.

With Python 3.9 or newer, GNU Make, Clang and Clang++ installed, run this
from the repository root:

```sh
python3 -B tests/e2e/menu_e2e.py MenuE2E.test_script_file_to_three_ticks
```

[![CI](https://github.com/meneerkrabs/Vicewave/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/ci.yml)
[![Native DB](https://github.com/meneerkrabs/Vicewave/actions/workflows/nativedb.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/nativedb.yml)
[![Sanitizers](https://github.com/meneerkrabs/Vicewave/actions/workflows/sanitize.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/sanitize.yml)
[![Menu E2E](https://github.com/meneerkrabs/Vicewave/actions/workflows/e2e.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/e2e.yml)
[![v0.6 menu parity](https://github.com/meneerkrabs/Vicewave/actions/workflows/v06-parity.yml/badge.svg?branch=main)](https://github.com/meneerkrabs/Vicewave/actions/workflows/v06-parity.yml)

## Credits

Vicewave was previously called OpenLeonida. It builds on
[bizkut/OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader/commit/b546503a7e4e0354bcf2e8ef01a396cc14e036a3)
at `b546503`. AlexZero wrote the original Leonida loader.
