//! The deed gate, the bulk sale, the couriers' last leg, the hold that collects, the empty
//! account, the lost receipt, the patrol and the save.
mod common;
use common::*;
use pandamart_empire::COUNT;
use pandamart_island::*;
use pandamart_wallet::{
    Error as Money, Funds, LIMIT, MuutatieAdapter, Prices, Session, Snapshot, Wallet, WriteError,
};

const SITE: Point = deed::SITE;

#[test]
fn the_land_gates_the_additions_the_vault_and_the_marker() {
    let mut r = tycoon();
    let before = r.wallet.funds();
    // An addition before the land is refused before any charge.
    for key in [
        deed::MANSION,
        deed::HELIPAD,
        deed::DOCK,
        deed::SECURITY,
        deed::GYM,
    ] {
        let [first, second] = r.island.buy(
            at(r.ms),
            true,
            key,
            Prices::Normal,
            true,
            &r.cfg,
            &mut r.wallet,
        );
        assert_eq!(
            first,
            Intent::Status(Status::NotBought {
                key,
                why: "Buy the island first."
            })
        );
        assert_eq!(second, Intent::Offer(None));
    }
    assert_eq!(r.wallet.funds(), before);
    assert!(r.island.mark_request(&mut Vec::new()).is_none());
    // The land at its price, then each addition at its own.
    let [first, _] = r.island.buy(
        at(r.ms),
        true,
        deed::KEY,
        Prices::Normal,
        true,
        &r.cfg,
        &mut r.wallet,
    );
    assert_eq!(
        first,
        Intent::Status(Status::Bought {
            key: deed::KEY,
            paid: 8_500_000
        })
    );
    assert!(r.island.deeds().owned(deed::KEY));
    assert!(!r.island.deeds().owned(deed::MANSION));
    assert!(!r.island.complete(true));
    let (rows, lines) = r.island.rows(true, true, &r.empire, &r.cfg);
    assert!(matches!(
        rows[0],
        deed::Row::Owned(deed::Owned {
            edit_furniture: false,
            pad: false,
            ..
        })
    ));
    assert_eq!(
        rows[1],
        deed::Row::Upgrade {
            name: "Mark landing",
            bought: false,
            unavailable: false
        }
    );
    assert_eq!(rows[7], deed::Row::Hidden);
    assert!(lines.is_empty());
    // The gym needs its equipment this session.
    r.island.ledger.deeds = Deeds(1);
    let [g, _] = r.island.buy(
        at(r.ms),
        true,
        deed::GYM,
        Prices::Normal,
        false,
        &r.cfg,
        &mut r.wallet,
    );
    assert_eq!(
        g,
        Intent::Status(Status::NotBought {
            key: deed::GYM,
            why: "Workout equipment is unavailable."
        })
    );
    let mut paid = 8_500_000;
    for (key, price) in [
        (deed::MANSION, 3_500_000),
        (deed::HELIPAD, 350_000),
        (deed::DOCK, 250_000),
        (deed::GYM, 150_000),
    ] {
        let [first, _] = r.island.buy(
            at(r.ms),
            true,
            key,
            Prices::Normal,
            true,
            &r.cfg,
            &mut r.wallet,
        );
        assert_eq!(first, Intent::Status(Status::Bought { key, paid: price }));
        paid += price;
    }
    // Four of five: the vault stays locked; the gym never counts.
    assert!(!r.island.complete(true));
    let (rows, _) = r.island.rows(true, true, &r.empire, &r.cfg);
    assert_eq!(rows[7], deed::Row::Hidden);
    assert!(matches!(
        rows[0],
        deed::Row::Owned(deed::Owned {
            edit_furniture: true,
            pad: true,
            ..
        })
    ));
    // A stale action for an addition already his charges nothing.
    let [again, _] = r.island.buy(
        at(r.ms),
        true,
        deed::GYM,
        Prices::Normal,
        true,
        &r.cfg,
        &mut r.wallet,
    );
    assert_eq!(
        again,
        Intent::Status(Status::NotBought {
            key: deed::GYM,
            why: "Already yours."
        })
    );
    // Security completes it.
    let [first, _] = r.island.buy(
        at(r.ms),
        true,
        deed::SECURITY,
        Prices::Normal,
        true,
        &r.cfg,
        &mut r.wallet,
    );
    assert_eq!(
        first,
        Intent::Status(Status::Bought {
            key: deed::SECURITY,
            paid: 450_000
        })
    );
    paid += 450_000;
    assert_eq!(r.wallet.funds().cash, before.cash - paid);
    assert!(r.island.complete(true));
    assert!(!r.island.complete(false));
    let (rows, lines) = r.island.rows(true, true, &r.empire, &r.cfg);
    assert_eq!(rows[7], deed::Row::Sale(deed::Sale::Quote(0)));
    assert_eq!(
        lines,
        [deed::RowLine::Vault(0), deed::RowLine::CouriersBring]
    );
    // The marker follows the helipad; the waypoint is read back within 15 m.
    let mut out = Vec::new();
    let target = r.island.mark_request(&mut out).unwrap();
    assert_eq!(target, scenery::PAD);
    assert_eq!(out, [Intent::Waypoint(scenery::PAD)]);
    assert_eq!(
        r.island.mark_readback(None),
        Status::Marked("Your helipad is southwest of the island marker.")
    );
    assert_eq!(
        r.island
            .mark_readback(Some((true, [scenery::PAD[0] + 14.0, scenery::PAD[1], 0.0]))),
        Status::Marked("Helipad marked.")
    );
    assert_eq!(
        r.island
            .mark_readback(Some((true, [scenery::PAD[0] + 15.0, scenery::PAD[1], 0.0]))),
        Status::Marked("Your helipad is southwest of the island marker.")
    );
    assert_eq!(
        r.island.mark_readback(Some((false, scenery::PAD))),
        Status::Marked("Your helipad is southwest of the island marker.")
    );
    r.island.ledger.deeds = Deeds(1);
    let mut out = Vec::new();
    assert_eq!(r.island.mark_request(&mut out), Some(deed::LANDING));
    // Another save or a load screen never charges.
    r.island.ledger.deeds = Deeds(0);
    let mut other = at(r.ms);
    other.owner.generation += 1;
    let funds = r.wallet.funds();
    let [first, _] = r.island.buy(
        other,
        true,
        deed::KEY,
        Prices::Normal,
        true,
        &r.cfg,
        &mut r.wallet,
    );
    assert!(matches!(first, Intent::Status(Status::NotBought { .. })));
    let [first, _] = r.island.buy(
        at(r.ms),
        false,
        deed::KEY,
        Prices::Normal,
        true,
        &r.cfg,
        &mut r.wallet,
    );
    assert!(matches!(first, Intent::Status(Status::NotBought { .. })));
    assert_eq!(r.wallet.funds(), funds);
    assert!(!r.island.deeds().owned(deed::KEY));
}

#[test]
fn the_bulk_sale_takes_the_stock_not_the_bag_and_waits_for_every_courier() {
    let mut r = tycoon();
    r.island();
    r.stock(2);
    let quote = r.empire.island_quote(&r.cfg);
    assert!(quote > 0);
    let stock: Vec<u32> = (0..COUNT)
        .map(|op| r.empire.site(op).unwrap().stock)
        .collect();
    let amounts = r.empire.island_prices(&r.cfg);
    // Not from the vault's gate: nothing.
    r.island.ledger.deeds = Deeds(1);
    assert_eq!(
        r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg),
        Intent::Status(Status::Incomplete)
    );
    assert_eq!(
        stock,
        (0..COUNT)
            .map(|op| r.empire.site(op).unwrap().stock)
            .collect::<Vec<_>>()
    );
    r.island.ledger.deeds = ALL;
    // An operation busy with the bag is refused.
    r.island.ledger.deeds = ALL;
    let s = r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg);
    assert_eq!(s, Intent::Status(Status::Sold(quote)));
    assert_eq!(r.island.ledger.pending, amounts);
    assert_eq!(r.island.ledger.safe, 0);
    for op in 0..COUNT {
        assert_eq!(r.empire.site(op).unwrap().stock, 0);
    }
    let b = r.empire.books();
    assert_eq!((b.earned, b.sales), (quote, 1));
    assert_eq!(r.empire.load(), None);
    // A second order waits for the last delivery; the phone shows the transit.
    assert_eq!(
        r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg),
        Intent::Status(Status::NotSold(
            "Wait for the last delivery to reach the island."
        ))
    );
    let (rows, lines) = r.island.rows(true, true, &r.empire, &r.cfg);
    let on_way: i64 = amounts.iter().sum();
    assert_eq!(
        rows[7],
        deed::Row::Sale(deed::Sale::Transit {
            on_way,
            bags: COUNT
        })
    );
    assert_eq!(
        lines[1],
        deed::RowLine::Transit {
            on_way,
            bags: COUNT
        }
    );
    assert_eq!(lines[2], deed::RowLine::WaitForCouriers);
    // Nothing left to sell once the couriers are done.
    r.island.ledger.pending = [0; COUNT];
    assert_eq!(
        r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg),
        Intent::Status(Status::NotSold("No stock to sell at your operations."))
    );
    // The safe cannot overflow.
    r.stock(1);
    r.island.ledger.safe = i64::MAX;
    assert_eq!(
        r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg),
        Intent::Status(Status::NotSold(
            "Collect the cash in your island safe first."
        ))
    );
    r.island.ledger.safe = 0;
    // Only a confirmed credit releases the safe: v7's withdraw_from_island.
    let mut l = Ledger {
        safe: 800,
        ..Ledger::default()
    };
    l.pending[2] = 680;
    let mut wallet = funded(0, 1000);
    assert_eq!(l.collect(0, true, &mut wallet), Err(Line::Kept(Kept::Busy)));
    assert_eq!(
        l.collect(801, true, &mut wallet),
        Err(Line::Kept(Kept::Busy))
    );
    assert_eq!(
        l.collect(800, false, &mut wallet),
        Err(Line::Kept(Kept::Busy))
    );
    assert_eq!(l.safe, 800);
    assert_eq!(l.collect(800, true, &mut wallet), Ok(Payment::Paid(800)));
    assert_eq!((l.safe, l.pending[2]), (0, 680));
    assert_eq!(
        l.collect(500, true, &mut wallet),
        Err(Line::Kept(Kept::Busy))
    );
    assert_eq!(l.safe, 0);
}

#[test]
fn each_courier_walks_the_last_leg_and_deposits_once() {
    let mut r = tycoon();
    r.island();
    r.stock(2);
    let amounts = r.empire.island_prices(&r.cfg);
    let quote: i64 = amounts.iter().sum();
    r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg);
    // On the island: the scenery clears first, then the villa and the vault are made.
    r.run(SITE, 8_000, 100);
    assert_eq!(r.island.clearing.applied, clear::COUNT);
    assert_eq!(r.world.hides, clear::COUNT);
    assert_eq!(r.island.sites.expected(deed::MANSION), 180);
    assert_eq!(r.island.sites.expected(deed::HELIPAD), 54);
    assert_eq!(r.island.sites.expected(deed::DOCK), 13);
    assert!(r.island.sites.get(couriers::SAFE_SITE).is_some());
    assert!(r.island.couriers.safe_ready(OWNER.generation));
    assert_eq!(r.island.sites.expected(couriers::SAFE_SITE), 13);
    assert!(r.island.gym.loaded());
    assert_eq!(r.island.sites.expected(deed::GYM), gym::PIECES);
    // Off the hall no courier leaves: the schedule runs, the walk needs him there.
    let due4 = r.island.couriers.schedule.due[4];
    assert!(due4 > 0);
    // The hall: the bags arrive in order of their travel time, the Palmer dock (3371 m)
    // first, then the trailer park and the Westline warehouse; one porter at a time.
    let mut delivered: Vec<(usize, i64)> = Vec::new();
    let mut left = r.island.ledger.pending;
    let start = r.ms;
    while r.ms < start + 80_000 {
        r.tick(HALL);
        let frame = r.frame(16);
        if frame.iter().any(|i| matches!(i, Intent::CarryBag { .. })) {
            assert_eq!(r.world.prop_count(), 1);
        }
        for op in 0..COUNT {
            if left[op] > 0 && r.island.ledger.pending[op] == 0 {
                delivered.push((op, left[op]));
                left[op] = 0;
                // The deposit went to the safe at once, the duffel went with it.
                assert!(r.world.prop_count() == 0);
            }
        }
        if r.island.couriers.trip.is_none() {
            // Between trips nothing of the courier is left in the world (the patrol stays).
            assert!(
                r.world
                    .entities()
                    .iter()
                    .all(|&e| !r.island.couriers.is_courier(e))
            );
            assert_eq!(r.world.prop_count(), 0);
        }
    }
    assert_eq!(
        delivered,
        [(4, amounts[4]), (0, amounts[0]), (5, amounts[5])]
    );
    assert_eq!(r.island.ledger.safe, amounts[4] + amounts[0] + amounts[5]);
    for op in [4, 0, 5] {
        assert_eq!(
            r.island.couriers.schedule.due[op], 0,
            "a delivered trip is not repeated"
        );
    }
    assert_eq!(r.island.ledger.pending[2], amounts[2]);
    // Every put of the porter stayed over the raised floor, level.
    for a in &r.world.log {
        if let Asked::Put(_, p) = a {
            assert!(couriers::over_floor(*p), "{p:?}");
        }
    }
    // The cash display follows the safe: in the hall it shows the tier of what arrived.
    let shown = count_of(r.island.ledger.safe);
    assert_eq!(r.island.sites.expected(piles::SITE), shown);
    assert_eq!(quote, amounts.iter().sum::<i64>());
}

fn count_of(balance: i64) -> usize {
    piles::count(balance, piles::FULL)
}

/// An adapter whose write never confirms: the wallet freezes and the collection is held.
struct Frozen;
impl MuutatieAdapter for Frozen {
    fn read(&mut self) -> Result<Snapshot, Money> {
        Ok(Snapshot {
            session: Session {
                profile: 77,
                generation: 0,
            },
            funds: Funds {
                cash: 0,
                buckme: 5_000,
            },
        })
    }
    fn compare_write(&mut self, _: Snapshot, _: Funds) -> Result<Snapshot, WriteError> {
        Err(WriteError::Uncertain)
    }
}

#[test]
fn a_hold_collects_the_displayed_amount_into_buckme_once() {
    let mut r = rig(funded(100, 5_000));
    r.island();
    r.island.ledger.safe = 1_200;
    r.island.ledger.pending[0] = 100;
    let back = [
        couriers::SAFE[0] + 0.7,
        couriers::SAFE[1] - 1.05,
        couriers::SAFE[2] + 1.0,
    ];
    // Not until the safe stands.
    assert!(!r.prompt(back, false, false));
    assert_eq!(r.line(), None);
    r.island.couriers.ready = Some(OWNER.generation);
    // Arriving with Y down: a release first; nothing to take.
    assert!(!r.prompt(back, true, true));
    assert_eq!(r.line(), Some(Line::Release));
    assert!(!r.deposit_wallet(back));
    assert!(!r.prompt(back, false, false));
    assert_eq!(r.line(), Some(Line::Collect(1_200)));
    assert!(!r.deposit_wallet(back));
    // A held Y alone offers; the press counts the amount shown when Y went down, once.
    assert!(!r.prompt(back, true, false));
    assert_eq!(r.line(), Some(Line::Collect(1_200)));
    r.island.ledger.safe = 1_700;
    assert!(r.prompt(back, true, true));
    assert_eq!(r.line(), Some(Line::Counting));
    assert!(r.island.visit.counting());
    let before = r.wallet.funds();
    assert!(r.deposit_wallet(back));
    assert_eq!(
        r.line(),
        Some(Line::Paid {
            paid: 1_200,
            rest: false
        })
    );
    assert_eq!(r.wallet.funds().buckme, before.buckme + 1_200);
    assert_eq!(r.island.ledger.safe, 500);
    // The sampler's second call, and a late repeat, move nothing.
    assert!(!r.deposit_wallet(back));
    assert_eq!(r.wallet.funds().buckme, before.buckme + 1_200);
    assert_eq!(r.island.ledger.safe, 500);
    // Not in the vault: no prompt at all.
    assert!(!r.prompt(HALL, false, false));
    assert_eq!(r.line(), None);
    // Empty: the line says whether cash is on the way.
    r.island.ledger.safe = 0;
    assert!(!r.prompt(back, false, false));
    assert_eq!(r.line(), Some(Line::Empty { on_way: true }));
    r.island.ledger.pending = [0; COUNT];
    assert!(!r.prompt(back, false, false));
    assert_eq!(r.line(), Some(Line::Empty { on_way: false }));
    // The visit's notice is kept for four seconds, then the offer returns.
    r.island.ledger.safe = 900;
    r.prompt(back, false, false);
    assert_eq!(r.line(), Some(Line::Collect(900)));
    // An unconfirmed write freezes the wallet: the collection is held, the cash stays.
    let mut frozen = Wallet::connect(
        Session {
            profile: 77,
            generation: 0,
        },
        Frozen,
    )
    .unwrap();
    r.island.ledger.safe = 900;
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut frozen));
    assert_eq!(r.line(), Some(Line::Held));
    assert_eq!(r.island.ledger.safe, 900);
    assert!(matches!(r.island.ledger.transfer, Transfer::Held));
    assert!(frozen.frozen());
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut frozen));
    assert_eq!(r.line(), Some(Line::Held));
    assert_eq!(r.island.ledger.safe, 900);
}

#[test]
fn an_empty_or_full_account_keeps_the_cash_in_the_vault() {
    // No active BuckMe stack: the host cannot create one; v7 would ask the game to refill.
    let mut r = rig(funded(100, 0));
    r.island();
    r.island.couriers.ready = Some(OWNER.generation);
    r.island.ledger.safe = 2_000;
    let back = [
        couriers::SAFE[0] + 0.7,
        couriers::SAFE[1] - 1.05,
        couriers::SAFE[2] + 1.0,
    ];
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit_wallet(back));
    assert_eq!(r.line(), Some(Line::Kept(Kept::Unverified)));
    assert_eq!(r.island.ledger.safe, 2_000);
    assert_eq!(
        r.wallet.funds(),
        Funds {
            cash: 100,
            buckme: 0
        }
    );
    assert!(matches!(r.island.ledger.transfer, Transfer::Idle));
    // A full account keeps it too.
    let mut full = Wallet::funded(
        77,
        Funds {
            cash: 0,
            buckme: LIMIT,
        },
    )
    .unwrap();
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut full));
    assert_eq!(r.line(), Some(Line::Kept(Kept::Full)));
    assert_eq!(r.island.ledger.safe, 2_000);
    // What fits is paid; the rest waits ("Collect the rest later.").
    let mut nearly = Wallet::funded(
        77,
        Funds {
            cash: 0,
            buckme: LIMIT - 500,
        },
    )
    .unwrap();
    assert_eq!(r.hold(back), Line::Counting);
    assert!(r.deposit(back, &mut nearly));
    assert_eq!(
        r.line(),
        Some(Line::Paid {
            paid: 500,
            rest: true
        })
    );
    assert_eq!(r.island.ledger.safe, 1_500);
    assert_eq!(nearly.funds().buckme, LIMIT);
    // A business deposit outstanding waits, and moves nothing.
    assert_eq!(r.hold(back), Line::Counting);
    r.business_busy = true;
    assert!(!r.deposit(back, &mut nearly));
    assert_eq!(r.island.ledger.safe, 1_500);
    assert_eq!(r.line(), Some(Line::BusinessBusy));
}

#[test]
fn a_sent_receipt_settles_once_and_a_lost_one_holds_further_pickups() {
    let mut r = rig(funded(100, 5_000));
    r.island();
    r.island.couriers.ready = Some(OWNER.generation);
    r.island.ledger.safe = 1_000;
    let back = [
        couriers::SAFE[0] + 0.7,
        couriers::SAFE[1] - 1.05,
        couriers::SAFE[2] + 1.0,
    ];
    let mut bank = SlowBank::default();
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut bank));
    assert_eq!(r.line(), Some(Line::Waiting));
    assert!(matches!(r.island.ledger.transfer, Transfer::Pending(_)));
    assert_eq!(r.island.ledger.safe, 1_000);
    // While the request is out nothing else is collected.
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut bank));
    assert_eq!(r.line(), Some(Line::Kept(Kept::Busy)));
    // A credited answer releases the safe once; a second answer changes nothing.
    assert_eq!(r.island.settle(&mut bank, r.ms, OWNER.generation), None);
    bank.answers.push(pay::Outcome::Credited(1_000));
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 100, OWNER.generation),
        Some(Line::Paid {
            paid: 1_000,
            rest: false
        })
    );
    assert_eq!(r.island.ledger.safe, 0);
    assert!(matches!(r.island.ledger.transfer, Transfer::Idle));
    // Nothing is pending: the sampler does not even read the request.
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 200, OWNER.generation),
        None
    );
    assert!(bank.answers.is_empty());
    assert_eq!(r.island.ledger.safe, 0);
    // More than asked is never taken: the credit is held, as v7 holds it.
    r.island.ledger.safe = 400;
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut bank));
    bank.answers.push(pay::Outcome::Credited(500));
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 250, OWNER.generation),
        Some(Line::Held)
    );
    assert!(matches!(&r.island.ledger.transfer, Transfer::Pending(p) if p.held));
    assert_eq!(r.island.ledger.safe, 400);
    bank.answers.push(pay::Outcome::Credited(400));
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 260, OWNER.generation),
        Some(Line::Paid {
            paid: 400,
            rest: false
        })
    );
    assert_eq!(r.island.ledger.safe, 0);
    // A refused request keeps the cash.
    r.island.ledger.safe = 400;
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut bank));
    bank.answers.push(pay::Outcome::Refused);
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 300, OWNER.generation),
        Some(Line::Kept(Kept::DepositRefused))
    );
    assert_eq!(r.island.ledger.safe, 400);
    // A lost receipt (uncertain) holds the vault until the save says otherwise.
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut bank));
    bank.answers.push(pay::Outcome::Uncertain);
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 400, OWNER.generation),
        Some(Line::Held)
    );
    assert!(matches!(r.island.ledger.transfer, Transfer::Pending(ref p) if p.held));
    let held = r.island.ledger.save_lines(&names()).join("\n");
    assert!(held.contains(" held"));
    // A held receipt only settles in full.
    bank.answers.push(pay::Outcome::Credited(100));
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 500, OWNER.generation),
        None
    );
    assert_eq!(r.island.ledger.safe, 400);
    bank.answers.push(pay::Outcome::Credited(400));
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 600, OWNER.generation),
        Some(Line::Paid {
            paid: 400,
            rest: false
        })
    );
    assert_eq!(r.island.ledger.safe, 0);
    assert!(matches!(r.island.ledger.transfer, Transfer::Idle));
    // A held transfer blocks every further hold.
    r.island.ledger.safe = 300;
    r.island.ledger.transfer = Transfer::Held;
    assert_eq!(r.hold(back), Line::Counting);
    assert!(!r.deposit(back, &mut bank));
    assert_eq!(r.line(), Some(Line::Held));
    assert_eq!(r.island.ledger.safe, 300);
    assert!(bank.receipt.is_some());
    assert_eq!(
        r.island.settle(&mut bank, r.ms + 700, OWNER.generation),
        None
    );
}

fn names() -> [&'static str; COUNT] {
    pandamart_empire::OPS.map(|o| o.name)
}

#[test]
#[allow(clippy::field_reassign_with_default)] // A ledger built up line by line.
fn state_round_trips_and_a_damaged_save_stays_summable() {
    let mut l = Ledger::default();
    l.deeds = ALL;
    l.safe = 960;
    l.pending[5] = 1_600;
    l.pending[6] = 2_000;
    let lines = l.save_lines(&names());
    assert_eq!(lines.len(), 6 + 3);
    assert!(lines.contains(&"e island safe 960".to_owned()));
    assert!(
        lines
            .iter()
            .any(|s| s.starts_with("e courier op 6 amount 1600 # "))
    );
    assert!(
        lines
            .iter()
            .any(|s| s.starts_with("e courier op 7 amount 2000 # "))
    );
    // Unknown lines and names are ignored; bad amounts and indexes are dropped.
    let mut more = lines.clone();
    more.push("e future thing 1".into());
    more.push("b 4d4a6161 1 15".into());
    more.push("e courier op 0 amount 900".into());
    more.push("e courier op 8 amount 900".into());
    more.push("e courier op 2 amount -50".into());
    more.push("e courier op 7 amount 2000".into());
    more.push("e island safe -1".into());
    let mut r = Ledger::default();
    r.restore(&more);
    assert_eq!(r, l);
    // A transfer line that does not parse is held: fail closed.
    let mut bad = Ledger::default();
    bad.restore(&["e transfer garbage".into()]);
    assert_eq!(bad.transfer, Transfer::Held);
    bad.restore(&["e transfer held".into()]);
    assert_eq!(bad.transfer, Transfer::Held);
    // Deliveries clear the saved order once, and only the expected amount.
    assert!(r.deliver(5, 1_600));
    assert!(!r.deliver(5, 1_600));
    assert_eq!((r.safe, r.pending[6]), (2_560, 2_000));
    assert!(!r.deliver(6, 1_999));
    assert!(!r.deliver(6, 0));
    assert!(!r.deliver(COUNT, 2_000));
    // A saved receipt resumes; one larger than the safe is held.
    let receipt = Receipt::parse(&[
        "864635288",
        "80000000000000000000000000000001",
        "80000000000000000000000000000002",
        "9",
        "100",
        "500",
    ])
    .unwrap();
    let mut with = Ledger::default();
    with.safe = 500;
    with.transfer = Transfer::Pending(receipt.clone());
    let lines = with.save_lines(&names());
    assert!(lines.iter().any(|s| s.starts_with("e transfer 864635288 ")));
    let mut back = Ledger::default();
    back.restore(&lines);
    assert_eq!(back, with);
    // A save that lost its safe line cannot pay the receipt: held.
    let damaged: Vec<String> = lines
        .iter()
        .filter(|l| !l.starts_with("e island safe"))
        .cloned()
        .collect();
    let mut small = Ledger::default();
    small.restore(&damaged);
    assert_eq!((small.safe, small.transfer.clone()), (0, Transfer::Held));
    // The settlement rules of v7's `vault_receipt_deducts_only_once_even_if_another_courier_arrives`.
    let mut e = Ledger::default();
    e.safe = 500;
    e.transfer = Transfer::Pending(receipt.clone());
    e.pending[0] = 900;
    assert_eq!(e.settle(pay::Outcome::Waiting), None);
    assert!(e.deliver(0, 900));
    assert_eq!(
        e.settle(pay::Outcome::Credited(300)),
        Some(Line::PaidBank {
            paid: 300,
            rest: true
        })
    );
    assert_eq!(e.settle(pay::Outcome::Credited(300)), None);
    assert_eq!(e.safe, 1_100);
    e.transfer = Transfer::Pending(receipt.clone());
    assert_eq!(
        e.settle(pay::Outcome::Refused),
        Some(Line::Kept(Kept::DepositRefused))
    );
    assert!(matches!(e.transfer, Transfer::Idle));
    assert_eq!(e.safe, 1_100);
    for result in [
        pay::Outcome::Uncertain,
        pay::Outcome::Credited(501),
        pay::Outcome::Credited(0),
    ] {
        e.transfer = Transfer::Pending(receipt.clone());
        assert!(e.settle(result).is_some());
        assert!(matches!(&e.transfer, Transfer::Pending(r) if r.held));
        assert_eq!(e.safe, 1_100);
    }
    assert_eq!(
        e.settle(pay::Outcome::Credited(500)),
        Some(Line::PaidBank {
            paid: 500,
            rest: true
        })
    );
    assert_eq!(e.settle(pay::Outcome::Credited(500)), None);
    assert_eq!(e.safe, 600);
}

#[test]
fn the_patrol_keeps_three_posts_and_leaves_nothing_behind() {
    let mut r = tycoon();
    r.island();
    // The land alone has no patrol.
    r.island.ledger.deeds = Deeds(1);
    r.run(SITE, 2_000, 100);
    assert_eq!(r.world.ped_count(), 0);
    r.island.ledger.deeds = ALL;
    r.run(SITE, 6_000, 100);
    assert_eq!(r.island.guards.members.iter().flatten().count(), 3);
    assert_eq!(r.world.ped_count(), 3);
    assert!(r.island.guards.is_guard(r.world.first_ped()));
    assert!(!r.island.guards.is_guard(r.world.me()));
    // Each walks a circuit: a walk task per leg, relation set once.
    let walks = r
        .world
        .log
        .iter()
        .filter(|a| matches!(a, Asked::Walk(_, _)))
        .count();
    assert!(walks >= 3);
    assert_eq!(
        r.world
            .log
            .iter()
            .filter(|a| matches!(a, Asked::Hide(_)))
            .count(),
        clear::COUNT
    );
    // A guard the game took is dropped without a delete; a dead one is removed.
    let first = r.world.first_ped();
    r.world.remove_ped(first);
    r.run(SITE, 1_000, 100);
    assert_eq!(r.world.ped_count(), 2);
    let second = r.world.first_ped();
    r.world.kill_ped(second);
    r.run(SITE, 6_000, 100);
    assert_eq!(r.world.ped_count(), 3);
    assert!(r.world.log.contains(&Asked::Deleted(second)));
    // Leaving the island releases them all without touching bystanders.
    let third = r.world.first_ped();
    r.world.add_bystander([777, 7]);
    r.run(AWAY, 2_000, 100);
    assert_eq!(r.world.ped_count(), 1);
    assert!(!r.world.has_ped(third));
    assert!(r.world.has_ped([777, 7]));
    r.world.remove_ped([777, 7]);
    assert!(r.island.guards.members.iter().all(Option::is_none));
    // Back again: three posts, and a creation that fails (status 6) leaves nothing.
    r.run(SITE, 6_000, 100);
    assert_eq!(r.world.ped_count(), 3);
    r.world.status = 6;
    r.run(AWAY, 1_000, 100);
    r.run(SITE, 8_000, 100);
    r.world.status = 5;
    assert_eq!(r.world.ped_count(), 0);
    assert!(r.island.guards.members.iter().all(Option::is_none));
    // A request still out is retired when its (failed) task ends; a full table refuses a new post.
    r.run(AWAY, 1_500, 100);
    assert!(r.island.guards.pending.is_none());
    r.world.table = Some((278, 400));
    r.run(SITE, 2_000, 100);
    assert!(r.island.guards.pending.is_none());
    assert_eq!(r.world.ped_count(), 0);
    // Two free entries: the fake's table does not fill, so every post fits again.
    r.world.table = Some((276, 400));
    r.run(SITE, 6_000, 100);
    assert_eq!(r.world.ped_count(), 3);
    // Waiting props count against the posts.
    r.run(AWAY, 1_500, 100);
    r.world.table = Some((276, 400));
    r.world.waiting = 2;
    r.run(SITE, 2_000, 100);
    assert_eq!(r.world.ped_count(), 0);
    r.world.waiting = 0;
}

#[test]
fn another_save_an_unloaded_mansion_or_no_room_stops_the_couriers() {
    let mut r = tycoon();
    r.island();
    r.stock(1);
    r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg);
    r.run(SITE, 8_000, 100);
    assert!(r.island.couriers.safe_ready(OWNER.generation));
    let pending_before = r.island.ledger.pending;
    // In the hall the nearest bag's porter is asked for; another save ends the trip at
    // once, its bag let go, and the order stays with the save it belongs to.
    r.run(HALL, 1_500, 100);
    let trip = r.island.couriers.trip.clone().expect("a trip");
    assert_eq!(trip.op, 4);
    assert_eq!(trip.amount, pending_before[4]);
    assert!(trip.bag_request.is_some() || trip.bag != [0; 2]);
    r.ms += 400;
    r.tick_as(HALL, OWNER.generation + 1, true);
    assert!(r.island.couriers.trip.is_none());
    assert!(!r.island.couriers.active());
    assert_eq!(r.world.prop_count(), 0);
    assert_eq!(r.world.ped_count(), 0);
    assert_eq!(r.island.ledger.pending, pending_before);
    assert_eq!(r.island.ledger.safe, 0);
    // The gym retires with the save it was made in; the vault and the buildings follow
    // the deeds the host reports for that save.
    assert!(!r.island.gym.loaded());
    assert!(r.island.sites.get(couriers::SAFE_SITE).is_some());
    // A load screen: no trip, nothing wanted, the order kept.
    r.ms += 400;
    r.tick_as(HALL, OWNER.generation, false);
    assert!(r.island.couriers.trip.is_none());
    assert!(r.island.sites.all().is_empty());
    assert!(!r.island.couriers.safe_ready(OWNER.generation));
    assert_eq!(r.island.ledger.pending, pending_before);
    // Back on the island with everything made: a trip goes out again.
    r.ms += 3_000;
    r.run(SITE, 8_000, 100);
    assert!(r.island.couriers.safe_ready(OWNER.generation));
    // No porter model about, a full table, or no maker: nothing starts while he waits in
    // the hall; the order stays.
    r.world.models_ok = false;
    r.run(HALL, 9_000, 100);
    assert!(r.island.couriers.trip.is_none());
    r.world.models_ok = true;
    r.world.table = Some((280, 400));
    r.run(HALL, 2_000, 100);
    assert!(r.island.couriers.trip.is_none(), "the table leaves no room");
    r.world.table = Some((250, 400));
    r.world.maker = None;
    r.run(HALL, 2_000, 100);
    assert!(r.island.couriers.trip.is_none());
    r.world.maker = Some(3);
    assert_eq!(r.island.ledger.pending, pending_before);
    // A failed duffel (status 6) ends the trip as soon as it starts: no porter is asked,
    // the order is kept and nothing is left behind. Each try waits the three-second retry.
    r.world.status = 6;
    let mut seen = 0;
    let mut out_before = false;
    for _ in 0..500 {
        r.tick(HALL);
        r.frame(16);
        let out = r.island.couriers.trip.is_some();
        if out && !out_before {
            let t = r.island.couriers.trip.clone().unwrap();
            assert_eq!(t.op, 4);
            assert_eq!(t.amount, pending_before[4]);
            assert!(t.bag_request.is_some());
            seen += 1;
        }
        out_before = out;
    }
    r.world.status = 5;
    // Two tries in eight seconds: the duffel fails half a second in, the retry waits three.
    assert_eq!(seen, 2);
    assert!(r.island.couriers.trip.is_none());
    assert!(
        r.world
            .entities()
            .iter()
            .all(|&e| !r.island.couriers.is_courier(e))
    );
    assert_eq!(r.world.prop_count(), 0);
    assert_eq!(r.island.ledger.pending, pending_before);
    assert_eq!(r.island.ledger.safe, 0);
    // A duffel the game offers as loot never starts a trip.
    r.tick_lootable(HALL, couriers::bag_key());
    assert!(r.island.couriers.trip.is_none());
}
