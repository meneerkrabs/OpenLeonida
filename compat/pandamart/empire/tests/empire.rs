//! Gate, production, capacity, partial add and remove, death and arrest, unpaid proceeds.
mod common;
use common::*;
use pandamart_empire::*;
use pandamart_wallet::{
    Error as Money, Funds, LIMIT, MuutatieAdapter, Prices, Session, Snapshot, Wallet, WriteError,
};

/// Operation 5 (June Warehouse's neighbour, index 5) has no pickup: it loads by a held Y.
const WESTLINE: usize = 5;
const DOCK: usize = 4;
const PAWN: usize = 5;

#[test]
fn v7_prices_rooms_and_measured_sale_values() {
    let r = tycoon();
    let cfg = &r.cfg;
    let plain = Site::default();
    let up = |bits| Site {
        upgrades: bits,
        ..plain
    };
    // (a day for one load, bulk cost, premium unit, stockroom cap): shopupgrades.rs's table.
    let table = [
        (7_600, 48, 275, 50),
        (18_000, 80, 440, 75),
        (38_400, 168, 935, 75),
        (60_000, 200, 1_100, 100),
        (100_000, 264, 1_463, 125),
        (120_000, 400, 2_200, 100),
        (150_000, 500, 2_750, 100),
    ];
    for (i, (day, cost, premium, room)) in table.into_iter().enumerate() {
        let margin = unit(i, &plain, cfg) - supply_cost(i, &plain, cfg);
        assert_eq!(i64::from(cap(i, &plain, cfg)) * margin, day);
        assert_eq!(supply_cost(i, &up(BULK), cfg), cost);
        assert_eq!(unit(i, &up(PREMIUM), cfg), premium);
        assert_eq!(cap(i, &up(STOCKROOM), cfg), room);
        assert_eq!(supply_cap(i, &up(STOCKROOM), cfg), room);
        let both = Site {
            staff: true,
            ..up(STOCKROOM)
        };
        assert_eq!(
            cap(i, &both, cfg),
            (f64::from(cap(i, &plain, cfg)) * 1.875) as u32
        );
    }
    // shopempire.rs tests: runs 181, 184, 524 and 526.
    assert_eq!(value(DOCK, 100, Some(PAWN), &plain, cfg).0, 177_796);
    assert_eq!(value(0, 24, None, &plain, cfg).0, 3_600);
    let sites = [plain; COUNT];
    let goods = [3, 0, 0, 0, 1, 0, 0];
    assert_eq!(
        worth(&goods, Some(PAWN), &sites, cfg),
        1_004 + value(DOCK, 1, Some(PAWN), &plain, cfg).0
    );
    assert_eq!(worth(&goods, None, &sites, cfg), 450 + 798);
    // The bonus is capped at half again.
    let far = value(1, 10, Some(4), &plain, cfg);
    assert!(far.1 > 10.0);
    assert_eq!(far.0, 6_000);
}

#[test]
fn business_ownership_gates_the_first_operation() {
    let mut r = rig(funded(1_000_000, 0));
    assert!(!r.empire.listed(&r.wallet));
    assert!(matches!(
        r.buy(0, Purchase::Site),
        Notice::NotBought {
            why: Refusal::BuyBusinessFirst,
            ..
        }
    ));
    r.go(op_spot(0));
    assert_eq!(r.line(), Some(Line::Locked { op: 0 }));
    for what in [
        Purchase::Supplies,
        Purchase::Equipment,
        Purchase::Staff,
        Purchase::Security,
        Purchase::Upgrade(0),
    ] {
        assert!(matches!(
            r.buy(0, what),
            Notice::NotBought {
                why: Refusal::BuyFirst,
                ..
            }
        ));
    }
    r.business();
    assert!(r.empire.listed(&r.wallet));
    r.go(op_spot(0));
    assert!(matches!(r.line(), Some(Line::ForSale { op: 0, .. })));
    assert!(matches!(r.buy(0, Purchase::Site), Notice::Bought { .. }));
    for what in [Purchase::Site, Purchase::Upgrade(3)] {
        assert!(matches!(r.buy(0, what), Notice::NotBought { .. }));
    }
}

#[test]
fn purchases_charge_once_and_refusals_change_nothing() {
    let mut r = rig(funded(160_000, 0));
    r.business();
    let buy = |r: &mut Rig, what| {
        r.empire
            .buy(at(0), true, 0, what, Prices::Normal, &r.cfg, &mut r.wallet)[0]
    };
    buy(&mut r, Purchase::Site);
    assert_eq!(r.wallet.funds().cash, 10_000);
    buy(&mut r, Purchase::Supplies);
    assert_eq!(r.wallet.funds().cash, 10_000 - 40 * 60);
    assert!(matches!(
        buy(&mut r, Purchase::Supplies),
        Intent::Status(Notice::NotBought {
            why: Refusal::Full,
            ..
        })
    ));
    assert!(matches!(
        buy(&mut r, Purchase::Equipment),
        Intent::Status(Notice::NotBought {
            why: Refusal::Payment(Money::Short(37_400)),
            ..
        })
    ));
    assert!(!r.empire.site(0).unwrap().equipment);
    assert_eq!(r.empire.books().spent, 152_400);
    let stale = Frame {
        owner: Owner {
            generation: 0,
            ..OWNER
        },
        ms: 0,
    };
    let out = r.empire.buy(
        stale,
        true,
        0,
        Purchase::Staff,
        Prices::Free,
        &r.cfg,
        &mut r.wallet,
    );
    assert!(matches!(
        out[0],
        Intent::Status(Notice::NotBought {
            why: Refusal::NotReady,
            ..
        })
    ));
}

#[test]
fn supplies_become_stock_over_game_time_up_to_the_cap() {
    let mut r = tycoon();
    r.buy(0, Purchase::Site);
    r.buy(0, Purchase::Supplies);
    r.go(AWAY);
    // Eight an hour: 7.5 minutes make one pill, carried across counts.
    r.epoch += 7 * 60;
    r.go(AWAY);
    assert_eq!(r.empire.site(0).unwrap().stock, 0);
    r.epoch += 60;
    r.go(AWAY);
    assert_eq!(r.empire.site(0).unwrap().stock, 1);
    // A clock turned back only moves the starting point.
    r.epoch -= DAY;
    r.go(AWAY);
    r.go(AWAY);
    assert_eq!(r.empire.site(0).unwrap().stock, 1);
    r.epoch += 3 * DAY;
    r.go(AWAY);
    let site = *r.empire.site(0).unwrap();
    assert_eq!((site.stock, site.supplies), (40, 0));
}

#[test]
fn a_full_stock_is_raided_after_a_day_unless_there_is_security() {
    let mut r = tycoon();
    for op in [0, 1] {
        r.buy(op, Purchase::Site);
        r.buy(op, Purchase::Supplies);
    }
    r.buy(1, Purchase::Security);
    r.go(AWAY);
    r.epoch += 10 * 3600;
    r.go(AWAY);
    r.epoch += DAY - 60;
    r.go(AWAY);
    assert_eq!(r.empire.site(0).unwrap().stock, 40);
    r.epoch += 60;
    r.go(AWAY);
    assert_eq!(r.empire.site(0).unwrap().stock, 30);
    assert_eq!(r.empire.site(1).unwrap().stock, 60);
    assert!(
        r.notices()
            .contains(&Notice::Raid(Raid { op: 0, lost: 10 }))
    );
}

#[test]
fn a_load_gives_one_bag_and_moves_only_what_the_game_took() {
    let mut r = tycoon();
    r.stock(WESTLINE, 10);
    r.pockets.room = Some(30);
    r.press(op_spot(WESTLINE));
    let item = OPS[WESTLINE].item;
    assert_eq!(r.pockets.log, [Asked::Give, Asked::Add(item, 80)]);
    assert_eq!(r.empire.site(WESTLINE).unwrap().stock, 50);
    assert_eq!(
        r.empire.load(),
        Some(Load {
            op: WESTLINE,
            units: 30
        })
    );
    assert!(r.notices().contains(&Notice::Loaded {
        op: WESTLINE,
        units: 30,
        new_bag: true
    }));
}

#[test]
fn a_stray_bag_is_fetched_and_its_contents_are_not_a_load() {
    let mut r = tycoon();
    r.stock(WESTLINE, 10);
    let mut held = [0; COUNT];
    held[0] = 8;
    r.pockets.stray = Some(held);
    r.press(op_spot(WESTLINE));
    assert_eq!(
        r.pockets.log,
        [Asked::Move, Asked::Add(OPS[WESTLINE].item, 80)]
    );
    assert_eq!(r.empire.site(WESTLINE).unwrap().stock, 0);
    assert_eq!(r.empire.goods()[0], 8);
    assert_eq!(r.empire.goods()[WESTLINE], 80);
}

#[test]
fn a_held_y_from_elsewhere_does_nothing() {
    let mut r = tycoon();
    r.stock(WESTLINE, 10);
    r.go(AWAY);
    r.ms += 100;
    let mut s = r.sight(op_spot(WESTLINE));
    s.pressed = true;
    r.step(s);
    assert!(!r.empire.busy() && r.pockets.log.is_empty());
    let mut car = r.sight(op_spot(WESTLINE));
    car.in_vehicle = true;
    r.step(car);
    assert_eq!(r.line(), None);
}

fn carrying<A: MuutatieAdapter>(r: &mut Rig<A>) {
    r.stock(WESTLINE, 10);
    // Past any line still showing.
    r.ms += 10_000;
    r.press(op_spot(WESTLINE));
    r.notices();
    // Past the line that reports the load.
    r.ms += 10_000;
}

#[test]
fn a_buyer_pays_more_than_the_operation_and_stacks_go_one_by_one() {
    let mut r = tycoon();
    carrying(&mut r);
    r.pockets.stack = Some(30);
    let cash = r.wallet.funds().cash;
    let buyer = BUYERS[PAWN].spot;
    let want = value(WESTLINE, 80, Some(PAWN), &Site::default(), &r.cfg).0 as u32;
    assert!(i64::from(want) > value(WESTLINE, 80, None, &Site::default(), &r.cfg).0);
    r.press(buyer);
    assert_eq!(r.wallet.funds().cash - cash, want);
    assert_eq!(r.pockets.counts[WESTLINE], 0);
    assert_eq!(r.pockets.log.len(), 5);
    assert_eq!(r.empire.load(), None);
    let books = r.empire.books();
    assert_eq!(
        (books.sales, books.earned, books.owed),
        (1, i64::from(want), 0)
    );
}

#[test]
fn a_refused_or_partial_removal_pays_only_what_left_the_bag() {
    let mut r = tycoon();
    carrying(&mut r);
    r.pockets.refuse = true;
    let cash = r.wallet.funds().cash;
    r.press(BUYERS[PAWN].spot);
    assert_eq!(r.wallet.funds().cash, cash);
    assert!(r.notices().contains(&Notice::NotSold));
    assert_eq!(r.empire.load().unwrap().units, 80);
    // A removal that "succeeds" but takes nothing is not repeated.
    r.pockets.refuse = false;
    r.pockets.stack = Some(0);
    r.pockets.log.clear();
    r.ms += 10_000;
    r.press(BUYERS[PAWN].spot);
    assert_eq!(r.pockets.log.len(), 1);
    assert_eq!(r.empire.books().sales, 0);
}

#[test]
fn a_late_answer_cannot_sell_twice() {
    let mut r = tycoon();
    carrying(&mut r);
    r.pockets.pending = true;
    r.press(BUYERS[PAWN].spot);
    r.ms += 60_000;
    let mut s = r.sight(BUYERS[PAWN].spot);
    s.pressed = true;
    r.step(s);
    r.step(s);
    assert_eq!(r.pockets.log.len(), 3, "give, add, one remove");
    let said = r.notices();
    assert_eq!(
        said.iter().filter(|n| **n == Notice::Unconfirmed).count(),
        1
    );
    r.pockets.pending = false;
    let cash = r.wallet.funds().cash;
    r.go(BUYERS[PAWN].spot);
    r.go(BUYERS[PAWN].spot);
    assert!(r.wallet.funds().cash > cash);
    assert_eq!(r.empire.books().sales, 1);
}

#[test]
fn a_full_account_leaves_the_money_owed_and_paid_in_later() {
    let mut r = rig(funded(100_000_000, LIMIT - 1_000));
    r.business();
    carrying(&mut r);
    r.press(BUYERS[PAWN].spot);
    let books = r.empire.books();
    assert_eq!(books.owed, books.earned - 1_000);
    assert_eq!(
        r.empire.collect_owed(at(r.ms), true, &mut r.wallet),
        Some(Intent::Status(Notice::OwedNotPaid { why: Money::Full }))
    );
    assert_eq!(r.empire.books().owed, books.owed);
    // Room again: a purchase spends from BuckMe.
    r.wallet.withdraw(2_000_000).unwrap();
    let Some(Intent::Status(Notice::OwedPaid { paid, left })) =
        r.empire.collect_owed(at(r.ms), true, &mut r.wallet)
    else {
        panic!()
    };
    assert_eq!((i64::from(paid), left), (books.owed, 0));
    assert_eq!(r.empire.collect_owed(at(r.ms), true, &mut r.wallet), None);
}

struct Lossy(Snapshot);
impl MuutatieAdapter for Lossy {
    fn read(&mut self) -> Result<Snapshot, Money> {
        Ok(self.0)
    }
    fn compare_write(&mut self, _: Snapshot, target: Funds) -> Result<Snapshot, WriteError> {
        // Debits work; a deposit goes unanswered.
        if target.cash > self.0.funds.cash {
            return Err(WriteError::Uncertain);
        }
        self.0.funds = target;
        Ok(self.0)
    }
}

#[test]
fn an_unconfirmed_deposit_is_never_paid_again() {
    let session = Session {
        profile: 77,
        generation: 0,
    };
    let funds = Funds {
        cash: 10_000_000,
        buckme: 0,
    };
    let mut r = rig(Wallet::connect(session, Lossy(Snapshot { session, funds })).unwrap());
    r.business();
    r.stock(WESTLINE, 10);
    r.press(op_spot(WESTLINE));
    r.ms += 10_000;
    r.press(BUYERS[PAWN].spot);
    let books = r.empire.books();
    assert_eq!((books.owed, books.unconfirmed), (0, books.earned));
    assert!(books.earned > 0);
    assert_eq!(r.empire.collect_owed(at(r.ms), true, &mut r.wallet), None);
    let lines = r.empire.save_lines();
    r.empire.restore(OWNER, &lines);
    assert_eq!(r.empire.books(), books);
    // The wallet is now frozen: a later sale is never dispatched, so it is owed.
    r.ms += 10_000;
    carrying(&mut r);
    r.press(BUYERS[PAWN].spot);
    let after = r.empire.books();
    assert_eq!(after.unconfirmed, books.unconfirmed);
    assert_eq!(after.owed, after.earned - books.earned);
    assert!(after.owed > 0);
    assert_eq!(
        r.empire.collect_owed(at(r.ms), true, &mut r.wallet),
        Some(Intent::Status(Notice::OwedNotPaid {
            why: Money::Uncertain
        }))
    );
    assert_eq!(r.empire.books(), after);
}

#[test]
fn death_and_arrest_take_the_carried_stock_but_not_the_site() {
    for dead in [true, false] {
        let mut r = tycoon();
        carrying(&mut r);
        r.pockets.counts[0] = 5;
        r.go(AWAY);
        let mut s = r.sight(AWAY);
        r.ms += 1_000;
        s.frame = at(r.ms);
        (s.dead, s.arrested) = (dead, !dead);
        r.step(s);
        // Still carried until it is over: respawn plus 3 s, or 15 s after an arrest.
        r.go(BUYERS[PAWN].spot);
        assert_eq!(r.line(), None);
        assert_eq!(r.pockets.counts[WESTLINE], 80);
        for _ in 0..20 {
            r.go(AWAY);
        }
        assert_eq!(r.pockets.counts, [0; COUNT]);
        assert_eq!(r.empire.load(), None);
        assert!(r.notices().contains(&Notice::Lost { units: 85, dead }));
        assert!(r.empire.site(WESTLINE).unwrap().owned);
        assert_eq!(r.empire.books().sales, 0);
    }
}

#[test]
fn stock_the_game_already_took_is_reported_lost() {
    let mut r = tycoon();
    carrying(&mut r);
    r.go(AWAY);
    r.ms += 1_000;
    let mut s = r.sight(AWAY);
    s.dead = true;
    r.step(s);
    r.pockets.counts = [0; COUNT];
    for _ in 0..5 {
        r.go(AWAY);
    }
    assert!(r.notices().contains(&Notice::Lost {
        units: 80,
        dead: true
    }));
}

#[test]
fn pickups_from_a_pile_leave_the_stock() {
    let mut r = tycoon();
    r.stock(0, 10);
    r.go(op_spot(0));
    assert_eq!(r.line(), Some(Line::TakeBag { op: 0 }));
    r.press(op_spot(0));
    assert_eq!(r.pockets.log, [Asked::Give]);
    r.ms += 10_000;
    r.go(op_spot(0));
    assert_eq!(r.line(), Some(Line::PickUp { op: 0 }));
    r.go(pile_spot(0));
    assert_eq!(r.line(), None);
    r.pockets.counts[0] = 3;
    r.go(pile_spot(0));
    assert_eq!(r.empire.site(0).unwrap().stock, 37);
    // A rise far from the pile came from somewhere else.
    r.go(AWAY);
    r.pockets.counts[0] = 9;
    r.go(pile_spot(0));
    assert_eq!(r.empire.site(0).unwrap().stock, 37);
    assert!(r.seen.contains(&Intent::Pile {
        op: 0,
        units: 37,
        pickup: true
    }));
}

#[test]
fn state_round_trips_and_the_bag_is_brought_back_after_a_load() {
    let mut r = tycoon();
    carrying(&mut r);
    r.buy(WESTLINE, Purchase::Upgrade(1));
    r.buy(WESTLINE, Purchase::Equipment);
    let lines = r.empire.save_lines();
    let mut other = Empire::new(OWNER);
    other.restore(OWNER, &lines);
    assert_eq!(other.save_lines(), lines);
    assert_eq!(other.site(WESTLINE), r.empire.site(WESTLINE));
    assert_eq!(other.load(), r.empire.load());
    // The game moves the bag off the player at the load: it is moved back, once.
    r.empire.restore(OWNER, &lines);
    r.pockets.stray = Some(r.pockets.counts);
    r.pockets.bag = false;
    r.pockets.log.clear();
    for _ in 0..4 {
        r.go(AWAY);
    }
    assert_eq!(r.pockets.log, [Asked::Move]);
    assert_eq!(r.empire.load().unwrap().units, 80);
    // An older save: nothing carried over.
    r.empire.restore(OWNER, &[]);
    assert!(!r.empire.site(WESTLINE).unwrap().owned);
    assert!(r.empire.save_lines().is_empty());
    r.empire.restore(
        OWNER,
        &[
            "e op 0 owned 1".into(),
            "e op 8 owned 1".into(),
            "e load op 9 units 4".into(),
            "u o 7 7".into(),
            "e stats owed -5".into(),
        ],
    );
    assert!(r.empire.save_lines().is_empty());
}

#[test]
fn a_sale_can_bring_a_wanted_level() {
    let mut r = tycoon();
    r.cfg.parse("heat_chance_percent=100", &mut |_| {});
    carrying(&mut r);
    r.press(op_spot(WESTLINE));
    assert!(!r.seen.iter().any(|i| matches!(i, Intent::RaiseWanted(_))));
    carrying(&mut r);
    r.press(BUYERS[PAWN].spot);
    assert!(r.seen.contains(&Intent::RaiseWanted(1)));
}

#[test]
fn another_save_or_a_load_screen_does_nothing() {
    let mut r = tycoon();
    r.stock(WESTLINE, 10);
    r.go(op_spot(WESTLINE));
    let mut other = r.sight(op_spot(WESTLINE));
    other.frame.owner.generation = 2;
    other.pressed = true;
    r.step(other);
    assert_eq!(r.out, [Intent::Offer(None)]);
    let mut loading = r.sight(op_spot(WESTLINE));
    (loading.ready, loading.pressed) = (false, true);
    r.step(loading);
    assert_eq!(r.out, [Intent::Offer(None)]);
    assert!(r.pockets.log.is_empty());
}

#[test]
fn a_bag_moved_seconds_after_the_load_is_still_brought_back_within_twenty() {
    for (wait, fetched) in [(8, true), (25, false)] {
        let mut r = tycoon();
        carrying(&mut r);
        let lines = r.empire.save_lines();
        r.empire.restore(OWNER, &lines);
        r.pockets.log.clear();
        // Carried at first; the game moves the bag later.
        for _ in 0..wait {
            r.go(AWAY);
        }
        r.pockets.stray = Some(r.pockets.counts);
        r.pockets.bag = false;
        for _ in 0..3 {
            r.go(AWAY);
        }
        assert_eq!(r.pockets.log == [Asked::Move], fetched, "{wait} s");
        assert_eq!(r.empire.load().is_some(), fetched);
    }
}

/// v7 `island_sale_prices_all_seven_sites_once_and_leaves_the_bag_alone`: the island order
/// (slice 9) takes 80 % of every owned site's stock, counts once and leaves the bag alone.
#[test]
fn v7_island_order_prices_every_site_once_and_refuses_in_v7_order() {
    let mut r = tycoon();
    let full = |stock: u32| Site {
        owned: true,
        stock,
        supplies: 7,
        progress: 350,
        equipment: true,
        staff: true,
        security: true,
        full_since: 100,
        ..Site::default()
    };
    let prices = [400, 960, 2_720, 4_000, 6_384, 11_200, 16_000];
    for (i, &p) in prices.iter().enumerate() {
        assert_eq!(island_price(i, &full(i as u32 + 2), &r.cfg), p);
    }
    assert_eq!(
        island_price(
            1,
            &Site {
                stock: 2,
                ..Site::default()
            },
            &r.cfg
        ),
        0
    );
    let premium = Site {
        upgrades: PREMIUM,
        ..full(2)
    };
    assert_eq!(island_price(0, &premium, &r.cfg), 440);

    for op in 0..COUNT {
        r.buy(op, Purchase::Site);
        r.buy(op, Purchase::Supplies);
    }
    r.go(AWAY);
    r.epoch += 3 * 3600;
    r.go(AWAY);
    let amounts = r.empire.island_prices(&r.cfg);
    assert!(amounts.iter().all(|&n| n > 0), "{amounts:?}");
    assert_eq!(r.empire.island_quote(&r.cfg), amounts.iter().sum::<i64>());
    let bag_before = r.empire.goods();
    let (got, total) = r
        .empire
        .sell_for_island(at(r.ms), true, &r.cfg, 200, false)
        .unwrap();
    assert_eq!((got, total), (amounts, amounts.iter().sum::<i64>()));
    for op in 0..COUNT {
        let s = r.empire.site(op).unwrap();
        assert!(s.owned && s.stock == 0 && s.full_since == 0);
    }
    let b = r.empire.books();
    assert_eq!((b.earned, b.sales), (total, 1));
    assert_eq!(r.empire.goods(), bag_before);
    assert_eq!(r.empire.load(), None);

    // v7's refusals, in its order: a courier out, nothing left to sell.
    assert_eq!(
        r.empire.sell_for_island(at(r.ms), true, &r.cfg, 0, true),
        Err(IslandRefusal::Waiting)
    );
    assert_eq!(
        r.empire.sell_for_island(at(r.ms), true, &r.cfg, 0, false),
        Err(IslandRefusal::NoStock)
    );
    // Another save or a load screen never sells.
    let mut other = at(r.ms);
    other.owner.generation += 1;
    assert_eq!(
        r.empire.sell_for_island(other, true, &r.cfg, 0, false),
        Err(IslandRefusal::Unavailable)
    );
    assert_eq!(
        r.empire.sell_for_island(at(r.ms), false, &r.cfg, 0, false),
        Err(IslandRefusal::Unavailable)
    );

    // v7 sells with a load in the bag: only the sites' stock goes, the bag is left alone.
    r.stock(WESTLINE, 1);
    r.pockets.bag = true;
    r.press(op_spot(WESTLINE));
    let load = r.empire.load();
    assert!(load.is_some());
    r.stock(0, 1);
    let amounts = r.empire.island_prices(&r.cfg);
    let bag_before = r.empire.goods();
    let (got, _) = r
        .empire
        .sell_for_island(at(r.ms), true, &r.cfg, 0, false)
        .unwrap();
    assert_eq!(got, amounts);
    assert_eq!((r.empire.load(), r.empire.goods()), (load, bag_before));
    r.stock(WESTLINE, 1);
    // He sells the bag back at the operation once its "loaded" line has gone, then stands
    // at a pickup site's pile with the empty bag: the game can still complete a pickup
    // between two pile checks.
    for _ in 0..7 {
        r.go(op_spot(WESTLINE));
    }
    r.press(op_spot(WESTLINE));
    assert!(r.empire.load().is_none());
    r.stock(0, 1);
    r.go(pile_spot(0));
    let stock = r.empire.site(0).unwrap().stock;
    assert!(stock > 0);
    assert_eq!(
        r.empire.sell_for_island(at(r.ms), true, &r.cfg, 0, false),
        Err(IslandRefusal::AtPile)
    );
    // v7 checks the safe last: at the pile the pile is refused first.
    assert_eq!(
        r.empire
            .sell_for_island(at(r.ms), true, &r.cfg, i64::MAX, false),
        Err(IslandRefusal::AtPile)
    );
    r.go(AWAY);
    // The safe cannot hold it all.
    assert_eq!(
        r.empire
            .sell_for_island(at(r.ms), true, &r.cfg, i64::MAX, false),
        Err(IslandRefusal::SafeFull)
    );
    let amounts = r.empire.island_prices(&r.cfg);
    assert_eq!(amounts[0], (i64::from(stock) * 250 * 4 + 2) / 5);
    let west = r.empire.site(WESTLINE).unwrap().stock;
    assert_eq!(amounts[WESTLINE], (i64::from(west) * 2000 * 4 + 2) / 5);
    let before = r.empire.books();
    let total: i64 = amounts.iter().sum();
    assert_eq!(
        r.empire.sell_for_island(at(r.ms), true, &r.cfg, 200, false),
        Ok((amounts, total))
    );
    #[allow(clippy::needless_range_loop)] // `op` names the site as well as its price.
    for op in 0..COUNT {
        let s = r.empire.site(op).unwrap();
        assert_eq!(s.stock, if amounts[op] > 0 { 0 } else { s.stock });
    }
    assert_eq!(r.empire.site(0).unwrap().stock, 0);
    assert_eq!(r.empire.site(WESTLINE).unwrap().stock, 0);
    let b = r.empire.books();
    // The sale back at the operation counted too; the island order counts once more.
    assert_eq!(
        (b.earned, b.sales),
        (before.earned + total, before.sales + 1)
    );
    assert_eq!(b.sales, 4);
}
