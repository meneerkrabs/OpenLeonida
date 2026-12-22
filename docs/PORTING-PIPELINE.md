# Port a Leonida release with portgen

One portgen run produces and tests a complete **definition** for every placed
`(page, key)`, even for an empty delta. No hand-maintained list of missing rows
is needed. An unsupported operation is an explicit, disabled `unresolved` item,
not an omitted row or a successful no-op. Resolve those items by adding evidence,
a binding or a reusable tested rule, never by editing generated files. Portgen
does **not** install a menu, execute an archive or verify in-game effects.

## Generate from the repository root

Python 3.9+ (stdlib). Keep the ZIP outside the checkout. For bytecode and the
host checks, use Bash, CMake, Clang/Clang++ and Rust 1.77+ (edition 2021).
Build the vendored host tools once:

```sh
v=v0.7.1; zip="$HOME/Downloads/LeonidaMenu_$v.zip"; d="build/portgen/$v"
luau=tools/romp/vise-luau
(cd "$luau" && sh scripts/compiler.sh && cmake --build build/compiler --target Luau.VM --parallel 4)
compiler="$luau/build/compiler/luau-compile"
```

Generate the full definition, delta and optional bytecode in one run:

```sh
python3 tools/portgen/portgen.py "$zip" --version "$v" --emit rust --luau-compile "$compiler"
```

Omit `--luau-compile` for source-only `.luau` output. The same row contracts
run before publication. To reproduce CI, also verify against an independent
reference and exercise both host boundaries:

```sh
ref="data/parity/$v/rows.json"; test -f "$ref" || ref="$d/rows.json"
python3 tools/portgen/check_definition.py "$d/definition" --reference "$ref" --luau-compile "$compiler"
bash tests/portgen/run_scripts.sh "$d/definition"
cc -std=c11 -ILeonidaMenu/src "$d/definition/test_dispatch.c" -o "$d/probe" && "$d/probe"
python3 "$d/rust/test_rows.py"
```

`v06_worklist.json` and the separate worklist line in `summary.md` count
[host contracts](V06-PARITY-CI.md), not the release delta. Portgen reads the
CSV; only the v0.6 gate actually runs those contracts. With 70 Inventory
promotions the v0.7.1 static proposal moves from 473 to 543 pairs. The 63
row tasks and 930 descriptors do not change: 76 MDSL spawn descriptors already
existed, including six partial six-pack rows. No release baseline is rewritten.

## Full definition versus delta

`definition/definition.json` (schema 1) keeps exact page, key, placement source,
optional label/config and the evidence, predicate, kind and action. The sidecar
is **not** a `menu.bin` or a new wire format. On v0.7.1, all **930/930** pairs
have a descriptor and a case. The [MDSL](MENU-DSL.md) graph has 10
unreachable pages. `definition/coverage.json` lists them and counts the kinds:

| Kind | Rows | Meaning |
|---|---:|---|
| `mdsl` | 788 | Includes 90 `owner_action`, 35 `owner_link`, 4 `owner_browser`, 1 `owner_status`, 8 `native_call` and 5 plugin `run_script` controls |
| `menu_dispatch` | 7 | Offline routes (`auto`); index into **`definition/menu_rows.h`** |
| `run_lua_script` | 1 | `Vehicle Menu / Fix engine` lacks a matching live owner request |
| `unresolved` | 134 | 47 blocked, 29 missing adapters, 34 without a known operation, 16 needing live parameters, 8 ambiguous |

Only the last three kinds replace the 142 `needs_new_action` **in the sidecar**.
The fallback C table keeps scripts and refusals inert. Never mix its indices or
header with the delta adapter. An unresolved action has `enabled: false`, a
`code` and a `reason`; e.g. the changelog describes placing a weapon as a pickup
but supplies neither the current selection nor a ground placement contract.
A config key is not proof of a writable widget. A v0.6 veto takes precedence
over a plausible script. A bound host fixture is not a live state consumer.

[Recipes](../tools/portgen/recipes.py) require a unique page/key match and a
reviewed table, command and argument. They cover clock offsets, clearing a
post-effect, blood or wanted level, washing, engine health, boost and flipping.
The MDSL owner routes supersede ten previous script descriptors. The VM gate
still exercises the nine displaced programs separately in a temporary directory;
they are not emitted as duplicate routes in the release.
The `source` in each script action points to `scripts/<recipe>.luau`; `calls`
records the ordered 64-bit hash **strings** and VISE signatures. The compiler
writes the sibling `.luauc`. Loading returns a function without calling a
native. A trusted host must enforce `scripts_enabled`, then invoke the function
and handle errors or `false`. [The host test](../tests/portgen/luau_host.c)
loads actual bytecode with the vendored VM and VISE bindings and checks exact
native traces, arguments, clock wrap, capability and handle guards against a
recording backend. These are isolated operations, not menu synchronization,
freeze/god mode handling or PS5 proof. No script is auto-installed or run by MDSL.

Every run requires unique reviewed hashes in `tools/game/native_handlers.tsv`.
Add `--db "$HOME/projects/openleonida-mcp/data/gta6_natives.db"` for read-only
SQLite verification, or `--native-index /path/to/gta6_natives.json` for the
pinned Native DB input. Both check namespace, name, arity, return and parameter
signature by hash. No ABI is inferred from arity. No ZIP code, untrusted labels,
addresses or database files are embedded in scripts.

## Review and apply

1. Review `summary.md`, `delta.{json,md}`, `todo.{json,md}`, `rows.json` and the candidate `baseline.json` in `$d`. Add evidence for unplaced labels to `data/parity/$v/annotations.json` and repeat **before** pinning. Omit the ZIP to use `data/parity/$v/rows.json`. `--previous` accepts an earlier version, `v0.6`, or a path to schema-1 `rows.json`; otherwise the numerically nearest older version wins. `--data-dir` and `--out` change the two separate roots.
2. `definition/cases.json` is the passing, full-inventory contract suite. `--scaffold` separately generates deliberately **red** downstream effect templates for the delta. Use these when adding behavior tests to an owning module; they are not the coverage gate. Do not edit the disposable output. The next invocation replaces generated files, including optional outputs.
3. Only after reviewing the diff and testing the port, use `--apply` to install the reference and baseline in `data/parity/$v`. Review and commit those JSON files, annotations, integrated implementation and tests, **not** `build/` or the ZIP. [Release parity](PARITY-CI.md) checks every pinned version. A green check is not full coverage or PS5 verification.

The default run writes **only** the build directory. The generator checks both input versions’ existing pins including byte digests and each required page/key against the current source, not a net coverage count. It rejects pinned reference drift, a loss offset by a gain, and applying an empty floor. Without any wired pairs, planning still works but produces no baseline. A removal in the new inventory never rewrites the older gate.

## How to use the generated implementation

Each `items[]` entry in `todo.json` has an owner suggestion, stable test name, acceptance criterion, parity evidence status, index and `action` descriptor. `source` is the current menu page ID; `target` is a submenu page. `type`, `action` and `arg` follow [MenuItem](../LeonidaMenu/src/types.h); `handler` is the pad entry point. Indices are local to **this** generation. Keep the C and Rust outputs together.

- Include the generated `menu_rows.h` in **one** menu translation unit. Enumerate `portgen_rows[0..portgen_count)` by page/key. For a registered page, expose resolved rows via `portgen_item(index, selected, &item)` in the page provider; do not duplicate an existing exact row. Update its count/registration along with the provider. Keep the original backing rows for live lookups; do not recursively resolve the same generated row through `get_item`.
- In the existing menu context, `portgen_dispatch(index, selected, direction)` calls `run_action`, `pad_enter` or `change` exactly once for a valid input. It rejects wrong pages, missing bindings, out-of-range or busy selections and blocked actions. `selected` is the **live source row**, not a file index: `get_item` supplies the checked argument or widget pointer. `direction` is ±1 for widgets. Return: 1 forwarded, 0 navigation refused, −1 not dispatched. The generated `display` row reads the settings status, never an action.
- `parameterized` rows have operative navigation or widget code. On the menu thread call `portgen_bind(index, registered_source, data)` with a `MenuItem` containing the registered child `.page` or long-lived `.value` and verified `.min/.max/.step` or `.names` (zero-based choices). The owner supplies the state consumer, valid ranges and sufficient choice storage. No page IDs or gameplay limits are invented. The test binds host fixtures only.
- `needs_binding` records a known operation or data provider without a complete live adapter; `blocked` preserves the worklist veto. Neither can dispatch. `new_action_type` records a proposed C signature where no suitable existing operation was found. Implement and test that handler before adding a rule in [actions.py](../tools/portgen/actions.py). Family patterns such as teleport, spawn, toggle, stat, weapon and native-call are **not** authorization to guess an action number, native address or arguments.
- With `--emit rust`, `rust/menu_rows.rs` is an allocation-free `#![no_std]` crate with static C strings and `#[repr(C)]` descriptors. The exported `portgen_v0_7_1_row` (version varies) returns nulls after the last row. Call a row’s `run` with the matching C `portgen_dispatch` callback, selection and direction. Unresolved actions return −1 without a callback. No VM, heap, unwinding or console access is needed.

`rust/test_rows.py` compiles the crate and links the host probe to `test_dispatch.c`. It checks actual emitted bytes against the delta projected from `rows.json`, checks descriptors against the plan, and follows Rust → C → pad API spies. This proves routing, **not** the downstream effect. For C-only hosts omit `--emit rust` and substitute `cc -std=c11 -ILeonidaMenu/src "$d/test_dispatch.c" -o "$d/test_dispatch" && "$d/test_dispatch"` for the Rust check. Run generator tests with `python3 -m unittest discover -s tests/portgen -v`.

## What the counts mean

The importer reads only `language.json` and optional `CONFIG.md`, keeping exact English keys, not translations. The [v0.6 fixture](../tests/portgen/fixtures/v0.6/rows.json) is the same importer’s `reference(members(archive, "v0.6"), fixture_dir)` saved with `check_parity.save`, using the frozen page hints and no annotations. It is comparison data, not an extra pinned release. Its input digests match [the archive comparison](V071-DELTA.md). The hints themselves are partial and filtered to v0.7.1; these are **inferred groups**, not measured upstream page counts.

| v0.6 → v0.7.1 | Added | Changed | Removed |
|---|---:|---:|---:|
| Page groups | 12 | 13 | 0 |
| English keys | 1,672 | 28 | 79 |
| Placed page/key pairs | 63 | 0 | 4 |

A changed row keeps its page/key but differs in metadata. A changed page or shared label has different membership or evidence. The 28 shared keys are **not** 28 rewritten strings. Renames stay additions/removals unless reviewed; no fuzzy pairing. Pages and unplaced texts have separate review tasks, not executable rows. A text fragment or choice is not a missing feature.

On the initial checkout, 15 of 63 rows dispatch directly (13 commands, two submenu links) and one displays live status. Six of those 15 already had static parity evidence. Another 21 dispatch after supplying page/widget bindings; nine need adapters, seven are blocked and ten require new action types. For example `Save current position` under Saved locations is action 206, not Teleport Menu’s action 6. The four `Reload folder` routes must not be used for the unconnected Spooner browsers.

## GitHub Actions

On PRs and pushes to `main`, every committed release is generated. The gate
compares descriptor and case identities to the reference, validates MDSL
operands, C slots, script files and refusal reasons, and regenerates the entire
`definition/` directory for byte comparison. Missing, duplicate, extra or edited
artifacts fail even if totals balance. New uncommitted ZIPs use the validated
import as the reference. CI also compiles and exercises C, Rust and Luau.
This proves exhaustive generated output, not the absence of unrelated manual
code elsewhere in the menu.

`gh workflow run portgen.yml --ref main -f version=v0.7.1 -f previous=v0.6` uses the committed reference. For a new release, add `-f zip_url=https://github.com/OWNER/REPO/releases/download/TAG/LeonidaMenu_vX.Y.Z.zip` using a matching public release asset (64 MiB limit). No credentials, query strings or arbitrary hosts. The [read-only workflow](../.github/workflows/portgen.yml) validates inputs, tests C and Rust dispatch and existing parity gates, posts counts to the job summary and uploads `leonida-portgen` for 14 days. It never uses `--apply`. Deliberately red behavior templates are outside normal discovery; the generator suite verifies their failure.
