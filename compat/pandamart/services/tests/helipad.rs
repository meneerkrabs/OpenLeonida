//! The Panda Key helipad: the first candidate when its deed is owned, on its own slab.
mod common;
use common::*;
use pandamart_island::deed::{DOCK, HELIPAD, KEY, MANSION, SECURITY, SITE};
use pandamart_island::scenery::PAD;
use pandamart_services::*;

/// Soil below the slab (the survey: 2.2 to 2.4 m).
const SOIL: f32 = 2.3;

fn owned(helipad: bool) -> Deeds {
    let mut d = Deeds::default();
    for key in [KEY, MANSION, DOCK, SECURITY] {
        d.buy(key);
    }
    if helipad {
        d.buy(HELIPAD);
    }
    d
}

/// On the island's marker, calling for a flight to the mainland.
fn caller(helipad: bool, slab: bool) -> Rig {
    let mut r = rig();
    r.scene.level = SOIL;
    r.scene.player = [SITE[0], SITE[1], SOIL + 1.0];
    r.scene.slab = slab;
    r.deeds = owned(helipad);
    r.waypoint = Some([SITE[0] + 900.0, SITE[1], 2.0]);
    r.services.ask(Ride::Helicopter).unwrap();
    r
}

/// Called on the mainland, with the waypoint on the island marker, 36 m from the pad.
fn inbound(helipad: bool, slab: bool) -> Rig {
    let mut r = rig();
    r.scene.level = SOIL;
    r.scene.player = [SITE[0] + 900.0, SITE[1], SOIL + 1.0];
    r.scene.slab = slab;
    r.deeds = owned(helipad);
    r.waypoint = Some(SITE);
    r.services.ask(Ride::Helicopter).unwrap();
    r
}

fn waiting(r: &Rig) -> bool {
    r.services.flight_phase() == Some(FlightPhase::Waiting)
}

fn heli(r: &Rig) -> Point {
    r.thing("swift").unwrap().1.body.pos
}

fn over_pad(p: Point) -> bool {
    (p[0] - PAD[0]).hypot(p[1] - PAD[1]) < 0.5
}

/// The skids' height above the surface they stand on (model bounds -1.5, plus 0.08).
fn on(p: Point, floor: f32) -> bool {
    (p[2] - floor - 1.58).abs() < 0.1
}

fn prompted(r: &Rig, f: impl Fn(Prompt) -> bool) -> bool {
    r.count(|i| matches!(i, Intent::Prompt(_, Some(p)) if f(*p))) > 0
}

fn board_and_arrive(r: &mut Rig) {
    let p = heli(r);
    r.scene.player = [p[0] + 10.0, p[1], p[2]];
    r.step();
    r.press = Some(Channel::Ride);
    r.step();
    r.until(300_000, |r| r.services.current_ride().is_none());
}

#[test]
fn an_owned_pad_with_its_slab_takes_the_pickup() {
    let mut r = caller(true, true);
    r.until(60_000, waiting);
    let p = heli(&r);
    assert!(over_pad(p) && on(p, PAD[2]), "{p:?}");
    // The ground snap would settle the aircraft on the soil below the slab.
    assert_eq!(r.count(|i| matches!(i, Intent::OnGround(_))), 0);
}

#[test]
fn without_the_deed_the_pickup_is_an_ordinary_site() {
    let mut r = caller(false, true);
    r.until(60_000, waiting);
    let p = heli(&r);
    assert!(!over_pad(p) && on(p, SOIL), "{p:?}");
    assert_eq!(r.count(|i| matches!(i, Intent::OnGround(_))), 1);
}

#[test]
fn a_slab_that_is_not_made_is_waited_for_and_then_passed_over() {
    let mut r = caller(true, false);
    r.run(4_000);
    assert!(prompted(&r, |p| matches!(p, Prompt::PadWaiting)));
    assert_eq!(r.count(|i| matches!(i, Intent::Spawn { .. })), 0);
    r.until(60_000, waiting);
    let p = heli(&r);
    assert!(!over_pad(p) && on(p, SOIL), "{p:?}");
}

#[test]
fn a_slab_that_streams_in_late_still_gets_the_aircraft() {
    let mut r = caller(true, false);
    r.run(3_000);
    r.scene.slab = true;
    r.until(60_000, waiting);
    let p = heli(&r);
    assert!(over_pad(p) && on(p, PAD[2]), "{p:?}");
}

#[test]
fn a_slab_that_disappears_on_the_way_down_sends_it_elsewhere() {
    let mut r = caller(true, true);
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Approach)
    });
    r.scene.slab = false;
    r.until(60_000, waiting);
    assert!(r.heard("Pickup area blocked. Looking for another landing spot."));
    assert!(!over_pad(heli(&r)));
}

#[test]
fn an_owner_standing_on_the_pad_is_asked_to_step_off() {
    let mut r = caller(true, true);
    r.scene.player = [PAD[0] + 2.0, PAD[1], PAD[2] + 1.0];
    r.run(5_000);
    assert!(prompted(
        &r,
        |p| matches!(p, Prompt::StepOffPad(m) if m >= 11.0)
    ));
    assert_eq!(r.count(|i| matches!(i, Intent::Spawn { .. })), 0);
    r.scene.player = [SITE[0], SITE[1], SOIL + 1.0];
    r.until(60_000, waiting);
    assert!(over_pad(heli(&r)));
}

/// The only road is 30 m off and there is no footpath and no open field: an ordinary search
/// ends up beside the road. The owned pad is taken instead.
#[test]
fn a_flight_to_the_island_lands_on_the_pad_instead_of_by_the_road() {
    let road = [SITE[0] + 60.0, SITE[1], 6.0];
    for (helipad, expect_pad) in [(true, true), (false, false)] {
        let mut r = inbound(helipad, true);
        // Too high for an open field: only road access counts off the pad.
        r.scene.level = 6.0;
        r.scene.player[2] = 7.0;
        r.until(60_000, waiting);
        r.scene.only_road = Some(road);
        board_and_arrive(&mut r);
        assert!(r.heard("Flight complete."), "{:?}", r.said);
        let p = heli(&r);
        assert_eq!(over_pad(p), expect_pad, "{p:?}");
        if expect_pad {
            assert!(on(p, PAD[2]), "{p:?}");
        } else {
            assert!((p[0] - road[0]).hypot(p[1] - road[1]) <= 45.0, "{p:?}");
        }
    }
}

#[test]
fn a_drop_off_without_the_slab_waits_and_lands_beside_it() {
    let mut r = inbound(true, false);
    r.until(60_000, waiting);
    board_and_arrive(&mut r);
    assert!(r.heard("Flight complete."), "{:?}", r.said);
    let p = heli(&r);
    assert!(!over_pad(p) && on(p, SOIL), "{p:?}");
}

#[test]
fn a_drop_off_waits_for_a_slab_that_streams_in_late() {
    let mut r = inbound(true, false);
    r.until(60_000, waiting);
    let p = heli(&r);
    r.scene.player = [p[0] + 10.0, p[1], p[2]];
    r.step();
    r.press = Some(Channel::Ride);
    r.step();
    r.until(300_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::SearchLanding)
    });
    r.run(3_500);
    assert_eq!(r.services.flight_phase(), Some(FlightPhase::SearchLanding));
    r.scene.slab = true;
    r.until(300_000, |r| r.services.current_ride().is_none());
    let p = heli(&r);
    assert!(over_pad(p) && on(p, PAD[2]), "{p:?}");
}
