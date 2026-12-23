# PandaMart v7 · money and save profiles (host only)

[Slice 2](PANDAMART-V7-BEHAVIOUR-PORT.md) is a standalone [Rust ledger](../compat/pandamart/wallet/). It depends on `pandamart-core`, not the other way round. No loader, menu, Luau, [ship simulator](PANDAMART-SHIP-CORE.md), title inventory or console uses it. It cannot grant an item or move game money.

## What is paid and what is owned

`Wallet::new(profile)` starts with **$3,000 test cash**, no BuckMe stack and no orders. `funded` injects a different fixture. `connect` accepts a provider for one `(profile, generation)` instead; it does not fall back to test money. `Funds.cash` means **already spendable** funds outside BuckMe, not a ped read, raw stack sum or phone display.

1. Pass `Config` to `buy` at checkout. The [existing 999-setting parser](../compat/pandamart/src/config.rs) applies per-key ranges, vehicle/dealer overrides and defaults. Prices are whole dollars, at most $1,000,000,000. Zero or `Prices::Free` means a real order with zero paid and no money write. Unknown or non-price keys stay unavailable. A menu switch is not an INI price.
2. Order keys are case-insensitive. Vehicle models offer **Buy another** with a separate receipt per copy. Singletons show **Owned**. Cruise fixtures require the deed; business upgrades require their business and tier 2 requires tier 1. The ledger does not model parking, aircraft eligibility, consumable use or delivery. Other priced settings and dealer keys are single-order fixtures, not a claim that every price is a buy button.
3. The host chooses BuckMe first, then spendable cash. An active ordinary bank stack reserves $2; a direct debit at or above $400,000 leaves $1. The local $3,000 fixture is fully spendable. `Error::Short` carries the exact difference. For the default cruise ship: `Not enough money. You are $14,997,000 short.` No partial purchase.
4. `sell` reverses the newest remaining order for that key, including its **original funding split**, even after an INI change. If the refund would overflow, nothing changes. Cruise and business deeds and upgrades are permanent. This is a test buyback rule, **not** a universal v7 resale feature. v7 separately refunds a failed grant or a charge taken on a free vehicle; a refund request alone is not proof of receipt.

`charge` (v7's `Ask::Charge` for a yacht's crew or deck pack, see [yachts](PANDAMART-YACHTS-CORE.md)) debits the quoted setting once and records **no order**: nothing becomes owned, sellable or refundable, because the yacht keeps that ownership per hull. The log writes `charge <key>` and the loader accepts it only as a consistent debit of a known setting. Older wallet readers cannot parse a log containing the new action.

`receive` is v7's ordinary income (a storefront's takings or a sale): one destination, BuckMe when the stack is active, else spendable cash, clamped to its room. `collect` pays a store's quoted takings through it and keeps the rest as arrears (see [businesses](PANDAMART-BUSINESSES-CORE.md)). The log writes `income -`; older wallet readers cannot parse it.

The ledger reserves 256 open orders and the latest 64 committed transactions (sequence, operation, key if applicable, balances before/after). It rejects a full register before payment. The [provider](../compat/pandamart/wallet/src/adapter.rs) must confirm the same owner generation and pre-image, then the exact post-image. Only then can balances, log and ownership or paid-through dates change. A known refusal changes nothing. A missing, stale or wrong result **after dispatch** freezes the instance: no second charge, fallback or blind refund. Reconcile independently before creating a new session. This is an in-memory commit boundary, not a distributed transaction with a file or the game.

## BuckMe and business income

`deposit(due)` is incoming money, **not** a transfer from the pocket. Zero balance means no verified active stack. Credit `min(due, 1,000,000,000 − balance)` only to BuckMe; never spill into cash. $400,000 is the native request threshold, **not** the extended cap. Reject an over-limit starting balance. A full account or zero due creates no transaction. A home/ship stash in v7 is separate shared mod state, not another name for BuckMe.

[`payday`](../compat/pandamart/wallet/src/income.rs) takes an eligible game epoch in **seconds** from the caller. The 14 storefronts settle in v7 order, then PandaMart. For a day of 86,400 seconds:

- Base rate: INI dollars/day, clamped to 0–10,000,000. Store rate = floor(base × (100 + rise percent × tiers) / 100). Default +25% of base per tier, not compounded. Default wait is two days; a night safe uses the greater of that and its own wait (default four, maximum 30). PandaMart has no tiers or collection point.
- No valid start or a backwards clock gives zero, without moving the date. `waiting` includes prorated part-days; `due` normally includes only full days plus arrears. Cap at rate × wait days, never below already booked arrears. A full safe discards overflow time. If a partly paid safe refills before a day has passed, wait until payday.
- Sum in `u64`. Only accounts receiving confirmed dollars advance; retain their unpaid remainder and any unconsumed fractional day. For example, with $1,000 of room, $900 coffee and $1,800 car wash due, the wash still owes $1,700. A rejected credit advances neither account. Pause, mission/cutscene holds and the storefront interaction belong to the caller or a later slice.

## What is (not) loaded

**Upstream v7.** `modsave` watches whole-container loads and commits. Mod records are beside the saves (`phonemod-saves/state-<container>.txt` for the DLL), **not written into story saves**. A parking lot is a separate `lot-<container>.txt` from the same directory. Only a missing slot can seed from the built-in mod; never mix sources or replace a damaged slot that way. Versions 1–2 precede v3 cash snapshots. Pick the container **first**, then current or newest matching idle cash sample within it. No match uses current with a warning. A load changes the owner generation. Do not write before readiness. Restoring an extended BuckMe clamp requires the same revision, unique matching account and stack, and the exact discrepancy explained by a clamp to $400,000. A money total alone never identifies an owner.

**Host format.** Only `Wallet<TestFunds>` supports the [sidecar API](../compat/pandamart/wallet/src/profile.rs). Use an existing private host directory and one writer per numeric profile. `wallet-<16 hex digits>.pmw` stores `PMW1`, a damage checksum, the profile ID, balances, receipts, business dates/arrears and bounded log. It is not a v7 file converter. Nothing pulls in GTA saves, account GUIDs, PM01, another profile, the parking lot, DLL data, the INI or the ship simulator. A profile starts empty unless explicitly loaded.

- `sample(ms)` captures an idle checkpoint. `save(dir, ms)` includes current plus up to 40 distinct earlier totals from the last 60,000 **monotonic milliseconds**. This explicit I/O path allocates. The trading path does not. A new load clears sampling history.
- `Wallet::load(dir, profile, observed_total)` reports `New`, `Current`, `Earlier` or `Unmatched`. Only the requested file is read; the optional total selects a snapshot, never an account. Missing means new. Unknown version, wrong profile, malformed data or I/O error is not missing. The decoder checks the 2 MiB bound, all snapshots, catalogue keys, prerequisites, balances, sequence and retained receipt history before publishing anything. The checksum detects accidental damage; it is not authentication.
- Save validates old and new content, creates an exclusive sibling `.tmp`, syncs and renames. A stale temporary blocks replacement; inspect it before removing. A failed save leaves the in-memory session separate from the last committed file. Explicit `Wallet::recover` quarantines invalid data as `.bad` without overwriting an earlier quarantine, then returns a fresh fixture. It refuses to reset a valid, foreign or unsupported file. Save the fresh fixture explicitly.

## Evidence and remaining boundary

Sources: [PandaMart v7, `e1732d8`, `apps/larp/src`](https://github.com/Leering/PandaMart/tree/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src), [MIT notice](../compat/pandamart/LICENSE-PandaMart-MIT.txt).

| Files and lines | Evidence |
| --- | --- |
| `shopmoney.rs:377–415,1495–1526,1765–1850,2124–2135`; `shop.rs:1617–1638,2234–2257`; `shopphone.rs:1009–1048` | Spendable vs displayed, shortfall, outcome, zero charge, refund and duplicate rules |
| `shopbuckme.rs:6–28,66–83,140–167`; `shopdaily.rs:49–78`; `shopstash.rs:1–20` | One account, two limits, receipt, clamp and stash |
| `business.rs:124–146,484–535,619–669`; `shopclock.rs:44–55`; `shopupgrades.rs:99–108,346–354` | Order, elapsed time, guards, tiers, partial settlement |
| `modsave.rs:1–40,123–139,179–216,290–405,413–481` | Tagged owners, source selection, cash snapshots, readiness and generation |

From `compat/pandamart`:

```sh
./test.sh  # x86-64: catalogue, ship, wallet
cargo fmt --manifest-path wallet/Cargo.toml -- --check
cargo clippy --locked --offline --manifest-path wallet/Cargo.toml --all-targets -- -D warnings
RUSTFLAGS=-Zsanitizer=address cargo +nightly-2026-10-08 test --manifest-path wallet/Cargo.toml --locked --offline --target aarch64-apple-darwin --tests
sh native/test.sh
CC=clang sh native/test.sh -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
./menu/test.sh
./menu/test.sh -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
```

[Tests](../compat/pandamart/wallet/tests/) include a metered 4,000-operation loop with zero allocation requests after setup, denied and uncertain writes, exact shortfall, INI bounds, partial payday/reload, equal totals in different profiles, interrupted replace and corruption recovery.

**No NativeAdapter implementation.** `MuutatieAdapter` has only an in-memory implementation and host spies. [WP5b-1](PANDAMART-WP5.md#wp5b-1-managed-shop-probes-host-only) stays disabled by default. `GET_PED_MONEY` is not proof of spendable stacks and `SET_PED_MONEY` is not v7 checkout. Separately qualify read-only identity, generation, clock, active payer/stack ownership, limits and load/commit signals before considering any write. Actual checkout still needs guarded request and receipt lifecycles, independent balance and grant readback, failure reconciliation and a platform-specific save service. No console result is claimed here.
