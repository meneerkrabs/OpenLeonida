//! The bodies: making, set-up, group, wait, car, combat, death, duty and release.
mod common;
use common::*;
use pandamart_guards::*;

fn three() -> Rig {
    let mut r = rig(200_000);
    for t in 0..3 {
        r.hire(t).unwrap();
    }
    r.run(5_000);
    assert_eq!(r.peds().len(), 3);
    r
}

fn count(r: &Rig, f: impl Fn(&Intent) -> bool) -> usize {
    r.log.iter().filter(|i| f(i)).count()
}

#[test]
fn three_distinct_guards_are_set_up_and_join_his_group_once() {
    let r = three();
    let p = r.peds();
    assert!(p[0] != p[1] && p[1] != p[2] && p[0] != p[2]);
    for &g in &p {
        assert!(r.world.peds[&g].member && r.guards.owns(g));
        assert_eq!(count(&r, |i| matches!(i, Intent::Join(e, _) if *e == g)), 1);
    }
    assert_eq!(count(&r, |i| matches!(i, Intent::SetUpGroup(_))), 1);
    // The doorman's 200 and the contractor's two and a half times that.
    assert!(r.log.contains(&Intent::Health(p[0], 200)));
    assert!(r.log.contains(&Intent::Health(p[2], 500)));
    assert_eq!(count(&r, |i| matches!(i, Intent::Combat { .. })), 0);
}

#[test]
fn he_gets_a_group_when_he_has_none() {
    let mut r = rig(100_000);
    r.world.group = None;
    r.hire(0).unwrap();
    r.run(2_000);
    assert!(r.log.contains(&Intent::CreateGroup { leader: ME }));
    r.world.group = Some(GROUP);
    r.run(2_000);
    assert!(r.world.peds[&r.peds()[0]].member);
}

#[test]
fn after_three_failed_joins_he_follows_by_task() {
    let mut r = rig(100_000);
    r.world.no_join = true;
    r.hire(0).unwrap();
    r.run(8_000);
    assert_eq!(count(&r, |i| matches!(i, Intent::Join(..))), 3);
    assert_eq!(
        count(&r, |i| matches!(
            i,
            Intent::FollowOffset { persist: true, .. }
        )),
        1
    );
}

#[test]
fn an_unarmed_guard_gets_the_next_loadout() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.step();
    r.answer();
    let p = r.peds()[0];
    r.world.peds.get_mut(&p).unwrap().weapon = 0;
    r.run(2_750);
    assert!(r.log.contains(&Intent::Loadout(p, TIERS[0].loadouts[1])));
}

#[test]
fn wait_leaves_the_group_and_follow_takes_him_back() {
    let mut r = three();
    let p = r.peds()[0];
    let f = r.frame();
    r.guards.toggle_wait(f, true).unwrap();
    r.run(1_000);
    assert!(r.log.contains(&Intent::Scenario(p, WAIT_POSE)));
    assert!(!r.world.peds[&p].member);
    assert_eq!(r.guards.duty(0), Some(Duty::Waiting));
    let stood = r.world.peds[&p].at;
    // Far off: taken away, made again at the same place when he is near it.
    r.world.me().at = [500.0, 10.0, 5.0];
    r.run(2_000);
    assert!(r.peds().is_empty());
    r.world.me().at = [20.0, 10.0, 5.0];
    r.run(8_000);
    let again = r.guards.ped(0).unwrap();
    assert_eq!(r.world.peds[&again].at, stood);
    let f = r.frame();
    r.guards.toggle_wait(f, true).unwrap();
    r.run(2_000);
    assert!(r.world.peds[&again].member);
}

#[test]
fn a_lost_seat_is_given_up_for_another() {
    let mut r = three();
    let p = r.peds()[0];
    r.world.me().car = Some(CAR);
    r.run(3_250);
    let seat_of = |r: &Rig| {
        r.log.iter().rev().find_map(|i| match i {
            Intent::EnterVehicle { ped, seat, .. } if *ped == p => Some(*seat),
            _ => None,
        })
    };
    let first = seat_of(&r).unwrap();
    // Someone else takes his seat before he is in it.
    r.world.taken.insert(first);
    r.world.seats = 4;
    r.run(6_000);
    let second = seat_of(&r).unwrap();
    assert_ne!(first, second);
    // 15 s on he is put in it, in a seat no other guard has.
    r.run(8_000);
    let mut seats: Vec<_> = r.peds().iter().map(|g| r.world.peds[g].seat).collect();
    seats.sort_unstable();
    seats.dedup();
    assert_eq!(seats.len(), 3);
    assert!(seats.iter().all(|s| s.is_some() && *s != Some(first)));
    // On foot again: told to leave the car.
    r.world.me().car = None;
    r.run(500);
    assert!(r.log.contains(&Intent::LeaveVehicle(p)));
}

#[test]
fn a_full_car_makes_nobody() {
    let mut r = rig(100_000);
    r.world.me().car = Some(CAR);
    r.world.taken = (0..3).collect();
    r.hire(0).unwrap();
    r.run(3_000);
    assert!(r.peds().is_empty() && r.asked.is_empty() && r.log.is_empty());
}

#[test]
fn only_those_in_combat_with_him_are_fought() {
    let mut r = three();
    let foe = r.world.ped([200, 1], [20.0, 10.0, 5.0]);
    let passer = r.world.ped([201, 1], [12.0, 10.0, 5.0]);
    let police = r.world.ped([202, 1], [13.0, 10.0, 5.0]);
    let far = r.world.ped([203, 1], [80.0, 10.0, 5.0]);
    let down = r.world.ped([204, 1], [11.0, 10.0, 5.0]);
    r.world.peds.get_mut(&down).unwrap().dead = true;
    r.world.people = vec![ME, passer, police, far, down, foe];
    r.world
        .fights
        .extend([foe, far, down].map(|h| (h, Some(ME))));
    r.run(1_000);
    let targets: Vec<_> = r
        .log
        .iter()
        .filter_map(|i| match i {
            Intent::Combat { ped, target } => Some((r.guards.owns(*ped), *target)),
            _ => None,
        })
        .collect();
    assert_eq!(targets, [(true, foe); 3]);
}

#[test]
fn a_dead_guard_is_gone_and_stays_gone() {
    let mut r = three();
    let p = r.peds()[1];
    r.world.peds.get_mut(&p).unwrap().dead = true;
    r.run(3_000);
    assert!(r.log.contains(&Intent::NoLongerNeeded(p)));
    assert_eq!(r.guards.hired(), [Some(0), None, Some(2)]);
    assert!(!r.log.contains(&Intent::DeletePed(p)));
    assert_eq!(r.peds().len(), 2);
}

#[test]
fn a_stale_ped_is_replaced_and_a_late_creation_deleted() {
    let mut r = three();
    let old = r.peds()[0];
    r.world.peds.remove(&old);
    r.run(3_000);
    assert!(r.guards.ped(0).is_some_and(|p| p != old));
    assert_eq!(r.guards.hired()[0], Some(0));
    assert!(!r.log.contains(&Intent::DeletePed(old)));
    // A creation answered after its 30 s: nobody waits, the ped goes.
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.step();
    let (request, at) = r.asked[0];
    r.ms += 40_000;
    r.step();
    let late = r.world.ped([300, 1], at);
    let f = r.frame();
    r.guards
        .made(f, request, Some(late), &mut r.world, &mut r.out);
    assert_eq!(
        r.out,
        [Intent::MissionEntity(late), Intent::DeletePed(late)]
    );
    // Nor is the player, or another slot's ped, ever taken for a guard.
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.step();
    let f = r.frame();
    r.guards
        .made(f, r.asked[0].0, Some(ME), &mut r.world, &mut r.out);
    assert!(r.out.is_empty() && r.peds().is_empty());
}

#[test]
fn dismissed_while_being_made() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.step();
    let f = r.frame();
    r.guards.dismiss(f, true, 0).unwrap();
    r.answer();
    assert_eq!(r.world.peds.len(), 1);
    r.run(1_000);
    assert!(r.peds().is_empty());
}

#[test]
fn missions_and_places_take_them_away_and_bring_them_back() {
    let hull = Hull {
        at: [10.0, 10.0, 2.0],
        heading: 0.0,
        dims: Some(([-5.0, -20.0, 0.0], [5.0, 20.0, 8.0])),
    };
    for places in [
        Places {
            home: Some(false),
            ..Places::default()
        },
        Places {
            yacht: Some(hull),
            ..Places::default()
        },
        Places {
            cruise_ship: true,
            ..Places::default()
        },
        Places {
            business_room: true,
            ..Places::default()
        },
    ] {
        let mut r = three();
        r.places = places;
        r.run(1_000);
        assert_eq!(r.world.peds.len(), 1, "{places:?}");
        assert!(matches!(
            r.guards.duty(0),
            Some(Duty::WaitingOutside | Duty::WaitingAshore)
        ));
        assert_eq!(r.guards.count(), 3);
        r.places = Places::default();
        r.run(3_000);
        assert_eq!(r.peds().len(), 3);
    }
    let mut r = three();
    r.cutscene = true;
    r.run(1_000);
    r.cutscene = false;
    r.run(14_000);
    assert!(r.peds().is_empty());
    assert_eq!(r.guards.duty(0), Some(Duty::OffForMission));
    r.run(4_000);
    assert_eq!(r.peds().len(), 3);
    // A mission's companion in his group.
    let friend = r.world.ped([400, 1], [11.0, 10.0, 5.0]);
    r.world.peds.get_mut(&friend).unwrap().member = true;
    r.run(1_000);
    assert!(r.peds().is_empty() && r.world.peds.contains_key(&friend));
}

#[test]
fn in_the_water_beside_the_yacht_is_not_aboard() {
    let h = Hull {
        at: [0.0, 0.0, 2.0],
        heading: std::f32::consts::FRAC_PI_2,
        dims: Some(([-5.0, -20.0, 0.0], [5.0, 20.0, 8.0])),
    };
    // Heading 90: local +y points to world -x.
    assert!(aboard_yacht(h, [-18.0, 0.0, 4.0]));
    assert!(!aboard_yacht(h, [0.0, 18.0, 4.0]));
    assert!(!aboard_yacht(h, [-18.0, 0.0, 2.5]));
}

#[test]
fn a_jump_waits_six_seconds_and_the_table_reserve_holds() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.world.me().at = [5_000.0, 0.0, 5.0];
    r.run(5_750);
    assert!(r.peds().is_empty());
    r.run(500);
    assert_eq!(r.peds().len(), 1);
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    for _ in 0..4 {
        r.ms += 250;
        let mut s = r.sight();
        s.table = Some((280, 400));
        r.guards.tick(&s, &mut r.world, &mut r.out);
        assert!(r.out.is_empty());
    }
}

#[test]
fn a_load_deletes_the_old_bodies() {
    let mut r = three();
    let old = r.peds();
    r.guards.restore(OWNER, &["g 1 1".into()]);
    r.run(3_000);
    assert!(old.iter().all(|p| !r.world.peds.contains_key(p)));
    assert_eq!(r.peds().len(), 1);
}

#[test]
fn release_removes_every_guard_and_no_bystander() {
    let mut r = three();
    let bystander = r.world.ped([500, 1], [11.0, 10.0, 5.0]);
    let dead = r.peds()[2];
    r.world.peds.get_mut(&dead).unwrap().dead = true;
    let mine = r.peds();
    let start = r.log.len();
    assert!(!r.guards.release(&mut r.world, &mut r.out));
    r.apply();
    assert!(r.guards.release(&mut r.world, &mut r.out));
    r.apply();
    assert_eq!(r.guards.count(), 3, "the payroll stays");
    for i in &r.log[start..] {
        let p = match *i {
            Intent::MissionEntity(p)
            | Intent::DeletePed(p)
            | Intent::LeaveGroup(p)
            | Intent::NoLongerNeeded(p) => p,
            Intent::Offer(None) => continue,
            other => panic!("{other:?}"),
        };
        assert!(mine.contains(&p));
    }
    assert!(r.world.peds.contains_key(&bystander) && r.world.peds.contains_key(&ME));
}

#[test]
fn a_refused_delete_keeps_ownership_and_is_asked_again() {
    let mut r = three();
    let p = r.peds()[0];
    let f = r.frame();
    r.guards.dismiss(f, true, 0).unwrap();
    for _ in 0..3 {
        r.ms += 250;
        let s = r.sight();
        r.guards.tick(&s, &mut r.world, &mut r.out);
        assert!(r.out.contains(&Intent::DeletePed(p)) && r.guards.owns(p));
    }
    r.run(500);
    assert!(!r.guards.owns(p) && !r.world.peds.contains_key(&p));
}

#[test]
fn a_dismissed_waiting_place_does_not_hold_the_next_hire() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.run(3_000);
    let f = r.frame();
    r.guards.toggle_wait(f, true).unwrap();
    r.run(1_000);
    // Far from his place: taken away, his place remembered.
    r.world.me().at = [400.0, 10.0, 5.0];
    r.run(1_000);
    assert!(r.peds().is_empty());
    // Dismissed and hired again: the new one comes to the player, not to the old place.
    let f = r.frame();
    r.guards.dismiss(f, true, 0).unwrap();
    r.hire(0).unwrap();
    r.run(8_000);
    assert_eq!(r.peds().len(), 1, "the new guard is made near the player");
    let p = r.peds()[0];
    assert!(dist(r.world.peds[&p].at, [400.0, 10.0, 5.0]) < 10.0);
}

#[test]
fn a_same_tier_rehire_replaces_the_body() {
    let mut r = three();
    let old = r.peds()[0];
    let f = r.frame();
    r.guards.dismiss(f, true, 0).unwrap();
    r.hire(0).unwrap();
    r.run(5_000);
    assert!(!r.world.peds.contains_key(&old), "the paid-for body goes");
    assert_ne!(r.guards.ped(0), Some(old));
    assert_eq!(r.peds().len(), 3);
}

#[test]
fn a_task_follower_follows_again_after_wait() {
    let mut r = rig(100_000);
    r.world.no_join = true;
    r.hire(0).unwrap();
    r.run(8_000);
    let task = |r: &Rig| {
        count(r, |i| {
            matches!(i, Intent::FollowOffset { persist: true, .. })
        })
    };
    assert_eq!(task(&r), 1);
    let f = r.frame();
    r.guards.toggle_wait(f, true).unwrap();
    r.run(2_000);
    r.guards.toggle_wait(f, true).unwrap();
    r.run(3_000);
    assert_eq!(task(&r), 2, "his task was cleared with the wait");
}

#[test]
fn a_load_forgets_the_group_setup() {
    let mut r = three();
    assert_eq!(count(&r, |i| matches!(i, Intent::SetUpGroup(_))), 1);
    r.guards
        .restore(OWNER, &["g 1 1".into(), "g 2 2".into(), "g 3 3".into()]);
    r.run(5_000);
    assert_eq!(count(&r, |i| matches!(i, Intent::SetUpGroup(_))), 2);
}
