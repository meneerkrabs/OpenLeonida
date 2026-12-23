# PandaMart v7 · home furniture (host only)

The furniture half of [slice 6b](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [furnish](../compat/pandamart/furnish/), adapted from PandaMart v7 `e1732d8` (MIT): `shoplayout`, `shopfurniture` and `shopfurnitureplan`. Fitness, wardrobe and pets are not in it. It reads the [homes core](PANDAMART-HOMES-CORE.md)'s rooms and extras, pays through the [wallet](PANDAMART-WALLET-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here spawns a prop, reads the pad, charges an account or writes a save. The host fills a `Sight`, the core returns `Intent`s, and the host applies them through its single script-tick owner. The tests use a fake host; they prove the rules and state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `plan`, `departments` | `shopfurnitureplan`, `shopfurniture` | The 662 catalog items and their footprints, the mansion's defaults and reserved routes, Pandakea's departments |
| `layout` | `shoplayout` | Placements and purchases per home, limits, the `furniture` and `layout` save lines |
| `scene` | `shopfurniture` | Which props form a selectable piece, purchase ids, the Belville originals, the flat clearance rules |
| `editor` | `shopfurniture` | Preview, confirm, cancel, store, free retrieval, reset, the catalog, hides of originals, the highlight light |
| `probe`, `props` | `shopfurniture`, `shoprooms` | Floor and wall probes of a preview, and the editor's own props |

## Joining the homes core

1. Call `rooms.set_claim(pandamart_furnish::claims)` once. The homes maker then leaves the movable room props and channel 1 upgrade props to the editor, so nothing is made twice. `Rooms::set_extras` stays the way other modules list upgrade props.
2. Each tick, pass `rooms.room()`, `rooms.extra_list()`, `entry.inside_home()` and `entry.owned` into `Sight`.
3. Keep entities for which `Furniture::is_our_prop` is true out of the homes `Sight::objects`, or a room's hide line can strip them.
4. `AskProp` ids are the editor's own. Route creation reports back to the core that asked.
5. Write `Furniture::save_lines` into the save and pass the lines to `Furniture::restore` on load.

## Refusals the tests cover

- Unowned home, not inside, no room, unready save, workout under way.
- A stale Pandakea selection, and the launch press of a current one (it previews, it does not buy).
- A newer save, a stall over 1.5 s or leaving the home while previewing.
- Short of money, something in the way, standing on the spot, a blocked entrance, the mansion's routes and 21 slot budget.
- A model that fails to load, a full script entity table (12 s timeout).

`tests/steady.rs` runs 4,000 steady ticks (closed, browsing, catalog, dragging a preview in a house and in the mansion) with no allocation. Opening the editor, starting a preview, rebuilding a home and `listing` do allocate.

## Differences from v7

- Payment is one synchronous `Wallet::charge` of the item's setting. v7 starts a money ticket and settles it later, so its "Confirming payment..." state, the pending order and "Payment could not be confirmed." are absent. Any wallet error keeps the preview and grants nothing. The wallet's debit rules apply.
- The panel, its button prompts, the Pandakea phone app and the pad layer (`larp_hle/settings/furniture.rs`: phone dismissal, button edges, stick dead zone, heartbeat release) are the host's. The core returns `View` and `Notice` data, takes an `Input`, and says `Intent::Capture`.
- The editor keeps its own small prop list and returns intents. v7 shares the rooms' list and calls natives in place. Its "Late after 6 s" state, maker thread choice and `IS_MODEL_IN_CDIMAGE` pre-check are the host's: report a creation that cannot happen as faulted.
- The highlight light is one `Light` intent a tick. v7 redraws it every frame using `GET_FRAME_COUNT`. `LightOff` is v7's `LIGHT_UNTIL.store(0)`: the host stops drawing at once, on the tick the editor closes (B exit, stall, leaving, a new save, a workout) and on the tick a preview fails or times out.
- A request that is stale or refused while the editor is open gives the pad back and leaves the session standing, as v7 does; the next tick sends `Capture(true)` again.
- `Pool::exists` answers existence only. v7 logs a prop that landed with another model and keeps it; the model is passed for the host's log.
- A prop that may snap is grounded where it lands, a preview included, before a preview's collision is taken off. Editor previews never snap, so this shows with pieces a save brings back.
- v7 has one maker for rooms and furniture. Here the homes core and the editor can each ask for one prop in the same tick.
- The test switch `LARP_FURNITURE_TEST`, the studio staging override and the log lines are left out.
- The Panda Key's ownership and loading are host flags (`Island`); slice 9 is not ported.

## Gaps and limits

- **The homes core's fridge, wardrobe, bed and workout prompts do not follow moved pieces.** `scene::fixture_pose` gives the answer v7 uses, but the homes core does not ask it yet. A moved or stored fixture would keep its prompt at the old spot.
- **The door does not wait for furniture.** v7 holds an entry until the home's furniture parts are made; with `claims` set, `Rooms::prepared` only counts the homes core's own props, so furniture can appear after the player arrives.
- A crash between the charge and the host's save of the layout can lose a paid piece. The host has to persist both together.

## Native IDs

`native.rs` names the fourth `native(...)` argument of v7's `crates/modsig/src/table.rs`. The [audit test](../compat/pandamart/furnish/tests/native.rs) looks each up in the [native table](../tools/romp/sdk-native-table/data/native_table.tsv) and checks that every apply and read is refused. Two have **no handler**:

- `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD`: the gym lawn's ground height. Without a reading the piece keeps its default height.
- `GET_FRAME_COUNT`: the host needs its own frame counter for the light.

A handler address proves neither layout nor behaviour.

## Not proven

- No intent has been applied on a console. Object creation, collision switching, model hides, LOS probes, the light and the camera heading are unverified there.
- Footprints, heights, reserved routes and positions are v7's values, measured by its author. They were copied, not re-measured.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path furnish/Cargo.toml
./test.sh
```
