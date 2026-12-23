//! The catalogue, keys, frame geometry and the landing helpers of shopwater.rs, including the
//! eight pure v7 tests of that file.
mod common;
use common::*;
use pandamart_core::{Catalog, Config, K};
use pandamart_vehicles::model_key;
use pandamart_yachts::*;

// shopisland.rs and shopislandport.rs (IslandScout 20261216-095108-997).
const SITE: Point = [-7632.90, -5617.07, 3.12];
const LANDING: Point = [-7635.04, -5647.56, 1.668];

#[test]
fn rows_follow_the_v7_key_scheme_and_the_dibnah_has_no_dining_table() {
    let rows = rows();
    assert_eq!(rows.len(), 15);
    assert_eq!(rows[0], (0x5943_00ff, Item::CrewPage, 0));
    assert_eq!(rows[1], (0x5943_0000, Item::Role(0), 0));
    assert_eq!(rows[3], (0x5943_0002, Item::Role(2), 0));
    assert_eq!(rows[4], (0x5943_00fe, Item::DeckPage, 0));
    assert_eq!(rows[5], (0x5943_0010, Item::Pack(0), 0));
    assert_eq!(rows[6], (0x5943_0011, Item::Pack(1), 0));
    assert_eq!(rows[7], (0x5943_0012, Item::Pack(2), 0));
    assert_eq!(rows[8], (0x5943_01ff, Item::CrewPage, 1));
    assert!(rows.iter().any(|r| r.0 == 0x5943_0112));
    assert!(
        !rows.iter().any(|r| r.0 == 0x5943_0111),
        "dibnah has no dining table"
    );
    assert!(is_ours(0x5943_0100));
    assert!(
        is_ours(0x5943_0003),
        "the mask matches; the low byte is simply not a row"
    );
    assert_eq!(parts(0x5943_0003), None);
    assert!(is_crew_page(0x5943_00ff) && is_deck_page(0x5943_01fe));
    assert_eq!(parts(0x5943_0111), None);
    assert_eq!(parts(0x5943_0200), None);
    assert_eq!(parts(0x5943_01ff), Some((1, Item::CrewPage)));
    assert_eq!(shared(0, 1), Some(2));
    assert_eq!(shared(0, 2), Some(1));
    assert_eq!(shared(0, 0), None);
    assert_eq!(shared(1, 1), None);
    assert_eq!(yacht_of(0xd7be_a08e).unwrap().name, "Yakuruna yacht");
    assert_eq!(setting(Item::Role(1)), Some(K::YACHT_BARTENDER));
    assert_eq!(setting(Item::CrewPage), None);
    assert_eq!(setting_key(Item::Pack(0)), Some("yacht_sun_deck"));
}

#[test]
fn prices_come_from_the_yacht_settings_and_an_override_wins() {
    let cat = Catalog::bundled();
    let mut cfg = Config::new(&cat);
    for (y, price) in [(0, 7_500_000u32), (1, 6_000_000)] {
        assert_eq!(YACHTS[y].price(&cfg), Some(price));
    }
    for (item, price) in [
        (Item::Role(0), 40_000u32),
        (Item::Role(1), 60_000),
        (Item::Role(2), 50_000),
        (Item::Pack(0), 30_000),
        (Item::Pack(1), 20_000),
        (Item::Pack(2), 15_000),
    ] {
        assert_eq!(price_of(&cfg, item), Some(price), "{item:?}");
    }
    cfg.parse("yacht_deckhand=12345", &mut |_| {});
    assert_eq!(price_of(&cfg, Item::Role(0)), Some(12_345));
}

#[test]
fn model_keys_match_the_vehicles_catalogue_and_the_frame_geometry_is_v7() {
    assert_eq!(model_key("yakuruna"), YACHTS[0].model_key());
    assert_eq!(models().len(), 2);
    assert_ne!(YACHTS[0].model_key(), YACHTS[1].model_key());
    // Bow north: forward is +y, right is +x. Bow east (90 degrees CCW from north): forward is -x.
    let o = [10.0, 20.0, 0.5];
    let north = on_boat(o, 0.0, [2.0, 1.0, 3.0]);
    assert_eq!(north, [11.0, 22.0, 3.5]);
    let east = on_boat(o, std::f32::consts::FRAC_PI_2, [2.0, 1.0, 3.0]);
    assert!(
        (east[0] - 8.0).abs() < 1e-5 && (east[1] - 21.0).abs() < 1e-5,
        "{east:?}"
    );
    assert_eq!(
        YACHTS[0].on(o, 0.0, YACHTS[0].board),
        on_boat(o, 0.0, YACHTS[0].board)
    );
    assert_eq!(flat([0.0, 0.0, 5.0], [3.0, 4.0, -5.0]), 5.0);
    assert!((dist([0.0, 0.0, 0.0], [1.0, 2.0, 2.0]) - 3.0).abs() < 1e-6);
    assert_eq!(props(0, 0).count(), 2);
    assert_eq!(props(1, 0).count(), 3);
    assert_eq!(props(1, 1).count(), 0);
}

#[test]
fn recall_requires_the_island_or_its_pier_and_an_exact_inventory_tie() {
    let [x, y, _] = PIER_END;
    assert!(at_island(LANDING));
    assert!(at_island(SITE));
    assert!(at_island([x, y + 1.0, 2.0]));
    assert!(!at_island([x + 20.0, y, 2.0]));
    assert!(!at_island([x, y + 1.0, 40.0]));
    assert!(!at_island([x, f32::NAN, 2.0]));
    assert!(same_boat(7, ID, (7, [0, 1, 11, 17])));
    assert!(!same_boat(7, ID, (8, ID)));
    assert!(!same_boat(7, ID, (7, [0, 1, 10, 17])));
    assert!(!same_boat(7, ID, (7, [0, 1, 11, 18])));
    assert!(!same_boat(7, [0; 4], (7, [0; 4])));
}

#[test]
fn the_pier_volume_covers_the_gangway_and_pontoons_only() {
    let [x, y, top] = PIER_END;
    assert!(on_dock([x, y + 1.0, top]));
    assert!(
        on_dock([x + 3.0, y + 1.0, top + 1.0]),
        "the last pontoon row is wide"
    );
    assert!(!on_dock([x, y - 1.5, top]), "beside the seaward edge");
    assert!(
        !on_dock([x + 4.0, -5665.0, top]),
        "wide only on the pontoons"
    );
    assert!(on_dock([x + 0.8, -5665.0, top]), "narrow on the gangway");
    assert!(!on_dock([x, y + 1.0, top + 3.0]), "above waist height");
    assert!(!on_dock([x, y + 1.0, 0.0]), "in the water");
    // The dry end of the pier on the sand is not a boat spawn point either.
    assert!((y - (-5700.9946)).abs() < 1e-4, "{y}");
}

#[test]
fn every_recalled_hull_clears_the_pontoon_and_requires_open_water() {
    let [x, edge, _] = PIER_END;
    for (key, _) in BOATS {
        assert!(boat_spec(key));
        let size = hull(key);
        let (at, yaw) = dock_berth(size, &mut |_, _| Some(0.25)).unwrap();
        assert_eq!(at[0], x);
        assert_eq!(at[2], 0.75);
        for f in [-size.length, size.length] {
            assert!(on_boat(at, yaw, [f, size.width, 0.0])[1] <= edge - 0.99);
        }
        let (farther, _) = dock_berth(size, &mut |p, _| (p[1] < at[1]).then_some(0.0)).unwrap();
        assert!(farther[1] < at[1]);
        assert!(dock_berth(size, &mut |_, _| None).is_none());
        assert!(dock_berth(size, &mut |_, _| Some(f32::NAN)).is_none());
    }
    assert!(!boat_spec(0x31cd_4faf));
    assert_eq!(hull(0xaa1f_d368).depth, 4.0);
    assert_eq!(
        hull(YACHTS[1].key),
        Hull {
            length: 16.0,
            width: 5.0,
            depth: 3.0,
            height: 12.0
        }
    );
}

#[test]
fn catalogue_models_include_both_yachts_and_the_jet_ski() {
    for (spec, name) in BOATS {
        if let Some(y) = yacht_of(spec) {
            assert_eq!(y.model, name);
            assert_eq!(y.model_key(), model_key(name));
        } else {
            assert_eq!(yacht_of(spec), None);
        }
        assert!(catalogue_boat(&name.to_uppercase()));
        let mut watch = Watch::default();
        watch.refresh(at(0), [(ID, spec, false)]);
        watch.refresh(at(1500), [(ID, spec, true)]);
        assert!(watch.expects(ID, spec), "{name}");
    }
    for name in ["cruiser", "seasparrow", "dodo", "sultan", "buzzard"] {
        assert!(!catalogue_boat(name));
    }
}

#[test]
fn pavement_is_not_an_open_water_arrival_even_in_the_hull_projection() {
    assert!(on_land(2.2, false, 1.1, None));
    assert!(on_land(2.2, true, 1.1, Some(0.0)));
    assert!(!on_land(-0.1, true, -4.0, Some(0.0)));
    assert!(!on_land(1.3, true, 0.0, Some(0.0)));
    assert!(!on_land(0.0, true, -2.0, None));
    assert!(!on_land(1.0, false, -2.0, Some(0.0)));
    assert!(!on_land(1.0, false, f32::NAN, None));
    assert!(
        !on_land(1.0, false, 5.8, None),
        "more than 0.5 m above the hull"
    );
}

#[test]
fn use_clear_water_and_its_actual_height_or_decline() {
    let marina = BERTHS[0].boat;
    let player = [marina[0] + 14.0, marina[1], 2.0];
    for (key, _) in BOATS {
        let size = hull(key);
        let at = landing(player, size, &mut |_, _| Some(1.2)).unwrap();
        assert_eq!(at.2, BERTHS[0].name);
        assert_eq!(at.0, [marina[0], marina[1], 1.7]);
        let alternative =
            landing(player, size, &mut |p, _| (p[1] > player[1]).then_some(0.2)).unwrap();
        assert!(alternative.0[1] > player[1]);
        assert_eq!(alternative.0[2], 0.7);
        assert!(landing(player, size, &mut |_, _| None).is_none());
        assert!(footprint([0.0; 3], 0.0, size, |_| Some(0.0)));
        assert!(!footprint([0.0; 3], 0.0, size, |p| (p[1] < size.length).then_some(0.0)));
        assert!(!footprint([0.0; 3], 0.0, size, |p| (p[0] < size.width).then_some(0.0)));
    }
    // Far from every surveyed berth: the rings around the player, never the marina.
    let far = [3000.0, 3000.0, 2.0];
    let size = hull(YACHTS[0].key);
    let at = landing(far, size, &mut |_, _| Some(1.0)).unwrap();
    assert_eq!(at.2, "the waterfront");
    assert!((flat(at.0, far) - (size.length + 7.0)).abs() < 1e-3);
    assert_eq!(at.0[2], 1.5);
}
