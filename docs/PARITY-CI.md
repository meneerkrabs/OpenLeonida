# Leonida release parity

[Release parity](../.github/workflows/parity.yml) checks the imported English
menu targets against the checked-out Vicewave C sources. **Green means that no
previously wired target was lost.** It does not mean every item exists, that
settings files are compatible, or that a PS5 ran the actions.

## v0.7.1 baseline

The ZIP does **not** contain a menu tree. `language.json` has seven `_` notes
and **4,240 distinct English texts** (also the count in `CHANGELOG.txt`).
The English text is the key; values are translations. No page IDs, order,
row types, action IDs or multiplicities are supplied. Strings include headers,
choices, notifications and fragments. `TRANSLATING.md` also excludes generated
lists and game-provided names. Counting all texts as missing features would be
wrong. The exact upstream row/page total cannot be recovered from this file.

We can place **894 texts in 930 distinct (page, key) pairs on 101 page groups**.
The same label may belong to several pages; repeated labels on one page count
once. In the current scan, 25 groups have all targets wired, 7 only missing
targets and 69 mixed or uncertain results. **3,346 texts remain unplaced**;
23 have possible page matches. They remain in the report, outside the denominator.
Reimporting `LeonidaMenu_v0.7.1.zip` reproduced `rows.json` byte for byte
(SHA-256 `1317f65125219796e4ff08c6e67e36949cb9b7bee5cdfe134eafd5c5e932b6e5`).

| Basis | Pairs | Implemented | Missing | Unknown |
|---|---:|---:|---:|---:|
| `CONFIG.md`, matching English key | 180 | 94 | 6 | 80 |
| Legacy v0.6 page hint | 689 | 454 | 23 | 212 |
| Reviewed release hint | 61 | 8 | 46 | 7 |
| **Current scan** | **930** | **556 (59.78%)** | **75** | **299** |

All **556** implemented pairs are pinned in the
[committed baseline](../data/parity/v0.7.1/baseline.json). It grew from 473 to
556 in two reviewed steps: the 71 pairs earlier scans already reported as
unpinned gains (the 70 consumables rows dispatched by `CONSUMABLES_MENU_SPAWN`
in `pad.c`, and `Vehicle Menu / Fix engine`), then eight and four new ones. The
`Consumables Menu / Amount` slider writes `g_consAmount`;
[MD_SPAWN](../LeonidaMenu/src/mdsl_actions.c) checks its range before passing the
request to the consumables handler. This is a C state consumer, not evidence
that inventory changed.

The first eight new pairs come from three changes, none of them console evidence:

- `Weapon Menu / Max ammo`, `Refill clip`, `Type weapon name` and
  `Inventory / Give parachute` were already dispatched and host tested, but the
  handler names its action through a constant (`case WEAPON_ACTION_AMMO`). The
  scanner now accepts a constant the sources define with exactly one value.
- `ViceOnline Menu / Leave session` and `Send message` are posted to the
  family's own queue (`viceonline_menu_enqueue`), which guards on action 57 and
  handles args 103 and 106 on the tick. The scanner now accepts that queue as a
  dispatch entry.
- `World Menu / Chaos & Zombies` and `Sky & Physics` are two new submenu links to
  the existing pages 61 and 64. v0.7.1 lists both under World; the target pages
  keep their v0.6 titles and rows.

The next four are the `VI-Patches Menu` aliases `No Dark Edges`, `No Vignette`,
`No depth of field` and `No lens flare`. Their `kPatches` rows hold only a label;
`patches_menu_item()` hands out the matching `kPostFx` row under that label
(`test_patches_menu.c` checks the four state pointers). The scanner now follows
exactly that pattern: an item function that copies another table's row and keeps
the row's own label. The alias inherits the copied row's evidence, so the four
count through `g_vis*` in `visual.c`. The MDSL generator keeps reading the raw
label-only rows, so its blob did not change.

`CONFIG.md` names 184 saved settings. Four labels no longer appear verbatim;
their setting IDs are recorded in `config_without_key`, not silently renamed.
The other groups are hypotheses, especially where a feature moved (the old
Fun Menu vs World). The static scanner has no mapped rows for plugin lifecycle
controls or hunger/thirst settings. `Give all weapons` was removed upstream;
`Give as pickup` is a new target, not a synonym. See [release changes](V071-DELTA.md),
including the recorded disposition of the 48 v0.6 labels that lost their key.

### Static wiring versus MDSL

[Menu DSL](MENU-DSL.md) classifies descriptors for the same pairs. The parity
scanner does **not** count an opcode, route declaration or generated descriptor
as a handler. It can count a real C consumer in `mdsl_actions.c`, as above.
Comparing all 930 statuses at `8e6f03a`, `9b22d39` and `4ca8db4` found **no
status changes** as MDSL grew from 656 to 750 to 788 classified pairs.

The following join includes [the 70 inventory gains](V06-PARITY-CI.md) in
`1caf0a9`, the `Vehicle Menu / Fix engine` consumer and the twelve pairs above.
None of the reviewed notices count as a new C handler:

| MDSL v0.7.1 | Pairs | C implemented | C missing | C unknown |
|---|---:|---:|---:|---:|
| Standard bindings | 824 | 543 | 38 | 243 |
| Reviewed notices | 106 | 13 | 37 | 56 |
| Classified | 930 (100%) | 556 | 75 | 299 |

Join `build/menudsl/menu.json` to `report.json` on exact page name and key,
not on row position. The 930 include 101 `owner_action`, 35 `owner_link`,
4 `owner_browser` (handoff only), 22 `owner_status`, 103 `disabled` and 3
`view_only`. The latter three kinds never dispatch. The installed graph reaches
all 101 pages, which does not establish support for all rows. The five plugin
`run_script` descriptors count as classified, but only refresh requests a scan;
the other four are stubs. Do not add these counts to static coverage.

## Run and read the gate

From the repository root, Python 3.9+ standard library only:

```sh
python3 -m unittest discover -s tests/parity -v
python3 tools/parity/check_parity.py                         # every version
python3 tools/parity/check_parity.py --version v0.7.1 --min-coverage 50
```

Find `summary.md` and `<version>/report.{json,md}` under `build/parity/`.
JSON includes each pair's source, status, reason and C evidence where available.
For a matching baseline, `gains` lists newly wired pairs not yet pinned;
`regressions` lists lost pins. The Markdown summary shows up to 15 of each,
plus counts per page. Gains are informational and never update the baseline.
The workflow runs on relevant pushes to `main` and pull requests. It publishes
the summary and the `leonida-parity` artifact even on a regression. Queue all
versions without waiting:

```sh
gh workflow run parity.yml -R meneerkrabs/Vicewave --ref main -f min-coverage=0
gh run list -R meneerkrabs/Vicewave -w parity.yml
```

Each version is checked independently. Exit 1 for a lost implemented pair,
reference drift, an invalid/missing release or baseline, or coverage below the
requested percentage (0–100, default 0). The threshold uses the unrounded
fraction. A newly implemented row **cannot offset** a deletion elsewhere.
Exit 2 indicates setup/argument errors, including finding no versions. The
unit tests deliberately remove a state consumer and replace a wired label
with another, keeping the total constant. Both must fail the gate.

## Import the next release

1. Keep the ZIP outside the checkout. Use the actual version in both places:

   ```sh
   version=v0.7.1  # replace with the new vX.Y.Z
   python3 tools/parity/import_reference.py "$HOME/Downloads/LeonidaMenu_${version}.zip" --version "$version"
   python3 tools/parity/check_parity.py --version "$version"
   ```

   The first check for a new version **should fail** for lack of a baseline.
   Inspect its report. The importer reads just `language.json` and optional
   `CONFIG.md` inside `LeonidaMenu_vX.Y.Z/` (or a matching flat ZIP). It does
   not extract or execute the loader. It never uses live C sources to decide
   what the reference must contain.
2. Review release notes, `unplaced` and `candidate_pages`. Optionally add
   `data/parity/<version>/annotations.json` as `{"Page": ["Exact English key"]}`
   and re-run the import. Every annotation must exist in the release. Review
   ambiguous legacy placements rather than assuming old paths are current.
   Add new C table names to [pages.json](../tools/parity/pages.json) as needed.
3. Only after reviewing gaps and the diff, create the baseline and rerun all:

   ```sh
   python3 tools/parity/check_parity.py --version "$version" --write-baseline
   python3 tools/parity/check_parity.py
   git add "data/parity/$version"
   git diff --cached --stat
   git commit -m "test(parity): track Leonida $version"
   ```

   Commit any intentional scanner or page-map changes too. Do not commit the
   ZIP. To ratchet up an existing release, review the old-vs-new implemented
   set before updating it. Never regenerate a baseline just to clear red CI.

## Data and evidence rules

- [Data provenance](../data/parity/README.md). `rows.json` schema 1 stores
  `version`, input `sha256` digests, `key_count`, `config_without_key`, `rows`
  and `unplaced`. Rows are `{page, key, source, config?}`; `key` **is** the
  exact English label, including whitespace. `config` is a setting ID, not a
  game action. CONFIG evidence takes precedence over annotations and then
  legacy hints for the same pair. `baseline.json` schema 1 binds `version`,
  `rows_sha256` and `implemented` (page → required keys).
- The 198-entry v0.6 worklist was a backlog, not a menu tree: 91 CSV labels
  were blank; 97 matched v0.7.1 verbatim. Its status snapshot had 67 ported and
  131 blocked. The separate [v0.6 gate](V06-PARITY-CI.md) resolves those rows,
  adds grouped controls and runs host cases. Here the public `v06_rows.csv`
  blocks positive claims on open/blocked entries and requires the named handler
  definition for ported ones. It does not override newer missing evidence.
- `menu_source.py` reads positional, designated, octal and common macro
  `MenuItem` initializers under `LeonidaMenu/src/tables/`, the world header,
  selected inline pages in `items.c` and community menus. It checks page
  registration, `*_menu.c`, `pad.c` dispatch and state references outside
  declarations/settings. A dispatch may name its action through a constant the
  sources define with exactly one value, a row may enter its family's
  handler through `*_menu_enqueue` in `pad.c`, and a label-only row that the
  family's item function replaces with another table's row (keeping its own
  label) inherits that row's evidence; a name defined twice with different
  values counts for nothing. It is not a compiler or a reachability
  proof.
- **Implemented** = matching page and key, plus static evidence of a submenu
  link, action dispatch or state consumer. A link does not prove its children.
  **Missing** = no mapped actionable control or an explicit unavailable action.
  **Unknown** = pending effect, browse-only, known blocker, stub or insufficient
  wiring evidence. A page is implemented or missing only if all its pairs are;
  mixed pages are unknown. New syntax, renamed labels and runtime-generated rows
  can cause false gaps. Numeric arguments, limits and in-game effects need
  separate tests. `menu_objectdb.c` is a model catalogue, and
  `tools/translations_en.tsv` covers text blobs, not handlers. Neither earns
  coverage. `unplaced_tsv` and `candidate_pages` are diagnostic only.
