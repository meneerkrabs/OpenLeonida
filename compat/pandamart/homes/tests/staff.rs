//! The staffed posts (shopstaff.rs): who is placed where, the lines, and the maker's flow:
//! asked one a tick while he is in the home, set up at the post, checked, let go when he
//! leaves, the service on a held line, the butler's report.
mod common;
use common::*;
use pandamart_homes::fixture::Fixtures;
use pandamart_homes::staff::*;
use pandamart_homes::way::*;
use pandamart_homes::{Intent, Line, Notice, Service, flat};

const KEEPER_HOMES: [u32; 14] = [
    KEY_LENTO_HOUSE,
    PENTHOUSE,
    MOTEL_ROOM,
    MOTEL_SUITE,
    BAYSIDE,
    WATSON,
    VICE_SEVEN_CONDO,
    BEACH_HOUSE,
    BELVILLE,
    EAST_GRACE,
    MOTOR_LODGE,
    SKY_LOFT,
    STAR_POINT,
    CUBA_UPSTAIRS,
];

fn keeper_of(home: u32) -> usize {
    POSTS
        .iter()
        .position(|p| p.home == home && p.groups == ["staff"])
        .unwrap()
}

#[test]
fn every_home_but_the_trailer_has_a_housekeeper_and_the_condo_a_cook() {
    assert_eq!(POSTS.len(), 16);
    for home in KEEPER_HOMES {
        assert!(has_place(home, "staff"), "{home:08x}");
    }
    assert!(!has_place(TRAILER, "staff"));
    assert!(has_place(VICE_SEVEN_CONDO, "staff:cook") && !has_place(PENTHOUSE, "staff:cook"));
    assert!(has_place(PENTHOUSE, BUTLER) && !has_place(VICE_SEVEN_CONDO, BUTLER));
    for home in KEEPER_HOMES {
        assert_eq!(
            POSTS.iter().filter(|p| p.home == home).count(),
            if home == VICE_SEVEN_CONDO || home == PENTHOUSE {
                2
            } else {
                1
            }
        );
    }
    // Every post stands two metres or more from every Hold Y line of its home (design).
    for p in POSTS.iter() {
        for &(home, _, at, _) in pandamart_homes::life::SPOTS {
            if home == p.home {
                assert!(
                    flat([p.at[0], p.at[1], p.at[2]], at) >= 2.0,
                    "{} at {:?} vs {:?}",
                    p.who,
                    p.at,
                    at
                );
            }
        }
        assert!(p.at[3] >= 0.0 && p.at[3] < 360.0);
    }
    // The heading cell of the task takes radians.
    let p = &POSTS[0];
    assert!((p.at[3].to_radians() - 5.149).abs() < 0.01);
}

#[test]
fn a_housekeeper_tidies_while_the_cook_is_hired_and_the_cook_serves_the_meal() {
    let f = Fixtures::default();
    let condo = keeper_of(VICE_SEVEN_CONDO);
    let cook = POSTS.iter().position(|p| p.who == "cook").unwrap();
    assert!(!cook_hired(VICE_SEVEN_CONDO, &f));
    assert_eq!(line_of(condo, &f), Some(Service::Meal));
    assert_eq!(line_of(cook, &f), Some(Service::Meal));
    let mut hired = Fixtures::default();
    hired.set(VICE_SEVEN_CONDO, "staff:cook", true);
    assert!(cook_hired(VICE_SEVEN_CONDO, &hired));
    assert_eq!(line_of(condo, &hired), Some(Service::Tidy));
    assert_eq!(line_of(keeper_of(PENTHOUSE), &hired), Some(Service::Meal));
    let butler = POSTS.iter().position(|p| p.who == "butler").unwrap();
    assert_eq!(line_of(butler, &f), Some(Service::Ready));
    assert_eq!(line_of(POSTS.len(), &f), None);
    // The butler's estimate: the businesses' takings, none when the books are busy or nothing
    // is his.
    assert_eq!(report(None), None);
    assert_eq!(report(Some(&[])), None);
    assert_eq!(report(Some(&[(1, false, 500)])), None);
    assert_eq!(
        report(Some(&[(1, true, 500), (2, false, 900), (3, true, 250)])),
        Some(750)
    );
}

#[test]
fn the_wanted_posts_are_staffed_one_a_tick_set_up_and_let_go_when_he_leaves() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    s.rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "staff", true);
    s.rooms
        .fixtures_mut()
        .set(VICE_SEVEN_CONDO, "staff:cook", true);
    // Outside: nobody.
    s.at([-1050.49, -1049.05, 2.76]);
    s.run(3);
    assert!(s.staff.members().is_empty());
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    let condo = keeper_of(VICE_SEVEN_CONDO);
    let cook = POSTS.iter().position(|p| p.who == "cook").unwrap();
    // Asked one a tick once the room is his; made by the host on the next step.
    let n = s.run_until(|s| s.staff.members().len() == 2, 10);
    assert!(n <= 2, "{n}");
    let asks: Vec<_> = s
        .all
        .iter()
        .filter_map(|x| match x {
            Intent::AskStaff {
                post, model, at, ..
            } => Some((*post, *model, *at)),
            _ => None,
        })
        .collect();
    assert_eq!(asks.len(), 2);
    assert_eq!(asks[0].0, condo);
    assert!(asks.iter().any(|a| a.0 == cook));
    assert_eq!(
        asks[0].1,
        pandamart_vehicles::model_key("s_f_x_aa_mansionstaffhousekeeper_00")
    );
    let p = &POSTS[condo];
    assert_eq!(asks[0].2, [p.at[0], p.at[1], p.at[2]]);
    // Made and set up: heading, events blocked, the task kept, fleeing, invincible, her scenario.
    let n = s.run_until(|s| s.staff.members().iter().all(|m| m.set_up), 10);
    assert!(n < 10);
    let e = s.staff.members()[0].entity;
    assert!(e != [0; 2] && s.staff.is_staff(e));
    for i in [
        Intent::StaffHeading(e, p.at[3]),
        Intent::BlockEvents(e, true),
        Intent::KeepTask(e),
        Intent::FleeAttributes(e),
        Intent::Invincible(e),
        Intent::Scenario {
            entity: e,
            name: "stand_sweep_withpushbroom",
        },
    ] {
        assert!(has(&s.all, i), "{i:?}");
    }
    assert_eq!(s.w.scenarios.iter().filter(|x| **x == e).count(), 1);
    // The line reaches 1.4 m flat, two metres in height.
    let m = &s.staff.members()[0];
    let at = m.at.unwrap();
    assert!(
        s.staff
            .line(
                s.w.now,
                [at[0] + 0.5, at[1], at[2] - 1.0],
                s.rooms.fixtures()
            )
            .is_some()
    );
    assert_eq!(
        s.staff
            .line(
                s.w.now,
                [at[0] + 0.5, at[1], at[2] - 1.0],
                s.rooms.fixtures()
            )
            .unwrap()
            .1,
        Line::Staff(Service::Tidy)
    );
    assert!(
        s.staff
            .line(
                s.w.now,
                [at[0] + 1.5, at[1], at[2] - 1.0],
                s.rooms.fixtures()
            )
            .is_none()
    );
    assert!(
        s.staff
            .line(
                s.w.now,
                [at[0] + 0.5, at[1], at[2] - 3.0],
                s.rooms.fixtures()
            )
            .is_none()
    );
    // Three seconds on she is looked at: in another interior, made again once.
    s.w.staff_interior = Some(0x1234);
    let before = s.all.len();
    let n = s.run_until(
        |s| {
            s.all[before..]
                .iter()
                .any(|x| matches!(x, Intent::AskStaff { post, .. } if *post == condo))
        },
        40,
    );
    assert!(n < 40, "made again once");
    // Leaving: let go (a mission entity first, so the delete is ours).
    s.w.scene_loaded = true;
    s.w.pressed = true;
    s.run_until(leaving, 5);
    s.w.pressed = false;
    s.run_until(outside, 5);
    s.w.pos = [-1050.49, -1049.05, 2.76];
    let n = s.run_until(|s| s.staff.members().is_empty(), 20);
    assert!(n < 20, "let go {} steps after the leave", n);
    assert!(
        s.all
            .iter()
            .any(|x| matches!(x, Intent::MissionEntity(_) | Intent::DeleteStaff(_)))
    );
    assert!(s.w.staff.is_empty());
}

#[test]
fn a_held_line_serves_the_meal_or_the_tidy_up_and_shows_its_notice() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    s.rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "staff", true);
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    let condo = keeper_of(VICE_SEVEN_CONDO);
    let n = s.run_until(
        |s| {
            s.staff
                .members()
                .iter()
                .any(|m| m.post == condo && m.set_up)
        },
        20,
    );
    assert!(n < 20);
    // Hold Y on her line: the meal (no cook hired), the notice for four seconds, the line gone.
    s.staff.press(condo);
    let before = s.all.len();
    s.step();
    assert!(has(&s.all[before..], Intent::Meal(s.w.me)));
    assert_eq!(s.w.health, s.w.max_health as i32);
    assert_eq!(s.staff.notice.unwrap().0, Notice::Meal { restored: true });
    let at = POSTS[condo].at;
    let near = [at[0] + 0.5, at[1], at[2]];
    let shown = s.staff.line(s.w.now, near, s.rooms.fixtures()).unwrap();
    assert_eq!(
        shown,
        (0.0, Line::Notice(Notice::Meal { restored: true }), None),
        "the notice shows first"
    );
    s.run(41);
    assert_eq!(
        s.staff.line(s.w.now, near, s.rooms.fixtures()).unwrap().2,
        Some(condo),
        "the line is back after four seconds"
    );
    // The cook hired: her line is the tidy-up, nothing to eat.
    s.rooms
        .fixtures_mut()
        .set(VICE_SEVEN_CONDO, "staff:cook", true);
    s.staff.press(condo);
    let before = s.all.len();
    s.step();
    assert!(!has(&s.all[before..], Intent::Meal(s.w.me)));
    assert_eq!(s.staff.notice.unwrap().0, Notice::Tidy);
    // A press for a post that is not staffed does nothing.
    s.staff.press(keeper_of(PENTHOUSE));
    let before = s.all.len();
    s.step();
    assert!(!s.all[before..].iter().any(|x| matches!(x, Intent::Meal(_))));
}

#[test]
fn the_butler_must_be_present_and_declines_while_a_workout_is_under_way() {
    let mut s = Sim::new(&[]);
    // The penthouse is owned through the inventory, not a deed.
    s.w.owned.push(PENTHOUSE);
    s.rooms.fixtures_mut().set(PENTHOUSE, BUTLER, true);
    s.rooms.fixtures_mut().set(PENTHOUSE, "staff", true);
    // Walked in through a panel: the entry adopts the visit and the room is the penthouse's.
    s.w.pos = [-11.0, -950.0, 183.38];
    s.w.here = shell_of_way(18);
    let n = s.run_until(
        |s| s.entry.inside_home() == Some(PENTHOUSE) && s.room_home() == Some(PENTHOUSE),
        10,
    );
    assert!(n < 10);
    let butler = POSTS.iter().position(|p| p.who == "butler").unwrap();
    let n = s.run_until(
        |s| {
            s.staff
                .members()
                .iter()
                .any(|m| m.post == butler && m.set_up)
        },
        20,
    );
    assert!(n < 20);
    // The line only within reach of his post.
    assert!(
        s.staff.line(s.w.now, s.w.pos, s.rooms.fixtures()).is_none(),
        "he stands thirteen metres from the post"
    );
    let at = POSTS[butler].at;
    s.w.pos = [at[0] + 0.5, at[1], at[2]];
    assert_eq!(
        s.staff
            .line(s.w.now, s.w.pos, s.rooms.fixtures())
            .unwrap()
            .1,
        Line::Staff(Service::Ready)
    );
    // A set under way: he declines.
    s.w.gym_set_live = true;
    s.staff.press(butler);
    let before = s.all.len();
    s.step();
    assert_eq!(s.staff.notice.unwrap().0, Notice::GymBusy);
    assert!(!s.all[before..].iter().any(|x| matches!(x, Intent::Meal(_))));
    // Otherwise: the meal, the clean-up, the stamina, no sweat, and his report.
    s.w.gym_set_live = false;
    s.w.stamina = 10.0;
    s.staff.press(butler);
    let before = s.all.len();
    s.step();
    for i in [
        Intent::Meal(s.w.me),
        Intent::CleanUp(s.w.me),
        Intent::Sweat(s.w.me, 0.0),
        Intent::RestoreStamina(s.w.me),
    ] {
        assert!(has(&s.all[before..], i), "{i:?}");
    }
    assert_eq!(s.w.stamina, s.w.max_stamina);
    assert_eq!(s.staff.notice.unwrap().0, Notice::Ready { takings: None });
    // Away from the post by the time the tick runs: the press is dropped.
    s.run(70);
    s.w.pos = [-11.0, -950.0, 183.38];
    s.staff.press(butler);
    let before = s.all.len();
    s.step();
    assert!(!s.all[before..].iter().any(|x| matches!(x, Intent::Meal(_))));
}

/// Out through the door: the Leave line where he stands, the 6 s wait, then away.
pub fn leave(s: &mut Sim) {
    s.w.scene_loaded = true;
    s.w.pressed = true;
    let n = s.run_until(leaving, 5);
    assert!(n < 5, "the leave line takes the press");
    s.w.pressed = false;
    let n = s.run_until(outside, 5);
    assert!(n < 5);
    s.at([-2400.0, -5560.0, 3.0]);
    s.run(1);
}

#[test]
fn a_failed_or_timed_out_ask_leaves_the_post_empty_for_the_visit() {
    let mut s = Sim::new(&[KEY_LENTO_HOUSE]);
    s.rooms.fixtures_mut().set(KEY_LENTO_HOUSE, "staff", true);
    let keeper = keeper_of(KEY_LENTO_HOUSE);
    // The host's task fails: the entity comes back zero.
    s.w.staff_fault_next = true;
    assert!(s.enter(KEY_LENTO_HOUSE) < 600);
    let n = s.run_until(|s| s.w.staff_faulted_total == 1, 20);
    assert!(n < 20);
    // Not made: the post stays empty for the rest of the visit (nobody is asked again), as
    // v7 keeps a placeholder member.
    s.run(200);
    let asked = |s: &Sim| {
        s.all
            .iter()
            .filter(|x| matches!(x, Intent::AskStaff { post, .. } if *post == keeper))
            .count()
    };
    assert_eq!(asked(&s), 1, "not asked again while he stays");
    assert!(
        s.staff
            .members()
            .iter()
            .any(|m| m.post == keeper && m.failed)
    );
    assert!(
        !s.staff
            .line(s.w.now, s.w.pos, s.rooms.fixtures())
            .is_some_and(|(_, l, _)| matches!(l, Line::Staff(_)))
    );
    // Leaving lets the placeholder go; returning asks again, this time made.
    leave(&mut s);
    assert!(!s.staff.members().iter().any(|m| m.post == keeper));
    assert!(s.enter(KEY_LENTO_HOUSE) < 600);
    let n = s.run_until(
        |s| {
            s.staff
                .members()
                .iter()
                .any(|m| m.post == keeper && m.entity != [0; 2])
        },
        20,
    );
    assert!(n < 20);
    assert_eq!(asked(&s), 2, "one failed, one made after his return");
    // Spawning not allowed: no ask.
    let mut t = Sim::new(&[KEY_LENTO_HOUSE]);
    t.rooms.fixtures_mut().set(KEY_LENTO_HOUSE, "staff", true);
    t.w.spawn_allowed = false;
    assert!(t.enter(KEY_LENTO_HOUSE) < 600);
    t.run(5);
    assert!(!t.all.iter().any(|x| matches!(x, Intent::AskStaff { .. })));
}

#[test]
fn a_creation_under_way_is_dropped_with_its_post_and_its_result_ignored() {
    let mut s = Sim::new(&[KEY_LENTO_HOUSE]);
    s.rooms.fixtures_mut().set(KEY_LENTO_HOUSE, "staff", true);
    let keeper = keeper_of(KEY_LENTO_HOUSE);
    s.w.staff_hold = true;
    assert!(s.enter(KEY_LENTO_HOUSE) < 600);
    let n = s.run_until(|s| s.staff.members().iter().any(|m| m.post == keeper), 20);
    assert!(n < 20 && s.staff.members()[0].pending());
    // He leaves at once: the post is no longer wanted, the creation under way is dropped too
    // (v7 unpins the task; nothing is deleted, nothing is set up when it lands).
    leave(&mut s);
    assert!(s.staff.members().is_empty());
    let before = s.all.len();
    s.w.staff_made.push((keeper, [5, 99]));
    s.run(60);
    assert!(
        !s.all[before..]
            .iter()
            .any(|x| matches!(x, Intent::Scenario { entity, .. } if *entity == [5, 99]))
    );
    // Back inside: asked again.
    assert!(s.enter(KEY_LENTO_HOUSE) < 600);
    let n = s.run_until(|s| s.staff.members().iter().any(|m| m.post == keeper), 20);
    assert!(n < 20);
}

#[test]
fn the_meal_line_says_health_restored_only_when_it_was_below_the_maximum() {
    let mut s = Sim::new(&[KEY_LENTO_HOUSE]);
    s.rooms.fixtures_mut().set(KEY_LENTO_HOUSE, "staff", true);
    s.w.health = s.w.max_health as i32;
    assert!(s.enter(KEY_LENTO_HOUSE) < 600);
    s.run(120);
    let keeper = keeper_of(KEY_LENTO_HOUSE);
    assert!(
        s.staff
            .line(s.w.now, s.w.pos, s.rooms.fixtures())
            .is_none_or(|(_, _, p)| p != Some(keeper))
    );
    s.staff.press(keeper);
    let before = s.all.len();
    s.step();
    assert!(s.all[before..].iter().any(|x| matches!(x, Intent::Meal(_))));
    assert_eq!(s.staff.notice.unwrap().0, Notice::Meal { restored: false });
}
