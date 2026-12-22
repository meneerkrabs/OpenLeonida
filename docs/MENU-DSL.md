# Runtime menu definitions (MDSL v1)

**The VISE-Luau integration build links MDSL into LeonidaMenu.** `Menu DSL`
is an additional entry at the end of the regular root. The static menu stays
available. The built-in release doubles as the authorization list: an external
binary may reorder or omit rows and pages, not introduce new authorities.
The generic decoder supports more than the installed bindings. Neither
classification nor successful dispatch proves an in-game effect.

## Reading the controller UI

With version text enabled, the left header slot reads `Menu DSL` on a virtual
page. A chevron (or `Open` with row icons off) is a display hint, **not** a
change to `MenuItem.type`. `current/total` counts focusable rows; a notice or
separator does not count. A page with only notices says `Info`. A script row
can be focusable yet show `Not supported` because its command is refused.
The [controller UX review](UI-UX-REVIEW.md) lists the pad-only bulk-delete
confirmation, truncation limits and outstanding shop feedback checks. These
presentation changes do not add a confirmation round trip to MCP commands.

## Installed menu

[build.sh](../tools/romp/vise-luau/build/build.sh) generates `mdsl_embedded.h`
in its private menu tree and verifies that the ELF contains the packed data
exactly once. Standalone builds without that generated header do not add a
new entry. Do not copy a generated header into the source checkout.

The [runtime](../LeonidaMenu/src/mdsl_runtime.c) starts once on the ready VISE
tick. It reads `/data/leonida/menu/menu.bin` through `ol_fs_read` (8 KiB per
request, up to 64 KiB, one shared mailbox). JSON is for offline authoring only.
There is a single static 64 KiB staging buffer and a 256-byte duplicate bitmap,
not a reservation in the shared 576 KiB Luau heap. Readers acquire one immutable
view after validation. The built-in view wins on open failure, bad or changing
length, malformed data, authorization failure or timeout (600 ticks). Late replies
cannot replace it. A new file takes effect at the next menu startup, not mid-page.

Page zero must stay `Main Menu`. Page names and per-page keys must be unique.
Each `(page, key, config, op, predicate, hash, arguments)` must match the installed
release exactly. Submenu targets are checked by name after remapping. Unknown
or relabelled actions reject the **entire file**. Only `always` and
`scripts_enabled` are used by this release. Nothing runs on load.

`menu_page`, `menu_set` and `menu_run` use virtual page **512 + page index**;
these are 32-bit menu IDs, not `MenuItem.page` bytes. List the active page first:
row order can change. With the embedded release, `menu_page` on 512 lists the
root, 523 lists Consumables, and 529 lists Food. In the host bridge test,
`menu_set(523, 0, 7)` and `menu_run(529, 1)` produce an Apple request (item 17,
amount 7) read back via `consumables_menu_take`. This exercises the real request
owner, not inventory changes in the game.

[Bindings](../LeonidaMenu/src/mdsl_actions.c):

| Primitive | Menu destination and limitations |
|---|---|
| `submenu` | One `go` step on the existing eight-entry back stack. |
| `owner_link` | One guarded `pad_enter` to an existing static or dynamic page, retaining the virtual parent and selection. No direct file selection. |
| `owner_action` | One reviewed menu command via its own request API, not global `run_action`. The clock, FX, wash, vehicle deletion, weapon and position requests refuse a busy slot. |
| `owner_browser` | Enter the existing location, model favorites, car or outfit list through `pad_enter`. No filename, row index or automatic file activation. |
| `owner_status` | Display the settings owner's live status or an exact reviewed type-5 notice. Never runnable or writable, even if a dispatch callback is installed. |
| `disabled`, `view_only` | Display a compiled reason as a type-5 status. No handler, writable state, file text or destination. |
| `toggle`, `slider`, `choice` | Unique exact `get_item` match on a reviewed source page; `change` for pad input or checked `menu_set`. Missing state, ambiguous matches, patch writers and controls with a secondary action are read-only. |
| `teleport` | `g_tpReq`: waypoint, objective, saved **position** (not an XML filename), forward, up, space. |
| `spawn` | `consumables_effects_action` for inventory only, using the live amount and hand. |
| `set_stat` | Relationship points slider (`g_statsPoints`); a menu edit, not a confirmed save write. |
| `give_weapon` | `weapon_menu_action` for a parachute; `bodyguard_effects_post` for the guards. |
| `native_call` | Fixed whole-hour clock presets and weather reset only, via `g_tmReq` / `g_wxReq`; no raw calls. |
| `run_script` | `Refresh list` requests the existing VISE directory scan, which can load/reload bytecode. Requires an idle, initialized manager. No file selection from the descriptor. Start, stop, reload and stop-all are stubs. |
| `weather`, `notify` | `kWeather` → `g_wxReq`; notification kind → `g_nfReq`. |
| `interior` | `ipl_menu_action` / `world_rest_menu_action` record requests; effects are still stubs. |

All four owner operations have **zero operands**. The [compiled routes](../LeonidaMenu/src/mdsl_routes.inc)
are shared with the packer. Generation requires a unique source table match and
checks the command or destination and argument against the reviewed record.
At display and activation the runtime checks the exact page/key, opcode and
one matching live `get_item` (type, action, destination and argument) on the
specified owner. `MD_ANCHOR` pairs a release key with an explicit source label:
for instance, `Cross on a car` requires a unique `Reload folder` command but
opens its **page**, not the command. Neither a filename nor a second matching
label can acquire that authority. Status also requires the exact `g_settings_status`
pointer or an exact match to the compiled notice text. The resolver does not retain temporary label buffers. For example,
`Vehicle Menu / Repair vehicle` belongs to 123, not 37. Missing, duplicate or
changed rows stay read-only. Link requests do not bypass `pad_enter` guards.
Parent-dependent outfit links, patch writers and unbound selections are excluded.

The loader samples `mdsl code/rows/source` from CTRL + `0x1b4/0x1b8/0x1bc`.
`0x60` means loaded, `0x61` means rejected or timed out. Source 0 = unavailable,
1 = embedded, 2 = file. An invalid override can thus report **0x61, 930, 1**.
`mdsl seq/code/op` is a separate last-event word at `0x1c0` (16/8/8 bits):
`0x62` stub, `0x63` accepted, `0x64` refused. Sampling may miss intermediate
events. Neither channel overwrites VISE ticks, phase or heap statistics.

### Console check after a separately authorized deployment

Rebuild and verify **both** pinned ELFs with `bash tools/romp/vise-luau/build/build.sh`.
Use that matched pair and initially leave the override absent. At startup expect
`0x60 / 930 / 1`; to test a file, use the same build's `menu.bin`, restart and
expect source 2. A previous full override containing old disabled opcodes will
fail exact authorization and fall back (`0x61 / 930 / 1`). Wire v1 and IDs 0–17
are unchanged; old decoders reject unknown opcodes. Do not mix builds.

1. List virtual page 593 and locate `Nightclubs` (embedded row 3). Activate it
   via `menu_run` or the pad. Check a fresh `0x63 / op 15`, page 13, the correct
   category, then Back to the same virtual row. Do not activate a destination.
2. On 527, **only with the grading controls at their defaults**, set Exposure
   and Saturation to 20 and 65. Run `Reset defaults` (embedded row 8). Require
   a new `0x63 / op 14` and, after a tick, read back 0 and 50. Restore the
   controls manually on failure. [Check PostFX separately](MDSL-EFFECT.md);
   an accepted event is not evidence of an effect. Restore any prior installation
   and its matching override together.

## Reproduce and update

From the repository root, with Python 3.9+ (stdlib), Bash, Clang and `nm`:

```sh
bash tests/menudsl/run.sh
# Optional: also verify against a local, read-only native database.
bash tests/menudsl/run.sh --db "$HOME/projects/openleonida-mcp/data/gta6_natives.db"
```

[Menu DSL CI](../.github/workflows/menudsl.yml) runs the first command and
publishes `menu-dsl`: `menu.json`, `menu.bin`, `summary.json` and stack reports (`*.su`).
The [integration fixture](../tests/menudsl/integrated.c) tests all 19 classified opcodes,
malformed frames, authorization and fallback with recording pad/game boundaries.
It also tests missing and multi-chunk files with the real C bridge, mailbox and
file client under a temporary host root. This is not a console test.
The [host fixture](../tests/menudsl/host.c) walks the release, checks distinct
recording callbacks and arguments, rejects malformed inputs, then reads a
[replacement menu](../tests/menudsl/reload.json) in the **same executable**.
It runs once against the freestanding object and once with both fixture and
decoder instrumented by ASan/UBSan.

1. [Import the release](PARITY-CI.md#import-the-next-release). Pass the new
   schema-1 `rows.json` instead of the default below.
2. Review `evidence`, the `needs_new_action` rows and the `unreachable` list.
   Fix the authoring JSON, not the parity reference. Keep reviewed files apart
   from the generated directory, which the next import can replace.
3. Pack the reviewed definition. `--menu` bypasses inference and does not write
   back to the source JSON. Use output only on successful exit.

```sh
python3 -B tools/menudsl/generate.py --rows data/parity/v0.7.1/rows.json
python3 -B tools/menudsl/generate.py --menu build/menudsl/menu.json --out build/repacked
cmp build/menudsl/menu.bin build/repacked/menu.bin  # before editing
```

## What the v0.7.1 data supports

[The release reference](../data/parity/v0.7.1/rows.json) places **930 distinct
(page, key) pairs on 101 page groups**. It is not a dump of row order, types or
handlers. There are 894 distinct placed texts; 3,346 unplaced translation keys
are **not** turned into controls. The input order is preserved within pages;
`Main Menu` comes first when present.

The [generator](../tools/menudsl/generate.py) joins the **exact** pair to the
[parity page map](../tools/parity/pages.json) and parsed `MenuItem` initializers,
including the World root macro and delegated camera rows. It recognizes state
control types, internal links, and selected table/action and page/key mappings.
A matching placed page can also supply an inferred root or reviewed link.
Identical navigation records may agree; conflicting rows do not get resolved by
picking the first match. `config` alone never implies a toggle.

**930/930 classified; zero `needs_new_action`.** These are 824 standard
bindings (including 22 read-only statuses), 103 reviewed `disabled` reasons
and 3 `view_only` rows. All 811 descriptors from [PR #29](https://github.com/meneerkrabs/Vicewave/pull/29)
are unchanged, including the 788 from [PR #18](https://github.com/meneerkrabs/Vicewave/pull/18).
Only 119 opcode bytes change relative to #29. The tests reconstruct the 811-, 788-,
750- and 656-classification wire images by SHA-256. The 29,116-byte `menu.bin`
has SHA-256 `1c56ea93790f057792a7b717d86556978d2a0f82a14c0aa8e11b501b4fc6929e`.

| Evidence before binding | Before | Decision | Remaining |
|---|---:|---|---:|
| Unique command (`type 0`) | 61 | 11 `owner_action`, 4 `toggle`, 46 `disabled` | 0 |
| No source table match | 58 | 21 `owner_status`, 37 `disabled` | 0 |
| External or parameterized navigation (`type 1`) | 12 | `disabled`, reason below | 0 |
| Conflicting candidates | 8 | `disabled`, no guess between variants | 0 |
| Weapon browse rows | 3 | `view_only`, no weapon selection | 0 |
| **Total since #18** | **142** | **142 classified** | **0** |

Use the old evidence and exact `(page, key)` for this comparison. The 83
[new refusals](../LeonidaMenu/src/mdsl_notices.inc) require matching evidence
for v0.7.1. Changed evidence fails generation; a new release or key does not
inherit these decisions. The packer checks `action.reason` against the
compiled reason. Neither text nor a reason index is serialized.

- The [route table](../LeonidaMenu/src/mdsl_routes.inc) reuses existing opcodes.
  Four VI-Patches labels bind only to matching Screen Effects toggles. The
  21 fixed notices (16 Animations, four Bodyguard, one convoy) expose the
  owner's type-5 explanation, **not** animation playback or spawning.
- Possession, return, clone-last-car and bring-last-car share a single pending
  binding. The script tick rechecks its owner and slot before invoking the
  handler. A busy slot refuses the request. Engine repair uses vehicle action
  32, not full repair. Passenger and sentry requests share the spawn budget.
- A request is not a game effect. Spooner removal is limited to adopted
  objects and animals. Dismissal only sweeps owned chauffeurs (creation is
  not connected); tennis needs an already held racket, not an automatic grant.

- `Ready outfits` for Jason or Lucia would open **player** outfits. For
  `Outfit slot`, the [safety check](../LeonidaMenu/src/pad.c) needs a static
  parent. Never impersonate that parent from a virtual page.
- The six [Mission Replay groups](../LeonidaMenu/src/tables/menu_patches.c)
  lead to one placeholder, not a selectable list. `pad_enter` rejects Paint
  categories 84 and 116 and the [empty ped list](../LeonidaMenu/src/tables/menu_world_rest.c).
- Seven [Stats keys](../LeonidaMenu/src/tables/menu_stats.c) lack a character;
  `Weather Menu / Clouds` can be a choice or a weather preset. The three
  [Weapon rows](../LeonidaMenu/src/tables/menu_weapon.c) are explicitly browse-only.
  These decisions remain inert even if an upstream candidate disappears.

The owner routes added in [PR #18](https://github.com/meneerkrabs/Vicewave/pull/18) retain their original scope:

- The 26 existing button rows cover models and outfit slots, animation and
  guard input, player actions, attackers and convoys, chaos, garage slots,
  map reveal, Preview, full heal, stance, ViceOnline and weapons. See the
  [exact mapping](../LeonidaMenu/src/mdsl_routes.inc), [model](../LeonidaMenu/INTEGRATION-playermodel.md)
  and [weapon](../LeonidaMenu/INTEGRATION-weapon.md) owners. A queued command
  may still fail on the effect tick (for instance without a peer). An in-memory
  slot clear does not delete a saved XML file. No keyboard text comes from MDSL.
- The five previously unmatched commands reload four folders or ask to save
  the current location. Reload can be refused while busy. File selection
  still belongs to the live browser. `Paint` forwards only categories 114 and
  115; unsupported wraps and trim (84 and 116) remain disabled.

An offline check of the built menu ELF found **166/166** exact bindings,
including four toggle aliases, **106/106** compiled notices and **9/9**
navigation pairs. Resolve pointers via `.rela.dyn`, join `mdsl_resolve.bindings`
(32 bytes) by page/key to the evidence table, and check label, type, target,
command and argument in each 56-byte `MenuItem`. Check the type-5 text or
settings pointer and the aliased toggle's state pointer too. This does not
prove live page registration or effects.

[Portgen](PORTING-PIPELINE.md#full-definition-versus-delta) tests all 930
pairs separately. Its 106 fallback slots preserve the installed `mdsl_notice`
alongside 13 offline pad routes and 93 `final-unresolved` decisions. The
installed runtime does not load these alternatives.

### Navigation from Main Menu

The 96 wire submenus alone reach **91/101** pages (877 rows). Nine
[compiled links](../LeonidaMenu/src/mdsl_navigation.inc) bring the installed
menu to **101/101** pages (930 rows). They mirror existing UI navigation, not
new reference pairs. `summary.json` reports `wire_unreachable`, the active
`navigation` pairs and the resulting `unreachable` list separately.

| Parent | Appended virtual submenus | Existing source |
|---|---|---|
| Main Menu | Fun Menu (already links to Alien & UFO) | `kMain` |
| Fun Menu | Nearby peds & vehicles, Insanity | `kFunRoot` |
| Settings | Layout, Hotkeys | `kSettingsHotkeysLinks` |
| Misc Menu | ViceOnline Menu | `kMisc` |
| Outfit presets | Jason, Lucia | `kPmPresets` |
| Saved outfits (XML) | Outfit slot | `get_item` provider tail |

The runtime resolves names once after authorization and appends links after
the last imported row. It skips missing pages and never shadows an existing
key. Reordering cannot redirect a link. `menu_run` and the pad use the same
bounded Back stack as wire submenus. The host fixture traverses every page
from the root and a reordered subset, including stack limits and Back indices.
Navigation does not prove that the controls have working effects.

## Authoring schema

```json
{
  "schema": 1,
  "version": "example",
  "pages": [
    {"name": "Main Menu", "rows": [
      {"key": "Clock", "when": "always", "action": {"op": "submenu", "args": ["Clock"]}},
      {"key": "God mode", "config": "godMode", "when": "on_foot", "action": {"op": "toggle", "args": []}}
    ]},
    {"name": "Clock", "rows": [
      {"key": "Sunset 19:00", "when": "always", "action": {"op": "native_call", "hash": "0x04D21127C5AD3A60", "args": [19, 0, 0, 0]}}
    ]}
  ]
}
```

`version` is a nonempty release string, not the wire format version. Page names
are unique and row keys are unique **per page**. `name` and `key` are exact
English i18n lookups and fallback labels. Never trim, case-fold, decode entities
or pass labels as format strings. Translations are external; the wire keys and
optional `config` identifier are 1–120 printable ASCII bytes in v1. The optional
`evidence` field is for review only. The packer rejects duplicate JSON fields.

`when` is one predicate, not an expression: `always` (0), `on_foot` (1, not in
vehicle), `in_vehicle` (2) or `scripts_enabled` (3). The host supplies the two
flags. Check `md_visible` for display; `md_dispatch` checks it again at activation.
Missing handlers, notices, read-only status and the unresolved opcode always refuse dispatch.

| ID | `action.op` | `args` in order | Rows |
|---:|---|---|---:|
| 0 | `needs_new_action` | none; disabled | 0 |
| 1 | `submenu` | destination page name, compiled to a zero-based index | 96 |
| 2 | `toggle` | none; use the approved state binding | 223 |
| 3 | `slider` | none; selected value comes from the host | 101 |
| 4 | `choice` | none; selection comes from the host | 99 |
| 5 | `teleport` | target 0–5: waypoint, objective, saved, forward, up, space | 6 |
| 6 | `spawn` | consumable catalogue index 0–75 | 76 |
| 7 | `set_stat` | 0 = relationship points; host supplies the value | 1 |
| 8 | `give_weapon` | 0 = parachute, 1 = selected weapon for guards | 2 |
| 9 | `native_call` | separate `hash` string and 0 or 4 unsigned scalars, below | 8 |
| 10 | `run_script` | 0–4: start, stop, reload, refresh, stop all; requires `scripts_enabled` | 5 |
| 11 | `weather` | preset index 0–13 | 13 |
| 12 | `notify` | notification kind 1–10 | 10 |
| 13 | `interior` | catalogue 0 (IPL, 0–11) or 1 (interior, 0–7), then item index; 255 unloads | 22 |
| 14 | `owner_action` | none; compiled command and live owner required | 101 |
| 15 | `owner_link` | none; compiled destination, category and live owner required | 35 |
| 16 | `owner_browser` | none; enter the provider identified by its fixed command | 4 |
| 17 | `owner_status` | none; read-only status or notice | 22 |
| 18 | `disabled` | none; reviewed refusal with compiled reason | 103 |
| 19 | `view_only` | none; browse-only status | 3 |

Only two native forms are admitted, in **both** the [packer](../tools/menudsl/pack.py)
and the [decoder](../LeonidaMenu/src/menudsl.c). `0x04D21127C5AD3A60` is
`SET_CLOCK_TIME(hour 0–23, minute 0–59, second 0–59, 0)` for fixed presets
([clock logic](../LeonidaMenu/src/hook_world.inc#L336-L343)). `0xECE1B51627A201A3`
is `CLEAR_WEATHER_TYPE_PERSIST()` ([weather reset](../LeonidaMenu/src/world_weather.c#L22-L27)).
These describe the calls, not the surrounding state transitions. The packer
checks hashes against the [repository index](../tools/game/native_handlers.tsv)
used by [Native DB CI](../.github/workflows/nativedb.yml). `--db` additionally
joins `natives` by hash and requires a unique matching namespace, name and
parameter count. Missing or conflicting metadata fails the build. No name-only
lookup, inference of calling convention from arity, addresses or pointers.

## Wire layout and budgets

All fields are little-endian unsigned integers. Sections immediately follow one
another without alignment or padding. Offsets into the string pool are bytes;
row and argument offsets are **indices**, not byte offsets.

| Section | Record fields | v0.7.1 bytes |
|---|---|---:|
| Header | `MDSL` (4 literal bytes), u16 format=1, pages, rows, word count; u32 total bytes | 16 |
| Pages | u16 name offset, first row, row count | 606 |
| Rows | u16 key offset, config offset (`0xffff` absent), first word; u8 op, when, word count, reserved=0 | 9,300 |
| Words | u32 operands; native calls prepend the low then high u32 of the hash | 1,188 |
| Strings | interned, NUL-terminated keys and identifiers | 18,006 |

The **29,116-byte** file is borrowed in place. Hard caps: **64 KiB** per blob,
256 nonempty pages, 2,048 rows, four scalar arguments plus an optional hash.
There is no heap, CRT initialization, recursive traversal, VLA or input-sized
stack buffer. On arm64 macOS with Apple Clang 21 `-O2 -ffreestanding`, the view
was 40 B, a decoded row 56 B and `.su` reported 208 B for `md_open` and 112 B
for `md_dispatch` (excluding callbacks). CI checks individual frames against
512 B and rejects undefined symbols. These are **not** PS5 stack measurements.
Rebuild with target flags, sum live frames including callbacks and measure the
tick thread as in the [engineering checklist](ENGINEERING-CHECKLIST.md).

The [576 KiB arena](ARCHITECTURE.md) is shared, not a reservation. One maximum
blob consumes 64 KiB; staged replacement can require 128 KiB for the two blobs
alone. Check actual free space alongside VM peaks, I/O buffers and alignment.
Refuse reload if staging cannot fit; never put the file on the tick stack.

## Runtime contract and trust boundary

- Read at most the cap with a separate overflow check, not a silently truncated
  prefix. `md_open` takes the actual byte count and a distinct output view.
  It validates the full layout **before** exposing it: exact size, magic and
  version, contiguous exhaustive page/word ranges, terminated strings and
  start offsets, reserved fields, predicates, opcodes, arity, ranges, native
  allowlist and link targets. Failed open clears the output. Cost is linear
  at load and constant per indexed lookup.
- Keep bytes immutable and alive. Use `md_page_at` and `md_row_at` with page
  and page-local row indices. `md_dispatch` passes a temporary decoded row and
  caller context to `md_handlers.by_op[op]`; only nonzero callback success is
  accepted. See the [API](../LeonidaMenu/src/menudsl.h). Submenus request one
  navigation step; do not recursively follow links. Bound any navigation history.
- Validation is not authorization. Labels, `config` and predicates are untrusted.
  Bind only approved `(page, key, config, op)` tuples, validate live values and
  enforce capabilities independently in real callbacks. Script actions take no
  path or source; selection belongs to a trusted manager. Unknown bindings stay
  disabled. The generic host stubs only record calls.
- For any future **hot reload**, validate into a separate candidate, swap views
  at a serialized tick boundary, reset stale indices and retire the old buffer
  after its last reader. The installed runtime deliberately publishes only once.
