//! The way in and out (shopentry.rs): the door's offer, the entry with the room made first, the
//! leave with the door area loaded, the refusals and the resumed visit. The core steps at most
//! every 150 ms, so single 100 ms steps can be empty: the tests wait on state.
mod common;
use common::*;
use pandamart_homes::way::*;
use pandamart_homes::{Intent, Line, Point, Source, Status};

const CONDO_DOOR: Point = [-1050.49, -1049.05, 2.76];
const CONDO_INSIDE: Point = [1361.3, 1382.95, 12.3];
const CONDO_FROM: [f32; 4] = [-1050.49, -1049.05, 2.06, 340.0];

fn door_line(key: u32, line: fn(usize) -> Line) -> impl Fn(&Sim) -> bool {
    let i = way_of(key).unwrap();
    move |s: &Sim| matches!(last_offer(&s.all, Source::Door), Some(Some((_, l))) if l == line(i))
}

/// Press at the door until the state holds; the key is released after.
fn press_until(s: &mut Sim, done: impl Fn(&Sim) -> bool, max: usize) -> usize {
    s.w.pressed = true;
    let n = s.run_until(done, max);
    s.w.pressed = false;
    n
}

#[test]
fn a_door_offers_enter_and_the_key_puts_the_owner_inside_once_the_room_is_made() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    let i = way_of(VICE_SEVEN_CONDO).unwrap();
    s.at(CONDO_DOOR);
    let out = s.step();
    let offer = last_offer(&out, Source::Door).unwrap().unwrap();
    assert!(
        offer.0 < 1.0 && matches!(offer.1, Line::Enter(j) if j == i),
        "{out:?}"
    );
    assert!(
        has(&out, Intent::PinInterior(0x9ea01)),
        "the interior is pinned within 40 m"
    );
    assert_eq!(s.entry.pinned(), Some((i, 0x9ea01)));
    // The owned homes get a map blip half a metre below the door.
    assert_eq!(
        s.entry.blips(),
        &[pandamart_homes::entry::Blip {
            key: VICE_SEVEN_CONDO,
            at: [-1050.49, -1049.05, 1.56],
            label: 0
        }]
    );
    // Not pressed: the line stays, nothing moves.
    s.run(4);
    assert!(door_line(VICE_SEVEN_CONDO, Line::Enter)(&s));
    assert!(
        !s.all
            .iter()
            .any(|x| matches!(x, Intent::Put(..) | Intent::AskProp { .. }))
    );
    // Pressed: the room is asked for first, the line says entering, and he is not moved yet.
    let n = press_until(&mut s, entering, 10);
    assert!(n < 10 && entering(&s));
    assert_eq!(s.entry.entering_home(), Some(VICE_SEVEN_CONDO));
    let n = s.run_until(|s| matches!(last_offer(&s.all, Source::Door), Some(Some((0.0, Line::Entering(j)))) if j == i), 5);
    assert!(n < 5);
    assert!(
        s.all.iter().any(|x| matches!(x, Intent::AskProp { .. })),
        "the room's props are asked while he waits"
    );
    assert!(
        !s.all.iter().any(|x| matches!(x, Intent::Put(..))),
        "not before the room is made"
    );
    // The room is made: the host answers every ask, then he is put inside.
    let n = s.run_until(inside, 400);
    assert!(inside(&s), "not inside after {n} steps");
    assert!(s.rooms.prepared(VICE_SEVEN_CONDO));
    let puts: Vec<_> = s
        .all
        .iter()
        .filter_map(|x| match x {
            Intent::Put(e, p) => Some((*e, *p)),
            _ => None,
        })
        .collect();
    assert_eq!(puts, [(s.w.me, [1361.3, 1382.95, 12.3, 0.0])]);
    assert_eq!(s.entry.inside_home(), Some(VICE_SEVEN_CONDO));
    assert_eq!(s.w.here, 0x9ea01, "the host moved him into the shell");
    // Where he came in: Leave, and Hold Y loads the door area first.
    let n = s.run_until(door_line(VICE_SEVEN_CONDO, Line::Leave), 5);
    assert!(n < 5);
    assert!(
        s.rooms
            .props()
            .iter()
            .filter(|p| p.state == pandamart_homes::room::PropState::Made)
            .count()
            >= 10
    );
    let n = press_until(&mut s, leaving, 10);
    assert!(n < 10);
    assert!(
        has(&s.all, Intent::Collision([-1050.49, -1049.05, 2.06]))
            && has(&s.all, Intent::LoadScene([-1050.49, -1049.05, 2.06], 50.0))
    );
    // The scene is not loaded yet: he waits where he is.
    s.w.scene_loaded = false;
    s.run(5);
    assert!(leaving(&s) && s.w.pos == CONDO_INSIDE);
    s.w.scene_loaded = true;
    let before = s.all.len();
    let n = s.run_until(outside, 5);
    assert!(n < 5);
    let out = &s.all[before..];
    assert!(has(out, Intent::Put(s.w.me, CONDO_FROM)) && has(out, Intent::StopScene));
    assert_eq!(s.w.pos, [-1050.49, -1049.05, 2.06]);
    assert_eq!(s.entry.inside_home(), None);
    // Outside again: the door offers Enter again and the room's props are let go.
    let n = s.run_until(door_line(VICE_SEVEN_CONDO, Line::Enter), 5);
    assert!(n < 5);
    let n = s.run_until(|s| !s.w.deleted.is_empty(), 40);
    assert!(n < 40, "the props are deleted once he is away");
}

#[test]
fn without_a_load_scene_the_leave_puts_at_once() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    s.w.scene_ok = false;
    s.w.scene_loaded = false;
    let before = s.all.len();
    let n = press_until(&mut s, leaving, 10);
    assert!(n < 10);
    let n = s.run_until(outside, 5);
    assert!(outside(&s) && n < 5);
    assert!(has(&s.all[before..], Intent::Put(s.w.me, CONDO_FROM)));
    assert!(
        !has(&s.all[before..], Intent::StopScene),
        "no scene was started"
    );
}

#[test]
fn a_room_that_never_becomes_ready_leaves_him_outside_with_a_status() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    s.w.ready_interiors.retain(|i| *i != 0x9ea01);
    s.at(CONDO_DOOR);
    s.run_until(|s| s.entry.pinned().is_some(), 3);
    press_until(&mut s, entering, 5);
    let since = s.w.now;
    let n = s.run_until(outside, 120);
    assert!(
        outside(&s) && s.w.now - since >= 7800,
        "the wait is 8 s: {n} steps"
    );
    assert!(s.all.contains(&Intent::Status(Status::HomeLoading)));
    assert!(
        !s.all.iter().any(|x| matches!(x, Intent::Put(..))),
        "never moved"
    );
    assert_eq!(s.w.pos, CONDO_DOOR);
}

#[test]
fn a_deed_home_dropped_from_the_save_ends_the_claim_at_the_next_tick() {
    let mut s = Sim::new(&[]);
    s.deeds.buy(BELVILLE);
    let door = [-1444.20, 2986.36, 15.19];
    s.at(door);
    s.run_until(door_line(BELVILLE, Line::Enter), 3);
    assert!(s.entry.owned(BELVILLE), "a deed is ownership");
    let n = press_until(&mut s, entering, 5);
    assert!(n < 5);
    let n = s.run_until(inside, 20);
    assert!(
        inside(&s) && n <= 3,
        "Belville has no room to make: in at once"
    );
    assert_eq!(s.w.pos, [-1444.20, 2990.02, 15.24]);
    assert_eq!(s.entry.inside_home(), Some(BELVILLE));
    let puts = s
        .all
        .iter()
        .filter(|x| matches!(x, Intent::Put(..)))
        .count();
    // The deed goes from the save: the core stops claiming the home at the next tick (the
    // title itself moves a restored player; nothing is put anywhere).
    s.deeds = Deeds::default();
    let n = s.run_until(outside, 60);
    assert!(outside(&s) && n <= 3, "a deed is read as of this tick: {n}");
    assert_eq!(
        s.all
            .iter()
            .filter(|x| matches!(x, Intent::Put(..)))
            .count(),
        puts
    );
    assert_eq!(s.entry.inside_home(), None);
}

#[test]
fn walking_into_belville_through_its_own_door_counts_as_being_home() {
    let mut s = Sim::new(&[]);
    s.deeds.buy(BELVILLE);
    s.w.pos = [-1437.00, 2998.15, 15.2];
    s.w.here = 0x504d_0101;
    s.w.belville_shell = 0x504d_0101;
    let n = s.run_until(|s| s.entry.inside_home().is_some(), 5);
    assert!(n < 5);
    assert_eq!(s.entry.inside_home(), Some(BELVILLE));
    assert_eq!(
        s.entry.at,
        Where::Outside,
        "no mod door: the walked-in flag alone"
    );
    assert!(!s.all.iter().any(|x| matches!(x, Intent::Put(..))));
    // Outdoors at the driveway: not home.
    s.w.pos = [-1435.24, 2987.05, 15.2];
    s.w.here = 0;
    let n = s.run_until(|s| s.entry.inside_home().is_none(), 5);
    assert!(n < 5);
    // Not his: never home.
    s.deeds = Deeds::default();
    s.w.pos = [-1437.00, 2998.15, 15.2];
    s.w.here = 0x504d_0101;
    s.run(45);
    assert_eq!(s.entry.inside_home(), None);
}

#[test]
fn out_another_way_through_a_second_owned_door_ends_the_visit() {
    let mut s = Sim::new(&[MOTEL_ROOM, MOTEL_SUITE]);
    let room = way_of(MOTEL_ROOM).unwrap();
    let suite = way_of(MOTEL_SUITE).unwrap();
    assert!(s.enter(MOTEL_ROOM) < 600);
    assert_eq!(s.entry.inside_home(), Some(MOTEL_ROOM));
    // Out through the window, outdoors at the suite's door 12 m away (run 177).
    let d = WAYS[suite].door();
    s.w.pos = [d[0], d[1], d[2]];
    s.w.here = 0;
    let since = s.w.now;
    let n = s.run_until(outside, 60);
    assert!(
        outside(&s) && s.w.now - since >= 3800,
        "the visit ends four seconds after he left the room: {n}"
    );
    // Back in: the suite's door now offers.
    let n = s.run_until(door_line(MOTEL_SUITE, Line::Enter), 5);
    assert!(n < 5, "{:?}", last_offer(&s.all, Source::Door));
    // Sixty metres off inside another shell ends it too.
    assert!(s.enter(MOTEL_ROOM) < 600);
    let r = WAYS[room].door();
    s.w.pos = [r[0] - 70.0, r[1], r[2]];
    s.w.here = 0x1234;
    let n = s.run_until(outside, 60);
    assert!(outside(&s) && n < 60);
}

#[test]
fn a_restored_owner_inside_his_home_resumes_the_visit_and_makes_the_room() {
    let mut s = Sim::new(&[]);
    s.deeds.buy(STAR_POINT);
    s.w.pos = [-7437.55, 668.68, 3.70];
    s.w.here = 0x38701;
    let out = s.step();
    assert!(inside(&s));
    assert_eq!(s.entry.inside_home(), Some(STAR_POINT));
    assert_eq!(
        last_offer(&out, Source::Door),
        Some(None),
        "a queued press belongs to the old visit"
    );
    assert!(!s.all.iter().any(|x| matches!(x, Intent::Put(..))));
    // Standing where he came in: Leave puts him at the street door.
    let n = s.run_until(door_line(STAR_POINT, Line::Leave), 5);
    assert!(n < 5);
    let n = press_until(&mut s, leaving, 5);
    assert!(n < 5);
    s.w.scene_loaded = true;
    let n = s.run_until(outside, 5);
    assert!(n < 5);
    assert_eq!(
        s.w.pos,
        [-7434.42, 667.67, 3.17],
        "the street door, not the roof"
    );
}

#[test]
fn the_key_is_ignored_in_a_vehicle_and_while_the_save_is_unready() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    s.w.in_vehicle = true;
    s.at(CONDO_DOOR);
    s.run(3);
    assert_eq!(
        last_offer(&s.all, Source::Door),
        Some(None),
        "no line in a vehicle"
    );
    assert!(
        s.all.iter().any(|x| matches!(x, Intent::PinInterior(_))),
        "the interior is pinned within 40 m all the same"
    );
    s.w.in_vehicle = false;
    s.w.ready = false;
    s.run(3);
    assert_eq!(
        last_offer(&s.all, Source::Door),
        Some(None),
        "no door without the save"
    );
    press_until(&mut s, |_: &Sim| false, 5);
    assert!(outside(&s));
    s.w.ready = true;
    let n = s.run_until(door_line(VICE_SEVEN_CONDO, Line::Enter), 5);
    assert!(n < 5);
}

#[test]
fn another_character_starts_over_and_is_resumed_where_he_stands() {
    let mut s = Sim::new(&[]);
    s.deeds.buy(EAST_GRACE);
    assert!(s.enter(EAST_GRACE) < 600);
    let since = match s.entry.at {
        Where::Inside { since, .. } => since,
        _ => panic!(),
    };
    // Another character in the same world: the visit is dropped with the character's
    // ownership and, as he stands in the room of a home that is still owned, resumed at once
    // with a new start time; the doors' access is dropped with it.
    let before = s.all.len();
    s.w.me = [1, 2];
    s.run(5);
    assert!(
        matches!(s.entry.at, Where::Inside { since: s2, .. } if s2 > since),
        "{:?}",
        s.entry.at
    );
    assert!(
        !s.all[before..]
            .iter()
            .any(|x| matches!(x, Intent::Put(..) | Intent::UnpinInterior(_)))
    );
    // The deed gone: the resumed visit is refused and the claim ends.
    s.deeds = Deeds::default();
    let n = s.run_until(outside, 5);
    assert!(outside(&s) && n < 5);
}

#[test]
fn ownership_is_listed_every_four_seconds_but_a_deed_is_his_at_once() {
    let door = [-1444.20, 2986.36, 15.19];
    let mut s = Sim::new(&[]);
    s.at(door);
    s.run(2);
    assert!(!s.entry.owned(BELVILLE));
    s.deeds.buy(BELVILLE);
    // The door's line follows at the next 4 s listing, the ownership at once.
    s.run(1);
    assert!(
        s.entry.owned(BELVILLE),
        "owned() reads the deed as of this tick"
    );
    assert!(!door_line(BELVILLE, Line::Enter)(&s));
    let n = s.run_until(door_line(BELVILLE, Line::Enter), 45);
    assert!((20..45).contains(&n), "listed every 4 s: {n}");
    let mut t = Sim::new(&[]);
    t.at(door);
    t.run(2);
    t.w.owned.push(BELVILLE);
    t.run(1);
    assert!(
        !t.entry.owned(BELVILLE),
        "an inventory item as last read: every 4 s"
    );
}

#[test]
fn the_patient_handoff_waits_for_the_ambulance() {
    // Admitted after a bust at 3 s: at 2.4 s not yet, from 2.5 s yes; 6.5 s after the arrival,
    // or 0.6 s away from the door, cancelled.
    let door = Some((BELVILLE, 1.0));
    use pandamart_homes::entry::{Patient, patient_entry};
    let mut p = Some(Patient {
        session: (1, [1, 1]),
        home: BELVILLE,
        arrived_ms: 3000,
    });
    assert!(!patient_entry(&mut p, (1, [1, 1]), door, 5399));
    assert!(patient_entry(&mut p, (1, [1, 1]), door, 5500));
    assert!(p.is_none());
    p = Some(Patient {
        session: (1, [1, 1]),
        home: BELVILLE,
        arrived_ms: 100_000,
    });
    assert!(
        !patient_entry(&mut p, (1, [1, 1]), door, 106_501),
        "not the clock since the start"
    );
    assert!(p.is_none());
    p = Some(Patient {
        session: (1, [1, 1]),
        home: BELVILLE,
        arrived_ms: 100_000,
    });
    assert!(!patient_entry(
        &mut p,
        (1, [1, 1]),
        Some((BELVILLE, 1.6)),
        100_600
    ));
    assert!(p.is_none(), "away from the door");
}
