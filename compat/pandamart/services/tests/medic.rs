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

fn covers(r: &Rig) -> Vec<(Entity, Entity)> {
    r.seen
        .iter()
        .filter_map(|i| match i {
            Intent::Cover { medic, target } => Some((*medic, *target)),
            _ => None,
        })
        .collect()
}

/// The six medics stand around a patient near home; nobody is fighting yet.
fn team_on_the_street() -> Rig {
    let mut r = covered();
    stand_near(&mut r, door(BELVILLE), 90.0);
    hurt(&mut r, 40);
    r.until(60_000, |r| {
        r.count(|i| matches!(i, Intent::EquipMedic(_))) == 6
    });
    // Out of the truck's reach: the patient does not board, so the scene stays open.
    r.scene.player[1] += 30.0;
    r.run(1_000);
    assert!(covers(&r).is_empty());
    assert!(r.services.responding());
    r
}

fn team(r: &Rig) -> Vec<Entity> {
    r.seen
        .iter()
        .filter_map(|i| match i {
            Intent::EquipMedic(ped) => Some(*ped),
            _ => None,
        })
        .collect()
}

/// One more scan, with every medic free to be given a target again.
fn rescan(r: &mut Rig) {
    let medics = team(r);
    r.scene.combat.retain(|(a, _)| !medics.contains(a));
    r.seen.clear_covers();
    r.run(350);
}

trait ClearCovers {
    fn clear_covers(&mut self);
}
impl ClearCovers for Vec<Intent> {
    fn clear_covers(&mut self) {
        self.retain(|i| !matches!(i, Intent::Cover { .. }));
    }
}

#[test]
fn the_medics_never_target_the_player_staff_or_passers_by() {
    let mut r = team_on_the_street();
    let passer_by = r.scene.stranger(901, 4.0);
    let staff = r.scene.stranger(902, 5.0);
    let other_protagonist = r.scene.stranger(903, 6.0);
    let player_model = r.scene.stranger(904, 7.0);
    let down = r.scene.stranger(905, 8.0);
    let far = r.scene.stranger(906, 60.0);
    let fights_others = r.scene.stranger(907, 9.0);
    let attacker = r.scene.stranger(908, 10.0);
    // The player himself is in the ped pool too.
    let at = r.scene.player;
    r.scene.people.push(Person {
        ped: ME,
        model: 7,
        at: [at[0] + 1.0, at[1], at[2]],
    });
    r.scene.staff.push(staff);
    r.scene.players.push(other_protagonist);
    r.scene.people[3].model = 0x6b13_b6b4_3f95_9856;
    r.scene.down.push(down);
    for h in [
        ME,
        staff,
        other_protagonist,
        player_model,
        down,
        far,
        attacker,
    ] {
        r.scene.combat.push((h, ME));
    }
    r.scene.combat.push((fights_others, passer_by));
    let medic = team(&r)[0];
    r.scene.combat.push((medic, NONE));
    rescan(&mut r);
    let got = covers(&r);
    assert_eq!(got.len(), 6, "{got:?}");
    assert!(got.iter().all(|&(_, t)| t == attacker), "{got:?}");
}

#[test]
fn with_nobody_fighting_the_patient_no_medic_is_tasked() {
    let mut r = team_on_the_street();
    let passer_by = r.scene.stranger(901, 4.0);
    let medic = team(&r)[0];
    // A quarrel of others, and someone after a medic only: neither is the patient's attacker.
    let other = r.scene.stranger(902, 5.0);
    r.scene.combat.push((other, passer_by));
    r.scene.combat.push((passer_by, medic));
    r.run(3_000);
    assert!(covers(&r).is_empty());
}

#[test]
fn the_medics_spread_over_the_attackers_and_need_a_clear_head_shot() {
    let mut r = team_on_the_street();
    let a = r.scene.stranger(901, 10.0);
    let b = r.scene.stranger(902, 12.0);
    let c = r.scene.stranger(903, 14.0);
    for h in [a, b, c] {
        r.scene.combat.push((h, ME));
    }
    rescan(&mut r);
    let targets: Vec<Entity> = covers(&r).iter().map(|c| c.1).collect();
    assert_eq!(targets, [a, b, c, a, b, c]);
    // Fighting medics keep their fight.
    r.seen.clear_covers();
    r.run(2_000);
    assert!(covers(&r).is_empty());
    // A hidden head is skipped for the next attacker.
    r.scene.headless.push(a);
    rescan(&mut r);
    assert!(covers(&r).iter().all(|&(_, t)| t != a));
    assert_eq!(covers(&r).len(), 6);
    // So is a head bone that reads far from its ped.
    r.scene.headless.clear();
    r.scene.stray_heads.push(b);
    rescan(&mut r);
    assert!(covers(&r).iter().all(|&(_, t)| t != b));
    assert_eq!(covers(&r).len(), 6);
    // Someone in the way of every line: nobody shoots past him.
    r.scene.in_the_way = Some([999, 9]);
    rescan(&mut r);
    assert!(covers(&r).is_empty());
}

#[test]
fn a_driver_or_pilot_of_ours_is_refused_without_the_host_saying_so() {
    let mut r = team_on_the_street();
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
    let driver = r.services.actors().next().unwrap();
    let at = r.scene.player;
    r.scene.people.push(Person {
        ped: driver,
        model: 7,
        at: [at[0] + 3.0, at[1], at[2]],
    });
    r.scene.combat.push((driver, ME));
    rescan(&mut r);
    assert!(covers(&r).is_empty());
}

#[test]
fn after_boarding_only_confirmed_attackers_stay_targets() {
    let mut r = covered();
    armored(&mut r);
    r.until(60_000, |r| {
        r.count(|i| matches!(i, Intent::EquipMedic(_))) == 6
    });
    let first = r.scene.stranger(901, 10.0);
    r.scene.combat.push((first, ME));
    rescan(&mut r);
    assert!(covers(&r).iter().any(|c| c.1 == first));
    r.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Driving)
    });
    assert!(
        r.services.responding(),
        "the detail stays for eight seconds"
    );
    let late = r.scene.stranger(902, 11.0);
    r.scene.combat.push((late, ME));
    // The first one turns on a medic instead.
    let medic = team(&r)[0];
    r.scene.combat.retain(|&c| c != (first, ME));
    r.scene.combat.push((first, medic));
    rescan(&mut r);
    let got = covers(&r);
    assert!(!got.is_empty());
    assert!(got.iter().all(|&(_, t)| t == first), "{got:?}");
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
