mod common;
use common::*;
use pandamart_homes::way::{CUBA_UPSTAIRS, STAR_POINT};
use pandamart_living::Intent;
use pandamart_living::house::{CHECK_MS, TASK_MS, Task};
use pandamart_living::passive::Reading;
use pandamart_living::space::{Body, Furnishing};
use pandamart_living::spots::SPOTS;

fn asked(out: &[Intent]) -> usize {
    out.iter()
        .filter(|i| matches!(i, Intent::AskPet { .. }))
        .count()
}

#[test]
fn one_animal_per_spot_protected_and_gone_on_exit() {
    let mut h = Home::new(STAR_POINT, &[0, 1, 2, 3, 4]);
    let out = h.run(100);
    assert_eq!(asked(&out), 5);
    assert_eq!(h.standing(), [0, 1, 2, 3, 4]);
    assert_eq!(h.world.stand, Some(STAR_POINT));
    assert!(h.world.peds.iter().all(|p| calm(&p.1)), "non-contact");
    assert_eq!(h.house.actors().len(), 5);
    assert!(h.house.is_ours(h.world.peds[0].0));
    assert_eq!(asked(&h.run(400)), 0);
    // Leaving empties the room.
    h.home = None;
    h.run(3);
    assert!(h.world.peds.is_empty(), "{:?}", h.standing());
    assert_eq!(h.world.stand, None);
    assert!(h.house.actors().is_empty());
}

#[test]
fn a_switch_waits_for_the_old_animal_to_be_gone() {
    let mut h = Home::new(STAR_POINT, &[2]);
    h.run(20);
    let old = h.world.peds[0].0;
    h.pets = Home::new(STAR_POINT, &[22]).pets;
    // The title defers the deletion.
    let mut out = Vec::new();
    for _ in 0..10 {
        h.tick(&mut out);
    }
    assert!(out.contains(&Intent::DeletePet(old)));
    assert_eq!(asked(&out), 0);
    h.world.apply(&out);
    h.run(20);
    assert_eq!(h.standing(), [22]);
}

#[test]
fn leaving_with_a_request_in_flight_still_deletes_it() {
    let mut h = Home::new(CUBA_UPSTAIRS, &[1]);
    h.world.auto = false;
    let out = h.run(5);
    let (id, model) = out
        .iter()
        .find_map(|i| match *i {
            Intent::AskPet { id, model, .. } => Some((id, model)),
            _ => None,
        })
        .expect("asked");
    h.home = None;
    h.run(5);
    assert_eq!(h.house.actors().len(), 1);
    let e = [3, 3];
    let reading = Reading {
        exists: true,
        model,
        ..Reading::default()
    };
    h.world.peds.push((e, reading));
    h.world.tasks.push((id, Task::Ended(e)));
    let out = h.run(3);
    assert!(out.contains(&Intent::DeletePet(e)));
    assert!(h.house.actors().is_empty() && h.world.peds.is_empty());
}

#[test]
fn a_failed_request_is_retried_once_and_a_timeout_never() {
    let mut h = Home::new(CUBA_UPSTAIRS, &[1]);
    h.world.auto = false;
    let mut asks = 0;
    for _ in 0..200 {
        for i in h.step() {
            if let Intent::AskPet { id, .. } = i {
                asks += 1;
                h.world.tasks.push((id, Task::Ended([0, 0])));
            }
        }
    }
    assert_eq!(asks, 2);
    let mut h = Home::new(CUBA_UPSTAIRS, &[1]);
    h.world.auto = false;
    let out = h.run((TASK_MS / 100) as usize + 200);
    assert_eq!(asked(&out), 1);
}

#[test]
fn a_fighting_or_lost_pet_is_removed_and_not_remade() {
    let mut h = Home::new(STAR_POINT, &[2]);
    h.run(20);
    let dog = h.world.peds[0].0;
    h.world.with(dog, |r| r.combat = true);
    let out = h.step();
    assert_eq!(out, [Intent::ClearTasks(dog), Intent::DeletePet(dog)]);
    assert_eq!(asked(&h.run(100)), 0);
    // A new visit asks again.
    h.home = None;
    h.run(3);
    h.home = Some(STAR_POINT);
    assert_eq!(asked(&h.run(20)), 1);
    // A reused handle is never touched.
    let dog = h.world.peds[0].0;
    h.world.with(dog, |r| r.model = 1);
    let out = h.run(50);
    assert!(out.is_empty(), "{out:?}");
    h.home = None;
    assert!(!h.run(3).contains(&Intent::DeletePet(dog)));
}

#[test]
fn a_pet_in_the_wrong_interior_is_made_again_once() {
    let mut h = Home::new(STAR_POINT, &[2]);
    let mut asks = 0;
    for _ in 0..(CHECK_MS / 100) * 4 {
        asks += asked(&h.step());
        for p in &mut h.world.peds {
            p.1.interior = 1;
        }
    }
    assert_eq!(asks, 2);
    assert_eq!(h.standing(), [2]);
}

#[test]
fn no_request_without_care_floor_or_room() {
    let mut h = Home::new(STAR_POINT, &[2]);
    h.care = false;
    assert_eq!(asked(&h.run(100)), 0);
    h.care = true;
    h.world.walls = true;
    assert_eq!(asked(&h.run(100)), 0);
    h.world.walls = false;
    h.world.floor = Some(-500.0);
    assert_eq!(asked(&h.run(100)), 0);
    h.world.floor = None;
    // A prop still being made near the spot holds the request back.
    let spot = SPOTS
        .iter()
        .find(|s| s.home == STAR_POINT && s.slot == 2)
        .unwrap();
    h.furnishings.push(Furnishing {
        at: [spot.at[0], spot.at[1], spot.at[2]],
        heading: 0.0,
        model: 0,
        pending: true,
    });
    assert_eq!(asked(&h.run(100)), 0);
    h.furnishings.clear();
    assert_eq!(asked(&h.run(100)), 1);
}

#[test]
fn a_bird_waits_for_its_stand() {
    let mut h = Home::new(STAR_POINT, &[0]);
    let mut out = Vec::new();
    for _ in 0..50 {
        h.tick(&mut out);
    }
    assert!(matches!(out[..], [Intent::AskStand { .. }]), "{out:?}");
    h.world.apply(&out);
    assert_eq!(asked(&h.run(40)), 1);
}

#[test]
fn a_new_world_forgets_the_old_handles_and_keeps_counting() {
    let id = |out: &[Intent]| {
        out.iter().find_map(|i| match *i {
            Intent::AskPet { id, .. } => Some(id),
            _ => None,
        })
    };
    let mut h = Home::new(CUBA_UPSTAIRS, &[1]);
    let first = id(&h.run(5)).unwrap();
    h.house.reset();
    h.world.peds.clear();
    let out = h.run(5);
    assert!(!out.iter().any(|i| matches!(i, Intent::DeletePet(_))));
    assert!(id(&out).unwrap() > first);
}

#[test]
fn footprints() {
    let cat = Body::for_pet(1, None);
    let at = [1.0, 0.0, 0.0, 0.0];
    let bench = ([-0.2, -1.3, 0.0], [0.2, 1.3, 0.8]);
    assert!(!cat.hits_prop(at, [0.0; 3], 0.0, bench));
    assert!(cat.hits_prop(at, [0.0; 3], 90.0, bench));
    let gator = Body::for_pet(12, None);
    let dog = Body::for_pet(2, None);
    assert!(gator.overlaps([0.0; 4], dog, [0.0, -1.6, 0.0, 90.0]));
    assert!(!gator.overlaps([0.0; 4], dog, [1.5, -1.6, 0.0, 90.0]));
}

#[test]
fn no_animal_is_asked_while_the_entity_table_is_at_its_reserve() {
    // v7's `spawn_allowed` (shopstaff.rs): no task is started, nothing is recorded, and the
    // ask comes again on a later tick.
    let mut h = Home::new(CUBA_UPSTAIRS, &[1]);
    h.spawn = false;
    assert_eq!(asked(&h.run(50)), 0);
    assert!(h.house.actors().is_empty());
    h.spawn = true;
    assert_eq!(asked(&h.run(5)), 1);
    assert_eq!(h.standing(), [1]);
}

#[test]
fn a_stand_refused_at_once_is_asked_again_until_it_stand_or_six_asks_were_made() {
    let mut h = Home::new(STAR_POINT, &[0]);
    h.world.stand_fault = true;
    let asks = |out: &[Intent]| {
        out.iter()
            .filter(|i| matches!(i, Intent::AskStand { .. }))
            .count()
    };
    let mut all = Vec::new();
    let step = |h: &mut Home, all: &mut Vec<Intent>| {
        let out = h.step();
        let n = asks(&out);
        all.extend(out);
        n
    };
    // v7's maker: a prop refused at once is asked again within 400 ms, six tries in all.
    assert_eq!(step(&mut h, &mut all), 1);
    assert_eq!(
        step(&mut h, &mut all) + step(&mut h, &mut all),
        0,
        "not before 400 ms"
    );
    let mut second = None;
    for i in 0..40 {
        if step(&mut h, &mut all) == 1 {
            second = Some(i);
            break;
        }
    }
    let i = second.expect("asked again");
    assert!((1..5).contains(&i), "400 ms at 100 ms a tick: {i}");
    for _ in 0..200 {
        step(&mut h, &mut all);
    }
    assert_eq!(asks(&all), 6, "then it stays failed");
    assert_eq!(asked(&all), 0, "the bird waits for its table");
    // The want changing starts over; a stand made in place ends the asking.
    h.world.stand_fault = false;
    h.home = None;
    h.run(3);
    h.home = Some(STAR_POINT);
    let mut all = Vec::new();
    assert_eq!(step(&mut h, &mut all), 1);
    assert_eq!(h.world.stand, Some(STAR_POINT));
    for _ in 0..40 {
        step(&mut h, &mut all);
    }
    assert_eq!(asks(&all), 1, "{all:?}");
    assert_eq!(asked(&all), 1);
}
