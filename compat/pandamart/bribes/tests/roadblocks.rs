//! The roadblocks (shopbribes.rs `makers`): posts only while a road runs, nothing made with a
//! tight script entity table, displaced posts, removal at the end and after a load, late
//! results, borrowed patrols, and nothing left behind.
mod common;
use common::*;
use pandamart_bribes::*;

/// A rig with a northbound road through junctions every 50 m, the camera looking north.
fn city() -> Rig {
    let mut r = rich();
    {
        let mut w = r.world.borrow_mut();
        w.nodes = true;
        w.width = 100.0;
    }
    r.record = true;
    r
}

fn staffed() -> (Rig, usize) {
    let mut r = city();
    assert!(r.ask(Action::Road).contains(&Intent::Hold {
        quiet_traffic: true
    }));
    let ticks = r.until_staffed(600);
    assert!(ticks < 600, "the fleet was not staffed");
    r.effects();
    let posts = r.bribes.blocks().posts().to_vec();
    assert!(!posts.is_empty());
    (r, ticks)
}

fn deletes(out: &[Intent]) -> (usize, usize) {
    (
        count(out, |i| matches!(i, Intent::DeleteVehicle(_))),
        count(out, |i| matches!(i, Intent::DeletePed(_))),
    )
}

#[test]
fn posts_are_made_only_while_a_road_runs() {
    let mut r = city();
    for _ in 0..60 {
        assert!(r.after(16).is_empty());
    }
    assert_eq!((r.maker.cars, r.maker.officers), (0, 0));
    assert!(r.bribes.blocks().posts().is_empty());
    assert!(r.bribes.blocks().drained());
    // A look-away alone makes nothing.
    r.ask(Action::Look);
    for _ in 0..60 {
        assert!(r.after(16).iter().all(|i| matches!(i, Intent::Hold { .. })));
    }
    assert_eq!((r.maker.cars, r.maker.officers), (0, 0));
    assert!(r.after(300_000).contains(&Intent::Release { ceiling: 5 }));
    // A clear's grace alone makes nothing.
    r.sight.stars = 1;
    r.ask(Action::Clear);
    for _ in 0..60 {
        r.after(16);
    }
    assert_eq!((r.maker.cars, r.maker.officers), (0, 0));
    assert!(r.bribes.blocks().drained());
}

#[test]
fn the_fleet_is_made_per_post_with_the_look_and_lights_and_out_of_sight() {
    let (r, _) = staffed();
    let posts = r.bribes.blocks().posts().to_vec();
    assert!(posts.len() >= 4);
    assert!(posts.iter().all(|p| p.complete()));
    // Each car was asked for as a riot van at its spot, each officer by it.
    assert_eq!(r.maker.cars, posts.len());
    assert_eq!(r.maker.officers, posts.len());
    let (car, officer, _) = r.maker.last.unwrap();
    assert!(!car && officer == model_key(OFFICER));
    // Every entity made is ours, and the officers are protected from other removers.
    let ours = r.world.borrow().ours();
    assert_eq!(ours.len(), 2 * posts.len());
    for p in &posts {
        assert!(r.bribes.blocks().is_officer(p.officer));
        assert!(r.bribes.blocks().is_car(p.car));
        assert!(!r.bribes.blocks().is_officer(p.car));
    }
    // Nothing was placed where the camera protects: within 100 m, or in the 375 m arc ahead.
    let view = View {
        eye: [0.; 3],
        camera: Some(0.0),
        vehicle: None,
        moving: false,
    };
    for p in &posts {
        assert!(
            !view.protected(p.spot.0) && !view.protected([p.spot.2[0], p.spot.2[1], p.spot.2[2]])
        );
    }
    // The look and the lights: a made van gets the ground read and the light bar with a
    // state in turn; an officer is blocked, kept, allied, armed and standing guard.
    let mut effects = Vec::new();
    {
        let mut r2 = city();
        r2.ask(Action::Road);
        for _ in 0..4 {
            effects.extend(r2.after(16).iter().copied());
        }
    }
    let look = effects
        .iter()
        .filter_map(|i| match *i {
            Intent::Look { car, state } => Some((car, state)),
            _ => None,
        })
        .collect::<Vec<_>>();
    assert_eq!(look.len(), 1);
    assert_eq!(look[0].1, Some(1));
    assert!(effects.contains(&Intent::Settle(look[0].0)));
    let officer = effects
        .iter()
        .find_map(|i| match *i {
            Intent::Relation(e) => Some(e),
            _ => None,
        })
        .expect("an officer was made");
    for i in [
        Intent::BlockEvents(officer, true),
        Intent::KeepTask(officer, true),
        Intent::Relation(officer),
        Intent::Loadout(officer),
        Intent::Scenario(officer),
    ] {
        assert!(effects.contains(&i), "{i:?}");
    }
    assert!(
        effects
            .iter()
            .any(|i| matches!(i, Intent::Heading(e, h) if *e == officer && *h != 0.0))
    );
    assert_eq!(
        (
            r.bribes.blocks().posts().len(),
            r.world.borrow().ours().len()
        ),
        (posts.len(), ours.len()),
        "the second rig's fleet is intact too"
    );
}

#[test]
fn nothing_is_made_with_a_tight_script_entity_table() {
    for (table, cars) in [
        (Some((280, 400)), 0),
        (Some((279, 400)), 0),
        (Some((278, 400)), 1),
        (None, 1),
        (Some((0, 0)), 1),
    ] {
        let mut r = city();
        r.maker.table = table;
        r.ask(Action::Road);
        // The survey, the car asked for and made, the officer asked for.
        for _ in 0..3 {
            r.after(16);
        }
        assert_eq!(r.maker.cars, cars, "{table:?}");
        assert_eq!(r.maker.officers, cars, "{table:?}");
    }
    // The table is read again for the next car: the first pair took two entries.
    let mut r = city();
    r.maker.table = Some((278, 400));
    r.ask(Action::Road);
    for _ in 0..5 {
        r.after(16);
    }
    assert_eq!((r.maker.cars, r.maker.officers), (2, 1));
    // A fleet made before the table filled is still taken away when the road ends.
    let mut r = city();
    r.ask(Action::Road);
    r.until_staffed(600);
    r.maker.table = Some((400, 400));
    r.sight.waypoint = None;
    let out = r.after(16).to_vec();
    assert!(out.contains(&Intent::Status(Notice::RoadOpen(Opened::MarkerGone))));
    let (cars, officers) = deletes(&out);
    assert!(cars > 0 && cars == officers);
    assert!(r.bribes.blocks().drained());
}

#[test]
fn a_displaced_post_is_rebuilt_out_of_sight_and_left_alone_in_view() {
    let (mut r, _) = staffed();
    let post = r.bribes.blocks().posts()[0];
    let (car, officer, spot) = (post.car, post.officer, post.spot);
    let at = r.world.borrow().at(car).unwrap();
    // Knocked 10 m along the street: out of sight, after three unseen sweeps it is put back.
    r.world
        .borrow_mut()
        .move_to(car, [at[0] + 10.0, at[1], at[2]]);
    let mut effects = Vec::new();
    for _ in 0..40 {
        effects.extend(r.after(16).iter().copied());
    }
    assert!(
        effects.contains(&Intent::Coords(
            car,
            [spot.0[0], spot.0[1], spot.0[2] + 0.6]
        )),
        "the car is put back on its spot"
    );
    assert!(effects.contains(&Intent::Coords(
        officer,
        [spot.2[0], spot.2[1], spot.2[2] + 0.3]
    )));
    assert!(effects.contains(&Intent::Rotation(car, spot.1.to_radians())));
    assert!(effects.contains(&Intent::Settle(car)));
    assert_eq!(deletes(&effects), (0, 0));
    assert_eq!(
        r.bribes
            .blocks()
            .posts()
            .iter()
            .filter(|p| p.car == car)
            .count(),
        1
    );
    // Displaced while in view: neither rebuilt nor removed while he looks at it.
    let at = r.world.borrow().at(car).unwrap();
    r.sight.pos = [at[0], at[1] - 60.0, at[2]];
    r.world
        .borrow_mut()
        .move_to(car, [at[0] + 10.0, at[1], at[2]]);
    let effects = {
        let mut v = Vec::new();
        for _ in 0..40 {
            v.extend(r.after(16).iter().copied());
        }
        v
    };
    assert_eq!(deletes(&effects), (0, 0));
    assert!(
        !effects
            .iter()
            .any(|i| matches!(i, Intent::Coords(e, _) if *e == car))
    );
    assert!(
        r.bribes
            .blocks()
            .posts()
            .iter()
            .any(|p| p.car == car && p.officer == officer)
    );
}

#[test]
fn a_displaced_post_is_removed_when_a_player_takes_its_lane_or_it_blocks_his() {
    // (1) He got into a post's car: it is let go, never deleted, and the officer taken away.
    let (mut r, _) = staffed();
    let post = r.bribes.blocks().posts()[0];
    let (car, officer) = (post.car, post.officer);
    r.world.borrow_mut().occupy(car);
    let mut effects = Vec::new();
    for _ in 0..40 {
        effects.extend(r.after(16).iter().copied());
    }
    assert!(
        effects.contains(&Intent::Freeze(car, false)) && effects.contains(&Intent::Doors(car, 1))
    );
    assert_eq!(deletes(&effects), (0, 1));
    assert!(effects.contains(&Intent::DeletePed(officer)));
    assert!(!r.bribes.blocks().is_car(car));
    assert!(
        r.world.borrow().ours().contains(&car),
        "still in the world, no longer ours"
    );
    // (2) A knocked patrol lying in his lane within 90 m leaves the lane at once, in view
    // and although its corner is protected by the near zone: a lane obstruction goes. With
    // a junction further on to guard, the pair is moved there; with nothing to guard, it is
    // taken away.
    for (width, moved) in [(100.0, true), (0.0, false)] {
        let (mut r, _) = staffed();
        let post = r
            .bribes
            .blocks()
            .posts()
            .iter()
            .copied()
            .find(|p| p.spot.0[1] > 375.0)
            .expect("a post ahead");
        let (car, officer) = (post.car, post.officer);
        // He drives north toward it and stops 80 m short, then rolls 20 m on.
        r.sight.vehicle = Some([6, 1]);
        r.sight.heading = Some(0.0);
        r.sight.pos = [0.0, post.spot.0[1] - 80.0, 0.0];
        for _ in 0..40 {
            r.after(16);
        }
        r.world.borrow_mut().width = width;
        r.effects();
        r.sight.pos = [0.0, post.spot.0[1] - 60.0, 0.0];
        r.world
            .borrow_mut()
            .move_to(car, [0.0, post.spot.0[1], 0.0]);
        let mut effects = Vec::new();
        for _ in 0..40 {
            effects.extend(r.after(16).iter().copied());
        }
        if moved {
            let to = effects
                .iter()
                .find_map(|i| match *i {
                    Intent::Coords(e, at) if e == car => Some(at),
                    _ => None,
                })
                .expect("the pair is moved off the lane at once");
            assert!(to[1] > 375.0 + 60.0, "onto a junction further on: {to:?}");
            assert!(effects.contains(&Intent::Coords(officer, [to[0] + 3.0, to[1], to[2] - 0.3])));
            assert_eq!(deletes(&effects), (0, 0));
            assert!(r.bribes.blocks().is_car(car) && r.bribes.blocks().is_officer(officer));
        } else {
            assert!(effects.contains(&Intent::DeleteVehicle(car)), "{effects:?}");
            assert!(effects.contains(&Intent::DeletePed(officer)));
            assert!(!r.world.borrow().ours().contains(&car));
            assert!(!r.bribes.blocks().is_officer(officer));
        }
    }
}

#[test]
fn every_vehicle_and_officer_is_taken_away_when_the_road_ends() {
    let (mut r, _) = staffed();
    let posts = r.bribes.blocks().posts().to_vec();
    let ours = r.world.borrow().ours();
    assert_eq!(ours.len(), 2 * posts.len());
    r.sight.pos = [0.0, 961.0, 0.0];
    let out = r.after(16).to_vec();
    assert!(out.contains(&Intent::Status(Notice::RoadOpen(Opened::Arrived))));
    let (cars, officers) = deletes(&out);
    assert_eq!((cars, officers), (posts.len(), posts.len()));
    assert_eq!(
        out.iter()
            .filter(|i| matches!(i, Intent::ReleaseCar(_)))
            .count(),
        0
    );
    assert!(r.world.borrow().ours().is_empty(), "nothing left behind");
    assert!(r.bribes.blocks().drained());
    assert!(out.contains(&Intent::Release { ceiling: 5 }));
    assert!(!r.bribes.drained(), "the ceiling is not read back yet");
    assert!(r.after(1).is_empty() && r.bribes.drained());
    // Nothing more is made or asked.
    let (cars, officers) = (r.maker.cars, r.maker.officers);
    for _ in 0..60 {
        assert!(r.after(16).is_empty());
    }
    assert_eq!((r.maker.cars, r.maker.officers), (cars, officers));
}

#[test]
fn a_pair_in_sight_at_the_end_is_handed_back_to_traffic() {
    let (mut r, _) = staffed();
    let post = r.bribes.blocks().posts()[0];
    let (car, officer) = (post.car, post.officer);
    let at = r.world.borrow().at(car).unwrap();
    // He stands 50 m from it, looking at it.
    r.sight.pos = [at[0], at[1] - 50.0, at[2]];
    r.sight.waypoint = None;
    let out = r.after(16).to_vec();
    for i in [
        Intent::Freeze(car, false),
        Intent::Doors(car, 1),
        Intent::ReleaseCar(car),
        Intent::KeepTask(officer, false),
        Intent::BlockEvents(officer, false),
        Intent::ReleaseOfficer(officer),
    ] {
        assert!(out.contains(&i), "{i:?} missing from {out:?}");
    }
    assert!(!out.contains(&Intent::DeleteVehicle(car)));
    assert!(!out.contains(&Intent::DeletePed(officer)));
    assert!(r.world.borrow().ours().is_empty());
    let released = r.world.borrow().released();
    assert!(released.contains(&car) && released.contains(&officer));
    assert!(r.bribes.blocks().drained());
}

#[test]
fn a_load_takes_the_fleet_away_with_the_rest() {
    // The world after the load no longer has the entities: nothing to delete, all gone.
    let (mut r, _) = staffed();
    let posts = r.bribes.blocks().posts().to_vec();
    let next = Owner {
        generation: 2,
        actor: [8, 8],
        ..OWNER
    };
    r.bribes.load(next);
    {
        let mut w = r.world.borrow_mut();
        for p in &posts {
            w.gone.push(p.car);
            w.gone.push(p.officer);
        }
    }
    assert!(
        r.ask(Action::Look).is_empty(),
        "a sight from before the load"
    );
    r.sight.frame = Frame { owner: next, ms: 0 };
    r.sight.ready = false;
    assert!(r.tick().is_empty());
    assert!(
        !r.bribes.blocks().drained(),
        "waited for the next ready tick"
    );
    r.sight.ready = true;
    let out = r.tick().to_vec();
    assert_eq!(
        out,
        [
            Intent::Status(Notice::RoadOpen(Opened::Ended)),
            Intent::Release { ceiling: 5 }
        ]
    );
    assert!(r.bribes.blocks().drained());
    assert!(r.after(1).is_empty() && r.bribes.drained());
    // Entities that survived the load in the host's reading are taken away.
    let (mut r, _) = staffed();
    r.bribes.load(next);
    r.sight.frame = Frame { owner: next, ms: 0 };
    let out = r.tick().to_vec();
    assert!(out.contains(&Intent::Status(Notice::RoadOpen(Opened::Ended))));
    assert!(deletes(&out).0 > 0);
    assert!(r.world.borrow().ours().is_empty());
    assert!(r.bribes.blocks().drained());
}

#[test]
fn a_late_creation_after_the_road_ended_is_deleted_or_handed_back() {
    // Out of sight: deleted as soon as it is made.
    let mut r = city();
    r.maker.answer = Answer::Never;
    r.ask(Action::Road);
    let mut asked = None;
    for _ in 0..20 {
        r.after(16);
        if let Some(id) = r.maker.request(0) {
            asked = Some(id);
            break;
        }
    }
    let id = asked.expect("a car was asked for");
    assert!(r.bribes.blocks().pending().0.is_some());
    r.sight.waypoint = None;
    let out = r.after(16).to_vec();
    assert!(out.contains(&Intent::Status(Notice::RoadOpen(Opened::MarkerGone))));
    assert!(
        !r.bribes.blocks().drained(),
        "the car in flight is waited for"
    );
    let e = r.maker.finish(id).expect("finished by hand");
    r.world.borrow_mut().place(e, Some([0.0, -400.0, 0.0]));
    let out = r.after(16).to_vec();
    assert!(out.contains(&Intent::MissionEntity(e)) && out.contains(&Intent::DeleteVehicle(e)));
    assert_eq!(deletes(&out), (1, 0));
    assert!(r.bribes.blocks().drained());
    assert!(!r.bribes.blocks().is_car(e));
    // In sight: handed back to the game.
    let mut r = city();
    r.maker.answer = Answer::Never;
    r.ask(Action::Road);
    let id = (0..20)
        .find_map(|_| {
            r.after(16);
            r.maker.request(0)
        })
        .expect("a car was asked for");
    r.sight.waypoint = None;
    r.after(16);
    let e = r.maker.finish(id).unwrap();
    r.world.borrow_mut().place(e, Some([0.0, 40.0, 0.0]));
    let out = r.after(16).to_vec();
    assert!(out.contains(&Intent::Freeze(e, false)) && out.contains(&Intent::ReleaseCar(e)));
    assert!(!out.contains(&Intent::DeleteVehicle(e)));
    assert!(r.bribes.blocks().drained());
    // A failed creation leaves nothing and backs off.
    let mut r = city();
    r.maker.answer = Answer::Fails;
    r.ask(Action::Road);
    for _ in 0..10 {
        r.after(16);
    }
    assert!(r.maker.cars > 0, "asked again after the back-off");
    assert!(r.world.borrow().ours().is_empty());
    assert!(r.bribes.blocks().posts().iter().all(|p| p.car == NOBODY));
    // Given up after MAKE_MS.
    let mut r = city();
    r.maker.answer = Answer::Never;
    r.ask(Action::Road);
    for _ in 0..20 {
        r.after(16);
    }
    assert!(r.bribes.blocks().pending().0.is_some());
    r.after(MAKE_MS);
    assert!(r.bribes.blocks().pending().0.is_none());
}

#[test]
fn a_borrowed_patrol_is_moved_onto_the_first_spot_with_its_crew_taken_out() {
    let mut r = city();
    {
        let mut w = r.world.borrow_mut();
        let patrol = Patrol {
            car: [900, 1],
            pos: [0.0, -200.0, 0.0],
            model: 0x1234,
            law: true,
            mission: false,
            class: 18,
        };
        w.patrols = vec![
            Patrol {
                car: [901, 1],
                pos: [0.0, -300.0, 0.0],
                ..patrol
            },
            patrol,
        ];
        w.place([900, 1], Some([0.0, -200.0, 0.0]));
        w.place([901, 1], Some([0.0, -300.0, 0.0]));
        // A driver and a passenger in the nearest one.
        w.crew.push((
            [900, 1],
            Occupant {
                ped: [910, 1],
                player: false,
                mission: false,
            },
        ));
        w.crew.push((
            [900, 1],
            Occupant {
                ped: [911, 1],
                player: false,
                mission: false,
            },
        ));
    }
    let mut out = r.ask(Action::Road).to_vec();
    out.extend(r.after(16).iter().copied());
    let spot = r.bribes.blocks().posts()[0].spot;
    // The nearest patrol (200 m behind, out of the camera's arc) is moved onto the spot.
    assert!(out.contains(&Intent::MissionEntity([900, 1])));
    assert!(
        out.contains(&Intent::MissionEntity([910, 1]))
            && out.contains(&Intent::DeletePed([910, 1]))
    );
    assert!(out.contains(&Intent::DeletePed([911, 1])));
    assert!(out.contains(&Intent::Coords(
        [900, 1],
        [spot.0[0], spot.0[1], spot.0[2] + 0.6]
    )));
    assert!(out.contains(&Intent::Rotation([900, 1], spot.1.to_radians())));
    assert!(out.contains(&Intent::Settle([900, 1])));
    assert!(out.contains(&Intent::Look {
        car: [900, 1],
        state: None
    }));
    assert_eq!(
        r.maker.cars, 0,
        "no van asked for while a patrol is borrowed"
    );
    assert_eq!(r.bribes.blocks().posts()[0].car, [900, 1]);
    // The second patrol serves the next spot; vans for the rest.
    r.until_staffed(600);
    assert_eq!(r.maker.cars, r.bribes.blocks().posts().len() - 2);
    let ours = r.world.borrow().ours();
    assert!(ours.contains(&[900, 1]) && ours.contains(&[901, 1]));
}

#[test]
fn a_borrowed_patrol_is_left_alone_when_it_is_protected_or_in_view() {
    // A player in it: protected.
    let mut r = city();
    {
        let mut w = r.world.borrow_mut();
        w.patrols = vec![Patrol {
            car: [900, 1],
            pos: [0.0, -200.0, 0.0],
            model: 0x1234,
            law: true,
            mission: false,
            class: 18,
        }];
        w.place([900, 1], Some([0.0, -200.0, 0.0]));
        w.crew.push((
            [900, 1],
            Occupant {
                ped: [910, 1],
                player: true,
                mission: false,
            },
        ));
    }
    r.ask(Action::Road);
    for _ in 0..6 {
        r.after(16);
    }
    let out = r.world.borrow().effects.clone();
    assert!(!out.iter().any(|i| matches!(i, Intent::DeletePed(_))));
    assert!(!out.iter().any(|i| matches!(i, Intent::Coords([900, 1], _))));
    assert!(r.world.borrow().ours().contains(&[900, 1]));
    assert!(r.bribes.blocks().posts().iter().all(|p| p.car != [900, 1]));
    // Driven into the picture since the survey: not taken, and dropped from the list.
    let mut r = city();
    {
        let mut w = r.world.borrow_mut();
        w.patrols = vec![Patrol {
            car: [900, 1],
            pos: [0.0, -200.0, 0.0],
            model: 0x1234,
            law: true,
            mission: false,
            class: 18,
        }];
        w.place([900, 1], Some([0.0, 40.0, 0.0]));
    }
    r.ask(Action::Road);
    for _ in 0..6 {
        r.after(16);
    }
    let out = r.world.borrow().effects.clone();
    assert!(!out.iter().any(|i| matches!(i, Intent::Coords([900, 1], _))));
    assert!(r.bribes.blocks().posts().iter().all(|p| p.car != [900, 1]));
    assert!(r.maker.cars > 0, "a van is made instead");
    // A mission entity, or a non-law vehicle, or a helicopter: never borrowed.
    let mut r = city();
    {
        let mut w = r.world.borrow_mut();
        let patrol = Patrol {
            car: [900, 1],
            pos: [0.0, -200.0, 0.0],
            model: 0x1234,
            law: true,
            mission: true,
            class: 18,
        };
        w.patrols = vec![
            patrol,
            Patrol {
                car: [901, 1],
                law: false,
                ..patrol
            },
            Patrol {
                car: [902, 1],
                class: 15,
                ..patrol
            },
        ];
        w.place([900, 1], Some([0.0, -200.0, 0.0]));
    }
    r.ask(Action::Road);
    for _ in 0..6 {
        r.after(16);
    }
    assert!(
        !r.world
            .borrow()
            .effects
            .iter()
            .any(|i| matches!(i, Intent::Coords([900, 1], _)))
    );
    assert!(r.maker.cars > 0);
}

#[test]
fn an_officer_whose_car_is_gone_or_who_is_down_is_taken_away() {
    // Streamed out.
    let (mut r, _) = staffed();
    let post = r.bribes.blocks().posts()[0];
    let (car, officer) = (post.car, post.officer);
    r.world.borrow_mut().vanish(car);
    let mut effects = Vec::new();
    for _ in 0..40 {
        effects.extend(r.after(16).iter().copied());
    }
    assert!(effects.contains(&Intent::DeletePed(officer)));
    assert!(
        !effects
            .iter()
            .any(|i| matches!(i, Intent::DeleteVehicle(e) if *e == car))
    );
    assert!(!r.bribes.blocks().is_officer(officer));
    // Down.
    let (mut r, _) = staffed();
    let post = r.bribes.blocks().posts()[0];
    let officer = post.officer;
    r.world.borrow_mut().kill(officer);
    let mut effects = Vec::new();
    for _ in 0..40 {
        effects.extend(r.after(16).iter().copied());
    }
    assert!(effects.contains(&Intent::DeletePed(officer)));
    assert!(!r.bribes.blocks().is_officer(officer));
    // An officer in sight whose car is gone is handed back, not deleted.
    let (mut r, _) = staffed();
    let post = r.bribes.blocks().posts()[0];
    let (car, officer) = (post.car, post.officer);
    let at = r.world.borrow().at(officer).unwrap();
    r.sight.pos = [at[0], at[1] - 50.0, at[2]];
    r.world.borrow_mut().vanish(car);
    let mut effects = Vec::new();
    for _ in 0..40 {
        effects.extend(r.after(16).iter().copied());
    }
    assert!(effects.contains(&Intent::ReleaseOfficer(officer)));
    assert!(!effects.contains(&Intent::DeletePed(officer)));
}

#[test]
fn without_a_maker_nothing_is_made_or_retired() {
    let mut r = city();
    r.maker.thread = None;
    r.ask(Action::Road);
    for _ in 0..40 {
        assert!(r.after(16).iter().all(|i| matches!(i, Intent::Hold { .. })));
    }
    assert_eq!((r.maker.cars, r.maker.officers), (0, 0));
    assert!(r.bribes.blocks().posts().is_empty());
    // The maker thread alone retires.
    let (mut r, _) = staffed();
    r.maker.thread = None;
    r.sight.waypoint = None;
    let out = r.after(16).to_vec();
    assert!(out.contains(&Intent::Status(Notice::RoadOpen(Opened::MarkerGone))));
    assert_eq!(deletes(&out), (0, 0));
    assert!(!r.bribes.blocks().drained());
    assert_eq!(
        r.world.borrow().ours().len(),
        2 * r.bribes.blocks().posts().len()
    );
    r.maker.thread = Some(2);
    let out = r.after(16).to_vec();
    assert!(deletes(&out).0 > 0);
    assert!(r.bribes.blocks().drained());
}

#[test]
fn a_spot_with_a_vehicle_in_it_is_left_alone_until_it_is_clear() {
    let mut r = city();
    r.world.borrow_mut().within = Some(true);
    r.ask(Action::Road);
    for _ in 0..10 {
        r.after(16);
    }
    assert_eq!(r.maker.cars, 0, "nothing made onto an occupied spot");
    assert!(r.bribes.blocks().posts().iter().all(|p| p.car == NOBODY));
    r.world.borrow_mut().within = None;
    for _ in 0..10 {
        r.after(16);
    }
    assert_eq!(r.maker.cars, 0, "an unreadable pool is treated as blocked");
    r.world.borrow_mut().within = Some(false);
    let n = r.until_staffed(600);
    assert!(n < 600);
}

#[test]
fn the_unload_ends_the_road_and_the_fleet_is_taken_away_on_the_next_tick() {
    let (mut r, _) = staffed();
    let mut out = Vec::new();
    r.bribes.unload(&mut out);
    assert!(out.contains(&Intent::Release { ceiling: 5 }));
    assert!(!r.bribes.blocks().drained());
    let out = r.after(16).to_vec();
    assert!(deletes(&out).0 > 0);
    assert!(r.bribes.blocks().drained());
    assert!(r.after(1).is_empty() && r.bribes.drained());
}

#[test]
fn the_driven_road_is_part_of_every_survey() {
    let mut blocks = Blocks::default();
    let fleet = Fleet::default();
    blocks.start([0.0; 3], &fleet);
    let mut previous = None;
    let mut plan = Plan::default();
    for y in [0.0, 20.0, 40.0] {
        let pos = [0.0, y, 0.0];
        plan = blocks.survey(pos, MARKER, previous, None, Some(0.0), &fleet);
        previous = Some(pos);
    }
    assert_eq!(
        plan.recent.as_slice(),
        [[0.0; 3], [0.0, 20.0, 0.0], [0.0, 40.0, 0.0]]
    );
    // A new road starts with an empty record.
    blocks.start([0.0; 3], &fleet);
    let plan = blocks.survey([0.0; 3], MARKER, None, None, Some(0.0), &fleet);
    assert_eq!(plan.recent.as_slice(), [[0.0; 3]]);
}
