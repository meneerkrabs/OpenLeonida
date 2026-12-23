# PandaMart v7 · services (host only)

[Slice 12](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [services](../compat/pandamart/services/), adapted from PandaMart v7 `e1732d8` (MIT): `shoprides`, `shopair`, `shopmed`, `shoprescue`, `shopconvoy`, `shopdealertruck`, `shopdealer`, `shopdealerstock` and `shopdealerluxury`. Weapons, ammunition and clothes are fictional single-player story-mode gameplay, modelled as inventory counts. It takes homes from the [homes core](PANDAMART-HOMES-CORE.md), pays through the [wallet](PANDAMART-WALLET-CORE.md), reads the shop core's copy of the dealer stock and audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here spawns, moves, heals or arms anyone, or pays game money. The host fills a `Sight`, implements `World` and `Loadout` and applies the returned `Intent`s. The tests use a fake host; they prove the state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `service` | `shoprides`, maker tick order in `shoprooms` | One shared booking; PandaMed, then ride, then truck and counter |
| `road`, `curb` | `shoprides` | Pickup curb, approach, boarding, detours, drop-off, handoff, release |
| `flight`, `air_pure` | `shopair` | Pad search, landing, boarding, parachute, cruise, return, release |
| `med` | `shopmed` | Platinum purchase, save record, current main home |
| `rescue` | `shoprescue` | Fresh on-foot damage at 35 % or less, six medics, air with one road fallback, 90 s rearm |
| `convoy` | `shopconvoy` | Traction assist and verified lane recovery for the armored truck |
| `truck` | `shopdealertruck` | Call, arrive, park, open at the window only |
| `dealer` | `shopdealer` | Categories, review, payment, delivery check, refund |

## Rules

- **Booking.** Chauffeur and helicopter share one booking. The same request cancels; the other is refused. Rides are free. The dealer cannot be called during a ride, and a ride sends it away.
- **PandaMed.** One charge, owned per save, needs an owned main home with an exterior door. It dispatches to the main home at the time of the injury. A main-home switch during the ride keeps the booked drive and skips the door handoff.
- **Dealer.** No remote purchase: the player is on foot within 4.5 m of the cab, the truck is stopped and the sight line is clear, and the check is repeated before delivery. Ammunition needs a carried firearm and the whole pack must fit under its cap. An owned item, an unreadable closet or the other character's clothes are refused before payment.
- **Money.** The charge is taken before delivery. A delivery not seen in the inventory is refunded; a request still pending is waited for, never repeated. A refund that cannot be paid stays owed. After an uncertain write the wallet is frozen and nothing is paid twice.
- **Another save or player.** All handles and pending work are dropped without touching them. `Services::restore` reads the PandaMed record; without it there is no cover.

## Differences from v7

- Effects are applied by the host after the tick, so a touchdown or seat check sees what was applied up to the previous tick.
- `Sight::paused` covers the standing clock, cutscenes and character switches for every service; v7 applies the last two to the medical ride and flights only. Task-owner thread checks belong to the host.
- The dealer charge is one wallet `withdraw` and the refund a `receive`; v7 issues asynchronous money requests and can see a partial charge.
- The surveyed Panda Key helipad (slice 9) is not ported: no `owned_pad` candidate and no raised-slab checks.
- After a dealer notice the next confirm acts at once; v7 spends one press dismissing the line.
- The offline test drills, log lines, HUD wording of the counter and map marker styling stay out. Prompts are data (`Prompt`); most status lines are v7's text.
- The rescue team's combat target choice (head sight lines, spreading over targets) is one `Cover` intent; `World::attackers` supplies positively identified attackers. Medic setup is one `EquipMedic` intent.

## Native IDs

`native.rs` lists the IDs. The [audit test](../compat/pandamart/services/tests/native.rs) parses the PS5 table, checks a handler for each intent and read, and checks that everything is refused as disconnected, with one exception:

**`GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` has no handler in the table.** `World::ground` is needed to choose a helicopter pad, to confirm the home door for the handoff and to recover a wet or boxed truck. With only the current table, those cannot be enabled: a helicopter would never find a pad (PandaMed would go to the truck) and the armored ride would end at the curb. The audit test pins this.

A handler address proves neither a cell layout nor behaviour. That applies to every ID here.

## Not ported

This is why the pull request is a draft.

- `shopguards` helpers behind the medics' defence (`possible_attacker`, `defending`, `medic_target`, the head sight lines) are left to `World::attackers` and the host's handling of `Cover`. The rule "never the player, staff or passers-by" is therefore not enforced or tested by this core.
- The slice 9 helipad candidate and raised-slab checks.
- No upstream comparison review by a second reader yet.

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
