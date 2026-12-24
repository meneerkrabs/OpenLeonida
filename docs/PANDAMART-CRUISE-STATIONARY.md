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

## Plate hooks and creator trial

- The adapter now carries two-slot handles and all four hooks. `game_spawn_plate` uses the v7 `VI_CREATE_OBJECT_ASYNC` handler `0x7018150` with the 11-cell ABI from the VISE SDK: model `prop_am_barge_01a` (`0xdf8cca00be5bd741`), packed XY and Z `(1500, -2600, 28.0)`, `is_network=0`, `script_host_obj=1`, padding 0, `dynamic=0`, `force=0`, flags 0, owner 0, request token. It polls the returned task pointer (`+0x12` status, `+0x28/+0x30` entity), checks the entity exists and reports a foreign model as unavailable without adopting it, then verifies the exact model on readback. `game_remove_plate` never deletes a foreign model; an already absent plate completes cleanup idempotently.
- The shop-open one-shot diagnostics logs `PandaMart | live`, `PandaMart | ok`, or a compact failure marker (`P...` for probe stage, `S...` for a later stage). The old-phase module probe API was folded into the board request. Host fakes exercise probe, create, async task completion, model readback, leave/cleanup, timeout, create failure and foreign-model quarantine. `menu/test.sh` runs both C fakes and `#105`'s read-only console proof remains the last verified console state.
- Console trial findings that led here: the existing v0.6 `spooner_spawn` request reached `MODEL_WAIT=2` and failed after 181 polls; `HAS_MODEL_LOADED` stayed zero for the plate and a small valid prop after `REQUEST_MODEL`. A direct call to the neighbouring candidate handler `0x70d2750` crashed the game. Those addresses must not be used. The PS5 entered rest mode before the direct-create build (`f84e9276…` menu / `ed531f01…` loader) could be verified on console, so this build is host-built and CI-reproducible only, not console-proven.

## Not yet connected

Console verification of the direct-create plate test, plate cleanup on the console, the owned-row GoAboard action and the full ship rig remain open. Flatdeck gates stay intact.
