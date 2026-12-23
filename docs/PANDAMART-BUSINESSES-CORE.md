# PandaMart v7 · businesses (host only)

[Slice 7](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [businesses](../compat/pandamart/businesses/), adapted from PandaMart v7 `e1732d8` (MIT): `business`, `shopclock`, `shopdaily` and `shopupgrades`. Deeds, paid-through dates and arrears live in the [wallet](PANDAMART-WALLET-CORE.md); the crate audits its IDs through the [ship core](PANDAMART-SHIP-CORE.md) native table.

**No production adapter is installed.** Nothing here reads a game clock or inventory, draws a blip or pays game money. The host fills a `Sight`, the core returns `Intent`s. The tests run against the wallet's test ledger; they prove the rules, not console behaviour.

## Rules

- **Deeds.** Fourteen storefronts and PandaMart itself, priced by the INI. A refused, stale or unready purchase leaves the deed absent. The company pays its dividend into BuckMe and has no marker, door or upgrades.
- **Tiers.** Tier 1 and tier 2 each add a share of the base takings (default 25 %), tier 2 needs tier 1, the night safe raises the wait from two to four in-game days.
- **Days.** Time is the title's epoch in seconds. Whole days go to BuckMe; part days wait. A deed bought while the clock is unreadable is dated at the first readable tick. A clock turned back pays nothing twice.
- **Holds.** No payout or prompt while the epoch stands for more than 1.5 s (pause menu), on a loading screen or for another save. A title objective holds payouts for five real minutes after it goes, a cutscene for three seconds.
- **Storefront.** Within 2.5 m flat and 3 m in height, on foot: the price when not owned, else the amount waiting. A held Y collects exactly the quoted amount as of the quote. What does not fit stays as arrears.
- **Settlement.** A short payout advances only the accounts that received money, stores first and the company last, and retries after a minute.
- **Uncertain deposit.** An unconfirmed write stops all payouts and collections and saves `b held`.

## Differences from v7

- v7 keeps the pending BuckMe receipt (target stack, amount, batch) and settles it from a later inventory readback. This core has no inventory: it only quarantines. Reconciliation is work for a real adapter.
- A storefront collection pays one destination through the new wallet action `Income` (BuckMe when the stack is active, else spendable cash). v7 can split an income over several accounts. The log writes `tx <n> income - ...`; **older wallet readers cannot parse a log containing it.**
- Privacy rows are not ported (no v7 business enables them), nor are the phone page texts, the spot probe and the test switches.
- Upgrades for drug operations belong to slice 8.

## Native IDs

`native.rs` lists the player, vehicle, clock, cutscene and blip IDs. The [audit test](../compat/pandamart/businesses/tests/native.rs) finds a handler for each and checks that every read and apply is refused. v7 leaves the cutscene native unnamed; the table calls it `_IS_CUTSCENE_PLAYING`. A handler address proves neither layout nor behaviour, and the epoch's rate on PS5 is unmeasured.

## Not proven

- No intent or read has run on a console. Clock pausing, sleep jumps, the objective and cutscene signals, markers and storefront positions are v7's observations on its author's PC.
- The required console observation (day rollover to one credit, store marker, arrears across reload) is still open.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path businesses/Cargo.toml
./test.sh
```
