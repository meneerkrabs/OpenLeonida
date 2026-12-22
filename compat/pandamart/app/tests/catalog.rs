// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_app::*;
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Prices, Wallet};

#[test]
fn groups_follow_detail_order_not_tunables_or_tab_membership_order() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut wallet = Wallet::new(1);
    let shop = Shop::new(&cfg, &wallet, Live::default());
    assert_eq!(
        TABS.map(|t| t.name),
        [
            "Vehicles",
            "Homes",
            "Businesses",
            "Drugs",
            "Bribes",
            "Guards",
            "Services",
            "Pets"
        ]
    );
    let groups = |shop: &Shop| {
        (0..TABS.len())
            .map(|t| {
                shop.groups(t)
                    .map(|g| (g.name(), shop.list(g, false).len()))
                    .collect::<Vec<_>>()
            })
            .collect::<Vec<_>>()
    };
    let mut expected = vec![
        vec![
            ("Cars", 81),
            ("Motorcycles & bicycles", 16),
            ("Trucks, vans & service", 27),
            ("Boats", 8),
            ("Helicopters", 9),
            ("Planes", 7),
            ("My Vehicles", 1),
        ],
        vec![("Garages", 23), ("Homes", 16)],
        vec![("Businesses", 15)],
        vec![],
        vec![("Bribes", 3)],
        vec![("Bodyguards", 4)],
        vec![
            ("Private transport", 2),
            ("Medical cover", 1),
            ("Arms dealer", 1),
        ],
        vec![
            ("Predators", 13),
            ("Birds", 9),
            ("Cats", 2),
            ("Dogs", 15),
            ("Reptiles", 6),
            ("Exotics", 8),
        ],
    ];
    assert_eq!(groups(&shop), expected);
    wallet
        .buy(&cfg, "pandamart_price", Prices::Free, 1)
        .unwrap();
    let shop = Shop::new(&cfg, &wallet, Live::default());
    expected[3].push(("Empire", 8));
    assert_eq!(groups(&shop), expected);
    let mut ids = std::collections::BTreeSet::new();
    for t in 0..TABS.len() {
        for g in shop.groups(t) {
            let normal = shop.list(g, false).collect::<Vec<_>>();
            let sorted = shop.list(g, true).collect::<Vec<_>>();
            if matches!(g, Group::Empire | Group::Guards) {
                assert_eq!(normal, sorted);
            } else {
                assert!(
                    normal
                        .windows(2)
                        .all(|pair| pair[0].name.to_lowercase() <= pair[1].name.to_lowercase())
                );
                assert!(
                    sorted
                        .windows(2)
                        .all(|pair| pair[0].price.unwrap_or(u32::MAX)
                            <= pair[1].price.unwrap_or(u32::MAX))
                );
            }
            for i in normal {
                assert!(ids.insert(i.key));
                if let Some(k) = i.product {
                    assert_eq!(i.price, Some(cfg.price(k).unwrap()), "{k}");
                }
            }
        }
    }
    for v in catalog.vehicles() {
        assert!(ids.contains(&v.id), "{}", v.name);
    }
}
#[test]
fn labels_and_picture_candidates_do_not_lookup_files() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let w = Wallet::new(1);
    let s = Shop::new(&cfg, &w, Live::default());
    let ship = s.item(0x4352_5553).unwrap();
    assert_eq!(ship.pitch(), Some("Beta No Refunds."));
    assert_eq!(ship.photo().unwrap().to_string(), "vehicles/43525553.png");
    assert_eq!(
        s.item(0x504d_444c).unwrap().photo().unwrap().to_string(),
        "vehicles/3c1d32da.png"
    );
    assert_eq!(
        s.detail(ship.key, false).unwrap().chip.to_string(),
        "$15,000,000"
    );
    assert_eq!(s.detail(ship.key, true).unwrap().chip.to_string(), "Free");
    assert_eq!(
        Group::Boats.count_line(8).to_string(),
        "8 listed. The sea keeps no records."
    );
    assert!(TABS[3].hint().unwrap().starts_with("Operations"));
}
#[test]
fn page_candidates_prefer_the_exact_key_then_the_owners_interior_and_front() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut w = Wallet::new(1);
    for name in ["bayside_apartment", "yakuruna", "pandamart_price"] {
        w.buy(&cfg, name, Prices::Free, 1).unwrap();
    }
    let s = Shop::new(&cfg, &w, Live::default());
    let paths = |key| s.photos(key).map(|p| p.to_string()).collect::<Vec<_>>();
    assert_eq!(
        paths(0x5041_14ff),
        [
            "buildings/504114ff.png",
            "buildings/242f09fb-inside.png",
            "buildings/242f09fb.png"
        ]
    );
    assert_eq!(paths(0x5943_00ff), ["vehicles/594300ff.png"]);
    assert_eq!(
        paths(0x5254_0002),
        ["rides/52540002.png", "vehicles/15734375.png"]
    );
    assert_eq!(
        paths(0x504d_4901),
        ["buildings/504d4901.png", "buildings/504d4903.png"]
    );
    for k in [0xe3e0_fff0, 0x4352_5401, 0x5041_12ff, 0] {
        assert!(paths(k).is_empty());
    }
    assert_eq!(
        s.pitch(0x5943_00fe),
        Some("Furniture for the decks, delivered without a manifest.")
    );
    assert_eq!(
        s.pitch(0x5041_14ff),
        Some("Improvements, fitted without a planning application.")
    );
}
#[test]
fn supplied_names_disambiguate_and_resort_without_rekeying_prices() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let w = Wallet::new(1);
    let names = &[
        (0x66a6_0ae5, " ~b~Ápex <x> —   GT"),
        (0x332f_f6e4, "Apex - GT"),
        (0x689e_38fb, "000"),
        (0x1d28_5cdb, "Garage"),
        (0x3bb3_ec12, "Garage"),
        (0x20be_ddd0, "bad"),
        (0x3262_a68d, "abcdefghijklmnopqrstuvwxyz123456789"),
    ];
    let s = Shop::new(
        &cfg,
        &w,
        Live {
            names,
            ..Live::default()
        },
    );
    assert_eq!(s.title(0x66a6_0ae5), Some("Apex - GT (banshee)"));
    assert_eq!(s.title(0x332f_f6e4), Some("Apex - GT (aleutian)"));
    assert_eq!(s.title(0x1d28_5cdb), Some("Garage (04)"));
    assert_eq!(s.title(0x3bb3_ec12), Some("Garage (11)"));
    assert_eq!(s.title(0x20be_ddd0), Some("dibnah"));
    assert_eq!(s.title(0x3262_a68d).unwrap().len(), 31);
    assert_eq!(s.list(Group::Cars, false).next().unwrap().key, 0x689e_38fb);
    assert_eq!(s.item(0x66a6_0ae5).unwrap().product, Some("banshee"));
}
