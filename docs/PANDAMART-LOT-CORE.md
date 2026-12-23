# PandaMart v7 · parking lot and hangar (host only)

[Slice 4b](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [lot](../compat/pandamart/lot/). It consumes normalized observations and emits `Intent`s. **No production adapter is installed**, nothing reads or writes a title save, and no file I/O happens inside the crate. The offline tests play a fake host that does exactly what each intent says; that is not evidence of what the game does.

## Vice Dock lot

- `Lot::buy` takes the pressed row: `LOT_ROW` charges `parking_lot` for 50 bays, `MORE_ROW` charges `parking_lot_expansion` for 50 more, as `charge` entries in the [test wallet](PANDAMART-WALLET-CORE.md). A repeated press never buys the other half. Vehicle orders and garages are untouched.
- `Lot::rows` carries v7's two phone rows: price, bays used, hidden and still loading. The parked list is `parked` and `marked`.
- `Lot::park` is Hold Y: driver, under 1 m/s, on the lot, road vehicle, a free bay, a saved game, a readable look. A car tied to **any** inventory is refused (`Registered`), and so is an unreadable tie. It emits `Persist`; only `written(true)` after the host's `verify` makes anyone get out. Then: leave, at most 8 s (else `PutPlayer`), 1.5 s, `ClearBay`, `Settle`, `Persist`.
- Getting into a parked car removes the record and releases it as a street car: `Freeze(false)`, `Invincible(false)`, `Release`, `Persist`. No inventory step and no second handoff.
- Streaming: made within 150 m, one at a time, the nearest 20, removed past rank 24 or beyond 200 m. `ClearBay` only allows what `Bystander::removable` accepts.
- A look is put back as v7 does: mod items in rounds (never all off, at most 8), then plate, mud, inside dirt, dirt, fuel, lights and seed, repeated until a fresh read is equal or 40 tries.

### Records

Two records, as in v7: `state_line` (`l lot 50|100`, matched to the save's cash) and the car file. `cars_text` is the working copy for `Persist` (it includes a car still being parked). `slot_text` is what the host writes beside the slot after `saved(slot)`. Write to a temporary file, sync and rename. `restore` takes the slot's own file and rejects a wrong profile or slot (`Stale`) and any torn, altered or non-canonical text (`Damaged`), so a partial read never replaces a file. As in v7, a state that owns the lot without its file loads as an empty lot, because v7 writes the file at every save of the title. Cars beyond the paid capacity are kept on disk until the expansion is owned. The checksum catches accidents, not tampering.

The `PML1` header and checksum are new. The car lines are v7's `lot-rt` fields without its `state` tail. v7 `larp-lot 1` files are refused (`Legacy`) and not imported.

### Not ported

- Every registered-car path (remove and add requests, data, garage spot, tie, the `watch` and `copies` tables, `check_load`). v7 keeps the code but play cannot reach it.
- The `shoplottest.rs` scout, camera, walk and load tests, the `LARP_LOT_*` switches, `customise_parts` and the title's stored-state comparison.
- Phone wording, vehicle names, the parked list's search and sort, row links, prompts and the marked-bay map pin. The host owns them; the core keeps the row data and the mark.
- Changed on purpose: at most 128 mod items per car (more is `Unreadable`); a car that vanishes mid-park drops its record; a make that cannot be read is abandoned after 30 s; the model is released on every abandoned make; a creation that finishes after it was given up is deleted.

## Northern Airfield

- `Hangar` holds the deed and one of each aircraft spec, as one `a fac10001 <n> …` line. The deed comes first; the airliner `jet` is refused. `buy` charges `northern_airfield` or the aircraft's catalogue price (`unsold_vehicle` unless overridden) and charges nothing when the host says it cannot deliver. Garage and lot records are not read.
- `Dispatch` is one pickup request at a time: on foot 25–80 m from the pad, model loaded within 20 s, footprint and apron probes, one creation task, position read back after creation and again after `PlaceAircraft`. The aircraft is held 60 s, then released once empty. The same spec is refused while it still exists. A new load needs a new `Dispatch`.
- `airfield_row` and `aircraft_row` carry v7's phone row states and prices: buy, hangar required, stored (request at no charge) and unavailable.
- `Police::decline` is the airport access, separate from pickup: deed owner, airside, no mission, stars, score or incident, the game's own trespass answer and the exact warning.

## Host contract

Supply a fresh `Owner.generation` on every load and monotonic `Frame.ms`, and drop `Lot` and `Dispatch` on unload. Job numbers restart with a new instance, so **discard creation results from an earlier load**. Report each `Spawned` under its job, and in `Look::model` the model of the car actually read. Read back every handle before acting on it.

## Native IDs

[The audit test](../compat/pandamart/lot/tests/native.rs) looks up the v7 IDs of every read and intent in the [native table](../tools/romp/sdk-native-table/data/native_table.tsv) and always refuses to dispatch. Not covered by any ID:

- `Plate`: v7 calls private title functions. `Seed`: v7 writes vehicle memory. Both return `NotNative`, so **plate and seed restore have no route**.
- The plate read, the mod component fields (`mirror`, `mflag`, `kit`, `v350`), `vf8`, `c16_80` and the inventory tie are private title data in `shoplotcopy.rs`. Without the tie, registered cars cannot be told apart, so a provider must not enable parking.
- `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` has no PS5 handler in the table, so the apron probe, and with it aircraft pickup, cannot run as ported.
- The table labels v7's `IS_PLANE` hash `_IS_THIS_MODEL_A_JETSKI`. A handler address proves neither signature nor behaviour.

## Not proven

- Any console behaviour: creation, streaming, look restore, parking clearance, pickup, airport warning. Bay and pad coordinates are v7's PC values.
- Paint, tint, plate type, extras, roof and the kit are recorded and compared but **never set directly**; they return only if the items carry them. Damage (body health, burst tyres) is recorded and never restored.
- Whether a title save contains a parked or released street car.
- Atomicity between the wallet file, the state lines and the car file. The host provides none.

## Reproduction

From `compat/pandamart`:

```sh
cargo fmt --manifest-path lot/Cargo.toml -- --check
cargo clippy --locked --offline --manifest-path lot/Cargo.toml --all-targets -- -D warnings
cargo test --locked --offline --manifest-path lot/Cargo.toml
```

Source: [PandaMart v7 `e1732d8`](https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src), `shoplot`, `shoplotcopy`, `shoplottest`, `shophangar`, `shophangar_pickup` and `shopairport` (`.rs`), [MIT notice](../compat/pandamart/LICENSE-PandaMart-MIT.txt).
