//! The slice 12 review: branch by branch against v7. Each test names the v7 line it holds.
mod common;
use common::*;
use pandamart_homes::way::{BELVILLE, EAST_GRACE, STAR_POINT, WAYS};
use pandamart_services::*;

fn name(home: u32) -> &'static str {
    WAYS.iter().find(|w| w.key == home).unwrap().name
}

/// The spawn of `model`, with the heading the fake host gave it.
fn spawn(r: &Rig, model: &str) -> [f32; 4] {
    r.seen
        .iter()
        .find_map(|i| match i {
            Intent::Spawn { model: m, at, .. } if *m == model => Some(*at),
            _ => None,
        })
        .unwrap_or_else(|| panic!("no {model} spawned; said {:?}", r.said))
}

/// v7 heads a spawned vehicle with `bearing(spawn, target)`: its forward vector,
/// `(-sin h, cos h)`, points at the place it is about to be driven to.
fn faces(at: [f32; 4], target: [f32; 3]) -> bool {
    let h = at[3].to_radians();
    let forward = [-h.sin(), h.cos()];
    let dx = target[0] - at[0];
    let dy = target[1] - at[1];
    let d = dx.hypot(dy);
    d > 1.0 && (forward[0] * dx + forward[1] * dy) / d > 0.99
}

// shoprides.rs `approach`: `h = (p[0] - pickup[0]).atan2(pickup[1] - p[1])`.
#[test]
fn a_car_is_spawned_facing_the_pickup_curb() {
    let mut r = rig();
    r.services.ask(Ride::Chauffeur).unwrap();
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Driver)
    });
    let curb = [0.0, 0.0, FLOOR];
    let at = spawn(&r, "schafter3");
    assert!((at[0] - 16.0).abs() < 0.01 && (at[1] - curb[1]).abs() < 0.01);
    assert!(
        faces(at, curb),
        "heading {} faces away from the curb",
        at[3]
    );
}

// The armored unit takes the same ring (shoprides.rs `approach`, patient branch).
#[test]
fn an_armored_truck_is_spawned_facing_the_patients_curb() {
    let mut r = covered();
    r.scene.level = door(BELVILLE)[2] - 0.5;
    r.scene.player = [
        door(BELVILLE)[0] + 90.0,
        door(BELVILLE)[1],
        door(BELVILLE)[2] + 0.5,
    ];
    r.health = 40;
    r.step();
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Driver)
    });
    let curb = [door(BELVILLE)[0] + 90.0, door(BELVILLE)[1], r.scene.level];
    let at = spawn(&r, "stockade");
    assert!(faces(at, curb), "heading {} faces away", at[3]);
}

// shopdealertruck.rs `approach`: `h = (p[0] - x).atan2(y - p[1])` with (x, y) the curb.
#[test]
fn the_dealer_truck_is_spawned_facing_the_curb() {
    let mut r = rig();
    r.services.ask_dealer().unwrap();
    r.until(60_000, |r| {
        r.services.visit_phase() == Some(VisitPhase::Driver)
    });
    let curb = [0.0, 0.0, FLOOR];
    let at = spawn(&r, "stockade");
    assert!((distance(at, curb) - 36.0).abs() < 0.01, "{at:?}");
    assert!(faces(at, curb), "heading {} faces away", at[3]);
}

fn distance(a: [f32; 4], b: [f32; 3]) -> f32 {
    (a[0] - b[0]).hypot(a[1] - b[1])
}

fn covered() -> Rig {
    let mut r = rig();
    r.insure();
    r.run(100);
    r
}

// shoprides.rs `live` and shopdealertruck.rs `live`.
#[test]
fn the_phone_rows_name_their_service_its_button_and_its_block() {
    let mut r = rig();
    assert_eq!(Ride::Chauffeur.key(), 0x5254_0001);
    assert_eq!(Ride::Helicopter.key(), 0x5254_0002);
    assert_eq!(Ride::Chauffeur.name(), "Chauffeur");
    assert_eq!(Ride::Helicopter.name(), "Helicopter pickup");
    assert_eq!(Ride::Chauffeur.detail().1, "schafter3");
    assert_eq!(Ride::Helicopter.detail().1, "swift");
    let rows = r.services.ride_rows(true);
    assert_eq!(rows[0].button, Some("Call chauffeur"));
    assert_eq!(rows[1].button, Some("Call helicopter"));
    assert!(
        rows.iter()
            .all(|row| !row.disabled && row.price == Some("No charge"))
    );
    assert!(r.services.ride_rows(false).iter().all(|row| row.disabled));
    let dealer = r.services.dealer_row(true);
    assert_eq!(
        (dealer.button, dealer.price, dealer.disabled),
        (Some("Call dealer"), Some("No charge"), false)
    );
    assert!(r.services.dealer_row(false).disabled);
    // A booked chauffeur: its own row cancels, the helicopter and the dealer wait.
    r.services.ask(Ride::Chauffeur).unwrap();
    r.step();
    let rows = r.services.ride_rows(true);
    assert_eq!(rows[0].button, Some("Cancel ride"));
    assert!(!rows[0].disabled);
    assert_eq!(rows[1].button, Some("Ride in progress"));
    assert!(rows[1].disabled);
    let dealer = r.services.dealer_row(true);
    assert_eq!(
        (dealer.button, dealer.disabled),
        (Some("Ride in progress"), true)
    );
    // A called dealer: its row dismisses; a ride may still be called.
    let mut r = rig();
    r.services.ask_dealer().unwrap();
    r.step();
    assert!(r.services.visit_phase().is_some());
    let dealer = r.services.dealer_row(true);
    assert_eq!(
        (dealer.button, dealer.disabled),
        (Some("Dismiss dealer"), false)
    );
    assert!(r.services.ride_rows(true).iter().all(|row| !row.disabled));
    assert!(r.services.dealer_row(false).disabled);
}

// shopmed.rs `listing` and `eligibility`.
#[test]
fn the_pandamed_row_shows_the_address_or_links_owned_homes_and_blocks_without_one() {
    let mut r = rig();
    assert_eq!(POLICY_KEY, 0x504d_4d01);
    // Not covered with an owned main home: the price button and the address it will use.
    let row = r.services.policy.live(true, r.homes());
    assert_eq!(
        row,
        Live {
            lines: vec![Line::RecoveryAddress(name(BELVILLE))],
            ..Live::default()
        }
    );
    assert_eq!(
        r.services.policy.live(false, r.homes()).price,
        Some("Loading")
    );
    assert!(r.services.policy.live(false, r.homes()).disabled);
    for main in [None, Some(STAR_POINT)] {
        r.main = main;
        let row = r.services.policy.live(true, r.homes());
        assert!(row.disabled && row.price.is_none());
        assert_eq!(
            row.links,
            [(BELVILLE, name(BELVILLE)), (EAST_GRACE, name(EAST_GRACE))]
        );
        assert_eq!(row.lines, [Line::ChooseMainHome]);
    }
    // Nothing eligible at all.
    let row = r.services.policy.live(
        true,
        Homes {
            main: None,
            owns: &|_| false,
        },
    );
    assert_eq!(row.lines, [Line::NeedHome]);
    assert!(row.links.is_empty());
    // Covered: the address once a main home is set, paused until then.
    r.main = Some(BELVILLE);
    r.insure();
    r.main = None;
    let row = r.services.policy.live(true, r.homes());
    assert_eq!(row.price, Some("Owned"));
    assert_eq!(row.lines, [Line::CoveragePaused, Line::ChooseMainHome]);
    r.main = Some(EAST_GRACE);
    let row = r.services.policy.live(true, r.homes());
    assert_eq!(row.price, Some("Owned"));
    assert_eq!(row.lines, [Line::RecoveryAddress(name(EAST_GRACE))]);
    assert!(row.links.is_empty() && row.disabled);
}

// shopair.rs `Flight::marker`: no landing pin once the aircraft has landed, none after.
#[test]
fn the_landing_pin_is_only_shown_while_flying_to_a_far_pad() {
    let mut r = rig();
    r.services.ask(Ride::Helicopter).unwrap();
    r.run(1_000);
    assert!(
        r.services.landing_marker().is_none(),
        "still searching here"
    );
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    assert!(r.services.pickup_marker().is_some());
    assert!(
        r.services.landing_marker().is_none(),
        "the pad is next to the caller"
    );
    r.services.ask(Ride::Helicopter).unwrap();
    r.until(5_000, |r| r.services.current_ride().is_none());
    assert!(r.services.pickup_marker().is_none());
    assert!(r.services.landing_marker().is_none());
}

// shopair.rs `Flight::marker`: a pad over 25 m from the caller gets its own pin.
#[test]
fn a_far_pickup_pad_gets_its_own_pin_until_the_landing() {
    let mut r = rig();
    r.scene.blocked = true;
    r.services.ask(Ride::Helicopter).unwrap();
    // Past the second ring (13 m and 19 m) before any spot is clear.
    r.run(3_000);
    r.scene.blocked = false;
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Approach)
    });
    let pad = r.services.landing_marker().expect("a far pad is pinned");
    assert!(pad[0].hypot(pad[1]) > 25.0, "{pad:?}");
    assert!(r.services.pickup_marker().is_some());
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    assert!(r.services.landing_marker().is_none(), "landed");
}

// shopair.rs `tick`: another save clears the streaming focus only if the flight holds it.
#[test]
fn another_save_releases_the_streaming_focus_only_when_a_flight_holds_it() {
    let cleared = |r: &Rig| r.out.iter().any(|i| matches!(i, Intent::ClearFocus));
    let mut r = rig();
    r.step();
    r.owner.generation += 1;
    r.step();
    assert!(!cleared(&r), "nothing of ours to release: {:?}", r.out);
    r.services.ask(Ride::Helicopter).unwrap();
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    let pad = r.thing("swift").unwrap().1.body.pos;
    r.scene.player = [pad[0] + 10.0, pad[1], 3.0];
    r.step();
    r.press = Some(Channel::Ride);
    r.step();
    r.until(300_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::LineUp)
    });
    r.owner.generation += 1;
    r.step();
    assert!(cleared(&r), "{:?}", r.out);
    assert!(r.services.current_ride().is_none());
}

// shopair.rs `descend`: ON_GROUND is applied before the touchdown is confirmed, so an
// aircraft that has not settled is snapped again on every tick it is waited for.
#[test]
fn an_unsettled_drop_off_keeps_being_put_on_the_ground() {
    let mut r = rig();
    r.services.ask(Ride::Helicopter).unwrap();
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    let (heli, thing) = r.thing("swift").unwrap();
    r.scene.player = [thing.body.pos[0] + 10.0, thing.body.pos[1], 3.0];
    r.step();
    r.press = Some(Channel::Ride);
    r.step();
    r.until(300_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Descent)
    });
    let settling = |r: &Rig| {
        r.out
            .iter()
            .any(|i| matches!(i, Intent::Prompt(_, Some(Prompt::Settling))))
    };
    for _ in 0..2_000 {
        r.step();
        if settling(&r) {
            assert!(
                r.out
                    .iter()
                    .any(|i| matches!(i, Intent::OnGround(e) if *e == heli)),
                "{:?}",
                r.out
            );
            return;
        }
        // The aircraft reads back well above where it was put.
        r.scene.things.get_mut(&heli[0]).unwrap().body.pos[2] += 10.0;
    }
    panic!("never waited for the touchdown; said {:?}", r.said);
}
