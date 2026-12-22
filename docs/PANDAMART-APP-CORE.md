# PandaMart v7: offline app and navigation

[Slice 3](PANDAMART-V7-BEHAVIOUR-PORT.md) is a [standalone Rust host crate](../compat/pandamart/app/). It borrows the catalogue, [wallet](PANDAMART-WALLET-CORE.md) and [ship](PANDAMART-SHIP-CORE.md) types. Neither the menu nor the freestanding core depends on it. It does not install a tile, draw an overlay, write saves, spend money or grant items.

## What the player can select

`Shop::new(&config, &wallet, live)` builds a snapshot outside the input loop. The phone lists **267 roots** initially and **275** with Empire visible. These are not the INI setting count: a shared price can apply to many actions, and a service can have no product. The bundled 147 vehicle specs come from `vehicles.tsv`; its original indices, not alphabetical ranks, identify valet actions. The table follows first-detail order within each tab.

| Tab | Groups and listing counts |
| --- | --- |
| Vehicles | Cars 81, Motorcycles & bicycles 16, Trucks, vans & service 27, Boats 8, Helicopters 9, Planes 7, My Vehicles 1 |
| Homes | Garages 23, Homes 16 |
| Businesses | Businesses 15 |
| Drugs | Empty with a business-ownership hint; Empire 8 after unlock (summary and seven operations) |
| Bribes | Bribes 3 |
| Guards | Bodyguards 4 |
| Services | Private transport 2, Medical cover 1, Arms dealer 1 |
| Pets | Predators 13, Birds 9, Cats 2, Dogs 15, Reptiles 6, Exotics 8 |

- **Home → List → Item.** Left/right and shoulders wrap tabs. Home also offers Price and The full list under Vehicles. Lists start at 1; position 0 toggles A to Z / By price. Up/down wrap. Page steps clamp by eight. Empire and Bodyguards keep their fixed order. Only vertical list scrolling repeats: after 480 ms, every 155 ms, then every 85 ms after 1,500 ms. The launching press is consumed; a held confirm cannot buy again. Confirm edges closer than 250 ms are ignored.
- **Item → child → Back.** The stack restores the parent and selected button, including cross-links such as View hangar. A nested page is not another listing or a purchase of its parent. `Detail::buttons()` excludes hidden and disabled entries; disabled explanations follow in `states()`. `App::counter()` excludes Sort and child pages. `title`, `hint`, `label`, `value`, `ownership`, price chips and `photos` give the presenter text and path candidates, not image data. `Live::names` supplies optional title text; shared names get model or house-number suffixes. The fallback name is not a translated game label.
- **Dynamic rows.** Refresh the snapshot after a wallet, price or observation change. A repeatable vehicle can show Yours x2, Buy another and Call valet. A deed replaces Buy with management. Fixture identity includes the property and original option number; owning a shared price key does not install every matching fixture. `Live` supplies installed bits, visibility, pending payments, roster, police, fleet and voyage observations. An unavailable jet, a full guard roster and a missing road marker do not submit an order. Pets require a home. Calling the dealer is not a remote checkout.
- **Special pages.** My Vehicles uses observed browse/review/armed states, not a local deletion. `VehicleClose` recognizes Home then the same top My Vehicles view within 100 ms; it proves neither a fee nor delivery. The owned lot takes up to 50 + 50 distinct bays, with model/plate/bay search and sorting. A bay selection is an intent, not GPS. Pandakea and the plain full list are handoffs, not additional shop groups.

## Adapter contract

Feed `App::tick` one monotonic `Frame` with logical buttons. The provider has already identified the profile, generation, grid and unique tile token. A highlight is not a launch. A call ends the lease; loss of focus, a rebuilt grid or a different owner cannot release a peer's overlay. Repeated or older timestamps cannot submit. A changed selection or quote rejects a simultaneous confirm; acquiring PandaMart requires two distinct presses at the displayed price and navigation cancels review.

`Adapter::request` receives the owner, page, exact row and price mode. Revalidate identity, prerequisites, mode and quote before consuming it. A posted request is not a receipt. A host must refresh from confirmed observations, not infer ownership from a press. `Adapter::release` concerns only the current lease. No actual provider is installed here.

**GPS is separate.** Only a GPS child calls `WaypointAdapter::set` and reads `active_xy`. The fixed v7 table has 57 routable listings, including Delights' street entrance rather than its collection point. Unknown garages have no pin. Confirmation requires an active XY readback strictly within 5 m; the owned island's separate landing/helipad action uses 15 m. There is no automatic pin on browse or purchase. `Course::to` reuses `Destination::endpoint` for all six captain routes. It returns straight-line metres and degrees counter-clockwise from north, with no heading at the destination. It neither plans safe water nor moves the vessel. Sail to waypoint is a captain request, not a marker write.

## Reproduction and limits

From `compat/pandamart`:

```sh
./test.sh  # includes the app on x86-64
cd app
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline -- --nocapture
# Apple Silicon, nightly with rust-src and cached build-std dependencies
RUSTFLAGS='-Zsanitizer=address -Zub-checks=yes -Coverflow-checks=yes' cargo +nightly-2026-10-08 test --locked --offline --target aarch64-apple-darwin --tests
RUSTFLAGS=-Zsanitizer=thread cargo +nightly-2026-10-08 test -Zbuild-std --locked --offline --target aarch64-apple-darwin --tests
```

The [tree walk](../compat/pandamart/app/tests/rows.rs) checks root/child identity, 42 nested pages and GPS keys. The [allocation test](../compat/pandamart/app/tests/steady.rs) detects allocations during snapshot creation as a positive control, then observes **0 allocation requests over 4,000 ticks**, including 200 adapter requests and 199 pin attempts. On x86-64 macOS `App` was 400 bytes and `Detail` 1,616 bytes. These are type sizes, not stack peaks, console arena measurements or a promise that snapshot rebuilding, external adapters or rendering allocate nothing.

**Still unproved on console:** grid registration and stable launch events, controller capture and release across calls/unload, text and image lifetimes, memory fit, actual wallet/inventory outcomes and pin lifetime. The `shopmap` blip pool, `shopprompt` held-action arbitration and `shophud` rendering remain outside this core. A future provider must prevent cached world presses leaking through a phone session and keep temporary pickup objectives separate from GPS. No console action is needed to run these tests.

## Source references

PandaMart [v7 source](https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src): `shop`, `shopphone`, `shopphonepage`, `phonegrid`, `visephone`, `visephone_lifecycle`, `shopnames`, `shopvoice`, `shopmap`, `shopwaypoint`, `shopprompt`, `shophud` and the respective listing modules. The active [phoneapp](https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/crates/larp-hle/src/settings/phoneapp.rs) and sibling `lotpage` are in `crates/larp-hle/src/settings`. Adapted tables and text retain the [PandaMart notice](../compat/pandamart/LICENSE-PandaMart-MIT.txt). No DLL or pictures are bundled.
