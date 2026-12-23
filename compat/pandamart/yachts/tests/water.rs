//! The delivery watch of shopwater.rs: arming, the Request visit, two dry samples, the
//! correction decision, the readback and the explicit recall. No craft is ever spawned here.
mod common;
use common::*;
use pandamart_yachts::*;
use std::sync::LazyLock;

const KEY: u32 = YACHTS[0].key;
const HULL: Entity = [1, 2];
const P: Point = [0.0, 0.0, 2.2];

fn facts() -> Facts {
    Facts {
        wet: true,
        seats: 2,
        attached: false,
        occupied: false,
        speed: 0.0,
        solid: false,
        mission: true,
        population: DELIVERY_POPULATION,
    }
}

#[test]
fn only_the_exact_new_personal_order_arms_once() {
    let mut watch = Watch::default();
    let parked = (ID, KEY, false);
    let active = (ID, KEY, true);
    let another = ([0x8000_0000, 0, 11, 18], KEY, true);
    watch.refresh(at(0), [active]); // load with boat already deployed
    watch.refresh(at(1500), [active]);
    assert!(!watch.pending());
    watch.refresh(at(3000), [parked]);
    watch.refresh(at(4500), [parked, another]);
    assert!(!watch.pending());
    watch.refresh(at(6000), [active, another]);
    assert!(watch.expects(ID, KEY));
    assert!(!watch.expects(ID, YACHTS[1].key));
    assert!(!watch.expects(another.0, KEY));
    watch.refresh(at(6000 + DROP_WINDOW), [active]);
    assert!(!watch.pending()); // cannot move it later when the player beaches it
    watch.refresh(at(40_000), [parked]);
    watch.refresh(at(41_500), [active]);
    assert!(watch.pending());
    watch.refresh(at(43_000), [parked]);
    assert!(!watch.pending());
    watch.refresh(at(44_500), [(ID, 0x2077_09b7, true)]);
    assert!(!watch.pending());
}

#[test]
fn a_personal_resend_needs_a_real_dispatch_and_a_new_arrival() {
    let boat = (ID, KEY);
    let p = [10.0, 10.0, 1.0];
    let start = || {
        let mut w = Watch::default();
        w.refresh(at(0), [(ID, KEY, true)]);
        for t in [1200, 2700] {
            w.phone(at(t), p, Screen::MyVehicles, &[boat], 0);
        }
        w
    };
    // Not Away, no close stamp, a late stamp, a moved player or a slow close: no dispatch.
    for (screen, stamp, pos, t) in [
        (Screen::MyVehicles, 3000, p, 4100),
        (Screen::Away, 0, p, 4100),
        (Screen::Away, 600, p, 4100),
        (Screen::Away, 3000, [10.0, 25.0, 1.0], 4100),
        (Screen::Away, 3000, p, 9500),
    ] {
        let mut w = start();
        w.phone(at(t), pos, screen, &[], stamp);
        assert!(!w.first_appearance(boat), "{screen:?} {stamp} {t}");
    }
    let mut w = start();
    w.phone(at(4100), p, Screen::Away, &[], 3000);
    assert!(w.pending(), "dispatched: the first appearance is awaited");
    assert!(w.first_appearance(boat));
    assert!(!w.first_appearance(boat));
    assert!(!w.pending());
    // Seeing it listed while browsing excludes it from the entire request.
    let mut w = start();
    w.phone(at(2800), p, Screen::MyVehicles, &[boat], 0);
    w.phone(at(2900), p, Screen::MyVehicles, &[], 0);
    w.phone(at(4100), p, Screen::Away, &[], 3000);
    assert!(!w.first_appearance(boat));
}

#[test]
fn same_dry_empty_yacht_twice_before_correcting() {
    let p = [0.0, 0.0, 2.2];
    for y in &YACHTS {
        let new = || Drop::new((ID, y.key), 30_000);
        let mut pending = new();
        assert_eq!(pending.sample(1_500, [1, 2], p, true), Decision::Wait);
        assert_eq!(pending.sample(1_500, [1, 2], p, true), Decision::Wait);
        assert_eq!(pending.sample(3_000, [1, 2], p, true), Decision::Correct);
        assert_eq!(new().sample(1_500, [1, 2], p, false), Decision::Leave);
        assert_eq!(pending.sample(3_000, [1, 2], p, false), Decision::Leave);
        assert_eq!(pending.sample(3_000, [1, 3], p, true), Decision::Leave);
        assert_eq!(
            pending.sample(3_000, [1, 2], [3.0, 0.0, 2.2], true),
            Decision::Leave
        );
        assert_eq!(pending.sample(7_000, [1, 2], p, true), Decision::Leave);
    }
}

/// Poll the watch for `(ID, KEY)` at hull `HULL` with the player at `player`.
fn poll(
    w: &mut Watch,
    ms: u64,
    ready: bool,
    facts: Facts,
    player: Point,
    near: &[Near],
    clear: &mut Clearance,
) -> Correction {
    w.poll(&mut Polling {
        f: at(ms),
        ready,
        order: (ID, KEY),
        hull: HULL,
        player,
        pos: P,
        facts,
        near,
        clear,
    })
}

const MARINA: Point = [BERTHS[0].boat[0], BERTHS[0].boat[1], 0.0];
const BESIDE: Point = [BERTHS[0].boat[0] + 14.0, BERTHS[0].boat[1], 2.0];

/// A Request's visit: two samples on My Vehicles, then the app closed while Away.
fn requested() -> Watch {
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, true)]);
    w.phone(at(1000), P, Screen::MyVehicles, &[(ID, KEY)], 0);
    w.phone(at(1500), P, Screen::MyVehicles, &[(ID, KEY)], 0);
    w.phone(at(2000), P, Screen::Away, &[], 1800);
    assert!(w.pending());
    w
}

#[test]
fn a_first_appearance_needs_the_games_delivery_flags() {
    let mut clear = |_: Point, _: f32| Some(1.0);
    // Not the game's own delivery: the request is spent and nothing is armed. One shot, as v7.
    for wrong in [
        Facts {
            mission: false,
            ..facts()
        },
        Facts {
            population: 7,
            ..facts()
        },
    ] {
        let mut w = requested();
        assert_eq!(
            poll(&mut w, 2500, true, wrong, BESIDE, &[], &mut clear),
            Correction::None
        );
        assert!(!w.pending(), "{wrong:?}");
    }
    let mut w = requested();
    assert_eq!(
        poll(&mut w, 2700, true, facts(), BESIDE, &[], &mut clear),
        Correction::None
    );
    assert!(w.pending(), "armed as a drop for 9 s");
    assert_eq!(w.waiting().len(), 1);
    // After the first-appearance window the watch does not arm anything seen later.
    let mut w = requested();
    w.phone(at(9000), P, Screen::Away, &[], 1800);
    assert!(!w.pending());
}

#[test]
fn an_unoccupied_delivery_in_water_is_left_and_associated_without_a_move() {
    let mut clear = |_: Point, _: f32| Some(1.0);
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    assert!(w.expects(ID, KEY));
    // First poll: the handle is recorded and an unoccupied craft is given a tick to settle.
    assert_eq!(
        poll(&mut w, 2000, true, facts(), BESIDE, &[], &mut clear),
        Correction::None
    );
    // Second poll: wet is never eligible, so the watch leaves at once and associates it.
    assert_eq!(
        poll(&mut w, 2600, true, facts(), BESIDE, &[], &mut clear),
        Correction::Left {
            yacht: Some(0),
            collect: true
        }
    );
    assert!(!w.pending());
    // Someone aboard: the first poll already leaves it; associated but not collected.
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    let occupied = Facts {
        occupied: true,
        speed: 3.0,
        ..facts()
    };
    assert_eq!(
        poll(&mut w, 2000, true, occupied, BESIDE, &[], &mut clear),
        Correction::Left {
            yacht: Some(0),
            collect: false
        }
    );
    assert!(!w.pending());
}

#[test]
fn a_dry_delivery_is_moved_to_clear_water_once_and_only_a_near_readback_associates() {
    let mut clear = |_: Point, _: f32| Some(1.2);
    let dry = Facts {
        wet: false,
        solid: true,
        ..facts()
    };
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    assert_eq!(
        poll(&mut w, 2000, true, dry, BESIDE, &[], &mut clear),
        Correction::None,
        "handle recorded"
    );
    assert_eq!(
        poll(&mut w, 2600, true, dry, BESIDE, &[], &mut clear),
        Correction::None,
        "first dry sample"
    );
    assert_eq!(
        poll(&mut w, 3500, true, dry, BESIDE, &[], &mut clear),
        Correction::None,
        "under a second later"
    );
    let Correction::Move {
        at: landing,
        yaw,
        location,
    } = poll(&mut w, 3700, true, dry, BESIDE, &[], &mut clear)
    else {
        panic!("two dry samples correct")
    };
    assert_eq!(landing, [MARINA[0], MARINA[1], 1.7]);
    assert_eq!(yaw, 0.0);
    assert_eq!(location, BERTHS[0].name);
    assert!(!w.pending());
    assert_eq!(w.moved([0.0; 3], landing), Err(Error::Unreadable));
    w.moved([landing[0] + 1.9, landing[1], landing[2]], landing)
        .unwrap();
    // Another yacht nearby rules out the marina: the rings find the waterfront south of it.
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    let near = [Near {
        model: YACHTS[1].model_key(),
        at: [MARINA[0] + 30.0, MARINA[1], 0.0],
        entry: 9,
    }];
    let mut south = |p: Point, _: f32| (p[1] < MARINA[1]).then_some(0.3);
    assert_eq!(
        poll(&mut w, 2000, true, dry, BESIDE, &near, &mut south),
        Correction::None
    );
    assert_eq!(
        poll(&mut w, 2600, true, dry, BESIDE, &near, &mut south),
        Correction::None
    );
    let Correction::Move {
        at: landing,
        location,
        ..
    } = poll(&mut w, 3700, true, dry, BESIDE, &near, &mut south)
    else {
        panic!("the waterfront is clear")
    };
    assert_eq!(location, "the waterfront");
    assert!(landing[1] < MARINA[1]);
    // No clear water anywhere: refused, never a forced move.
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    let mut none = |_: Point, _: f32| None;
    assert_eq!(
        poll(&mut w, 2000, true, dry, BESIDE, &near, &mut none),
        Correction::None
    );
    assert_eq!(
        poll(&mut w, 2600, true, dry, BESIDE, &near, &mut none),
        Correction::None
    );
    assert_eq!(
        poll(&mut w, 3700, true, dry, BESIDE, &near, &mut none),
        Correction::Refused
    );
    assert!(!w.pending());
}

#[test]
fn a_stale_owner_or_an_unready_save_moves_nothing() {
    let mut clear = |_: Point, _: f32| Some(1.2);
    let dry = Facts {
        wet: false,
        solid: true,
        ..facts()
    };
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    assert_eq!(
        poll(&mut w, 2000, true, dry, BESIDE, &[], &mut clear),
        Correction::None
    );
    assert_eq!(
        poll(&mut w, 2600, true, dry, BESIDE, &[], &mut clear),
        Correction::None
    );
    assert_eq!(
        poll(&mut w, 3700, false, dry, BESIDE, &[], &mut clear),
        Correction::None,
        "not ready"
    );
    assert!(!w.pending(), "the drop was consumed without a move");
    // The craft moved between the samples: never re-armed.
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    assert_eq!(
        poll(&mut w, 2000, true, dry, BESIDE, &[], &mut clear),
        Correction::None
    );
    assert_eq!(
        poll(&mut w, 2600, true, dry, BESIDE, &[], &mut clear),
        Correction::None
    );
    assert_eq!(
        poll(
            &mut w,
            3700,
            true,
            Facts { speed: 2.0, ..dry },
            BESIDE,
            &[],
            &mut clear
        ),
        Correction::Left {
            yacht: None,
            collect: false
        }
    );
    // A new generation drops the watch with the registration.
    let mut w = Watch::default();
    w.refresh(at(0), [(ID, KEY, false)]);
    w.refresh(at(1000), [(ID, KEY, true)]);
    let other = Frame {
        owner: Owner {
            generation: 2,
            ..OWNER
        },
        ms: 2000,
    };
    let mut p = Polling {
        f: other,
        ready: true,
        order: (ID, KEY),
        hull: HULL,
        player: BESIDE,
        pos: P,
        facts: dry,
        near: &[],
        clear: &mut clear,
    };
    assert_eq!(w.poll(&mut p), Correction::None);
    assert!(!w.pending());
}

fn seen() -> Seen {
    Seen {
        handle: HULL,
        at: [-7500.0, -5900.0, 0.5],
        entry: 4,
        model: YACHTS[0].model_key(),
        unattended: true,
        tie: Some((7, ID)),
    }
}

fn valet<'a, 'c>(clear: &'a mut Clearance<'c>) -> Valet<'a, 'c> {
    let [x, edge, _] = PIER_END;
    Valet {
        f: at(50_000),
        key: KEY,
        model: YACHTS[0].model_key(),
        has_dock: true,
        last_request_ms: 0,
        player: [x, edge + 3.0, 1.5],
        in_vehicle: false,
        inventory: 7,
        purchase: Some(ID),
        pool: &*POOL,
        busy: false,
        clear,
    }
}

static POOL: LazyLock<[Seen; 1]> = LazyLock::new(|| [seen()]);

#[test]
fn recall_needs_the_island_one_tied_unattended_hull_and_a_free_yacht() {
    let [x, edge, _] = PIER_END;
    let mut clear = |_: Point, _: f32| Some(0.25);
    let Recall::Move { hull, at, yaw } = recall(&mut valet(&mut clear)) else {
        panic!("a free yacht at the island recalls")
    };
    assert_eq!(hull, HULL);
    assert_eq!(at, [x, edge - 6.0, 0.75]);
    assert_eq!(yaw, std::f32::consts::FRAC_PI_2);
    assert_eq!(
        at[1] - 5.0,
        edge - 11.0,
        "the widest hull clears the pontoon by a metre"
    );
    // Every refusal leaves the normal Request intact.
    let base = seen();
    let other_tie = [Seen {
        tie: Some((8, ID)),
        ..base
    }];
    let attended = [Seen {
        unattended: false,
        ..base
    }];
    let two = [base, Seen { entry: 5, ..base }];
    let moored = [
        base,
        Seen {
            handle: [9, 9],
            entry: 6,
            at: [x, edge - 7.0, 0.0],
            model: 0x1234,
            unattended: true,
            tie: None,
        },
    ];
    for case in 0..11 {
        let mut clear = |_: Point, _: f32| Some(0.25);
        let mut v = valet(&mut clear);
        match case {
            0 => v.has_dock = false,
            1 => v.last_request_ms = 50_000 - DROP_WINDOW + 1,
            2 => v.player = [x + 40.0, edge, 1.5],
            3 => v.in_vehicle = true,
            4 => v.purchase = None,
            5 => v.busy = true,
            6 => v.key = 0x31cd_4faf,
            7 => v.pool = &other_tie,
            8 => v.pool = &attended,
            9 => v.pool = &two,
            _ => v.pool = &moored,
        }
        assert_eq!(recall(&mut v), Recall::Leave, "{case}");
    }
    let mut none = |_: Point, _: f32| None;
    let mut v = valet(&mut none);
    assert_eq!(recall(&mut v), Recall::Leave, "no open water at the dock");
    // A Request exactly DROP_WINDOW ago is old enough again.
    let mut clear = |_: Point, _: f32| Some(0.25);
    let mut v = valet(&mut clear);
    v.last_request_ms = 50_000 - DROP_WINDOW;
    assert!(matches!(recall(&mut v), Recall::Move { .. }));
}
