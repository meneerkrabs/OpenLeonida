# PandaMart v7 · services (host only)

[Slice 12](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [services](../compat/pandamart/services/), adapted from PandaMart v7 `e1732d8` (MIT): `shoprides`, `shopair`, `shopmed`, `shoprescue`, `shopconvoy`, `shopdealertruck`, `shopdealer`, `shopdealerstock` and `shopdealerluxury`, plus the medics' target helpers of `shopguards`. Weapons, ammunition and clothes are fictional single-player story-mode gameplay, modelled as inventory counts. It takes homes from the [homes core](PANDAMART-HOMES-CORE.md), pays through the [wallet](PANDAMART-WALLET-CORE.md), reads the shop core's copy of the dealer stock, takes the helipad's deed, coordinates and dock from the [island core](PANDAMART-ISLAND-CORE.md) and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here spawns, moves, heals or arms anyone, or pays game money. The host fills a `Sight`, implements `World` and `Loadout` and applies the returned `Intent`s. The tests use a fake host; they prove the state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `service` | `shoprides`, maker tick order in `shoprooms` | One shared booking; PandaMed, then ride, then truck and counter |
| `road`, `curb` | `shoprides` | Pickup curb, approach, boarding, detours, drop-off, handoff, release |
| `flight`, `air_pure` | `shopair` | Pad search, the owned helipad, landing, boarding, parachute, cruise, return, release |
| `med` | `shopmed` | Platinum purchase, save record, current main home |
| `rescue` | `shoprescue`, `shopguards` | Fresh on-foot damage at 35 % or less, six medics, their targets, air with one road fallback, 90 s rearm |
| `convoy` | `shopconvoy` | Traction assist and verified lane recovery for the armored truck |
| `truck` | `shopdealertruck` | Call, arrive, park, open at the window only |
| `dealer` | `shopdealer` | Categories, review, payment, delivery check, refund |

## Rules

- **Booking.** Chauffeur and helicopter share one booking. The same request cancels; the other is refused. Rides are free. The dealer cannot be called during a ride, and a ride sends it away.
- **Spawning.** The car or armored truck is spawned on a lane 12 to 55 m from the curb, the dealer truck 30 to 85 m, each facing the curb it is about to be driven to (v7 `approach` on both sides).
- **Phone and map.** `ride_rows`, `dealer_row` and `Policy::live` are the three rows' data (button, price chip, lines, links) in v7's words; `Ride::key`, `name` and `detail` are the two transport pages. `pickup_marker` is the one service pin and `landing_marker` the second pin at a pad the helicopter chose more than 25 m from where it was called.
- **PandaMed.** One charge, owned per save, needs an owned main home with an exterior door. It dispatches to the main home at the time of the injury. A main-home switch during the ride keeps the booked drive and skips the door handoff.
- **Dealer.** No remote purchase: the player is on foot within 4.5 m of the cab, the truck is stopped and the sight line is clear, and the check is repeated before delivery. Ammunition needs a carried firearm and the whole pack must fit under its cap. An owned item, an unreadable closet or the other character's clothes are refused before payment.
- **Money.** The charge is taken before delivery. A delivery not seen in the inventory is refunded; a request still pending is waited for, never repeated. A refund that cannot be paid stays owed. After an uncertain write the wallet is frozen and nothing is paid twice.
- **Another save or player.** All handles and pending work are dropped without touching them. `Services::restore` reads the PandaMed record; without it there is no cover.

## Medics' defence

The core chooses the targets itself (`rescue`, from `shopguards` `attackers`, `possible_attacker`, `defending`, `medic_target`, `exposed_head` and `cover`). The host only reports: the ped pool (`World::person`), `in_combat`, `is_player`, `dead_or_dying`, `mod_actor`, `head` and `ray`.

- Every 300 ms, a target is a ped from 0.3 to 50 m from the patient that is in combat with the patient. Fighting only a medic or someone else is not enough, so passers-by are never targets.
- Refused: the patient, the medics, both protagonists' models (the one not controlled too), a herring gull, no model, any player, a dead or dying ped and the mod's own actors. The services' own driver, pilot and dealer driver are refused by the core; other PandaMart staff, guards and crews come from `World::mod_actor`. An unreadable player or staff reading refuses the person.
- After boarding only already confirmed attackers stay, while they still fight the patient or a medic. The scene is then the landing site.
- A medic who is up and not yet fighting takes one target: the attackers are spread from his index, at most four head sight lines per scan, and only a head within 2.2 m of its ped with nothing but that ped in the way counts. The result is `Intent::Cover { medic, target }`.

Relationship groups play no part in this choice, as in v7: medic setup (`EquipMedic`) sets the medics' own group. v7 walks the ped pool in game memory; there is no audited native ID for `World::person`, so a PS5 host still needs its own way to list peds.

## Panda Key helipad

`Host::deeds` is the island core's `Deeds`; without `owned(HELIPAD)` (the land and the helipad) nothing below applies.

- Pickup: a booked ride called on the island, on its dock or within 55 m of the pad tries the pad first. The caller is asked to step off it. The first probe waits up to 5.5 s for the slab, then the ordinary search runs and the pad is tried again every 2 s. PandaMed's pickup never uses the pad.
- Drop-off: a destination within 55 m of the pad makes it the first probe, with the same wait for the slab. A return flight does not.
- Slab: on the pad, the centre and all eight skid samples are short downward rays (`World::ray` with `SOUNDING`) that must hit within 0.20 m of the pad's height; the soil below does not count. They are repeated on the way down and at touchdown. The aircraft is not snapped to the ground there, and touchdown must be within 0.5 m flat and 0.20 m in height, else it goes around.
- The host must have the island core make the slab: `ClearSight::air_active` is true while a flight is under way.

## Differences from v7

- Effects are applied by the host after the tick, so a touchdown or seat check sees what was applied up to the previous tick.
- `Sight::paused` covers the standing clock, cutscenes and character switches for every service; v7 applies the last two to the medical ride and flights only. Task-owner thread checks belong to the host.
- The dealer charge is one wallet `withdraw` and the refund a `receive`; v7 issues asynchronous money requests and can see a partial charge.
- At most eight attackers are kept per scan, the first in pool order; v7 keeps them all.
- After a dealer notice the next confirm acts at once; v7 spends one press dismissing the line.
- The offline test drills, log lines, HUD wording of the counter and map marker styling stay out. Prompts, the map pins and the phone rows are data; most status lines are v7's text.
- Medic setup is one `EquipMedic` intent.

## Native IDs

`native.rs` lists the IDs. The [audit test](../compat/pandamart/services/tests/native.rs) parses the PS5 table, checks a handler for each intent and read, and checks that everything is refused as disconnected, with one exception:

**`GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` has no handler in the table.** `World::ground` is needed to choose a helicopter pad, to confirm the home door for the handoff and to recover a wet or boxed truck. With only the current table, those cannot be enabled: a helicopter would find no landing site except the owned helipad, whose slab is sounded by ray (PandaMed would go to the truck) and the armored ride would end at the curb. The audit test pins this.

A handler address proves neither a cell layout nor behaviour. That applies to every ID here.

## Not ported

This is why the pull request is a draft.

- v7's private two-attacker medic drill (`shopguardspair`).

## Review against v7

A second reader compared every module branch by branch, apart from the medics' target selection and the helipad pad search (added alongside this review), with `shoprides`, `shopair`, `shopmed`, `shoprescue`, `shopconvoy`, `shopdealertruck`, `shopdealer`, `shopdealerstock` and `shopdealerluxury`, and the maker tick order in `shoprooms`: the booking and cancel rules, `begin`, `approach`, `step`, `finish` and `tick` of the ride and the flight, the pure curb and air decisions (ported verbatim), `through_speed`, `pull`, `escape`, `Momentum::step` and `RoadWatch::recover`, the truck's call, park and window, the dealer's `check`, `Counter::key`, `Order::advance` and `refund`, and the stock tables (identical). The money paths were followed first: one `withdraw` per order, one `receive` per failed delivery that tracks what is still owed, nothing dispatched on a frozen wallet.

Three divergences were found and fixed, each with a test that fails on the old code. A touchdown that did not read as settled was never put on the ground, because the snap was asked for only after the check; v7 asks first. Both `approach` functions spawned the vehicle facing away from the curb: v7's `(p[0] - pickup[0]).atan2(pickup[1] - p[1])` is `bearing(p, pickup)`, and the port had `bearing(pickup, p)`. Another save or player cleared the global streaming focus even when no flight held it. One small difference was left alone: on a standing clock the last health reading is forgotten, where v7 keeps it, so damage taken during the pause does not dispatch.

The phone rows, the two transport pages and the landing pin were reached in play by v7 and are now ported as data; see [review.rs](../compat/pandamart/services/tests/review.rs).

## Not proven

- Nothing has run on a console. Models, seat numbers, driving styles, distances, timings, item hashes, closet slots and request states are v7's observations on its author's PC.
- The required console observation (pickup, boarded seat, actual drop-off and cleanup; one dispatch per injury; at the truck proximity, order, inventory or outfit delta and balance) is still open.
- The fake host drives on a flat, empty world. Traffic, obstacles, recovery moves, detours and the landing search beyond the tested decision functions are not replayed end to end. Not replayed through the service either: a blocked flight path, a relief truck and a zero-price purchase.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path services/Cargo.toml
./test.sh
```
