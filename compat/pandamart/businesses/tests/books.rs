//! Deeds, tiers, pauses, missions, backwards loads, caps and partial settlement, replayed
//! against the wallet's test ledger.
use pandamart_businesses::*;
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{
    Error as Money, Funds, LIMIT, MuutatieAdapter, Prices, Session, Snapshot, Wallet, WriteError,
};

const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};
const DAY: i64 = 86_400;
const T0: i64 = 100 * DAY;
const AWAY: Point = [0.0, 0.0, 0.0];

fn at(ms: u64) -> Frame {
    Frame { owner: OWNER, ms }
}
fn door(i: usize) -> Point {
    let s = STORES[i].spot;
    [s[0], s[1], s[2]]
}
fn sight(ms: u64, epoch: i64, pos: Point) -> Sight {
    Sight {
        frame: at(ms),
        epoch,
        pos,
        in_vehicle: false,
        in_world: true,
        ready: true,
        mission: false,
        cutscene: false,
        pressed: false,
    }
}
fn wallet(cash: u32, buckme: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme }).unwrap()
}
fn line(out: &[Intent]) -> Option<Line> {
    out.iter().rev().find_map(|i| match i {
        Intent::Offer(l) => Some(l.map(|x| x.1)),
        _ => None,
    })?
}
fn paid(out: &[Intent]) -> Option<u32> {
    out.iter().find_map(|i| match i {
        Intent::Status(Notice::Paid { amount }) => Some(*amount),
        _ => None,
    })
}

struct Rig<A: MuutatieAdapter = pandamart_wallet::TestFunds> {
    books: Books,
    wallet: Wallet<A>,
    catalog: &'static Catalog<'static>,
    out: Vec<Intent>,
}

fn rig<A: MuutatieAdapter>(wallet: Wallet<A>) -> Rig<A> {
    Rig {
        books: Books::new(OWNER),
        wallet,
        catalog: Box::leak(Box::new(Catalog::bundled())),
        out: Vec::new(),
    }
}

impl<A: MuutatieAdapter> Rig<A> {
    fn buy(&mut self, key: u32, epoch: i64) -> Notice {
        let cfg = Config::new(self.catalog);
        let [first, _] = self.books.buy(
            at(0),
            true,
            key,
            epoch,
            Prices::Free,
            &cfg,
            &mut self.wallet,
        );
        let Intent::Status(n) = first else {
            panic!("{first:?}")
        };
        n
    }
    fn up(&mut self, store: usize, upgrade: usize) -> Notice {
        let cfg = Config::new(self.catalog);
        let [first, _] = self.books.upgrade(
            at(0),
            true,
            STORES.get(store).map_or(COMPANY_KEY, |s| s.key),
            upgrade,
            Prices::Free,
            &cfg,
            &mut self.wallet,
        );
        let Intent::Status(n) = first else {
            panic!("{first:?}")
        };
        n
    }
    fn tick(&mut self, s: Sight) -> &[Intent] {
        let cfg = Config::new(self.catalog);
        self.books.tick(&s, &cfg, &mut self.wallet, &mut self.out);
        &self.out
    }
}

#[test]
fn figures_match_the_v7_design_table_and_tiers_need_their_order() {
    let table: [(&str, u64, u64, u64); 14] = [
        ("Bump & Grind Coffee", 900, 1125, 1350),
        ("RON Car Wash - Salton", 1800, 2250, 2700),
        ("Riverbank Waterside Bar", 3600, 4500, 5400),
        ("The Rusty Anchor", 6500, 8125, 9750),
        ("Vice Auto Customs", 11000, 13750, 16500),
        ("The Vault", 16500, 20625, 24750),
        ("Delights Cabaret", 19800, 24750, 29700),
        ("Dynamix Fitness", 7800, 9750, 11700),
        ("247 - Bayside", 2400, 3000, 3600),
        ("Electric Boulevard", 5600, 7000, 8400),
        ("Empowered Electronics", 5200, 6500, 7800),
        ("Liquor Store", 2800, 3500, 4200),
        ("Peewees - Belville", 4200, 5250, 6300),
        ("Salon Belle", 1600, 2000, 2400),
    ];
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut r = rig(wallet(0, 1));
    for (i, (name, base, one, two)) in table.into_iter().enumerate() {
        let s = &STORES[i];
        assert_eq!(s.name, name);
        assert!(matches!(
            r.up(i, 0),
            Notice::NotBought {
                why: Refusal::BuyFirst,
                ..
            }
        ));
        assert!(matches!(r.buy(s.key, T0), Notice::Bought { .. }));
        let key = setting(s.price);
        assert_eq!(r.wallet.business_terms(&cfg, key), Ok((base, 2)));
        assert!(matches!(
            r.up(i, 1),
            Notice::NotBought {
                why: Refusal::NeedsTier1,
                ..
            }
        ));
        for (u, rate, days) in [(0, one, 2), (1, two, 2), (2, two, 4)] {
            assert!(matches!(r.up(i, u), Notice::Upgraded { .. }));
            assert_eq!(r.wallet.business_terms(&cfg, key), Ok((rate, days)));
            assert!(matches!(
                r.up(i, u),
                Notice::NotBought {
                    why: Refusal::Installed,
                    ..
                }
            ));
        }
    }
    assert!(matches!(
        r.buy(STORES[0].key, T0),
        Notice::NotBought {
            why: Refusal::Owned,
            ..
        }
    ));
    assert!(matches!(
        r.buy(1, T0),
        Notice::NotBought {
            why: Refusal::Unknown,
            ..
        }
    ));
}

#[test]
fn refused_purchases_leave_the_deed_absent() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut w = wallet(100, 0);
    let mut books = Books::new(OWNER);
    let key = STORES[0].key;
    let old = Frame {
        owner: Owner {
            generation: 0,
            ..OWNER
        },
        ms: 0,
    };
    for (frame, ready, why) in [
        (old, true, Refusal::NotReady),
        (at(0), false, Refusal::NotReady),
        (at(0), true, Refusal::Payment(Money::Short(24_900))),
    ] {
        let out = books.buy(frame, ready, key, T0, Prices::Normal, &cfg, &mut w);
        assert_eq!(
            out[0],
            Intent::Status(Notice::NotBought { account: 0, why })
        );
        assert!(!owns_any(&w));
    }
}

#[test]
fn a_day_is_paid_once_and_a_clock_rewind_pays_nothing() {
    let mut r = rig(wallet(0, 1));
    r.buy(STORES[0].key, T0);
    assert_eq!(paid(r.tick(sight(0, T0 + DAY - 1, AWAY))), None);
    assert_eq!(paid(r.tick(sight(100, T0 + DAY, AWAY))), Some(900));
    for (ms, epoch) in [(200, T0 + DAY), (300, T0), (400, T0 + 2 * DAY - 1)] {
        assert_eq!(paid(r.tick(sight(ms, epoch, AWAY))), None);
    }
    assert_eq!(paid(r.tick(sight(500, T0 + 2 * DAY, AWAY))), Some(900));
    // Two days of a long absence, never the whole gap.
    assert_eq!(paid(r.tick(sight(600, T0 + 30 * DAY, AWAY))), Some(1800));
    assert_eq!(r.wallet.funds().buckme, 3601);
}

#[test]
fn the_pause_menu_missions_and_cutscenes_hold_the_payout() {
    let mut r = rig(wallet(0, 1));
    r.buy(STORES[0].key, T0);
    let due = T0 + DAY;
    r.tick(sight(0, due - 1, AWAY));
    // The clock stands: nothing is paid or offered, however long.
    let mut paused = sight(2_000, due - 1, door(0));
    assert_eq!(r.tick(paused), [Intent::Offer(None)]);
    paused.frame = at(60_000);
    assert_eq!(r.tick(paused), [Intent::Offer(None)]);
    // A mission holds for five minutes of real time after its objective goes.
    let mut mission = sight(61_000, due, AWAY);
    mission.mission = true;
    assert_eq!(paid(r.tick(mission)), None);
    for ms in [91_000, 200_000, 360_999] {
        assert_eq!(paid(r.tick(sight(ms, due + ms as i64, AWAY))), None);
    }
    assert_eq!(paid(r.tick(sight(361_000, due + 9, AWAY))), Some(900));
    // A cutscene alone holds for three seconds.
    let mut cut = sight(400_000, due + DAY, AWAY);
    cut.cutscene = true;
    assert_eq!(paid(r.tick(cut)), None);
    assert_eq!(paid(r.tick(sight(402_999, due + DAY + 1, AWAY))), None);
    assert_eq!(paid(r.tick(sight(403_000, due + DAY + 2, AWAY))), Some(900));
}

#[test]
fn a_load_screen_unreadable_clock_or_other_save_changes_nothing() {
    let mut r = rig(wallet(0, 1));
    r.buy(STORES[0].key, T0);
    let mut s = sight(0, T0 + DAY, door(0));
    s.in_world = false;
    assert_eq!(r.tick(s), [Intent::Offer(None)]);
    assert_eq!(r.tick(sight(1, 0, door(0))), [Intent::Offer(None)]);
    let mut other = sight(2, T0 + DAY, door(0));
    other.frame.owner.generation = 2;
    assert_eq!(r.tick(other), [Intent::Offer(None)]);
    let mut unready = sight(3, T0 + DAY, door(0));
    unready.ready = false;
    assert_eq!(r.tick(unready), [Intent::Offer(None)]);
    assert_eq!(r.wallet.funds().buckme, 1);
}

#[test]
fn a_deed_without_a_clock_starts_at_the_first_readable_tick() {
    let mut r = rig(wallet(0, 1));
    r.buy(STORES[0].key, 0);
    assert_eq!(paid(r.tick(sight(0, T0, AWAY))), None);
    assert_eq!(paid(r.tick(sight(1, T0 + DAY, AWAY))), Some(900));
}

#[test]
fn storefront_lines_quote_then_collect_exactly_that() {
    let mut r = rig(wallet(0, 0));
    let store = 0;
    let half = T0 + DAY / 2;
    assert!(matches!(
        line(r.tick(sight(0, T0, door(store)))),
        Some(Line::ForSale {
            store: 0,
            price: 25_000
        })
    ));
    r.buy(STORES[store].key, T0);
    assert_eq!(
        line(r.tick(sight(1, T0, door(store)))),
        Some(Line::Empty {
            store,
            per_day: 900
        })
    );
    // A press without a quoted amount, in a car or after walking off collects nothing.
    let mut s = sight(2, half, door(store));
    s.pressed = true;
    assert_eq!(line(r.tick(s)), Some(Line::Collect { store, amount: 450 }));
    let mut car = sight(3, half, door(store));
    (car.in_vehicle, car.pressed) = (true, true);
    assert_eq!(line(r.tick(car)), None);
    r.tick(sight(4, half, AWAY));
    s.frame = at(5);
    assert_eq!(line(r.tick(s)), Some(Line::Collect { store, amount: 450 }));
    assert_eq!(r.wallet.funds().cash, 0);
    s.frame = at(6);
    s.epoch = half + 60;
    let got = Line::Collected {
        store,
        amount: 450,
        left: 0,
    };
    assert_eq!(line(r.tick(s)), Some(got));
    // The result line stays; a second press takes nothing.
    s.frame = at(7);
    assert_eq!(line(r.tick(s)), Some(got));
    assert_eq!(r.wallet.funds().cash, 450);
    assert!(matches!(
        line(r.tick(sight(5_006, half + 61, door(store)))),
        Some(Line::Empty { .. }) | Some(Line::Collect { amount: 0..=1, .. })
    ));
}

#[test]
fn a_full_bank_keeps_the_arrears_for_later() {
    let mut r = rig(wallet(0, LIMIT - 1000));
    r.buy(STORES[1].key, T0);
    assert_eq!(paid(r.tick(sight(0, T0 + DAY, AWAY))), Some(1000));
    let cfg = Config::new(r.catalog);
    let name = setting(STORES[1].price);
    assert_eq!(
        r.wallet.takings(&cfg, name, (T0 + DAY) as u64).unwrap().due,
        800
    );
    // The retry waits a minute, then meets a full account and keeps the arrears.
    assert_eq!(paid(r.tick(sight(59_999, T0 + DAY + 1, AWAY))), None);
    assert_eq!(paid(r.tick(sight(60_000, T0 + DAY + 2, AWAY))), None);
    r.tick(sight(60_001, T0 + DAY + 3, door(1)));
    let mut s = sight(60_002, T0 + DAY + 4, door(1));
    s.pressed = true;
    assert_eq!(
        line(r.tick(s)),
        Some(Line::NotCollected {
            store: 1,
            why: Money::Full
        })
    );
    assert_eq!(r.wallet.funds().buckme, LIMIT);
}

struct Flaky(Snapshot, WriteError);
impl MuutatieAdapter for Flaky {
    fn read(&mut self) -> Result<Snapshot, Money> {
        Ok(self.0)
    }
    fn compare_write(&mut self, _: Snapshot, target: Funds) -> Result<Snapshot, WriteError> {
        // Deeds are free here, so every write is a payout.
        let _ = target;
        Err(self.1)
    }
}

fn flaky(error: WriteError) -> Rig<Flaky> {
    flaky_with(error, 1)
}

fn flaky_with(error: WriteError, buckme: u32) -> Rig<Flaky> {
    let session = Session {
        profile: 77,
        generation: 0,
    };
    let funds = Funds { cash: 0, buckme };
    let adapter = Flaky(Snapshot { session, funds }, error);
    rig(Wallet::connect(session, adapter).unwrap())
}

#[test]
fn a_refused_deposit_retries_and_an_unconfirmed_one_is_quarantined() {
    let mut r = flaky(WriteError::Refused);
    r.buy(STORES[0].key, T0);
    r.tick(sight(0, T0 + DAY, AWAY));
    assert!(!r.books.held());
    let cfg = Config::new(r.catalog);
    let name = setting(STORES[0].price);
    assert_eq!(
        r.wallet.takings(&cfg, name, (T0 + DAY) as u64).unwrap().due,
        900
    );

    let mut r = flaky(WriteError::Uncertain);
    r.buy(STORES[0].key, T0);
    r.tick(sight(0, T0 + DAY, AWAY));
    assert!(r.books.held());
    assert_eq!(
        line(r.tick(sight(100_000, T0 + DAY + 1, door(0)))),
        Some(Line::Paused)
    );
    let saved = r.books.save_lines();
    assert_eq!(saved, [HELD_LINE]);
    r.books.restore(OWNER, &saved);
    assert!(r.books.held());
    r.books.restore(OWNER, &[]);
    assert!(!r.books.held());
}

#[test]
fn the_company_pays_a_dividend_without_a_marker_or_a_door() {
    let mut r = rig(wallet(0, 1));
    r.buy(COMPANY_KEY, T0);
    assert!(owns_any(&r.wallet));
    assert_eq!(markers(&r.wallet).count(), STORES.len());
    assert!(markers(&r.wallet).all(|m| !m.owned));
    assert_eq!(paid(r.tick(sight(0, T0 + DAY, AWAY))), Some(2_500_000));
    assert!(matches!(
        r.up(COMPANY, 0),
        Notice::NotBought {
            why: Refusal::Unknown,
            ..
        }
    ));
}

#[test]
fn markers_and_partnership_doors() {
    // business.rs: the cabaret's marker is its entrance, not the bar inside.
    let w = wallet(0, 0);
    let cabaret = markers(&w).nth(6).unwrap();
    assert_eq!(cabaret.at, [-6361.54, 3588.88, 8.0]);
    // The seven partnerships collect on the pavement, clear of the doorway.
    let doors = [
        [-366.53f32, 1509.74, 3.44],
        [-431.42, 1628.94, 3.93],
        [-377.42, 1560.55, 3.28],
        [-1311.45, 2896.51, 11.52],
        [-1298.05, -400.55, 3.61],
        [-1388.30, 2872.56, 11.40],
        [-1305.61, 814.14, 6.62],
    ];
    for (i, d) in doors.into_iter().enumerate() {
        let s = &STORES[7 + i];
        assert!(s.partnership);
        assert!(((d[0] - s.spot[0]).powi(2) + (d[1] - s.spot[1]).powi(2)).sqrt() > RADIUS + 2.0);
    }
    assert!(STORES[..7].iter().all(|s| !s.partnership));
}

#[test]
fn keys_are_the_title_hashes_v7_logs() {
    assert_eq!(STORES[7].key, 0x9bfe_bfda);
    assert_eq!(STORES[13].key, 0x6387_3468);
}

#[test]
fn a_wallet_frozen_by_a_purchase_pauses_without_quarantining_deposits() {
    let mut r = flaky_with(WriteError::Uncertain, 10);
    r.buy(STORES[0].key, T0);
    let cfg = Config::new(r.catalog);
    let out = r.books.buy(
        at(0),
        true,
        STORES[1].key,
        T0,
        Prices::Normal,
        &cfg,
        &mut r.wallet,
    );
    assert!(matches!(out[0], Intent::Status(Notice::NotBought { .. })));
    assert!(
        !r.wallet.frozen(),
        "a shortfall is known and freezes nothing"
    );
    assert!(r.wallet.withdraw(1).is_err() && r.wallet.frozen());
    assert_eq!(paid(r.tick(sight(0, T0 + DAY, AWAY))), None);
    assert_eq!(
        line(r.tick(sight(1, T0 + DAY + 1, door(0)))),
        Some(Line::Paused)
    );
    assert!(!r.books.held() && r.books.save_lines().is_empty());
}
