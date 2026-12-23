//! PandaMed Platinum: the policy, fresh damage at 35 % or less, six medics, the current main home.
mod common;
use common::*;
use pandamart_homes::way::{BELVILLE, EAST_GRACE, STAR_POINT};
use pandamart_services::*;
use pandamart_wallet::{Error as Money, Funds, Prices, Wallet};

/// On the street `away` metres east of a door, on the door's level.
fn stand_near(r: &mut Rig, home: [f32; 4], away: f32) {
    r.scene.level = home[2] - 0.5;
    r.scene.player = [home[0] + away, home[1], home[2] + 0.5];
}

fn covered() -> Rig {
    let mut r = rig();
    r.insure();
    // The first tick only learns who the player is.
    r.run(100);
    r
}

fn hurt(r: &mut Rig, health: i32) {
    r.health = health;
    r.step();
}

#[test]
fn the_policy_is_charged_once_and_needs_an_owned_main_home() {
    let mut r = rig();
    let buy = |r: &mut Rig| {
        let homes = r.homes();
        r.services
            .policy
            .buy(true, homes, &r.cfg, Prices::Normal, &mut r.wallet)
    };
    r.main = None;
    assert_eq!(buy(&mut r), Err(Cover::NoMainHome));
    r.main = Some(STAR_POINT); // not owned
    assert_eq!(buy(&mut r), Err(Cover::NoMainHome));
    r.main = Some(BELVILLE);
    assert_eq!(buy(&mut r), Ok(500_000));
    assert_eq!(buy(&mut r), Err(Cover::Owned));
    assert_eq!(r.wallet.funds().cash, 1_500_000);
    assert_eq!(r.services.policy.save_line(), Some("pandamed platinum"));
}

#[test]
fn a_short_wallet_grants_nothing_and_the_save_record_is_per_slot() {
    let mut r = funded(
        Wallet::funded(
            77,
            Funds {
                cash: 10,
                buckme: 0,
            },
        )
        .unwrap(),
    );
    let homes = r.homes();
    assert!(matches!(
        r.services
            .policy
            .buy(true, homes, &r.cfg, Prices::Normal, &mut r.wallet),
        Err(Cover::Payment(Money::Short(_)))
    ));
    assert!(!r.services.policy.covered());
    let mut out = Vec::new();
    r.services
        .restore(OWNER, &["pandamed platinum".into()], &mut out);
    assert!(r.services.policy.covered());
    r.owner.generation = 2;
    r.step();
    assert!(!r.services.policy.covered(), "another save, no record read");
}

#[test]
fn only_fresh_damage_to_35_percent_on_foot_dispatches() {
    let mut r = rig();
    r.run(100);
    hurt(&mut r, 40);
    assert!(!r.services.responding(), "no policy");
    let mut r = covered();
    hurt(&mut r, 71); // 35.5 %
    assert!(!r.services.responding());
    r.in_vehicle = true;
    hurt(&mut r, 60);
    assert!(!r.services.responding());
    r.in_vehicle = false;
    r.run(1_000);
    assert!(!r.services.responding(), "old damage is not fresh");
    hurt(&mut r, 59);
    assert!(r.services.responding());
}

#[test]
fn one_dispatch_per_injury_and_a_rearm_of_ninety_seconds() {
    let mut r = covered();
    r.scene.blocked = true;
    r.scene.vehicles_stuck = true;
    hurt(&mut r, 40);
    assert!(r.services.responding());
    r.until(100_000, |r| !r.services.responding());
    let requests = r.count(|i| matches!(i, Intent::Request("s_m_x_aa_emt_00")));
    assert_eq!(requests, 1);
    r.health = 200;
    r.step();
    r.run(100_000);
    assert!(!r.services.responding());
    hurt(&mut r, 40);
    assert!(r.services.responding());
    assert_eq!(
        r.count(|i| matches!(i, Intent::Request("s_m_x_aa_emt_00"))),
        2
    );
}

#[test]
fn a_dead_patient_is_never_revived() {
    let mut r = covered();
    r.health = 0;
    r.dead = true;
    r.run(2_000);
    assert!(!r.services.responding());
    assert_eq!(r.count(|i| matches!(i, Intent::SetHealth(..))), 0);
}

#[test]
fn a_blocked_landing_falls_back_to_the_truck_once() {
    let mut r = covered();
    r.scene.blocked = true;
    hurt(&mut r, 40);
    r.until(20_000, |r| r.services.ride_phase().is_some());
    assert!(r.heard("PandaMed   Landing unavailable. Armored unit en route."));
    assert!(r.services.rescuing());
    assert!(r.services.flight_phase().is_none());
}

/// Air pickup, six medics, flight and discharge.
#[test]
fn the_aircraft_brings_six_medics_and_flies_the_patient_home() {
    let mut r = covered();
    hurt(&mut r, 40);
    r.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    assert_eq!(
        r.count(|i| matches!(i, Intent::EquipMedic(_))),
        6,
        "{:?}",
        r.said
    );
    let (_, heli) = r.thing("swift").unwrap();
    r.scene.player = [heli.body.pos[0] + 10.0, heli.body.pos[1], 3.0];
    r.step();
    r.until(5_000, |r| r.scene.player_seat.is_some());
    r.until(400_000, |r| {
        r.services.current_ride().is_none() && !r.services.responding()
    });
    let home = door(BELVILLE);
    assert!((r.scene.player[0] - home[0]).abs() < 120.0);
    assert_eq!(r.health, 200);
    assert_eq!(r.count(|i| matches!(i, Intent::RemoveMedic(_))), 6);
}

/// Road pickup only: the player is within 100 m of home, so no aircraft is called.
fn armored(r: &mut Rig) {
    stand_near(r, door(BELVILLE), 90.0);
    hurt(r, 40);
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
    let (_, truck) = r.thing("stockade").unwrap();
    r.scene.player = [
        truck.body.pos[0] + 2.0,
        truck.body.pos[1],
        truck.body.pos[2] + 0.5,
    ];
}

#[test]
fn the_armored_truck_boards_the_patient_and_hands_him_off_at_the_door() {
    let mut r = covered();
    armored(&mut r);
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Driving)
    });
    r.until(200_000, |r| r.services.current_ride().is_none());
    assert!(r.heard("You have arrived."), "{:?}", r.said);
    assert_eq!(
        r.count(|i| matches!(i, Intent::HomeHandoff { home, .. } if *home == BELVILLE)),
        1
    );
    assert_eq!(r.health, 200);
}

#[test]
fn a_home_switch_in_transit_keeps_the_booked_drive_without_a_handoff() {
    let mut r = covered();
    armored(&mut r);
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Driving)
    });
    r.main = Some(EAST_GRACE);
    r.until(200_000, |r| r.services.current_ride().is_none());
    assert_eq!(r.count(|i| matches!(i, Intent::HomeHandoff { .. })), 0);
}

#[test]
fn the_next_dispatch_uses_the_current_main_home_and_none_without_one() {
    let mut r = covered();
    r.main = None;
    hurt(&mut r, 40);
    assert!(!r.services.responding());
    r.health = 200;
    r.step();
    r.main = Some(EAST_GRACE);
    stand_near(&mut r, door(EAST_GRACE), 30.0);
    hurt(&mut r, 40);
    r.step();
    assert!(r.services.rescuing());
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
}

#[test]
fn medics_cover_only_reported_attackers() {
    let mut r = covered();
    r.scene.attacker = Some([999, 0]);
    hurt(&mut r, 40);
    r.run(20_000);
    assert!(
        r.count(|i| matches!(i, Intent::Cover { targets, count: 1, .. } if targets[0] == [999, 0]))
            > 0
    );
}

#[test]
fn an_unanswered_medic_create_ends_the_response() {
    let mut r = covered();
    stand_near(&mut r, door(BELVILLE), 90.0);
    hurt(&mut r, 40);
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
    r.scene.stuck_spawns = true;
    r.run(60_000);
    assert!(!r.services.responding());
    assert_eq!(r.count(|i| matches!(i, Intent::EquipMedic(_))), 0);
}
