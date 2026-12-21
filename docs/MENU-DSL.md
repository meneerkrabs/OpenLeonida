# Runtime menu definitions (MDSL v1)

**Host prototype, not linked into LeonidaMenu.** A release supplies pages, exact
English keys, visibility and typed actions as data. The executable supplies a
small decoder, a table of trusted callbacks and any live state. An existing
primitive with different labels, layout, predicates or arguments needs a new
`menu.bin`, not a rebuild. A new primitive, native signature or platform binding
still needs code and review. No game native, script or file operation is run by a
descriptor here.

## Reproduce and update

From the repository root, with Python 3.9+ (stdlib), Bash, Clang and `nm`:

```sh
bash tests/menudsl/run.sh
# Optional: also verify against a local, read-only native database.
bash tests/menudsl/run.sh --db "$HOME/projects/openleonida-mcp/data/gta6_natives.db"
```

[Menu DSL CI](../.github/workflows/menudsl.yml) runs the first command and
publishes `menu-dsl`: `menu.json`, `menu.bin`, `summary.json` and `runtime.su`.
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
picking the first match. For example `Weather Menu / Clouds` can be a choice or
a preset; `Stats Menu / Max health` lacks the character identity. Both stay
unresolved. `config` alone never implies a toggle.

**656/930 (70.54%) classified; 274 `needs_new_action`.** The latter include
70 without a table match, 8 ambiguous pairs and 196 without a supported
mapping, including browse-only and external/dynamic destinations. The marker
means “needs a mapping or new action type”, not 274 distinct new primitives.
The inferred graph reaches 89 pages (864 rows) from page zero ignoring visibility;
`summary.json` names the other 12. They remain addressable by index. The counts
below describe **descriptor shapes**, not the [static parity gate](PARITY-CI.md)
or verified effects. In particular 419 state controls still need a registry of
live values, bounds, choices and any secondary activation behavior.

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
Missing handlers and the explicit unresolved opcode always refuse dispatch.

| ID | `action.op` | `args` in order | Rows |
|---:|---|---|---:|
| 0 | `needs_new_action` | none; disabled | 274 |
| 1 | `submenu` | destination page name, compiled to a zero-based index | 94 |
| 2 | `toggle` | none; use the approved state binding | 219 |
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

Only two native forms are admitted, in **both** the [packer](../tools/menudsl/pack.py)
and the [decoder](../tools/menudsl/menudsl.c). `0x04D21127C5AD3A60` is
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
| Words | u32 operands; native calls prepend the low then high u32 of the hash | 1,180 |
| Strings | interned, NUL-terminated keys and identifiers | 18,006 |

The **29,108-byte** file is borrowed in place. Hard caps: **64 KiB** per blob,
256 nonempty pages, 2,048 rows, four scalar arguments plus an optional hash.
There is no heap, CRT initialization, recursive traversal, VLA or input-sized
stack buffer. On arm64 macOS with Apple Clang 21 `-O2 -ffreestanding`, the view
was 40 B, a decoded row 56 B and `.su` reported 208 B for `md_open` and 112 B
for `md_dispatch` (excluding callbacks). CI checks individual frames against
512 B and rejects undefined symbols. These are **not** PS5 stack measurements.
Rebuild with target flags, sum live frames including callbacks and measure the
tick thread as in the [engineering checklist](ENGINEERING-CHECKLIST.md).

The [512 KiB arena](ARCHITECTURE.md) is shared, not a reservation. One maximum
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
  accepted. See the [API](../tools/menudsl/menudsl.h). Submenus request one
  navigation step; do not recursively follow links. Bound any navigation history.
- Validation is not authorization. Labels, `config` and predicates are untrusted.
  Bind only approved `(page, key, config, op)` tuples, validate live values and
  enforce capabilities independently in real callbacks. Script actions take no
  path or source; selection belongs to a trusted manager. Unknown bindings stay
  disabled. The host stubs only record calls.
- For a future menu integration, validate into a separate candidate, swap views
  at a serialized tick boundary, reset stale indices and retire the old buffer
  after its last reader. Keep the last known good view on rejection. The fixture
  tests sequential replacement, not asynchronous file I/O or console deployment.
