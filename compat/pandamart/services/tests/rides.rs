//! The shared booking: chauffeur and helicopter, busy, blocked landing and timeouts.
mod common;
use common::*;
use pandamart_services::*;

#[test]
fn a_chauffeur_picks_up_drives_to_the_waypoint_and_hands_the_car_back() {
    let mut r = rig();
    let funds = r.wallet.funds();
    r.services.ask(Ride::Chauffeur).unwrap();
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
    let (car, thing) = r.thing("schafter3").unwrap();
    r.scene.player = [thing.body.pos[0] + 2.0, thing.body.pos[1], 3.0];
    r.step();
    r.press = Some(Channel::Chauffeur);
    r.step();
    r.until(5_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Driving)
    });
    assert!(matches!(r.scene.player_seat, Some((c, seat)) if c == car && seat == 1));
    r.until(200_000, |r| r.services.current_ride().is_none());
    assert!(r.heard("You have arrived."), "{:?}", r.said);
    assert!((r.scene.player[0] - 600.0).abs() < 20.0);
    assert!(r.scene.player_seat.is_none());
    assert_eq!(r.count(|i| matches!(i, Intent::NoLongerNeeded(_))), 2);
    assert_eq!(r.count(|i| matches!(i, Intent::Request(_))), 2);
    assert_eq!(r.count(|i| matches!(i, Intent::Release(_))), 2);
    assert_eq!(r.count(|i| matches!(i, Intent::Delete(_))), 0);
    assert_eq!(r.wallet.funds(), funds, "rides are free");
}

#[test]
fn a_helicopter_lands_boards_flies_and_gives_one_parachute() {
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
    assert!(matches!(r.scene.player_seat, Some((c, 0)) if c == heli));
    r.until(300_000, |r| r.services.current_ride().is_none());
    assert!(r.heard("Flight complete."), "{:?}", r.said);
    assert!((r.scene.player[0] - 600.0).abs() < 100.0);
    assert_eq!(r.bag.parachute, 1);
    assert_eq!(r.count(|i| matches!(i, Intent::Delete(_))), 0);
}

#[test]
fn cancelling_in_the_air_returns_to_the_pickup_point() {
    let mut r = rig();
    r.services.ask(Ride::Helicopter).unwrap();
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    let pad = r.thing("swift").unwrap().1.body.pos;
    r.scene.player = [pad[0] + 10.0, pad[1], 3.0];
    r.step();
    r.press = Some(Channel::Ride);
    r.step();
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Cruise)
    });
    r.run(3_000);
    r.services.ask(Ride::Helicopter).unwrap();
    r.until(300_000, |r| r.services.current_ride().is_none());
    assert!(r.heard("Flight cancelled. Returning to the pickup point."));
    assert!(r.heard("Back at the pickup point."), "{:?}", r.said);
    assert!((r.scene.player[0] - pad[0]).abs() < 100.0);
}

#[test]
fn one_booking_at_a_time_and_the_same_row_cancels() {
    let mut r = rig();
    r.insure();
    r.services.ask(Ride::Chauffeur).unwrap();
    r.step();
    assert_eq!(
        r.services.ask(Ride::Helicopter),
        Err("Finish your current ride first.")
    );
    assert_eq!(
        r.services.ask_dealer(),
        Err("Finish your current ride first.")
    );
    // Injured while a ride is booked: no second vehicle.
    r.health = 40;
    r.run(1_000);
    assert!(!r.services.responding());
    r.services.ask(Ride::Chauffeur).unwrap();
    r.run(1_000);
    assert!(r.services.current_ride().is_none());
    assert!(r.heard("Pickup cancelled."), "{:?}", r.said);
}

#[test]
fn no_waypoint_no_room_and_bad_places_book_nothing() {
    let mut r = rig();
    r.waypoint = None;
    r.services.ask(Ride::Chauffeur).unwrap();
    r.step();
    assert!(r.heard("Set a waypoint on the map first."));
    r.waypoint = Some([20.0, 0.0, 2.0]);
    r.services.ask(Ride::Chauffeur).unwrap();
    r.step();
    assert!(r.heard("Set a waypoint at least 50 m away."));
    r.services.ask(Ride::Helicopter).unwrap();
    r.step();
    assert!(r.heard("Set a waypoint at least 100 m away."));
    r.waypoint = Some([600.0, 0.0, 2.0]);
    r.in_vehicle = true;
    r.services.ask(Ride::Chauffeur).unwrap();
    r.step();
    assert!(r.heard("Go outside on foot to call a driver."));
    assert!(r.services.current_ride().is_none());
    assert_eq!(
        r.count(|i| matches!(i, Intent::Spawn { .. } | Intent::Request(_))),
        0
    );
}

#[test]
fn a_blocked_landing_keeps_searching_and_cancel_releases_the_models() {
    let mut r = rig();
    r.scene.blocked = true;
    r.services.ask(Ride::Helicopter).unwrap();
    r.run(30_000);
    assert_eq!(r.services.flight_phase(), Some(FlightPhase::SearchPickup));
    assert_eq!(r.count(|i| matches!(i, Intent::Spawn { .. })), 0);
    r.services.ask(Ride::Helicopter).unwrap();
    r.run(200);
    assert!(r.services.current_ride().is_none());
    assert_eq!(r.count(|i| matches!(i, Intent::Release(_))), 2);
}

#[test]
fn unanswered_models_and_spawns_time_out() {
    let mut r = rig();
    r.scene.models_missing = true;
    r.services.ask(Ride::Chauffeur).unwrap();
    r.run(16_000);
    assert!(r.heard("No car is available."), "{:?}", r.said);
    r.services.ask(Ride::Helicopter).unwrap();
    r.run(21_000);
    assert!(r.heard("Helicopter models unavailable."), "{:?}", r.said);
    r.scene.models_missing = false;
    r.scene.stuck_spawns = true;
    r.services.ask(Ride::Chauffeur).unwrap();
    r.run(33_000);
    assert!(r.heard("Pickup timed out."), "{:?}", r.said);
    r.services.ask(Ride::Helicopter).unwrap();
    r.run(33_000);
    assert!(r.heard("The pickup did not respond."), "{:?}", r.said);
    assert!(r.services.current_ride().is_none());
}

#[test]
fn a_waiting_car_expires_and_a_stuck_one_gives_up() {
    let mut r = rig();
    r.services.ask(Ride::Chauffeur).unwrap();
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
    r.run(101_000);
    assert!(r.heard("Pickup expired."), "{:?}", r.said);
    let mut r = rig();
    r.scene.vehicles_stuck = true;
    r.services.ask(Ride::Chauffeur).unwrap();
    r.run(95_000);
    assert!(
        r.heard("The driver cannot reach you. Try another street.") || r.heard("Pickup expired."),
        "{:?}",
        r.said
    );
    assert!(r.services.current_ride().is_none());
}

#[test]
fn a_pause_stops_the_clock_and_another_save_drops_every_handle() {
    let mut r = rig();
    r.services.ask(Ride::Chauffeur).unwrap();
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
    r.paused = true;
    r.run(500_000);
    r.paused = false;
    r.run(1_000);
    assert_eq!(r.services.ride_phase(), Some(RidePhase::Waiting));
    r.owner.generation += 1;
    r.step();
    assert!(r.services.current_ride().is_none());
    assert_eq!(r.services.actors().count(), 0);
    assert!(
        r.out
            .iter()
            .all(|i| matches!(i, Intent::ClearFocus | Intent::Prompt(_, None))),
        "{:?}",
        r.out
    );
}
