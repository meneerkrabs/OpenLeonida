# PandaMart cruise ship stage 1b: stationary adapter skeleton

This is the host-tested skeleton for the separate stationary ship adapter required before any live ship rig. It is not linked into the menu build and is disabled by default; no game native has been called.

## Contract

- [ship_stationary.h](../compat/pandamart/menu/ship_stationary.h) exposes a bounded state machine with optional `probe`, `spawn_plate`, `read_plate` and `remove_plate` hooks. A NULL hook means unavailable and the request fails closed.
- Read-only `ss_probe` needs only `probe`. `ss_board_request` requires all four hooks and proceeds PROBE -> PLATE_WAIT -> PLATE_CHECK -> PLATE_ON. A missing or zero handle is rejected; `ss_aboard` is true only in PLATE_ON with a live handle.
- Every operation carries an opaque non-zero token. A second request while active is BUSY. Pending calls consume one tick each; there is a bounded timeout. After a handle exists, timeout or `ss_leave` enters CLEANUP, and cleanup keeps the handle quarantined until `remove_plate` reports completion. No new request is accepted while a handle or cleanup is outstanding.
- An unsafe probe reading (invalid player, water or LOS result) never reaches the spawn hook. A spawn timeout leaves no handle behind; a read failure after spawn cleans up.
- The host fake in [ship_stationary_test.c](../compat/pandamart/menu/ship_stationary_test.c) checks zero calls when disabled, missing hooks, single outstanding request, token/handle mismatch assertions, read-only isolation, zero-handle rejection, leave before handle, timeout cleanup, cleanup retry and sticky failure. `compat/pandamart/menu/test.sh` runs it before the normal menu host test.

## Read-only game probe

- `ship_stationary_game.c` fills only the `probe` hook; `spawn_plate`, `read_plate` and `remove_plate` stay NULL, so `ss_board_request` still refuses with `SS_UNAVAILABLE` and nothing can be created.
- `fx_heading` (GET_ENTITY_HEADING, `0x6f5eaf0`), `fx_water_height` (GET_WATER_HEIGHT, `0x71731e0`, 3 slots with an output pointer) and `fx_los` (existing LOS probe pair, completed status 2, hit/miss separated) were exercised read-only on the console through the menu bridge before wiring.
- The game probe reads the current player, coordinates and heading, checks water at the ship home `(1500, -2600, 10)`, and runs a downward LOS from z=20 to z=0 there. `PandaMart | ship probe r=0 state=2 px=-235274 py...` on GTA VI PID 317 under menu `64c18ac5…` / loader `4b036f83…` proves the safe reading reached `SS_PROBED`; entering the state requires player, heading, water and LOS all valid. The line is truncated by the log ring, but state 2 is the full pass gate.
- No ship, plate or other object was created; the game stayed alive and all five save images remained unchanged (fresh backup `run-probe317-1798127065`). The earlier per-value measurements were a completed floor hit, a completed clean miss over water, heading bits `0x3c1e9b43` (0.00968 degrees) and water height 0.1316 at home.

## Owned ship action

- A second `BUY` on the owned cruise ship is no longer an `already owned` error. Rust `pm_deed_execute` returns success with `owned=1` and leaves the deed bytes untouched; `shop.c` recognises `category && op == 1 && r.owned` only after the deed-save branch, publishes `cruise_ship 1/7 | aboard` and `GoAboard cruise_ship`, and performs no save. The host test `cruise_purchase` asserts the heading, status, idle filesystem and unchanged `spent=15000001` both before and after a restart.
- Console-proven on 2026-12-24 with menu `3aacc30d0bbf6df65ce93a88fd08d4adf82bfbbb654179062f615ce39dc6057a` / loader `e17cc1315369101b9e86c525f04391a227348407c4305bfd9c929ba833b45ad8` (game PID 454): `vise log 9 PandaMart | cruise_ship 1/7 | owned | ...`, then a Cross press produced `vise log 10 PandaMart | cruise_ship 1/7 | aboard | GoAboard ...`. The on-console `cruise-deed.bin` still read `spent=15000001` with no save. It is a free action only; boarding itself waits for a verified plate/ship rig.

## Not yet connected

The plate spawn/read/remove hooks and console verification remain open. Only a verified game-build bridge may populate those ops; Flatdeck gates stay intact.

## Existing-ship fallback boarding

- While the owned cruise-ship plate creator is unavailable, the owned `GoAboard cruise_ship` action now also requests a teleport onto the existing Lazaretto ship. The fallback does not create objects, spend funds, or save; it uses the game's normal `tp_start_floor` route.
- `fallback_board.c` is the pure target chooser and is host-tested (`PASS fallback board target`): with no player position or more than 30 m from the ship it selects the pier `(262, -320, 6)` so the existing ship can stream; within 30 m of the deck it selects deck 14 `(256.5, -247.7, 36.8)`. The 30 m radius is squared against `900.0f`; coordinates and the threshold are asserted in `fallback_board_test.c`.
- `shop.c` reads the player through `fx_player`/`fx_coords`, calls the chooser and invokes `tp_start_floor` only for `category && op == 1 && r.owned && r.category == "cruise_ship"`. The host menu tests keep the existing `GoAboard cruise_ship` heading/status checks; the game-side call is behind `OL_VISE`.
- The action is now a bounded two-stage plan: one press requests the pier; on subsequent ticks (after a 120-tick settle and while the player is within 8 m of the pier) the plan requests deck 14 once, then clears on arrival or after a 1800-tick timeout. The early 30 m deck shortcut still applies; on the deck (z >= 31.8) the same action goes ashore to the pier, while near the deck at ground level it boards directly. `fallback_board_test.c` covers direct/distant choice, the 120-tick gate, one deck request, clearing on arrival and timeout reset (`PASS fallback board plan`).
- Offline build: menu `0ca6d73e7c7e6397335e73cdc270c8b8118123955b70b0e148e0bff0f8d2be56`, loader `fab1548192ec07373c49ad39a28e6ca80c4a379232cc0868cab18bafa9ab9d76`. `menu/test.sh` is green.
- Console status: the build with the fallback is on the autoloader, but the physical PS5 stopped answering on the network before the `GoAboard` action could be triggered; therefore the actual teleport/boarding remains console-unverified. The last save backup is `run-fallback1-1798161184`.
