//! The Customize rows and packs (shoppacks.rs's own tests, replayed offline) and the
//! ask, pay and settle flow through the wallet.
mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_homes::fixture::{self, FIXTURE_GROUPS, group_bit};
use pandamart_homes::packs::*;
use pandamart_homes::way::*;
use pandamart_homes::{Blocked, Error, Status};
use pandamart_wallet::Kind;

fn cfg() -> Config<'static> {
    let cat = Box::leak(Box::new(Catalog::bundled()));
    Config::new(cat)
}

fn owned_all(_: u32) -> bool {
    true
}

fn way(key: u32) -> usize {
    way_of(key).unwrap()
}

#[test]
fn workout_catalog_tracks_the_home_class_and_rejects_old_requests() {
    let f = fixture::Fixtures::default();
    let equipment = [
        "workout:kettlebell",
        "workout:treadmill",
        "workout:bench",
        "workout:kettlebell2",
    ];
    for (i, w) in WAYS.iter().enumerate().filter(|(_, w)| is_home(w)) {
        let count = match class_of(w.key) {
            Class::Budget => 1,
            Class::Mid => 2,
            _ => 4,
        };
        for (n, group) in equipment.iter().enumerate() {
            let bit = FIXTURE_GROUPS.iter().position(|g| g == group).unwrap() as u8;
            let id = key(i, bit);
            // Pegassi supplies treadmills and weights with its shell: only the bench is sold.
            let offered = if w.key == PENTHOUSE {
                *group == "workout:bench"
            } else {
                n < count
            };
            assert_eq!(parts(id, &f).is_some(), offered, "{} {group}", w.name);
            assert_eq!(
                pack_in(w.key, group).is_some(),
                n < count,
                "the class decides what the pack is: {} {group}",
                w.name
            );
            assert_eq!(
                live(&f, &cfg(), &owned_all, true, None)
                    .0
                    .iter()
                    .filter(|(k, _)| *k == id)
                    .count(),
                usize::from(offered)
            );
        }
    }
    assert_eq!(
        pack("workout:kettlebell2").unwrap().needs,
        Some("workout:kettlebell")
    );
    assert!(
        gym_unavailable("workout:bench", false)
            && !gym_unavailable("workout:bench", true)
            && !gym_unavailable("fridge", false)
    );
}

#[test]
fn pet_orders_have_moved_out_of_customize() {
    let f = fixture::Fixtures::default();
    let (live, _) = live(&f, &cfg(), &owned_all, true, None);
    for (i, _) in WAYS.iter().enumerate() {
        for bit in 23..=26 {
            let old = key(i, bit);
            assert!(!live.iter().any(|(k, _)| *k == old));
            assert!(parts(old, &f).is_none());
        }
    }
}

#[test]
fn the_butler_has_one_penthouse_customize_row() {
    let f = fixture::Fixtures::default();
    let (rows, _) = live(&f, &cfg(), &owned_all, true, None);
    let hires: Vec<_> = rows
        .iter()
        .filter(|(k, _)| parts(*k, &f).is_some_and(|(_, g)| g == "staff:butler"))
        .collect();
    assert_eq!(hires.len(), 1);
    let row = hires[0].0;
    let (parent, name, about) = detail(row, &f).unwrap();
    assert_eq!(customize_home(parent, &f).unwrap().key, PENTHOUSE);
    assert_eq!(name, "Butler");
    assert!(fill(&cfg(), about).contains("15 minutes"));
    assert!(fill(&cfg(), pack("shower").unwrap().about).contains("20 minutes pass"));
    assert_eq!(
        price(&cfg(), PENTHOUSE, pack("staff:butler").unwrap()),
        50_000
    );
    assert!(pack_in(VICE_SEVEN_CONDO, "staff:butler").is_none());
    // Hired shows so on the row.
    let mut f2 = fixture::Fixtures::default();
    f2.set(PENTHOUSE, "staff:butler", true);
    let (live, _) = live(&f2, &cfg(), &owned_all, true, None);
    assert_eq!(
        live.iter().find(|(k, _)| *k == row).unwrap().1,
        State::Installed { hired: true }
    );
}

#[test]
fn keys_and_prices() {
    let f = fixture::Fixtures::default();
    let cfg = cfg();
    assert!(is_ours(key(3, 1)) && !is_ours(0xe3e0_0010) && !is_ours(0x5354_4103));
    let condo = VICE_SEVEN_CONDO;
    assert!(class_of(condo) == Class::Mid && !upper_home(condo));
    assert_eq!(price(&cfg, condo, pack("fridge").unwrap()), 1_800);
    assert_eq!(
        price(&cfg, condo, pack_in(condo, "workout:kettlebell").unwrap()),
        1_200
    );
    assert_eq!(
        price(&cfg, condo, pack_in(condo, "workout:treadmill").unwrap()),
        4_500
    );
    assert!(pack_in(condo, "workout:bench").is_none());
    assert!(pack_in(condo, "workout:kettlebell2").is_none());
    assert_eq!(
        price(&cfg, TRAILER, pack("workout:kettlebell").unwrap()),
        900
    );
    assert_eq!(price(&cfg, KEY_LENTO_HOUSE, pack("decor").unwrap()), 0);
    // Every pack's group is one the rooms know.
    for p in &PACKS {
        assert!(FIXTURE_GROUPS.contains(&p.group), "{}", p.group);
    }
    // Domestic Timbers Garage sells its three packs and its poster; 7th Avenue Garage (the
    // same shell, revision 2) the same four; Shore Court (no groups) nothing.
    let g = 0xba1c_a319;
    assert!(is_garage(g) && !is_garage(condo));
    assert_eq!(pack_in(g, "decor").unwrap().name, "Garage poster");
    assert_eq!(pack_in(condo, "decor").unwrap().name, "Rugs and plants");
    assert_eq!(
        [
            ("garage:storage", 800),
            ("garage:tools", 1_200),
            ("garage:bench", 900)
        ]
        .map(|(gr, _)| price(&cfg, g, pack_in(g, gr).unwrap())),
        [800, 1_200, 900]
    );
    let (rows, _) = live(&f, &cfg, &owned_all, true, None);
    let keys: Vec<u32> = rows.iter().map(|(k, _)| *k).collect();
    assert!(keys.contains(&key(way(g), CUSTOMIZE)));
    assert!(keys.contains(&key(way(0xd113_02f8), CUSTOMIZE)));
    assert!(keys.contains(&key(way(0xd113_02f8), group_bit("garage:storage").unwrap())));
    assert!(!keys.contains(&key(way(0x8239_8b06), CUSTOMIZE)));
    // Its Customize row and packs show under Garages; a home's under Homes.
    assert!(of_garage(key(way(g), CUSTOMIZE), &f) && of_garage(key(way(g), 1), &f));
    assert!(!of_garage(key(way(condo), CUSTOMIZE), &f) && !of_garage(key(way(condo), 1), &f));
    // House staff by class (STAFF.md): room service in the motels, the housekeeper by the
    // home's class, cooks where the designer placed them.
    assert_eq!(pack_in(MOTEL_ROOM, "staff").unwrap().name, "Room service");
    assert_eq!(
        price(&cfg, MOTEL_ROOM, pack_in(MOTEL_ROOM, "staff").unwrap()),
        5_000
    );
    for (home, fee) in [
        (MOTOR_LODGE, 5_000),
        (EAST_GRACE, 20_000),
        (SKY_LOFT, 40_000),
        (STAR_POINT, 30_000),
        (CUBA_UPSTAIRS, 20_000),
        (KEY_LENTO_HOUSE, 20_000),
        (VICE_SEVEN_CONDO, 20_000),
        (PENTHOUSE, 40_000),
    ] {
        assert_eq!(
            price(&cfg, home, pack_in(home, "staff").unwrap()),
            fee,
            "{home:08x}"
        );
    }
    // No cook in the beach house (R31) or the penthouse (R30); one in the condo.
    assert!(!rows.iter().any(|(k, _)| {
        parts(*k, &f).is_some_and(|(w, g)| w.key == BEACH_HOUSE && g == "staff:cook")
    }));
    assert!(
        !rows
            .iter()
            .any(|(k, _)| parts(*k, &f)
                .is_some_and(|(w, g)| w.key == PENTHOUSE && g == "staff:cook"))
    );
    assert!(
        rows.iter()
            .any(|(k, _)| parts(*k, &f).is_some_and(|(w, g)| w.key == condo && g == "staff:cook"))
    );
    assert!(
        !rows
            .iter()
            .any(|(k, _)| parts(*k, &f).is_some_and(|(w, g)| w.key == TRAILER && g == "staff"))
    );
    assert!(
        !rows
            .iter()
            .any(|(k, _)| parts(*k, &f).is_some_and(|(w, g)| w.key == WATSON && g == "staff:cook"))
    );
    // Another module's rows are not packs (run 707: the bodyguards' tiers).
    for k in [
        0x4247_0001,
        0x4247_0002,
        0x4247_0003,
        0x4247_00ff,
        0x5550_0001,
        0xe3e0_0010,
        0,
        u32::MAX,
    ] {
        assert!(detail(k, &f).is_none() && parts(k, &f).is_none(), "{k:#x}");
    }
    // Hidden rows: packs of homes not owned.
    let (rows, hidden) = live(&f, &cfg, &|k| k == condo, true, None);
    assert!(rows.iter().all(|(k, _)| customize_home(*k, &f).map_or_else(
        || parts(*k, &f).is_some_and(|(w, _)| w.key == condo),
        |w| w.key == condo
    )));
    assert!(hidden.contains(&key(way(TRAILER), CUSTOMIZE)));
    // The page counts what the condo sells (six: the bench and the second kettlebell are not
    // its class's), with the kettlebell on by default.
    assert_eq!(
        rows.iter()
            .find(|(k, _)| *k == key(way(condo), CUSTOMIZE))
            .unwrap()
            .1,
        State::Page { done: 1, total: 6 }
    );
}

#[test]
fn an_ask_checks_ownership_installation_and_prerequisites_then_charges_once() {
    let cfg = cfg();
    let mut f = fixture::Fixtures::default();
    let mut p = Packs::default();
    let mut wallet = funded(10_000);
    let beach = way(BEACH_HOUSE);
    let fridge = key(beach, group_bit("fridge").unwrap());
    let kb = key(beach, group_bit("workout:kettlebell").unwrap());
    let kb2 = key(beach, group_bit("workout:kettlebell2").unwrap());
    let decor = key(beach, group_bit("decor").unwrap());
    // Not owned.
    assert_eq!(
        p.ask(fridge, &f, &cfg, &|k| k != BEACH_HOUSE, true, 1),
        Err(Refusal::NotOwned)
    );
    // Installed by default (owned before the packs).
    assert!(
        matches!(p.ask(fridge, &f, &cfg, &owned_all, true, 1), Err(Refusal::Installed { way, .. }) if way == beach)
    );
    f.bought(BEACH_HOUSE);
    // The 53 lb kettlebell needs the first; the gym off this session blocks the first.
    assert!(
        matches!(p.ask(kb2, &f, &cfg, &owned_all, true, 1), Err(Refusal::NotBought { way, pack: 3, why: Blocked::NeedsFirst(3) }) if way == beach)
    );
    assert!(matches!(
        p.ask(kb, &f, &cfg, &owned_all, false, 1),
        Err(Refusal::NotBought {
            why: Blocked::GymUnavailable,
            ..
        })
    ));
    // Asked: nothing charged yet; a second ask is busy.
    let due = p
        .ask(fridge, &f, &cfg, &owned_all, true, 1)
        .unwrap()
        .unwrap();
    assert_eq!((due.key, due.price, due.way), (fridge, 2_500, beach));
    assert_eq!(p.buying(), Buying::Asked(fridge));
    let treadmill = key(beach, group_bit("workout:treadmill").unwrap());
    assert_eq!(
        p.ask(treadmill, &f, &cfg, &owned_all, true, 1),
        Err(Refusal::Busy)
    );
    assert_eq!(p.pay(&cfg, &mut f, &mut wallet, 1).unwrap(), None);
    // The wallet's first transaction.
    assert_eq!(
        p.buying(),
        Buying::Paying {
            number: 1,
            key: fridge,
            price: 2_500
        }
    );
    assert_eq!(wallet.funds().cash, 7_500);
    assert!(
        matches!(wallet.log().next_back().unwrap().kind, Kind::Charge(k) if k.name() == "fridge_upper")
    );
    // Settles on a later tick of the same save: the group is on, nothing owned in the ledger.
    let r = p.settle(&mut f, 1).unwrap().unwrap();
    assert_eq!((r.key, r.price, r.number), (fridge, 2_500, Some(1)));
    assert!(f.has(BEACH_HOUSE, "fridge"));
    assert_eq!(
        p.status(&r),
        Status::Bought {
            pack: 0,
            way: beach
        }
    );
    assert_eq!(p.settle(&mut f, 1).unwrap(), None);
    assert_eq!(wallet.count("fridge_upper"), 0);
    // A delayed ticket belongs to the save that ordered it.
    p.ask(kb, &f, &cfg, &owned_all, true, 1).unwrap();
    assert_eq!(p.pay(&cfg, &mut f, &mut wallet, 2), Err(Error::Stale));
    assert_eq!(p.buying(), Buying::Idle);
    assert_eq!(wallet.funds().cash, 7_500);
    // A short wallet: nothing installed and the ask is released.
    p.ask(kb, &f, &cfg, &owned_all, true, 1).unwrap();
    let mut poor = funded(100);
    assert!(matches!(
        p.pay(&cfg, &mut f, &mut poor, 1),
        Err(Error::Payment(pandamart_wallet::Error::Short(_)))
    ));
    assert_eq!(p.buying(), Buying::Idle);
    assert!(!f.has(BEACH_HOUSE, "workout:kettlebell"));
    // A free pack (rugs and plants) installs at once: no money moves; a bought home already
    // has it, so this one was sold off first.
    assert!(
        p.ask(decor, &f, &cfg, &owned_all, true, 1)
            == Err(Refusal::Installed {
                way: beach,
                pack: 9
            })
    );
    assert!(f.set(BEACH_HOUSE, "decor", false));
    let r = p
        .ask(decor, &f, &cfg, &owned_all, true, 1)
        .unwrap()
        .unwrap();
    assert_eq!(r.price, 0);
    let r = p.pay(&cfg, &mut f, &mut wallet, 1).unwrap().unwrap();
    assert_eq!((r.number, r.group), (None, "decor"));
    assert!(f.has(BEACH_HOUSE, "decor"));
    assert_eq!(
        p.status(&r),
        Status::Added {
            pack: 9,
            way: beach
        }
    );
    assert_eq!(wallet.funds().cash, 7_500);
    // The butler's receipt reads "hired".
    let ph = way(PENTHOUSE);
    let butler = key(ph, group_bit("staff:butler").unwrap());
    let mut rich = funded(1_000_000);
    p.ask(butler, &f, &cfg, &owned_all, true, 1).unwrap();
    p.pay(&cfg, &mut f, &mut rich, 1).unwrap();
    let r = p.settle(&mut f, 1).unwrap().unwrap();
    assert_eq!(p.status(&r), Status::Butler { cost: Some(50_000) });
    assert!(f.has(PENTHOUSE, "staff:butler"));
    // A Customize row is a page, not a purchase; an unknown key is refused.
    assert_eq!(
        p.ask(key(beach, CUSTOMIZE), &f, &cfg, &owned_all, true, 1)
            .unwrap(),
        None
    );
    assert_eq!(
        p.ask(0x4247_0001, &f, &cfg, &owned_all, true, 1),
        Err(Refusal::Unknown)
    );
    // The paid fridge now has a spot of its own for the Eat line.
    assert!(
        f.fridge_at(BEACH_HOUSE).is_none(),
        "the beach house's fridge is the shell's own, not a group prop"
    );
}

#[test]
fn a_stale_generation_settles_nothing_and_a_new_save_keeps_the_flags() {
    let cfg = cfg();
    let mut f = fixture::Fixtures::default();
    f.bought(BAYSIDE);
    let mut p = Packs::default();
    let mut wallet = funded(10_000);
    let b = way(BAYSIDE);
    let shower = key(b, group_bit("shower").unwrap());
    p.ask(shower, &f, &cfg, &owned_all, true, 7).unwrap();
    p.pay(&cfg, &mut f, &mut wallet, 7).unwrap();
    assert_eq!(p.settle(&mut f, 8), Err(Error::Stale));
    assert!(
        !f.has(BAYSIDE, "shower"),
        "a paid purchase of the previous save installs nothing"
    );
    assert_eq!(p.buying(), Buying::Idle);
}
