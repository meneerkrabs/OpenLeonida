# Port a Leonida release with portgen

Portgen generates `MenuItem` rows, dispatch code, tests and a proposed parity floor. It does **not** install a menu, execute an archive, or count generated code as a working effect.

## Three commands from the repository root

Python 3.9+, a C11 compiler and, for the Rust check, Rust 1.77+ (edition 2021). Keep the ZIP outside the checkout. Substitute the next release for `v0.7.1`:

```sh
v=v0.7.1; zip="$HOME/Downloads/LeonidaMenu_$v.zip"; d="build/portgen/$v"; python3 tools/portgen/portgen.py "$zip" --version "$v" --emit rust --scaffold
python3 "$d/rust/test_rows.py" && python3 "$d/scaffolds/test_delta.py"
python3 tools/portgen/portgen.py "$zip" --version "$v" --emit rust --scaffold --apply && python3 tools/parity/check_parity.py
```

1. Review `summary.md`, `delta.{json,md}`, `todo.{json,md}`, `rows.json` and the candidate `baseline.json` in `$d`. Add evidence for unplaced labels to `data/parity/$v/annotations.json` and repeat **before** pinning. Omit the ZIP to use `data/parity/$v/rows.json`. `--previous` accepts an earlier version, `v0.6`, or a path to schema-1 `rows.json`; otherwise the numerically nearest older version wins. `--data-dir` and `--out` change the two separate roots.
2. The linked dispatch test should pass. **The optional behavior scaffolds should fail.** Copy the selected tests out of `build/`, replace each `self.fail` with assertions, watch the real behavior test fail, then integrate the generated rows and supply missing state/handlers until it passes. Run the owning module’s tests. Do not edit the disposable output or skip a failing test. The next invocation replaces generated files, including optional outputs.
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

`gh workflow run portgen.yml --ref main -f version=v0.7.1 -f previous=v0.6` uses the committed reference. For a new release, add `-f zip_url=https://github.com/OWNER/REPO/releases/download/TAG/LeonidaMenu_vX.Y.Z.zip` using a matching public release asset (64 MiB limit). No credentials, query strings or arbitrary hosts. The [read-only workflow](../.github/workflows/portgen.yml) validates inputs, tests C and Rust dispatch and existing parity gates, posts counts to the job summary and uploads `leonida-portgen` for 14 days. It never uses `--apply`. Deliberately red behavior templates are outside normal discovery; the generator suite verifies their failure.
