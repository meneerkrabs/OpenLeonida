//! The main home's cash stash (shopstash.rs): choosing the home, the stepping line, transfers
//! through the wallet, refusals, save lines and the pile of props.
mod common;
use common::*;
use pandamart_homes::pile;
use pandamart_homes::stash::*;
use pandamart_homes::way::*;
use pandamart_homes::{Intent, Line, Notice, Source, Status};
use pandamart_wallet::Wallet;

fn spot() -> [f32; 3] {
    spot_of(TRAILER).unwrap().at
}

fn step(
    s: &mut Stash,
    w: &mut Wallet,
    now: u64,
    pressed: bool,
    inside: Option<u32>,
) -> Option<Line> {
    let mut out = Vec::new();
    s.tick(
        now,
        &Sight {
            pos: spot(),
            inside,
            pressed,
            table: None,
        },
        w,
        &mut out,
    );
    assert_eq!(out.len(), 1);
    last_offer(&out, Source::Stash).flatten().map(|l| l.1)
}

fn home() -> Stash {
    let mut s = Stash::default();
    s.set_main_home(TRAILER);
    s
}

#[test]
fn only_an_owned_mod_home_becomes_the_main_home() {
    let mut s = Stash::default();
    let i = way_of(TRAILER).unwrap();
    assert_eq!(s.ask(Stash::row(i), &|_| false), Status::BuyFirst(i));
    assert_eq!(s.main_home(), None);
    assert_eq!(
        s.ask(Stash::row(i), &|_| true),
        Status::MainHome { way: i, amount: 0 }
    );
    assert_eq!(s.ask(Stash::row(i), &|_| true), Status::AlreadyMain(i));
    assert_eq!(s.ask(0x1234, &|_| true), Status::NotYourHome);
    assert_eq!(s.set_main_home(7), Status::NotYourHome);
    let (live, hidden) = s.live(&|k| k == TRAILER);
    assert_eq!(live, vec![(Stash::row(i), true)]);
    assert!(!hidden.is_empty() && !hidden.contains(&Stash::row(i)));
}

#[test]
fn the_line_steps_every_two_and_a_half_seconds() {
    let mut s = home();
    s.add(50_000);
    let mut w = funded(0);
    let want = [
        (true, 10_000),
        (true, 100_000),
        (true, 1_000_000),
        (false, 10_000),
        (true, 10_000),
    ];
    for (k, (stash, amount)) in want.into_iter().enumerate() {
        let line = step(
            &mut s,
            &mut w,
            1_000 + k as u64 * STASH_STEP_MS,
            false,
            Some(TRAILER),
        );
        assert_eq!(line, Some(Line::Stash { stash, amount }));
    }
    // A rest under the smallest step can be taken whole.
    let mut rest = home();
    rest.add(1_234);
    step(&mut rest, &mut w, 0, false, Some(TRAILER));
    let line = step(&mut rest, &mut w, 3 * STASH_STEP_MS, false, Some(TRAILER));
    assert_eq!(
        line,
        Some(Line::Stash {
            stash: false,
            amount: 1_234
        })
    );
    // Elsewhere, or with another main home: no line.
    assert_eq!(step(&mut s, &mut w, 90_000, false, None), None);
    assert_eq!(step(&mut s, &mut w, 90_100, false, Some(BAYSIDE)), None);
}

#[test]
fn a_hold_stashes_what_was_shown_when_it_began() {
    let mut s = home();
    let mut w = funded(500_000);
    step(&mut s, &mut w, 0, false, Some(TRAILER));
    step(&mut s, &mut w, 2_400, false, Some(TRAILER));
    // The line has just stepped to $100,000; the hold began while $10,000 showed.
    step(&mut s, &mut w, 2_600, true, Some(TRAILER));
    assert_eq!(s.amount(), 10_000);
    assert_eq!(w.funds().cash, 490_000);
    let line = step(&mut s, &mut w, 2_700, false, Some(TRAILER));
    assert_eq!(
        line,
        Some(Line::Notice(Notice::Stashed {
            moved: 10_000,
            amount: 10_000
        }))
    );
}

#[test]
fn money_the_accounts_refuse_stays_where_it_was() {
    let mut s = home();
    let mut w = funded(500);
    step(&mut s, &mut w, 0, false, Some(TRAILER));
    step(&mut s, &mut w, 100, true, Some(TRAILER));
    assert_eq!((s.amount(), w.funds().cash), (0, 500));
    let line = step(&mut s, &mut w, 200, false, Some(TRAILER));
    assert_eq!(
        line,
        Some(Line::Notice(Notice::Stashed {
            moved: 0,
            amount: 0
        }))
    );
}

#[test]
fn a_take_pays_into_buckme_and_a_press_on_arrival_is_dropped() {
    let mut s = home();
    s.add(10_000);
    // BuckMe must be active for an income (the wallet's rule).
    let mut w = funded_with(0, 1);
    // Arriving with a queued press takes nothing.
    step(&mut s, &mut w, 0, true, Some(TRAILER));
    assert_eq!(s.amount(), 10_000);
    step(&mut s, &mut w, 3 * STASH_STEP_MS, false, Some(TRAILER));
    step(&mut s, &mut w, 3 * STASH_STEP_MS + 800, true, Some(TRAILER));
    assert_eq!(s.amount(), 0);
    assert_eq!(w.funds().buckme, 10_001);
    let mut amount = 100;
    assert_eq!(settle(&mut amount, false, 40), 40);
    assert_eq!(amount, 60);
    assert_eq!(settle(&mut amount, true, -5), 0);
}

#[test]
fn the_stash_survives_a_save_and_a_load_clears_the_rest() {
    let mut s = home();
    assert_eq!(Stash::default().save_lines().len(), 0);
    s.add(123_456);
    s.add(-4);
    let saved = s.save_lines();
    let mut t = Stash::default();
    t.restore(&saved);
    assert_eq!((t.amount(), t.main_home()), (123_456, Some(TRAILER)));
    t.restore(&lines("x 1\ns amount nope"));
    assert_eq!((t.amount(), t.main_home()), (0, None));
}

fn size(name: &'static str) -> pile::Size {
    pile::fallback(name)
}

#[test]
fn the_pile_grows_in_tiers_and_fits_its_spot_and_the_entity_table() {
    assert_eq!(pile::tier_of(0), 0);
    assert_eq!(pile::tier_of(1), 1);
    assert_eq!(pile::tier_of(25_000), 2);
    assert_eq!(pile::tier_of(100_000_000), 10);
    let mut s = home();
    assert!(s.pile(&size, None).is_empty());
    let mut counts = Vec::new();
    for amount in [1, 100_000, 1_000_000, 100_000_000] {
        let mut t = home();
        t.add(amount);
        assert!(t.pile_due());
        let props = t.pile(&size, None);
        assert!(!props.is_empty() && props.len() <= pile::MAX_PROPS);
        assert!(!t.pile_due());
        counts.push(props.len());
    }
    assert!(counts.windows(2).all(|w| w[0] <= w[1]), "{counts:?}");
    // A script entity table with little room takes a smaller pile.
    s.add(100_000_000);
    let small = s.pile(&size, Some((200, 330)));
    assert!(small.len() < counts[3], "{} {counts:?}", small.len());
    // A corner spot keeps every prop inside its bounds.
    let mut c = Stash::default();
    c.set_main_home(CUBA_UPSTAIRS);
    c.add(100_000_000);
    let spot = spot_of(CUBA_UPSTAIRS).unwrap();
    for p in c.pile(&size, None) {
        assert!(pandamart_homes::flat(p.at, spot.at) < 1.2);
    }
}

#[test]
fn every_stash_spot_belongs_to_a_known_home() {
    for s in SPOTS {
        assert!(way_of(s.home).is_some(), "{:08x}", s.home);
    }
    let _ = Intent::Offer(Source::Stash, None);
}

#[test]
fn a_main_home_left_behind_has_its_pile_cleared_by_the_host() {
    let mut s = Sim::new(&[TRAILER, BAYSIDE]);
    use pandamart_homes::Prop;
    let prop = Prop {
        model: 7,
        at: [0.0; 3],
        heading: 0.0,
        nosnap: false,
        tilt: 0.0,
    };
    s.rooms.set_extras(TRAILER, 0, &[prop]);
    let mut st = Stash::default();
    assert_eq!(st.take_vacated(), None);
    st.set_main_home(TRAILER);
    assert_eq!(st.take_vacated(), None, "no home left behind yet");
    st.set_main_home(BAYSIDE);
    assert_eq!(st.take_vacated(), Some(TRAILER));
    assert_eq!(st.take_vacated(), None, "answered once");
    // The host's part (shoprooms.rs `set_extras(old, Vec::new())`): the old home's pile
    // extras are taken away; its fixtures stay.
    s.rooms.set_extras(TRAILER, 1, &[Prop { model: 8, ..prop }]);
    s.rooms.set_extras(TRAILER, 0, &[]);
    assert!(
        s.rooms
            .extra_list()
            .iter()
            .all(|e| !(e.home == TRAILER && e.channel == 0))
    );
    assert!(
        s.rooms
            .extra_list()
            .iter()
            .any(|e| e.home == TRAILER && e.channel == 1)
    );
    // A save read: the main home it had is left behind too.
    st.restore(&lines("s main 242f09fb\ns amount 5"));
    assert_eq!(st.take_vacated(), Some(BAYSIDE));
    assert_eq!((st.main_home(), st.amount()), (Some(BAYSIDE), 5));
    assert_eq!(st.take_vacated(), None);
}
