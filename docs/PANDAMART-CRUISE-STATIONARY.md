# PandaMart cruise ship stage 1b: stationary adapter skeleton

This is the host-tested skeleton for the separate stationary ship adapter required before any live ship rig. It is not linked into the menu build and is disabled by default; no game native has been called.

## Contract

- [ship_stationary.h](../compat/pandamart/menu/ship_stationary.h) exposes a bounded state machine with optional `probe`, `spawn_plate`, `read_plate` and `remove_plate` hooks. A NULL hook means unavailable and the request fails closed.
- Read-only `ss_probe` needs only `probe`. `ss_board_request` requires all four hooks and proceeds PROBE -> PLATE_WAIT -> PLATE_CHECK -> PLATE_ON. A missing or zero handle is rejected; `ss_aboard` is true only in PLATE_ON with a live handle.
- Every operation carries an opaque non-zero token. A second request while active is BUSY. Pending calls consume one tick each; there is a bounded timeout. After a handle exists, timeout or `ss_leave` enters CLEANUP, and cleanup keeps the handle quarantined until `remove_plate` reports completion. No new request is accepted while a handle or cleanup is outstanding.
- An unsafe probe reading (invalid player, water or LOS result) never reaches the spawn hook. A spawn timeout leaves no handle behind; a read failure after spawn cleans up.
- The host fake in [ship_stationary_test.c](../compat/pandamart/menu/ship_stationary_test.c) checks zero calls when disabled, missing hooks, single outstanding request, token/handle mismatch assertions, read-only isolation, zero-handle rejection, leave before handle, timeout cleanup, cleanup retry and sticky failure. `compat/pandamart/menu/test.sh` runs it before the normal menu host test.

## Not yet connected

The live game hooks for heading/water/LOS, the plate spawn/read/remove functions and the owned-row GoAboard action remain open. Only a verified game-build bridge may populate the ops table; Flatdeck gates stay intact.
