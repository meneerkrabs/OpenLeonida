// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_app::*;
use pandamart_core::{Catalog, Config};
use pandamart_ship::{Destination, Goal};
use pandamart_wallet::{Prices, Wallet};
const SHIP: u32 = 0x4352_5553;
const HOUSE: u32 = 0x01c6_75fb;
const AIR: u32 = 0xfac1_0001;
fn buy(w: &mut Wallet, c: &Config<'_>, k: u32) {
    let name = Shop::new(c, w, Live::default())
        .item(k)
        .unwrap()
        .product
        .unwrap();
    w.buy(c, name, Prices::Free, 1).unwrap();
}
fn labels(d: &Detail) -> Vec<&str> {
    d.buttons().iter().map(|b| b.label).collect()
}
#[test]
fn wallet_counts_and_child_identity_drive_the_page() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut w = Wallet::new(1);
    let s = Shop::new(&cfg, &w, Live::default());
    let d = s.detail(SHIP, false).unwrap();
    assert_eq!(labels(&d), ["Buy"]);
    assert_eq!(d.buttons()[0].price, Some(15_000_000));
    assert_eq!(
        labels(&s.detail(HOUSE, false).unwrap()),
        ["Buy", "Set waypoint"]
    );
    assert_eq!(
        labels(&s.detail(0x10b2_0896, false).unwrap()),
        ["View hangar"]
    );
    assert_eq!(
        s.detail(0x69e4_eb10, false).unwrap().chip,
        Chip::State("Unavailable")
    );
    assert!(s.detail(0x5041_12ff, false).is_none());
    for k in [
        SHIP,
        HOUSE,
        0x66a6_0ae5,
        0x66a6_0ae5,
        AIR,
        0x10b2_0896,
        0x4d4a_6161,
    ] {
        buy(&mut w, &cfg, k);
    }
    w.buy(&cfg, "cruise_crew", Prices::Free, 1).unwrap();
    let live = Live {
        hidden: &[0x4352_5401],
        disabled: &[0x4352_5402],
        aboard: true,
        voyage: Some(Goal::Fixed(Destination::Keys)),
        ..Live::default()
    };
    let s = Shop::new(&cfg, &w, live);
    let d = s.detail(SHIP, false).unwrap();
    assert_eq!(d.chip, Chip::Yours);
    assert_eq!(d.buttons()[0].label, "Go ashore");
    assert_eq!(d.buttons().len(), 11);
    assert_eq!(d.states().len(), 2);
    assert!(!d.buttons().iter().any(|b| b.key == 0x4352_5401));
    assert!(d.buttons().iter().any(|b| b.label == "Skip to arrival"
        && b.target == Target::Sail(Goal::Fixed(Destination::Keys))));
    assert_eq!(d.buttons().last().unwrap().label, "Set a new course");
    let d = s.detail(0x66a6_0ae5, false).unwrap();
    assert_eq!(labels(&d), ["Buy another", "Call valet"]);
    assert_eq!(d.count, 2);
    assert_eq!(d.ownership().unwrap().to_string(), "Yours x2");
    assert_eq!(
        labels(&s.detail(AIR, false).unwrap()),
        ["Set waypoint", "buzzard"]
    );
    assert_eq!(
        labels(&s.detail(0x10b2_0896, false).unwrap()),
        ["Request aircraft"]
    );
    let d = s.detail(HOUSE, false).unwrap();
    assert_eq!(
        labels(&d),
        [
            "Make it your main home",
            "Customize",
            "Set waypoint",
            "Edit furniture"
        ]
    );
    let page = d.buttons()[1];
    assert_eq!(page.target, Target::Open);
    let sub = s.detail(page.key, false).unwrap();
    assert!(!sub.buttons().is_empty());
    assert!(sub.buttons().iter().all(|b| b.key != page.key));
    let d = s.detail(0x4d4a_6161, false).unwrap();
    assert_eq!(labels(&d), ["Upgrades", "Set waypoint"]);
    let sub = s.detail(d.buttons()[0].key, false).unwrap();
    assert_eq!(labels(&sub), ["Buy longer opening hours", "Buy night safe"]);
    assert_eq!(sub.states()[0].label, "Pastry counter");
}
#[test]
fn no_remote_dealer_orders_or_standalone_pet_purchases() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let mut w = Wallet::new(1);
    let s = Shop::new(&cfg, &w, Live::default());
    let d = |k| s.detail(k, false).unwrap();
    assert!(d(0x5054_ff01).buttons().is_empty());
    assert_eq!(d(0x5054_ff0b).chip, Chip::State("Unavailable"));
    assert_eq!(labels(&d(0x504d_444c)), ["Call dealer"]);
    assert!(d(0x504d_4d01).buttons().is_empty());
    assert_eq!(labels(&d(0x474d_0100)), ["Refresh parked list"]);
    assert_eq!(labels(&d(0x5254_0002)), ["Call helicopter"]);
    assert_eq!(d(0x4247_00ff).chip, Chip::Count(0, 3));
    assert_eq!(labels(&d(0x4247_0001)), ["Hire a doorman"]);
    assert_eq!(labels(&d(0x504d_4901)), ["Buy island"]);
    assert_eq!(labels(&d(0x504c_00ff)), ["Buy", "Set waypoint"]);
    assert!(d(0x4252_0001).buttons().is_empty());
    assert!(d(0x4252_0003).buttons().is_empty());
    for k in [
        0x504d_4901,
        0x504c_00ff,
        0x242f_09fb,
        HOUSE,
        0x4d4a_6161,
        0xd7be_a08e,
    ] {
        buy(&mut w, &cfg, k);
    }
    let s = Shop::new(&cfg, &w, Live::default());
    let d = |k| s.detail(k, false).unwrap();
    assert_eq!(
        labels(&d(0x5054_ff01)),
        ["Pegassi Penthouse", "Bayside Apartment"]
    );
    assert_eq!(labels(&d(0x5054_ff00)), ["Pegassi Penthouse"]);
    assert_eq!(
        labels(&d(0x504d_4d01)),
        ["View Pegassi Penthouse", "View Bayside Apartment"]
    );
    assert_eq!(
        labels(&d(0xd7be_a08e)),
        ["Buy another", "Crew", "Deck", "Call valet"]
    );
    assert_eq!(d(0x504d_4901).buttons()[0].label, "Mark landing");
    assert_eq!(d(0x504d_4901).buttons().len(), 6);
    assert_eq!(
        labels(&d(0x504c_00ff)),
        ["View parked vehicles", "Add 50 bays", "Set waypoint"]
    );
    assert_eq!(labels(&d(0xe3e0_0000)), ["Buy", "Set waypoint"]);
    assert_eq!(d(0xe3e0_0000).states().len(), 4);
    assert_eq!(d(0xe3e0_fff0).chip, Chip::Count(0, 7));
}
#[test]
fn all_reachable_children_are_distinct_and_never_promoted_to_products() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let mut w = Wallet::new(1);
    let root_keys = |s: &Shop| {
        (0..TABS.len())
            .flat_map(|t| s.groups(t))
            .flat_map(|g| s.list(g, false))
            .map(|i| i.key)
            .collect::<std::collections::BTreeSet<_>>()
    };
    buy(&mut w, &cfg, 0x4d4a_6161);
    let s = Shop::new(&cfg, &w, Live::default());
    let roots = root_keys(&s);
    assert_eq!(roots.len(), 275);
    let keys = roots
        .iter()
        .filter_map(|&id| {
            let i = s.item(id).unwrap();
            (i.group < Group::Predators && i.product.is_some() && i.count == 0 && i.name != "jet")
                .then_some(id)
        })
        .collect::<Vec<_>>();
    for id in keys {
        buy(&mut w, &cfg, id);
    }
    let s = Shop::new(&cfg, &w, Live::default());
    let mut buttons = std::collections::BTreeSet::new();
    let mut pins = 0;
    let mut pages = 0;
    for &k in &roots {
        let d = s.detail(k, false).unwrap();
        assert!(
            d.buttons()
                .iter()
                .all(|b| !matches!(b.target, Target::Disabled(_)))
        );
        assert!(
            d.states()
                .iter()
                .all(|b| matches!(b.target, Target::Disabled(_)))
        );
        for b in d.buttons().iter().chain(d.states()) {
            if b.key == k {
                continue;
            }
            if b.target == Target::Open {
                let sub = s.detail(b.key, false).unwrap();
                if sub.parent.is_none() {
                    assert!(roots.contains(&b.key));
                    continue;
                }
                assert_eq!(sub.parent, Some(k));
                pages += 1;
                for row in sub.buttons().iter().chain(sub.states()) {
                    assert!(!roots.contains(&row.key));
                    assert!(buttons.insert(row.key));
                    if let Some(p) = row.product {
                        assert_eq!(row.price, Some(cfg.price(p).unwrap()));
                    }
                }
            }
            if let Target::Gps(p) = b.target {
                assert_eq!(b.key, p.key());
                if b.key >> 16 == 0x5750 {
                    pins += 1;
                }
            }
            assert!(!roots.contains(&b.key));
            assert!(buttons.insert(b.key), "{:08x}", b.key);
        }
    }
    assert_eq!(pins, 57);
    assert_eq!(pages, 42);
}
#[test]
fn live_quotes_clamp_and_gate_and_pending_rows_do_not_accept() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let mut w = Wallet::new(1);
    buy(&mut w, &cfg, 0x4d4a_6161);
    buy(&mut w, &cfg, 0xe3e0_0000);
    let live = Live {
        guards: [true; 3],
        garage: Garage::Reviewing { armed: false },
        police: Police {
            stars: 3,
            marker_metres: Some(500.),
            ..Police::default()
        },
        supplies: [u32::MAX; 7],
        ..Live::default()
    };
    let s = Shop::new(&cfg, &w, live);
    assert_eq!(
        s.detail(0x4252_0001, false).unwrap().buttons()[0].price,
        Some(20000)
    );
    assert_eq!(
        s.detail(0x4252_0001, false).unwrap().buttons()[0].to_string(),
        "Pay $20,000"
    );
    for k in [0x4247_0001, 0x4252_0002, 0x4252_0003] {
        assert!(s.detail(k, false).unwrap().buttons().is_empty());
    }
    assert_eq!(s.detail(0x4247_00ff, false).unwrap().buttons().len(), 4);
    assert_eq!(
        labels(&s.detail(0x474d_0100, false).unwrap()),
        ["Keep vehicle"]
    );
    assert_eq!(
        s.detail(0xe3e0_0000, false).unwrap().states()[0].target,
        Target::Disabled("Full")
    );
    for (metres, price) in [
        (99., None),
        (100., Some(6000)),
        (525., Some(10500)),
        (50_000., Some(60000)),
        (f32::NAN, None),
    ] {
        let live = Live {
            police: Police {
                marker_metres: Some(metres),
                ..Police::default()
            },
            ..Live::default()
        };
        let s = Shop::new(&cfg, &w, live);
        assert_eq!(
            s.detail(0x4252_0003, false)
                .unwrap()
                .buttons()
                .first()
                .and_then(|b| b.price),
            price
        );
    }
}
#[test]
fn no_purchase_while_prices_load_or_medical_payment_is_pending() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let mut w = Wallet::new(1);
    buy(&mut w, &cfg, HOUSE);
    let s = Shop::new(
        &cfg,
        &w,
        Live {
            loading: &[0x504d_434f, SHIP],
            main_home: Some(HOUSE),
            medical_pending: true,
            ..Live::default()
        },
    );
    for (k, msg) in [
        (0x504d_434f, "Loading"),
        (SHIP, "Loading"),
        (0x504d_4d01, "Payment pending"),
    ] {
        for free in [false, true] {
            let d = s.detail(k, free).unwrap();
            assert_eq!(d.chip, Chip::State(msg));
            assert!(d.buttons().is_empty());
        }
    }
}
