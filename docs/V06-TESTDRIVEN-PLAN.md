# Leonida v0.6: test-driven parity plan

**Start with Self, Spooner and Inventory.** First reconcile the import (W00), then ship one observable behavior at a time. The 18 work packages below cover the 198 records in the v0.6 worklist, not the whole game or every item in the menu. A port is not a working effect.

For the current public CI inventory use [v0.6 parity](V06-PARITY-CI.md):
269 concrete rows, 189 host ports, 79 blocked and 1 retired (`Give all weapons`,
removed upstream in v0.7.1; was 164/105 after #48, 183/86 after
round 2 and 184/85 after round 3). The 19 additions of round 2 cover inventory,
gravity and melee, launch, aircraft spawn height, nearby gravity, local nickname
selection, Hulk and hold-to-possess; round 3 added the Forcefield Push walk and
round 4 the Superman pose (163), the air half of the Magic carpet (177), the
Funny car rows (102-104) on the port's Spooner and attach blocks and the matrix
fraction of Aim at (23).
The CI document lists all remaining refs and their evidence gates. A safe refusal,
host-only capability or unsupported operation is still blocked. No PS5 validation.
The 198-record package and gate tables below are the original planning snapshot;
ref 128 is now tested per action, not counted as one scanner comment.

## Which count to use

| Scope | Records | Ported / blocked / open (P/B/O) | Interpretation |
|---|---:|---|---|
| Requested baseline | 198 | 68/130/0 | Before the Infinite focus regression |
| Status snapshot, 2026-12-21 | 198 | **67/131/0** | Record 159 moved from `ported` back to `blocked` in its status note |
| Menu items in that snapshot | 193 | 67/126/0 | Excludes five comment records, not five shipped features |

Use the port inventory `v06-worklist.csv` for order and files, `v06-status.json` → `rows[].state` for status and `why` + `note` for triage. The older `v06-prioriteiten.md` and `v06-openstaande-rijen.md` scan counted 199 annotations; use their dependencies, not that denominator. Follow `v06-portproces.md` for source verification. These are **external inputs**, not CI dependencies. Snapshot SHA-256 prefixes: CSV `797cfb2bdd39`, JSON `baed532ca3f6`. C and test references below use Vicewave `2936703`.

**IDs** are one-based CSV record numbers, excluding the header, paired with JSON in the same order. Check length, page, address hints and nonempty labels before pairing. Do not join on label or address: 65 JSON labels are blank and some hints repeat. The [source index](#source-index) makes the mapping usable without either private input.

[The existing worklist test](../LeonidaMenu/tests/test_v06_worklist.py) expects a *normalized* inventory (193, including 125 blocked and 68 ported) with `row_index`, `action` and `arg`. It is not a test of the raw CSV. **Do not drop 57:** its metadata is blank, but `Launch vehicle up` is a real action 55/6. W00 accounts for the other five blank-page records. Reconcile 159 and replace frozen status/batch assertions with schema, identity and transition checks before making this a required job.

## Package ownership

Ranges are inclusive. W01 alone was **6/3/0** at the requested baseline. `open` is an explicit inventory state, not a synonym for untested or awaiting hardware.

| ID | Page or feature | Record IDs | N | P/B/O now |
|---|---|---|---:|---:|
| W00 | Inventory audit (comments, not controls) | 10, 59, 84, 105, 128 | 5 | 0/5/0 |
| W01 | Self: camera, health, movement, swim, Superman, stealth, stance | 158-164, 167, 175 | 9 | 5/4/0 |
| W02 | Object Spooner: XML, spawn, remove, extras | 1-9 | 9 | 0/9/0 |
| W03 | Weapon: Inventory | 12-19 | 8 | 0/8/0 |
| W04 | Weapon: crosshair, Aimbot | 11, 20-28 | 10 | 6/4/0 |
| W05 | Weapon: Bullets, Gun modes and aim | 29-32, 46-56 | 15 | 15/0/0 |
| W06 | Weapon: Fun guns | 33-45 | 13 | 0/13/0 |
| W07 | Teleport: vehicles and map; vehicle Extras | 57-58, 89-98 | 12 | 11/1/0 |
| W08 | Vehicle: Paint, Spawn Options, Funny car | 85-88, 99-104 | 10 | 0/10/0 |
| W09 | Fun: Chaos, Insanity | 106-115, 119-120 | 12 | 7/5/0 |
| W10 | Fun: Nearby, World, Alien | 116-118, 121-127 | 10 | 2/8/0 |
| W11 | Self: Ghost rider, Hulk, possess/clone/forcefield, flight | 165-166, 168-174, 176-182 | 16 | 8/8/0 |
| W12 | Bodyguard: keyboard, animations, convoy, attackers, other peds, player actions | 183-198 | 16 | 13/3/0 |
| W13 | Player Model: options, presets, Jason/Lucia, Soft swap | 129-148 | 20 | 0/20/0 |
| W14 | Mission Replay | 76-83 | 8 | 0/8/0 |
| W15 | Overlay | 71-75 | 5 | 0/5/0 |
| W16 | VI-Patches | 60-70 | 11 | 0/11/0 |
| W17 | ViceOnline: console name and Session options | 149-157 | 9 | 0/9/0 |
| **Total** | | | **198** | **67/131/0** |

## What to test

Each `stem` names **both** `LeonidaMenu/src/<stem>.c` and `LeonidaMenu/tests/test_<stem>.py` to start from, except W00 (test only). These files exist; the assertions and scenarios are targets, not claims about passing coverage. For every applicable ID, run the real table → input/dispatch → tick → effect → cleanup path on the host. Stub only the game, clock, file or transport boundary. Require a negative control and check the actual result, not a queued request.

| ID | Unit: source/test stems and assertion | Host end-to-end scenario | PS5 acceptance: compare before, active and after |
|---|---|---|---|
| W00 | `v06_worklist`: reject header comments even with braces; retain action 55/6. | Parse all indexed tables, round-trip IDs and fail on duplicate, missing or shifted bindings. | None for comments. Track the action-61 follow-up separately: compare inventory count vs ground object, not just request state. |
| W01 | `self_focus`, `self_move`, `self_swim`, `abilities_more`, `self_camera`, `self_stealth`, `self_stance`: pin meter operands, pose gates, speed scaling and blocked rays. | Toggle focus, run, change character, switch off; exercise swim/flight separately. Reject a missing component without writes. | Log meter and camera restore, displacement over equal intervals per speed, flight height, crouch and detection on/off. |
| W02 | `spooner_files`, `spooner_more`, `spooner_remove2`: parse valid and malformed XML; reject unknown models and stale owners. | List → load map/vehicle → spawn by name → delete owned set twice. Keep unrelated icons and vehicles. | Reopen both lists; compare transforms, spawn counts and surviving handles against baseline after cleanup. |
| W03 | `weapon_inventory2`, `inventory_more`: pin bitset membership, capacity, protected items and completion order. | Save → change → restore; inject failed grant and retry. Never clear a protected item or commit a partial set. | Record item IDs, carry limits and original positions. Compare after put-back and restore, including a second restore. |
| W04 | `loose_rows`, `xhair_style`, `weapon_aimbot2`: distinguish bone/occupant selection, recoil and sway; retain original HUD fields. | Select style → aim → lose target → release → Game/None. Check independent resets after a weapon change. | Compare reticle visibility, chosen target, camera direction and recoil/sway separately against the off run. |
| W05 | `bullets_paint`, `weapon_gunmodes`, `gunmode_ptfx`: pin hit vs miss, mode bounds, asset readiness and cadence. | Switch modes during a pending load; release input. No stale shot, laser or particle tick. | Record shot count, hit position, laser colour, shake and effect lifetime by mode. Verify silence after release. |
| W06 | `weapon_funguns`, `weapon_funguns2`: bound reach, hold time and impulse; reject duplicate melee events. | Acquire → hold → adjust → release or lose target. A miss or recycled handle must not receive force. | Compare target ID, travel distance and release time at slider endpoints; check exactly one response per hit. |
| W07 | `teleport_rest_effects.c` + `test_teleport_rest_menu.py`, `spooner_more`, `fun_vehicle`: separate 55/6 from 55/8; pin input edges and local axes. | Route both pages, handle no vehicle, advance reveal ticks; switch car mid-effect and release input. | Compare vertical displacement vs revealed cells, vehicle motion, attachment and grip after switch-off. |
| W08 | `bullets_paint`, `paint_overlay`, `nearby_more`: validate category tokens, undo order, aircraft predicates and height units. | Navigate page 41 → apply/undo → spawn → change disguise → switch car. Exclude XML restores from random styles. | Read back paint/trim, spawn altitude and prop height. Old car must retain neither prop nor unintended style. |
| W09 | `chaos_more`, `fun_storm`, `fun_extra2`: test deterministic intervals, protected targets, population cap and decal ownership. | Enable → change interval/count → lose target → off. Drain pending jobs and restore only owned state. | Timestamp events, count owned entities and decals, and compare weather and affected fields after off. |
| W10 | `nearby_more`, `fun_world2`, `fun_extra2`, `spawn_moving`: test radius boundaries, cache eviction and aim misses. | Enter/leave radius, cycle gravity/force, expire falling objects, abandon a failed UFO spawn. | Compare eligible vs excluded targets, gravity after exit, spawn cadence and remaining objects after shutdown. |
| W11 | `self_possess`, `self_air`, `self_powers`, `abilities_more`: pin hold threshold, target identity, surface hits and inherited toggles. | Possess → return; create/delete clones; change character in flight or mid-ability. Never delete a bystander. | Record original and final character, owned clone count, height, collision, active effects and restored toggles. |
| W12 | `bodyguard_more`, `bodyguard_attack2`, `bodyguard_veh`: validate keyboard cancellation, model, relationship, seats and waypoint. | Accept/cancel prompt, create guard, fill free seats only, dispatch and dismiss convoy/driver with a missing waypoint case. | Verify equipment, clip and actor, seats, route progress and roster after dismissal. Unowned passengers stay put. |
| W13 | `player_model2`, `playermodel_more`, `outfit_more`, `outfit_jl`: validate binary favourites, snapshot, mask and target selection. | Save → swap → wait for model → apply → undo. Abort on wrong character or pending model change. | Compare model, accessories, tattoos, walk, voice and loadout against original after undo; check both slots independently. |
| W14 | `mission_replay`, `mission_extra`, `replay_more`: check chapter filtering, full keys, duplicate names and restore preconditions. | Open list → select → cancel/block → replay on a disposable fixture → restore. Refuse missing backup. | Verify chapter, mission identity and replay flag. Require a matching original save digest after restore on a test profile. |
| W15 | `session_overlay`, `paint_overlay`: inject monotonic samples, format frame time and reject stale sensors. | Toggle each metric, close menu, disconnect source and turn off. Draw unavailable, never invented zeroes. | Compare overlay with independent render timing and sensor readings, including units, freshness and disappearance. |
| W16 | `patches_extra`, `patches_extra2`, `patches_menu` plus `LeonidaLoader/source/main.c`: check mutually exclusive choices and unsupported builds. | Persist choice → simulated boot → acknowledge or roll back. Missing readback must not advertise success. | On an approved test boot, record selected vs active setting and observable effect; verify Off after restart. |
| W17 | `session_overlay`, `session_more`, `viceonline_menu` and `vo_wire.c`: test role authority, distance boundaries and stale packets. | Drive two local peers through join → role change → out of range → leave. Clear tags and mirrored state. | In an isolated test session compare both peers’ roles, visible tags, entity counts and cleanup on disconnect. |

## Why work is blocked

These are **first gates**, assigned from the status notes and current C contracts, not mutually exclusive diagnoses of the engine. Each blocked ID has one owner above and one next step below. B01 is the new regression; the other groups partition the requested **130**. An existing helper can still lack a caller. A missing native name is not evidence that a handler is missing.

| Gate | Primary blocker | Record IDs | N | First failing test or measurement |
|---|---|---|---:|---|
| B00 | Comment, not a control | 10, 59, 84, 105, 128 | 5 | Reject four file headers and one area comment. Preserve their provenance; open separate action-61 cases for `consumables_effects.c` instead of counting a header as a control. |
| B01 | Reference mismatch | 159 | 1 | Compare `self_focus.c` and `self_focus.h` against independent reference operands, not values copied into `test_self_focus.py`. Check two direct meter calls and the model-type constant. Keep the affected paths off until resolved. |
| B02 | Native/lookup or reversible field contract unproved | 11, 23, 27-28, 160, 175 | 6 | Pass a missing widget, bone, model or controller; expect no writes. Then supply a valid target and verify field-specific restore. Reuse existing `fx.h` writes; prove the lookup and ownership. |
| B03 | Missing file/menu route | 1-2 | 2 | Select both XML entries through `items.c`/`pad.c` with a temporary directory. Fail if still unavailable, sent to Garage or saved without a successful reload. |
| B04 | Inventory handler or script completion | 12-19, 109, 132 | 10 | Exercise put-back and delayed grant completion through the script tick. `wim_missing()` distinguishes a staged request from a working consumer; assert rollback on a refused grant. |
| B05 | Spawn producer or queue consumer | 3-4, 8-9, 33, 37, 114-115, 127, 173 | 10 | Feed pending, failed and successful model/queue results. Require one valid owned handle before adopting it; count limits only after create succeeds. Test the bag queue separately. |
| B06 | Object ownership and cleanup | 5-7, 102-104, 120, 165, 174, 177 | 10 | Reuse a handle with a new generation during off/remove. Assert no foreign delete, detach or reset; repeated cleanup must do nothing. |
| B07 | Menu/input not consumed | 57, 99, 133, 172 | 4 | Drive the real page with the wrong then right action, vehicle class, model or hold duration. Require precisely one eligible tick-side change, not a set flag. |
| B08 | Target, event or physics consumer | 34-36, 38-45, 119, 121, 124-126, 166, 168, 179 | 19 | Inject ray miss, valid hit, duplicate event and expired target. Assert bounded cache refill, one impulse with expected direction and no later writes. Check `funguns2_blocker()` and `fx2_row_blocker()` first. |
| B09 | List UI and token pool | 85-88, 100-101 | 6 | Pass page-41 category 116 and a missing token to the picker. Reject an invalid index; undo in reverse order and never restyle an XML restore. |
| B10 | Wardrobe transaction | 116-118, 130-131, 136-148 | 18 | Round-trip a complete appearance snapshot and cancel between model ready and apply. Verify target identity and no partial writes on failure. |
| B11 | Persistence and animation ownership | 129, 134-135 | 3 | Round-trip favourites with a short write; switch animation sets twice and verify the original owner is restored. |
| B12 | Roster and task pairing | 190-191 | 2 | Pair a vehicle with an occupied seat or failed driver, then a clone with each relationship. Require cleanup on partial creation. |
| B13 | Live behavior unknown after wiring | 163, 195 | 2 | First prove the Superman pose/flight gate and chauffeur seat/task route on host. Then measure signed height and driver progress plus exit. A host-only job is not console readiness. |
| B14 | Replay and save safety | 76-83 | 8 | Refuse restore without a matching backup and mission identity. Test list reads separately from any save write. |
| B15 | Render sink and lifecycle | 71-72, 154-156 | 5 | Drive a fake clock and visible/hidden targets through the renderer with the menu closed. Expect draw, update, then clear, not just value publication. |
| B16 | Hardware source unknown | 73-75 | 3 | Use a read-only hardware sample per CPU, GPU and fan source. Record units and sample age against a reference; remain unavailable if the source cannot be established. |
| B17 | Loader capability and readback | 60-70 | 11 | Simulate unsupported version, conflicting options and failed acknowledgement. Expect unchanged effective state; only then schedule a reversible boot test. |
| B18 | Session authority and transport | 149-153, 157 | 6 | Simulate a late packet from the former owner after role transfer. Reject stale updates and retire out-of-range mirrors; refuse identity access when unavailable. |
| **Total** | **130 + 1 regression** | | **131** | |

## One CI workflow, one result per package (proposal)

Extend [CI](../.github/workflows/ci.yml) rather than cloning it per page. Keep `host-tests` on Linux and macOS and `cross-build` for both ELFs. Use the same PR, main push, scheduled and manual triggers. A manual `build-only` run is not parity evidence.

1. **`v06-inventory`** validates a reviewed, redistributable manifest. Start with the index below. Freeze `version + import_id` (e.g. `v06:159`); store package, status, blocker, file/table/index, label, action, arg, unit and host test selectors, console requirement and receipt reference. W00 entries have a reason, not fake row keys. Compare the bindings with actual initializers, not comments. Reject missing/duplicate IDs, drift or unmapped states. Emit the package list for the matrix.
2. **`v06-package / Wxx`** runs one Linux job per package (`strategy.fail-fast: false`). Run the package’s `v06-parity-unit-tests` and host `e2e-tests` selections in distinct steps with separate JUnit files. These are suite roles, not assumed command names. For blocked rows, exercise the refusal/no-side-effect contract; never count it as a positive pass. Always upload `v06-<package>` with both results, executed case IDs and diagnostics. Keep optional reference-image checks separate from portable cases. No console access, private fixtures or credentials on PR runners.
3. **`v06-coverage`** runs with `if: always()` after the matrix. Join by version and ID, not test count. Publish JSON plus a job summary for each package: imported, bound, P/B/O, unit passed, host passed, PS5 proven/required, done/bound, missing IDs and blocker. Show W00 separately, not as five completed effects. Report **198 imported / 193 bound** for this snapshot; leave unmeasured totals unknown until evidence arrives.
4. **Merge policy:** fail on failed jobs, missing artifacts, zero collected required cases, skipped required tests, an unowned row, loss of passing coverage versus the base branch, or a promotion without proof. Publish named outstanding gaps without making the existing backlog permanently red. A reopened row needs an explicit reviewed reason and a failing-behavior or safe-disable regression test. Require the host and cross-build checks as well.

Portable starting slice, from the repository root with pytest and a C compiler:

```sh
python3 -m pytest -q \
  LeonidaMenu/tests/test_v06_worklist.py::Worklist::test_only_initializers_count \
  LeonidaMenu/tests/test_self_focus.py LeonidaMenu/tests/test_self_move.py \
  LeonidaMenu/tests/test_spooner_more.py LeonidaMenu/tests/test_weapon_inventory2.py
```

This checks existing contracts, **not** the missing positive paths. A green focus test can agree with a wrong source constant. On the trusted reference runner, run `python3 tools/v06_port.py --elf "$REFERENCE_ELF" --verify "$MODULE"` for applicable modules. Require zero mismatches **and** coverage of expected sites. Check direct calls and reads separately with [v06_evidence.py](../LeonidaMenu/tests/v06_evidence.py); do not apply native address translation to direct calls. Publish the result, not the reference image.

## Definition of done per feature row

- [ ] **Red first:** reproduce the missing behavior or regression for this ID. See the expected failure, implement the smallest change, then rerun the package. A mock returning success, an inert stub or a matching label cannot close the row.
- [ ] **Unit green:** pin the reference contract, arguments, bounds and failure path. Deliberately perturb a relevant constant or condition and confirm the test notices.
- [ ] **Host E2E green:** exercise the real menu route through the consumer, including error, repeat and cleanup. Both required cases ran, no skips. Verify a warning-clean target build and embedded menu via the [engineering checklist](ENGINEERING-CHECKLIST.md).
- [ ] **Console evidence where required:** any game, rendering, timing, persistence or device effect needs a reviewed `source: ps5_console` receipt with row ID, commit, game version, menu/loader hashes, timestamp, starting state, action, expected vs actual readback or frame, undo and outcome. Match the build; invalidate stale evidence. Verify via the live menu and independent state, not just an acknowledgement. Use a disposable profile with verified backup for save/restart trials. No hardware run from CI.
- [ ] **Update status:** only mark `effect: connected` with a measured result and named test. Otherwise retain `effect: needs` with the exact gap. An offline-only exemption must be reviewed. Report `done` independently of `ported`.

## Delivery order

| Order | Package and first slice | Why now |
|---|---|---|
| Prerequisite | W00: make the import reproducible and pin 55/6. | Prevent false coverage and make every subsequent job attributable. |
| **1** | **W01 Self**: 159 independent operand regression, then 161–162 run speed and blocked ray. Keep 160 gated. | Protect a live tick path before adding more effects. Short feedback loop with existing host tests. |
| **2** | **W02 Spooner**: 1–2 through the real file picker; start with listing and invalid XML. | Existing workers and parser, useful without live spawning. Reuse typed ownership for the rest. |
| **3** | **W03 Inventory**: 18 save first, 19 rollback on failed restore next. | Deterministic host fixtures; the transaction also supports 109 and 132. |
| Next | W05 and W07 regression runs in parallel; W04 HUD and W08 paint before W06 force/target work. | Validate the ported paths early. Share selection, input and undo contracts. |
| Then | W09, W11 and W12 after spawn/ownership tests; W13 snapshot before W10 nearby appearance changes. | Reuse the target cache, roster and restore paths. Do not couple unrelated World tests to wardrobe. |
| Controlled trials | W14 list reads and W15 formatting can start offline. Defer real save changes, W16 restarts and W17 peer tests to isolated sessions. | Require verified recovery or a second test peer, not an unattended CI runner. |

Work in batches of three to five related rows, one red → green → refactor cycle per behavior. For newer releases, append a versioned manifest and diff added, changed, renamed and retired items. Start new rows `open` with an owner and a first failing case. Keep v0.6 IDs and totals stable; never inherit a console receipt across changed behavior or builds.

## Source index

<details>
<summary>193 item bindings in 45 tables, in raw ID order</summary>

Read each entry as `record IDs  C table  zero-based item indices`. Expand ranges left to right and zip, **do not sort**. In particular 114/115 reverse order. For 187 the longer C label is “Add my car (I take another)”. Files are under `LeonidaMenu/src/tables`.

| File | ID → table → index |
|---|---|
| `menu_spooner.c` | `1-2 kSpoonerRoot 5-6`; `3-4 kSpoonerSpawn 5-6`; `5-7 kSpoonerRemove 2-4`; `8-9 kSpoonerExtras 2,5` |
| `menu_weapon.c` | `11 kWeaponMenu 15`; `12-19 kWeaponInventory 0-3,5-6,8-9`; `20-28 kWeaponAimbot 0-3,5-7,9-10`; `29-32 kWeaponBullets 4-7`; `33-45 kWeaponFunGuns 1-6,8-10,12-15`; `46-56 kWeaponGunModes 2-3,5-6,11-14,16-18` |
| `menu_teleport_rest.c` | `57 kTeleportRestVehicles 5` |
| `menu_tp_move.c` | `58 kTpMove 5` |
| `menu_patches.c` | `60-70 kPatches 0-6,13-15,17`; `71-75 kPatchesOverlay 0-4`; `76-83 kPatchesMission 0-6,8` |
| `menu_vehsub.c` | `85-88 kVehsubPaint 7-10`; `89-98 kVehsubExtras 4,7-10,12-14,24-25`; `99-101 kVehsubSpawnOptions 1,3-4`; `102-104 kVehsubFunny 0-2` |
| `menu_fun.c` | `106-115 kFunChaos 0-4,6,8-9,11,10`; `116-118 kFunNearby 8-10`; `119-120 kFunInsanity 4-5`; `121-126 kFunWorld 0-1,3,5-7`; `127 kFunAlien 4` |
| `menu_playermodel.c` | `129-135 kPmOptions 4,8-9,12-13,15-16`; `136-143 kPmPresets 2-3,7-10,12-13`; `144 kPmJason 1`; `145 kPmLucia 1`; `146-148 kPmSoftSwap 5-7` |
| `menu_viceonline.c` | `149 kViceOnline 17`; `150-157 kViceOnlineOptions 1-4,10,13,18-19` |
| `menu_self.c` | `158 kSelf 3`; `159-160 kSelfHealth 9-10`; `161-162 kSelfMove 2-3`; `163-166 kSelfAbilities 0,2,9,11`; `167 kSelfStealth 1`; `168-174 kSelfPossess 0,2-5,7-8`; `175 kSelfLook 1`; `176-182 kSelfFlight 0-6` |
| `menu_bodyguard.c` | `183 kBodyguard 16`; `184-185 kBodyguardAnimations 2-3`; `186-188 kBodyguardConvoy 3-4,6`; `189-193 kBodyguardAttackers 3-7`; `194-196 kBodyguardOtherPeds 2-4`; `197-198 kBodyguardPlayerActions 1,3` |

W00 comments by ID: 10 weapon, 59 patches, 84 vehsub, 105 fun, 128 consumables (all `menu_<name>.c`). None maps to an individual initializer.

</details>
