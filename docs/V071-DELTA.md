# Leonida Menu v0.6 → v0.7.1: what changes for Vicewave

**Retire `Give all weapons` from the parity target first.** The new release removes it after reports of blocked story progress. `Give as pickup` drops one selected weapon; it is not a rename. **Done:** the row is gone from `menu_weapon.c`, an old 41/3 request grants nothing (`test_weapon_loadout.c`) and `test_weapon_menu.py` keeps it as a retired v0.6 row. `Give as pickup` is still unported.[1][7]

| Comparison | Result | What it measures |
|---|---:|---|
| `language.json` | 2,647 → 4,240; **+1,672 / −79** | Distinct English keys, including messages, fragments and choices. 2,568 unchanged; net +1,593. |
| Static v0.6 menu | **48** row occurrences lose their exact key on 17 pages | **8** plausible relabels, **1** explicit removal, **39** other occurrences without a confirmed disposition. All 48 have a recorded disposition in `reconcile.json`. |
| v0.6 worklist | **6** of 193 item labels drop out | A subset of those 48: 1 likely relabel, 1 removal, 4 unresolved. |
| `CONFIG.md` | **184 → 184** | No documented key additions, deletions, renames or changed key-to-row mappings. Vicewave uses a different file format. |

This is an offline comparison, not a PS5 result. The v0.7.1 translation template has no page IDs, row order or action IDs. It cannot give an exact count of new playable rows or prove that a missing string means a removed action. The page numbers below belong to **v0.6**, not to the port.

## Reproduced release delta and current coverage

[Portgen](PORTING-PIPELINE.md) compares the [v0.6 fixture](../tests/portgen/fixtures/v0.6/rows.json) with the [v0.7.1 import](../data/parity/v0.7.1/rows.json). Reimporting the ZIP reproduced the committed reference exactly. These are **placements**, not a new dump of either menu tree.

| Inventory | v0.6 → v0.7.1 | Added | Changed | Removed |
|---|---:|---:|---:|---:|
| Page groups | 89 → 101 | 12 | 13 | 0 |
| English keys | 2,647 → 4,240 | 1,672 | 28 | 79 |
| Placed `(page, key)` pairs | 871 → 930 | 63 | 0 | 4 |

The 28 changed keys are **among the 2,568 shared texts**: their placements changed, not their spelling. A group changes if it gains, loses or changes a pair. No retained pair changed metadata. The four removed pairs are the old display labels for the four settings listed below, not four deleted config keys.

[Static parity](PARITY-CI.md) found **544/930 implemented (58.49%), 77 missing, 309 unknown** at the import (552, 75 and 303 after the delta round; see the gains section of PARITY-CI.md). All 473 pinned pairs still match. Of the 63 added pairs, 6 are statically wired, 48 missing and 9 unknown.

[MDSL](MENU-DSL.md) now classifies **930/930** pairs: 824 standard bindings (including 22 read-only statuses), 103 disabled with reasons and 3 view-only. The 63 additions split into 27 standard bindings and 36 disabled rows. At `4ca8db4`, 142 pairs were still **unclassified**, not reviewed refusals. The two measures overlap; neither verifies in-game effects.

Reproduce from the repository root without updating any pins:

```sh
python3 tools/portgen/portgen.py "$HOME/Downloads/LeonidaMenu_v0.7.1.zip" --version v0.7.1 --previous v0.6
cmp data/parity/v0.7.1/rows.json build/portgen/v0.7.1/rows.json
python3 tools/parity/check_parity.py --version v0.7.1
python3 tools/menudsl/generate.py --out build/menudsl
```

## Release changes

The v0.7.1 `CHANGELOG.txt` covers **v0.7 → v0.7.1 only** (lines 3–42). The table combines those release notes with the v0.6 `CHANGELOG.txt` and static controls for the earlier baseline. Both READMEs specify GTA VI `01.002.001`, loader `1.9`. Do not date other differences between the templates to a particular patch.

| Area | Change and consequence |
|---|---|
| Scripts | Plugin Loader → Lua/Luau Plugins: refresh, start, stop, reload and stop all without restarting. Up to **16** concurrent scripts share **72 HUD commands per frame**. Panels, button icons, PNGs and map markers. The reference pairs each script with a matching `.grant` in `/data/leonida/plugins/lua4u/` (README lines 30–49). The separate SDK 0.1.0 beta adds offline Studio, Hello HUD, Base Menu and 21 examples. |
| Appearance and translation | Leonida plays a first-open intro and loops its header/footer; Leonida Old keeps the earlier look. Shared hue, smooth submenu transitions, hints under the menu / at screen bottom / off, names instead of dots while browsing. Christmas theme and missing hint icons fixed. Loaded text budget **128 → 512 KB**; file cap **1 MB** and **120 bytes per translation** unchanged (`TRANSLATING.md`, lines 41–44). |
| Survival and NPCs | Hunger and thirst have separate timers, replenishment, warning and damage controls. Bodyguard count **8 → 50**, randomized looks and individual dismissal; clones stay at 8. Zombie limit **24 → 48**, spawn speed and difficulty including Horde and Nightmare. The old limits are also visible in `menu_bodyguard.c` and `menu_fun.c`.[1] |
| Driving and inventory | Auto-tune a station on entry without locking out manual changes. Teleport with an attached trailer; prepare models while browsing. Towing itself existed in v0.6. Single-weapon pickup replaces the bulk-grant use case (changelog lines 30–33). |
| Fixes | Reset body restores the original build; infinite stamina covers the gym. In view and Possess follow the camera. Changing a looping exhaust effect no longer leaves the old one active. Smoother VI2GETHER minimap dots. |

**Other differences visible in text, not a v0.7 changelog:** `Replay Mode` describes recording the last minute, editing markers and saving three clips. Do not confuse it with v0.6 Mission Replay. Private/public session labels appear where v0.6 described private ViceOnline sessions. The convoy header and full-convoy message both change from 3 cars to 8. These are leads for verification, not measured capacities. The v0.6 archive already documents the phone web server, IPL, XML sharing and saved teleports.

## Saved settings: the gap is compatibility

The two `CONFIG.md` files differ on **one line**, line 252 under “Not saved on purpose”. The old Fun Menu is described under World → Chaos & Zombies and Sky & Physics, plus Crazy traffic, Magnet / Pinball mode, Drunk mode and Light aura. These remain excluded. Count the rows in the **Keys** table (lines 57–240), not the prose estimate of “~190”. The 184 keys span 36 page names. The largest are Vehicle Menu (24), Gun modes and aim (15), Extras (11), Fun guns (11) and Health & body (10).

| Reference contract (both versions) | Vicewave at `73191ad` and missing work[1][2][4] |
|---|---|
| `/data/leonida/config/config.json`, stable camelCase keys, JSON booleans, clamped numbers and zero-based lists | `settings.h` points to `/data/openleonida/config.json`. `settings.c` writes English labels and integers. **0 of 184** reference key names match the **110** emitted by the host settings worker. This is not a count of missing gameplay effects. |
| Keep Self `godMode` and Vehicle `vehicleGodMode` distinct; map e.g. `worldBlackout`, `viewCameraFOV`, `bodyguardCount`, `radioVolume` by page and setting | Only 29 reference entries even share a display label with an emitted key (28 distinct strings). `God mode` in `kVehicle` controls the car. A label-only import would conflate it with Self. `Black hole` is also reused across pages. |
| `loadOnStart` defaults off; apply after about 10 s, twice 250 ms apart. `config.applying` survives until 60 s of healthy runtime; a stale marker suppresses load and disables autoload | Vicewave reads on the first ready tick; a missing `Load on start` allows legacy loading. Validation followed by one assignment pass is not two delayed applications. Add the guard and explicit opt-in before enabling automatic import. |
| Preserve unknown keys, never overwrite invalid JSON, write by temporary file and rename, delete by writing `{}`. Exclude one-shot actions, time-of-day, transient effects and separately stored layout/hotkeys | The current save rebuilds the object from collected rows including `Hour`, `Minute` and layout. The Settings table has no Delete saved settings action. A compact object with the 184 key names and just `0` for every value already takes **4,447 bytes**, over `FILE_MAX = 4096`. This is a size lower bound, not a valid reference fixture. |

**Do not invent new config fields.** The table still lists `animationsBlend`, `animationsSyncWithPartner`, `stealthInvisibilityEveryoneIgnoresYou` and `stealthInvisibilityUndetectable` although their four old display labels are absent from v0.7.1. Verify by changing one setting and comparing saved files. No persistent keys are documented for hunger/thirst, random guard looks, zombie difficulty or spawn speed, station-on-entry or plugin grants. `bodyguardCount` already exists; the higher limit is not a new field.

**Host check:** `cd LeonidaMenu/tests && python3 -B -m unittest -q test_settings` passed 17 tests. Using the same `Settings` worker and its temporary file root, `save` reported `Saved (110 settings)`. On manual `load`, the eight-key v0.7.1 `CONFIG.md` example returned `Load failed: malformed`; `{"viewCameraFOV":60}` returned `Loaded (0 settings)`; the local control `{"Forward distance (m)":35}` returned `Loaded (1 settings)`. The parser rejects a boolean and ignores an unknown numeric key.[1][4]

## Which rows changed?

### Worklist: six lost labels, not six deleted features

Use the [v0.6 source index](V06-TESTDRIVEN-PLAN.md#source-index) and one-based record numbers excluding the CSV header.[7] Of **198** records, 107 have a label (106 distinct), 91 are blank. A literal join finds 97 named records in both templates, 1 only in v0.6 and 9 in neither. Calling the other 4,144 v0.7.1 keys “new rows” would count much of the old menu as new.

Pair `v06-status.json` by record order after checking page, address hints and all nonblank CSV labels. It supplies 26 labels; matching the remaining annotations to table initializers supplies 60 more. Keep #57 (`Launch vehicle up`); omit comment records #10, #59, #84, #105 and #128. Use the full table label `Add my car (I take another)` for #187. All **193** bindings matched the source index and C labels, giving **190 unique labels** on 45 tables.[1][7]

| Worklist page / IDs | Exact result | Interpretation |
|---|---|---|
| Nearby, #116–118 | 3 lost: `Strip nearest ped (30 m)`, `Strip nearby peds`, `Strip everyone (loop)` | `Strip` and `Strip (loop)` appear with new selection terminology. No reliable one-to-one mapping. |
| Inventory, #12 | 1 lost: `Give all weapons` | Explicitly removed. Do not map the old action to pickup. |
| Stealth & invisibility, #167 | 1 lost: `Undetectable (NPCs and police can't see you)` | Still in both settings tables. Runtime status unknown. |
| Bodyguard animations, #185 | 1 lost: `Type facial animation (dict clip)` | Likely `Type face clip (dict clip)`; also counted on reference page 63 below. |
| ViceOnline / Session options, #149–157 | 9 absent from **both** templates | Not evidence of removal. |
| Remaining records | **178** present in both (175 unique) | Largest unchanged groups: Fun guns 13, Gun modes and aim 11, VI-Patches 11, Extras 10, Chaos 10. Presence does not prove a working effect. |

### Reconciliation against the import

Every one of the 48 occurrences has a recorded disposition in [reconcile.json](../data/parity/v0.7.1/reconcile.json), checked by `tests/parity/test_reconcile.py`. All 48 old keys are absent from both the placed pairs and the unplaced texts of the v0.7.1 import.

| Disposition | Count | What changed |
|---|---:|---|
| Relabelled | 8 | The C rows now carry the v0.7.1 text. Actions, arguments and state are unchanged, and none of these labels is a saved-settings key. |
| Removed | 1 | `Give all weapons`, retired with its grant path. |
| Unconfirmed | 39 | Left as they are. A missing text does not show that a feature is gone, and no successor is established. |

The convoy relabel is the one with behaviour attached: the header and the full-convoy message both say 8, so the port's convoy list holds 8 instead of 3. This follows release text; it is not a measured upstream capacity, and no console has run it. The eight relabels do not change the static parity totals, because their new texts have no placed pair on the page that holds the C row.

### All static v0.6 pages

The separate `row-metadata.json` inventory contains **1,077 rows on 89 pages**, including headers and links (1,008 distinct labels). Match each `pages[page][row].label` literally against both templates, keeping repeated labels as separate rows.[5] **989** appear in both, **48** only in the old one, **13** only in the new one and **27** in neither. Those 13 were already v0.6 rows: 11 on ViceOnline (p67), 2 on Session options (p31). For example, `Send message` is new to the dictionary, not the menu.

**Losses by old page**, in descending order. These 48 occurrences account for 45 of the 79 lost keys. The other 34 do not match a static row label, e.g. `Give all weapons: ` is a message fragment, not a second removed action.

| v0.6 page | Lost / total | Old labels or interpretation |
|---|---:|---|
| 210 Nearby peds & vehicles | 17 / 18 | Only `Disco lights` still matches. Radius, both headers, ped and vehicle actions disappear as phrased. New selection labels suggest a reorganization. |
| 19 Player Model Menu | 4 / 24 | `Outfit Changer`, `Nearby peds' outfits`, `Outfit options`, `Model options` |
| 63 Animations | 4 / 33 | Four relabel candidates below. |
| 78 Fun Menu | 4 / 10 | `Chaos & zombies`, `Nearby peds & vehicles`, `Insanity`, `World & sky`. See the World exclusions in `CONFIG.md`. |
| 50 Stats | 3 / 24 | `Lucia`, `Jason`, `Money` |
| 62 Outfit presets; 67 ViceOnline | 2 / 18; 2 / 23 | `Jason`, `Lucia`; `!!!READ THIS!!!`, `Session options` |
| 110 Stance & wheels; 207 Stealth | 2 / 25; 2 / 5 | Both tint choices; `Everyone ignores you` and #167 above. |
| 0 Main; 29 World; 31 Session options; 33 Misc | 1 each | `Fun Menu`; `World` on each of 29 and 31; `ViceOnline Menu` |
| 37 Vehicle; 81 Extras; 159 Convoy; 220 Inventory | 1 each | `Garage (saved cars)`; `Lights and siren`; convoy limit; `Give all weapons` |

<details>
<summary>All 17 lost p210 labels, grouped by the original row type</summary>

- Slider (1): `Nearby radius (m)`.
- Header (2): `Nearby peds`, `Nearby vehicles`.
- Action (12): `Kill nearby peds`, `Explode nearby peds`, `Nearby peds into the sky`, `Knock down nearby peds`, `Set nearby peds on fire`, `Strip nearest ped (30 m)`, `Strip nearby peds`, `Explode nearby vehicles`, `Launch nearby vehicles`, `Kill nearby engines`, `Burst nearby tyres`, `Set off car alarms`.
- Toggle (2): `Everyone flees`, `Strip everyone (loop)`.

</details>

**Eight candidate relabels, not eight proven action identities.** Start with a lost static label and a new key. Case-fold and remove one trailing parenthesized qualifier from each; keep only one-to-one matches in the two difference sets. This yields seven. The eighth is a manual match on the distinctive face-animation input format. The two new variants of `Nearby peds` and `Nearby vehicles` are ambiguous and excluded.

| Page | Old → new |
|---|---|
| 63 | `Blend (smooth loop)` → `Blend`; `Walk style (mood)` → `Walk style`; `Sync with partner (?)` → `Sync with partner`; `Type facial animation (dict clip)` → `Type face clip (dict clip)` (manual) |
| 78 | `Chaos & zombies` → `Chaos & Zombies` |
| 110 | `Headlight tint (?)` → `Headlight tint`; `Tail light tint (?)` → `Tail light tint` |
| 159 | `Convoy cars (up to 3)` → `Convoy cars (up to 8)` (header, not a setting) |

Pairing just these eight leaves **1,664 unpaired additions and 71 unpaired losses** across all texts. These are not additional changes on top of the raw counts.

### New labels by likely page or feature

The table ranks a **reviewed sample of 78** distinct new keys by group size. Each key is absent from both the old template and the old static labels. These groups are inferred, **not** exhaustive page totals. They include navigation and option text. For an exact row count, capture the new page tree with row type, parent, action and argument, then compare those identities, including dynamic lists.

| Group | Keys | Exact v0.7.1 examples counted |
|---|---:|---|
| Replay Mode | 14 | `Replay Mode`, `Start recording`, `Finish recording`, `Replay last minute`, `Open current clip`, `Clear camera markers`, `Undo marker edit`, `Redo marker edit`, `Save clip 1`, `Save clip 2`, `Save clip 3`, `Load clip 1`, `Load clip 2`, `Load clip 3` |
| Nearby targets | 9 | `Peds Menu`, `Objects Menu`, `Nearby distance (m)`, `Nearby objects (X: select)`, `Nearby objects (all targeted)`, `Nearby peds (X: select)`, `Nearby peds (all targeted)`, `Nearby vehicles (X: select)`, `Nearby vehicles (all targeted)` |
| Vehicle / handling and sound | 9 | `Copy handling`, `Copy handling (drift cars)`, `Remember this car's handling`, `Use remembered handling`, `Favorite this car's handling`, `Car's own handling`, `Change engine sound`, `Engine sound from`, `Restore engine sound` |
| Plugins | 8 | `Plugin Loader Menu`, `Lua/Luau Plugins Menu`, `Refresh list`, `Script options`, `Start script`, `Stop script`, `Reload script`, `Stop all scripts` |
| Hunger & thirst | 8 | `Hunger & thirst`, `Show bars`, `Hunger empty (min)`, `Thirst empty (min)`, `Food restores (%)`, `Drink restores (%)`, `Warning at (%)`, `Damage at 0 (%/s)` |
| Sessions | 6 | `Private Session Menu`, `Public Session Menu`, `Session Info Menu`, `PvP Menu`, `Chat Menu`, `Join public session` |
| Outfits | 6 | `Outfit Menu`, `Outfit Options Menu`, `Outfit Preset Menu`, `Wardrobe Menu`, `Face Editor`, `Body shape sliders` |
| Bodyguards / convoy | 5 | `Random look per guard`, `Guard to delete`, `Delete this guard`, `Guards per car (0 = fill)`, `Target guard (0 = all)` |
| World / zombies | 5 | `Sky & Physics`, `Difficulty`, `Spawn speed`, `Horde`, `Nightmare` |
| Settings / HUD | 4 | `Menu hue`, `Under menu`, `Bottom of screen`, `Minimap shape` |
| Radio | 3 | `Station in every car`, `Folder stations on the wheel`, `Rescan folder stations` |
| Weapons | 1 | `Give as pickup` |

## First five implementation and verification priorities

These are proposed tests, not console results. Use the [PS5 checklist](ENGINEERING-CHECKLIST.md); record build IDs, before/after state and the observed effect. Keep originals untouched and use backed-up, disposable test data.[6]

| Order | Change | Host check | PS5 acceptance measurement |
|---:|---|---|---|
| 1 | Retire the bulk grant; expose pickup separately. **Host side done** (`#95`); `Give as pickup` and the console read-back are open. | Update `test_weapon_menu.py` to distinguish the historical fixture from the current menu. Assert old requests cannot grant anything. | Read back Inventory, confirm no bulk action, then observe one selected pickup on the ground. Compare inventory before and after **without collecting**. Do not exercise the old grant. |
| 2 | Import settings safely before adding new persistence | Extend `test_settings.py` with the reference example, booleans, both God modes, unknown keys, a full-size file, malformed input and a stale guard. | On an isolated copy, log both application times, marker creation and removal, then simulate a stale marker with a fixture. Confirm autoload stays off and the original file is untouched. |
| 3 | Verify the script lifecycle and shared HUD budget | Test start / reload / stop / stop-all, missing or mismatched grants, and boundaries 16/17 scripts and 72/73 draw commands. | Start with one harmless counter panel. Read advancing ticks, visible output, arena peak and HUD command count. Reload must leave one panel; stop must leave none. Scale only after checking headroom. |
| 4 | Resolve menu moves and translation capacity. **Eight relabels applied and all 48 dispositions recorded** (`#97`, `reconcile.json`); the 39 unconfirmed occurrences and the page captures are open. | Diff page captures against the eight candidate pairs; test UTF-8 at 120/121 bytes, empty fallback and the 512 KB limit. | Read back page paths, row kinds and choices plus `texts loaded: N` after reloading a known translation set. Check the first and last translated rows and verify each proposed rename on the same operation. |
| 5 | Raise population limits with cleanup, not just larger sliders | Extend `test_bodyguard_menu.py` and `test_fun_menu.py` for separate guard, clone and zombie caps, single dismissal and reset. | Ramp populations separately. Count live entities at 50 guards, 8 clones and 48 zombies; log frame time and peak memory. Dismiss one guard, verify the others remain, then confirm cleanup returns to baseline. |

For priority 3, the VISE manager default is 16 but `menu-link/src-vise/vise_glue.c` explicitly sets **4** at this snapshot and reads `/data/leonida/scripts/*.luauc`. That is not evidence of compatibility with the reference script/grant layout or HUD limits.[3] A host fixture or manager initialization alone does not establish PS5 script execution.[6]

## Reproducing the text counts

Use the unmodified `LeonidaMenu_v0.6.zip` and `LeonidaMenu_v0.7.1.zip`. Read only the text members under each matching directory. Both JSON objects have seven `_` notes and no duplicate keys. Preserve case, punctuation and boundary spaces. The port’s `tools/translations_en.tsv` is a blob translation table, not a v0.6 release dictionary.

```python
import json, zipfile

def labels(version):
    root = f"LeonidaMenu_v{version}"
    with zipfile.ZipFile(root + ".zip") as archive:
        pairs = json.loads(archive.read(root + "/language.json"), object_pairs_hook=list)
    assert len(pairs) == len(dict(pairs))
    return {k for k, _ in pairs if not k.startswith("_")}

old, new = labels("0.6"), labels("0.7.1")
print(len(old), len(new), len(old & new), len(new - old), len(old - new))
for sign, group in [("+", new - old), ("-", old - new)]:
    for key in sorted(group):
        print(sign, repr(key))
```

Local input fingerprints (SHA-256 prefixes, v0.6 then v0.7.1): `language.json` `5b41691b62d5` / `d2853753bbd0`; `CONFIG.md` `dc3bdd3f2f14` / `11c93d28f710`. The external port snapshots are `v06-worklist.csv` `797cfb2bdd39`, `v06-status.json` `baed532ca3f6` and `parity/v06/row-metadata.json` `84cff09799af`. The release archives and private inventories are not bundled here.

## Sources

[1] https://github.com/meneerkrabs/Vicewave/tree/73191ad9c129ad073f6d78462b436e3e012320fa/LeonidaMenu/src — Vicewave menu source (73191ad)
[2] https://github.com/meneerkrabs/Vicewave/tree/73191ad9c129ad073f6d78462b436e3e012320fa/LeonidaLoader — Vicewave loader (73191ad)
[3] https://github.com/meneerkrabs/Vicewave/tree/73191ad9c129ad073f6d78462b436e3e012320fa/tools/romp — VISE script manager and host (73191ad)
[4] https://github.com/meneerkrabs/Vicewave/blob/73191ad9c129ad073f6d78462b436e3e012320fa/LeonidaMenu/tests/test_settings.py — Settings host harness (73191ad)
[5] https://github.com/meneerkrabs/Vicewave/blob/73191ad9c129ad073f6d78462b436e3e012320fa/tools/v06_row_metadata.py — v0.6 static menu row schema (73191ad)
[6] https://github.com/meneerkrabs/Vicewave/blob/73191ad9c129ad073f6d78462b436e3e012320fa/docs/ENGINEERING-CHECKLIST.md — PS5 evidence checklist (73191ad)
[7] https://github.com/meneerkrabs/Vicewave/blob/31f7c9f3c0fa699afc30a25f0b48e91ad6104c09/docs/V06-TESTDRIVEN-PLAN.md — v0.6 inventory and worklist IDs
