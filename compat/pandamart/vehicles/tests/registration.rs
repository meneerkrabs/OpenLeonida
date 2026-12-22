mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_vehicles::*;

#[test]
fn exact_inventory_tie_once_per_handle_and_six_items_only() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 0, 1);
    let live = Live {
        handle: [2, 4],
        inventory: OWNER.inventory,
        model: quote(&cfg, "bmx", &title).unwrap().model,
        tie: [1, 9, 100, 1],
    };
    let obs = Sample {
        live,
        stolen: true,
        tracker: 0x8c57_0222,
        parts: None,
    };
    for wrong in [
        Live {
            inventory: 99,
            ..live
        },
        Live {
            tie: guid(2),
            ..live
        },
        Live {
            model: live.model ^ 1,
            ..live
        },
    ] {
        assert_eq!(
            g.register(at(0), a, Sample { live: wrong, ..obs }),
            Err(Error::Identity)
        );
    }
    let actions = g.register(at(1), a, obs).unwrap();
    assert!(actions.set_owned && actions.clear_stolen);
    assert_eq!(actions.remove_tracker, None);
    assert_eq!(g.register(at(1), a, obs).unwrap(), Actions::default());
    let mut observe = |ms, item| {
        g.register(
            at(ms),
            a,
            Sample {
                stolen: false,
                tracker: item,
                ..obs
            },
        )
        .unwrap()
    };
    let trackers = [
        0x8bc8_be8d,
        0x3a40_2c7e,
        0xbcd8_a25f,
        0x2147_f71c,
        0x6cfd_dd3e,
        0x499d_ebec,
    ];
    for (i, item) in trackers.into_iter().enumerate() {
        assert_eq!(
            observe(i as u64 + 2, item),
            Actions {
                remove_tracker: Some(item),
                ..Actions::default()
            }
        );
    }
    let item = trackers[5];
    assert_eq!(observe(3006, item).remove_tracker, None);
    assert_eq!(observe(3007, item).remove_tracker, Some(item));
    assert_eq!(observe(6007, item).remove_tracker, None);
    assert_eq!(observe(9007, item).remove_tracker, Some(item));
    assert_eq!(observe(9008, 0).remove_tracker, None);
    assert_eq!(observe(9009, item).remove_tracker, Some(item));
    assert_eq!(observe(9010, u32::MAX).remove_tracker, None);
    assert_eq!(g.wallet().count("bmx"), 1);
    let old = Record { flags: 0x20, ..a };
    assert_eq!(g.legacy(at(9011), old).unwrap(), Some(PARKED));
    assert_eq!(g.legacy(at(9012), old).unwrap(), None);
    assert!(g.legacy(at(9013), Record { flags: 0x30, ..a }).is_err());
    let last = Sample {
        tracker: item,
        ..obs
    };
    assert_eq!(
        g.register(at(u64::MAX), a, last).unwrap().remove_tracker,
        Some(item)
    );
    assert_eq!(
        g.register(at(u64::MAX), a, last).unwrap().remove_tracker,
        None
    );
}

#[test]
fn only_the_exact_personal_build_can_trigger_a_wheel_preset() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    for (name, count, digest, preset) in [
        ("coquette4", 126, 0x4e0f_ba66_b573_74f7, 0xfd43_4ea4),
        ("furia", 137, 0xc843_871f_e05a_1a34, FURIA_PRESET),
    ] {
        let mut g = fleet();
        let plan = g.plan(at(0), &cfg, name, &title).unwrap();
        let a = plan.parked(guid(1), 1);
        g.buy(at(0), &cfg, &title, plan.added(guid(1), 1), a)
            .unwrap();
        let live = Live {
            handle: [2, 4],
            inventory: OWNER.inventory,
            model: plan.quote().model,
            tie: a.guid,
        };
        let obs = |count, digest, speed| Sample {
            live,
            stolen: false,
            tracker: 0,
            parts: Some(Parts {
                count,
                digest,
                preset: Some(preset),
                speed,
                empty: true,
            }),
        };
        assert_eq!(
            g.register(at(1), a, obs(count, digest, 0.)).unwrap().preset,
            None
        );
        let page = g.valet(at(2), a, true, None).unwrap();
        g.request(at(3), page.ticket, a).unwrap();
        let active = a.personal();
        g.delivered(at(4), page.ticket, active, live).unwrap();
        let mut read = |ms, count, digest, speed| {
            g.register(at(ms), active, obs(count, digest, speed))
                .unwrap()
        };
        assert_eq!(read(5, count, digest ^ 1, 0.).preset, None);
        assert_eq!(read(1505, count, digest, 0.).preset, None);
        assert_eq!(read(1506, count, digest, 0.).preset, None);
        assert_eq!(read(3005, count, digest, 0.).preset, Some(preset));
        assert_eq!(read(4505, count, digest, 0.).preset, None);
    }
}

#[test]
fn furia_settles_only_once_after_exact_restoration_vacant_and_stationary() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let plan = g.plan(at(0), &cfg, "furia", &title).unwrap();
    let a = plan.parked(guid(1), 1);
    g.buy(at(0), &cfg, &title, plan.added(guid(1), 1), a)
        .unwrap();
    let live = Live {
        handle: [2, 4],
        inventory: OWNER.inventory,
        model: plan.quote().model,
        tie: a.guid,
    };
    let page = g.valet(at(1), a, true, None).unwrap();
    g.request(at(2), page.ticket, a).unwrap();
    g.delivered(at(3), page.ticket, a.personal(), live).unwrap();
    let mut read = |ms, parts| {
        g.register(
            at(ms),
            a.personal(),
            Sample {
                live,
                stolen: false,
                tracker: 0,
                parts: Some(parts),
            },
        )
        .unwrap()
    };
    let broken = Parts {
        count: 138,
        digest: 0x6abc_6f07_fcad_1f7d,
        preset: Some(FURIA_PRESET),
        speed: 0.,
        empty: true,
    };
    assert_eq!(read(4, broken).preset, None);
    assert_eq!(read(1504, broken).preset, Some(FURIA_PRESET));
    let fixed = Parts {
        count: 148,
        digest: 0x59e8_141e_9488_7de2,
        ..broken
    };
    assert!(
        !read(
            3004,
            Parts {
                speed: f32::NAN,
                ..fixed
            }
        )
        .settle
    );
    assert!(
        !read(
            4504,
            Parts {
                empty: false,
                ..fixed
            }
        )
        .settle
    );
    assert!(
        !read(
            6004,
            Parts {
                speed: 0.11,
                ..fixed
            }
        )
        .settle
    );
    assert!(read(7504, fixed).settle);
    assert!(!read(9004, fixed).settle);
    assert_eq!(
        Parts::fingerprint(&mut [3, 2, 1]),
        Parts::fingerprint(&mut [1, 2, 3])
    );
    assert_eq!(Parts::fingerprint(&mut [1; 257]), None);
}

#[test]
fn stock_pumper_world_alias_does_not_relax_the_inventory_check() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let plan = g.plan(at(0), &cfg, "firetruk", &title).unwrap();
    // The test wallet cannot pay the default price. A free override still requires a genuine GUID.
    let mut cfg = Config::new(&cat);
    cfg.parse("firetruk=0", &mut |_| {});
    let a = plan.parked(guid(1), 1);
    assert_eq!(
        g.buy(at(0), &cfg, &title, plan.added(guid(1), 1), a),
        Err(Error::Stale)
    );
    let plan = g.plan(at(1), &cfg, "firetruk", &title).unwrap();
    g.buy(at(1), &cfg, &title, plan.added(guid(1), 1), a)
        .unwrap();
    let mut sample = Sample {
        live: Live {
            handle: [2, 4],
            inventory: OWNER.inventory,
            model: 0x9f17_4535_f077_6a5b,
            tie: guid(2),
        },
        stolen: false,
        tracker: 0,
        parts: None,
    };
    assert_eq!(g.register(at(2), a, sample), Err(Error::Identity));
    sample.live.tie = guid(1);
    assert!(g.register(at(3), a, sample).unwrap().set_owned);
    assert_eq!(g.register(at(4), a, sample).unwrap(), Actions::default());
}
