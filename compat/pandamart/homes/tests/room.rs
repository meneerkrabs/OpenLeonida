//! The rooms and their maker (shoprooms.rs): the table, the visit's props asked one a tick,
//! placed once made, let go on leaving, the shell's own objects taken out and put back, the
//! refusals (a model the game lacks, a full entity table, a refused request, a slow stream)
//! and the save that began inside a room.
mod common;
use common::*;
use pandamart_homes::room::*;
use pandamart_homes::way::*;
use pandamart_homes::{Intent, Line, Prop, Source};
use pandamart_vehicles::model_key;

fn asks(out: &[Intent]) -> Vec<Prop> {
    out.iter()
        .filter_map(|i| match i {
            Intent::AskProp { prop, .. } => Some(*prop),
            _ => None,
        })
        .collect()
}

#[test]
fn the_table_has_v7s_rooms_and_fixtures() {
    let t = table();
    assert_eq!(t.rooms.len(), 19);
    assert_eq!(t.fixtures.len(), 121);
    assert_eq!(t.rooms.iter().filter(|r| r.home.is_some()).count(), 18);
    assert_eq!(t.rooms[0].name, "Vice Seven Condo");
    assert_eq!(
        (
            t.rooms[0].props.len(),
            t.rooms[0].hides.len(),
            t.rooms[0].maphides.len(),
            t.rooms[0].group_hides.len()
        ),
        (25, 187, 2, 5)
    );
    assert!(t.rooms[0].private && !t.rooms[1].private);
    assert_eq!(t.rooms[0].enter, Some([1361.3, 1382.95, 12.3, 0.0]));
    assert_eq!(t.rooms.iter().filter(|r| r.enter.is_some()).count(), 1);
    assert_eq!(t.rooms[1].props.len(), 2);
    assert_eq!(t.rooms[5].props.len(), 11);
    assert_eq!(t.rooms[16].props.len(), 1);
    assert_eq!(
        t.fixtures
            .iter()
            .filter(|f| f.home == VICE_SEVEN_CONDO)
            .count(),
        10
    );
    assert_eq!(
        t.fixtures.iter().filter(|f| f.home == 0x4352_5553).count(),
        23
    );
    // A `group` fixture is made while the group is on, an `unless` one while it is off.
    assert_eq!(t.fixtures.iter().filter(|f| !f.installed).count(), 2);
    assert_eq!(
        t.fixtures
            .iter()
            .filter(|f| f.home == VICE_SEVEN_CONDO && f.group == 8)
            .count(),
        2
    );
    assert_ne!(model_key("prop_am_fridge_01a"), 0);
    // A garage room has no hides of its own: its groups carry them.
    assert!(garage_room(&t.rooms[10]) && !garage_room(&t.rooms[0]));
    assert_eq!(
        home_inside(VICE_SEVEN_CONDO),
        Some([1361.3, 1382.95, 12.3, 0.0])
    );
    assert_eq!(home_inside(PENTHOUSE), None);
    // A prop's spot is its own place, except in a garage's room: there it is made 0.4 m
    // nearer the room's middle and 0.05 to 1.2 m above its floor.
    assert_eq!(
        make_spot(&t.rooms, [1362.4, 1384.2, 11.41]),
        [1362.4, 1384.2, 11.41]
    );
    let g = &t.rooms[10];
    let spot = make_spot(&t.rooms, [g.at[0] + 2.0, g.at[1], g.at[2] + 3.0]);
    assert!((spot[0] - (g.at[0] + 2.0 - 0.4)).abs() < 1e-4 && spot[1] == g.at[1]);
    assert_eq!(spot[2], g.at[2] + 1.2);
    let low = make_spot(&t.rooms, [g.at[0] + 2.0, g.at[1], g.at[2] - 1.0]);
    assert_eq!(low[2], g.at[2] + 0.05);
    // Gym pieces by name.
    assert!(
        GYM_PIECES.iter().all(|p| gym_piece(model_key(p)))
            && !gym_piece(model_key("prop_am_fridge_01a"))
    );
    // A visit is furnished when every asked prop of the visit is made, failed or let go.
    assert!(visit_furnished(&[], 0, 1));
}

#[test]
fn a_visit_asks_one_prop_a_tick_places_it_when_made_and_lets_all_go_on_leaving() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    let r = &table().rooms[0];
    // Through the door: the entry prepares the room before he is moved.
    s.at([-1050.49, -1049.05, 2.76]);
    s.step();
    s.w.pressed = true;
    s.run_until(entering, 5);
    s.w.pressed = false;
    // The room is asked one prop a tick (100 ms) while he waits at the door.
    let before = s.all.len();
    s.run(3);
    let asked = asks(&s.all[before..]);
    assert_eq!(asked.len(), 3, "{asked:?}");
    assert!(
        asked
            .iter()
            .all(|p| r.props.iter().any(|q| q.model == p.model))
    );
    // The hides of the room are asked once the shell is there; the map hides too, made again
    // at the pass two seconds in.
    assert!(s.all.iter().any(|x| matches!(x, Intent::HideModel { .. })));
    let n = s.run_until(
        |s| {
            s.all
                .iter()
                .any(|x| matches!(x, Intent::UnhideModel { .. }))
        },
        40,
    );
    assert!(n < 40, "the first pass");
    // He is put inside once every prop is made or given up.
    let n = s.run_until(inside, 400);
    assert!(inside(&s), "{n}");
    let made = s
        .rooms
        .props()
        .iter()
        .filter(|p| p.room == Some(0) && p.state == PropState::Made)
        .count();
    assert_eq!(
        made,
        r.props.len(),
        "every room prop made by the answering host"
    );
    assert!(
        s.rooms
            .props()
            .iter()
            .filter(|p| p.room.is_some())
            .all(|p| p.room == Some(0) && p.entity != [0; 2])
    );
    assert_eq!(s.rooms.props()[0].prop(), r.props[0]);
    assert!(s.w.objects.len() >= r.props.len());
    // Each made prop was placed on the ground with its heading.
    let places = s
        .all
        .iter()
        .filter(|x| matches!(x, Intent::PlaceProp { .. }))
        .count();
    assert!(places >= r.props.len(), "every room prop placed");
    // Leaving: the props are deleted and the map hides withdrawn.
    s.w.scene_loaded = true;
    s.w.pressed = true;
    s.run_until(leaving, 5);
    s.w.pressed = false;
    s.run_until(outside, 5);
    s.w.pos = [-1050.49, -1049.05, 2.76];
    let n = s.run_until(|s| s.w.objects.is_empty(), 40);
    assert!(n < 40, "all deleted {} steps after the leave", n);
    assert!(
        s.all
            .iter()
            .any(|x| matches!(x, Intent::UnhideModel { .. }))
    );
}

#[test]
fn the_shell_objects_of_the_hide_lines_are_taken_out_and_put_back_but_never_our_own() {
    let mut s = Sim::new(&[KEY_LENTO_HOUSE]);
    let r = &table().rooms[5];
    // A shell object of a hidden model inside the hide radius, one of another model, and one
    // of a hidden model far below.
    let hidden = r.hides[0].0;
    s.w.objects
        .push(([9, 1], hidden, [r.at[0] + 1.0, r.at[1], r.at[2]]));
    s.w.objects.push((
        [9, 2],
        0x1234_5678_9abc_def0,
        [r.at[0] + 1.0, r.at[1], r.at[2]],
    ));
    s.w.objects
        .push(([9, 3], hidden, [r.at[0] + 1.0, r.at[1], r.at[2] - 40.0]));
    assert!(s.enter(KEY_LENTO_HOUSE) < 600);
    assert!(inside(&s));
    assert!(
        has(
            &s.all,
            Intent::Strip([9, 1], [r.at[0] + 1.0, r.at[1], r.at[2]])
        ),
        "the shell's own object goes 40 m down"
    );
    assert!(
        !s.all.iter().any(|x| matches!(x, Intent::Strip([9, 2], _))),
        "another model stays"
    );
    assert!(
        !s.all.iter().any(|x| matches!(x, Intent::Strip([9, 3], _))),
        "below the floor stays"
    );
    // Our own props are never taken, though one may be of a hidden model.
    let ours: Vec<_> = s
        .rooms
        .props()
        .iter()
        .filter(|p| p.state == PropState::Made)
        .map(|p| p.entity)
        .collect();
    assert!(!ours.is_empty());
    assert!(
        !s.all
            .iter()
            .any(|x| matches!(x, Intent::Strip(e, _) if ours.contains(e)))
    );
    // A pass every two seconds takes out what streamed in late, and never twice.
    s.w.objects
        .push(([9, 4], hidden, [r.at[0] - 1.0, r.at[1], r.at[2]]));
    let strips = s
        .all
        .iter()
        .filter(|x| matches!(x, Intent::Strip(..)))
        .count();
    let n = s.run_until(
        |s| {
            s.all
                .iter()
                .filter(|x| matches!(x, Intent::Strip(..)))
                .count()
                > strips
        },
        40,
    );
    assert!(n < 40, "the second pass takes the late object");
    assert!(has(
        &s.all,
        Intent::Strip([9, 4], [r.at[0] - 1.0, r.at[1], r.at[2]])
    ));
    s.run(45);
    let strips = s
        .all
        .iter()
        .filter(|x| matches!(x, Intent::Strip(..)))
        .count();
    s.run(100);
    assert_eq!(
        s.all
            .iter()
            .filter(|x| matches!(x, Intent::Strip(..)))
            .count(),
        strips,
        "one object once"
    );
    // Leaving: thirty metres off, the objects are put back where they stood.
    s.w.pos = [r.at[0] + 30.0, r.at[1], r.at[2]];
    s.w.here = 0;
    let n = s.run_until(
        |s| {
            s.all
                .iter()
                .any(|x| matches!(x, Intent::Restore([9, 1], p) if *p == [r.at[0] + 1.0, r.at[1], r.at[2]]))
        },
        40,
    );
    assert!(n < 40, "restored {} steps after he left", n);
    assert!(has(
        &s.all,
        Intent::Restore([9, 4], [r.at[0] - 1.0, r.at[1], r.at[2]])
    ));
    let n = s.run_until(|s| !s.rooms.props().iter().any(|p| p.room.is_some()), 5);
    assert!(
        n < 5,
        "the room's own props deleted with the room: {:?}",
        s.rooms
            .props()
            .iter()
            .map(|p| (p.state, p.room))
            .collect::<Vec<_>>()
    );
}

#[test]
fn a_model_the_game_lacks_is_skipped_and_a_full_entity_table_refuses_the_request() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    let r = &table().rooms[0];
    s.w.unknown.push(r.props[0].model);
    s.w.unknown.push(r.props[1].model);
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    assert_eq!(
        s.rooms
            .props()
            .iter()
            .filter(|p| p.state == PropState::Failed)
            .count(),
        2
    );
    assert!(
        !s.all
            .iter()
            .any(|x| matches!(x, Intent::AskProp { prop, .. } if prop.model == r.props[0].model))
    );
    assert_eq!(
        s.rooms
            .props()
            .iter()
            .filter(|p| p.state == PropState::Made)
            .count(),
        r.props.len() - 2
    );
    // The entity table nearly full: no request goes out while it would leave less than the
    // reserve for the game.
    let mut t = Sim::new(&[VICE_SEVEN_CONDO]);
    t.w.table = Some((256 - RESERVE_FOR_GAME, 256));
    t.at([-1050.49, -1049.05, 2.76]);
    t.step();
    t.w.pressed = true;
    t.run_until(entering, 5);
    t.w.pressed = false;
    t.run(10);
    assert!(
        asks(&t.all).is_empty(),
        "no request while the table is short"
    );
    assert!(t.rooms.guard_refusing);
    assert!(!inside(&t));
    // Room again: the asks go out.
    t.w.table = Some((0, 256));
    let n = t.run_until(|s| !asks(&s.all).is_empty(), 10);
    assert!(n < 10 && !t.rooms.guard_refusing);
}

#[test]
fn a_request_refused_at_once_is_asked_again_and_a_slow_model_does_not_block_the_visit() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    let r = &table().rooms[0];
    // The first ask is refused by the host (its thread may not own entities): the task moves
    // to another thread and the prop is asked again, up to six times; the visit waits.
    s.at([-1050.49, -1049.05, 2.76]);
    s.step();
    s.w.pressed = true;
    s.run_until(entering, 5);
    s.w.pressed = false;
    s.w.refuse_next = true;
    let n = s.run_until(|s| s.w.refused_total == 1, 5);
    assert!(n < 5, "the first ask refused: {} asks", asks(&s.all).len());
    s.run(2);
    assert_eq!(s.w.thread, 78, "the object task moved to another thread");
    assert_eq!(s.rooms.maker(), Some(78));
    assert!(
        s.rooms.props().iter().any(|p| p.tries >= 2),
        "the refused prop asked again: {:?}",
        s.rooms.props().iter().map(|p| p.tries).collect::<Vec<_>>()
    );
    let n = s.run_until(inside, 400);
    assert!(inside(&s), "{n}");
    assert!(
        s.rooms
            .props()
            .iter()
            .filter(|p| p.room.is_some())
            .all(|p| p.state == PropState::Made),
        "every refused request asked again: {:?}",
        s.rooms.props().iter().map(|p| p.state).collect::<Vec<_>>()
    );
    assert!(
        s.rooms
            .props()
            .iter()
            .filter(|p| p.room.is_some() && p.state == PropState::Made)
            .count()
            >= r.props.len() - 1
    );
    // A slow model: six seconds at most, then the visit goes on without it; the task is kept.
    let mut t = Sim::new(&[VICE_SEVEN_CONDO]);
    t.w.slow.push(r.props[3].model);
    let n = t.enter(VICE_SEVEN_CONDO);
    assert!(n < 600 && inside(&t));
    let late: Vec<_> = t
        .rooms
        .props()
        .iter()
        .filter(|p| p.state == PropState::Late)
        .collect();
    assert_eq!(late.len(), 1);
    assert_eq!(late[0].model, r.props[3].model);
    assert!(
        t.rooms
            .props()
            .iter()
            .filter(|p| p.state == PropState::Made)
            .count()
            >= r.props.len() - 1
    );
    // The model streams after all: placed, unless he has left by then.
    t.w.slow.clear();
    let id = late[0].id;
    t.w.made.push((id, [3, 99]));
    t.w.objects.push(([3, 99], late[0].model, late[0].at));
    let n = t.run_until(
        |s| {
            s.rooms
                .props()
                .iter()
                .any(|p| p.entity == [3, 99] && p.state == PropState::Made)
        },
        5,
    );
    assert!(n < 5);
    // A model that never comes is given up after two minutes.
    let mut u = Sim::new(&[VICE_SEVEN_CONDO]);
    u.w.slow.push(r.props[3].model);
    u.enter(VICE_SEVEN_CONDO);
    u.run(1200);
    assert!(
        u.rooms
            .props()
            .iter()
            .any(|p| p.state == PropState::Failed && p.model == r.props[3].model)
    );
}

#[test]
fn the_fixture_groups_switched_on_bring_their_props_while_he_is_inside() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    let t = table();
    let tv: Vec<_> = t
        .fixtures
        .iter()
        .filter(|f| f.home == VICE_SEVEN_CONDO && f.group == 8)
        .collect();
    assert_eq!(tv.len(), 2);
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    assert!(
        !s.rooms
            .props()
            .iter()
            .any(|p| p.extra.is_some() && tv.iter().any(|f| f.prop.model == p.model)),
        "the TVs are not bought"
    );
    // The kettlebell group, on by default, is there as an extra.
    let n = s.run_until(
        |s| {
            s.rooms
                .props()
                .iter()
                .any(|p| p.extra.is_some() && p.state == PropState::Made)
        },
        20,
    );
    assert!(n < 20, "the default groups' extras");
    // Bought: the host applies the flags to the extras (as the packs' settle does) and the
    // group's hides again; the extras are asked while he stands there.
    s.rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "tv", true);
    s.rooms.fixtures_to_extras(VICE_SEVEN_CONDO, true);
    s.rooms.hides_dirty(VICE_SEVEN_CONDO);
    let tv_models: Vec<u64> = tv.iter().map(|f| f.prop.model).collect();
    let n = s.run_until(
        |s| {
            s.rooms
                .props()
                .iter()
                .filter(|p| {
                    p.extra.is_some() && p.state == PropState::Made && tv_models.contains(&p.model)
                })
                .count()
                == 2
        },
        20,
    );
    assert!(n < 20, "the two TVs made");
    assert!(
        s.all.iter().any(|x| matches!(x, Intent::HideModel { .. })),
        "the group's hides applied again"
    );
    // Switched off: sent away.
    s.rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "tv", false);
    s.rooms.fixtures_to_extras(VICE_SEVEN_CONDO, true);
    s.rooms.hides_dirty(VICE_SEVEN_CONDO);
    let n = s.run_until(
        |s| {
            !s.rooms
                .props()
                .iter()
                .any(|p| p.extra.is_some() && tv_models.contains(&p.model))
        },
        20,
    );
    assert!(n < 20, "the TVs sent away");
    assert!(s.w.objects.len() < 28);
    // The gym off this session: its pieces are not made (the kettlebell group on by default).
    let mut g = Sim::new(&[VICE_SEVEN_CONDO]);
    g.w.gym_ready = false;
    assert!(g.enter(VICE_SEVEN_CONDO) < 600);
    let pieces = g
        .rooms
        .props()
        .iter()
        .filter(|p| p.channel == 1 && gym_piece(p.model))
        .count();
    assert_eq!(pieces, 0);
}

#[test]
fn a_save_that_began_inside_a_room_puts_him_at_the_homes_door_frozen_until_the_ground() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    let r = &table().rooms[0];
    s.w.pos = r.at;
    s.w.ground = false;
    s.run(30);
    // Still in the room at the load: nothing to do (a story safehouse the title keeps him in).
    assert!(
        !s.all
            .iter()
            .any(|x| matches!(x, Intent::Put(..) | Intent::Freeze(..)))
    );
    // The title moved him out (to the street, nowhere near a door): after 20 s the mod puts him
    // at the home's door, held until the ground there is.
    let door = WAYS[way_of(VICE_SEVEN_CONDO).unwrap()].door();
    s.w.pos = [-1040.0, -1040.0, 2.76];
    s.w.here = 0;
    let n = s.run_until(|s| s.all.iter().any(|x| matches!(x, Intent::Put(..))), 260);
    assert!(
        n < 260
            && has(&s.all, Intent::Put(s.w.me, door))
            && has(&s.all, Intent::Freeze(s.w.me, true)),
        "{n}"
    );
    assert_eq!(s.w.pos, [door[0], door[1], door[2]]);
    // At the door: held until the ground is there, looked at every second.
    s.run(21);
    assert!(
        !s.all.contains(&Intent::Freeze(s.w.me, false)),
        "no ground yet: still held"
    );
    s.w.ground = true;
    let n = s.run_until(|s| s.all.contains(&Intent::Freeze(s.w.me, false)), 15);
    assert!(n < 15, "released {} steps after the ground came", n);
    // The door takes him in from there: the condo offers Leave once inside.
    s.w.pressed = true;
    let n = s.run_until(entering, 10);
    s.w.pressed = false;
    assert!(n < 10);
    let n = s.run_until(
        |s| {
            matches!(
                last_offer(&s.all, Source::Door),
                Some(Some((_, Line::Leave(_))))
            )
        },
        400,
    );
    assert!(n < 400);
}

#[test]
fn prepare_and_cancel_prepare_are_the_entrys_handshake() {
    let mut s = Sim::new(&[]);
    assert!(!s.rooms.prepared(VICE_SEVEN_CONDO));
    s.rooms.prepare(VICE_SEVEN_CONDO);
    assert!(!s.rooms.prepared(VICE_SEVEN_CONDO), "asked, not yet made");
    s.rooms.cancel_prepare(VICE_SEVEN_CONDO);
    // Another home's cancel does not drop this request.
    s.rooms.prepare(VICE_SEVEN_CONDO);
    s.rooms.cancel_prepare(PENTHOUSE);
    assert_eq!(s.rooms.prepare_key(), Some(0));
    s.rooms.cancel_prepare(VICE_SEVEN_CONDO);
    assert_eq!(s.rooms.prepare_key(), None);
    // A home whose room has no props (Belville) is ready at the first tick of its arrival.
    s.rooms.prepare(BELVILLE);
    let mut out = Vec::new();
    with_room_sight!(s.w, None, Some(BELVILLE), |sight| s
        .rooms
        .tick(0, sight, &mut out));
    assert!(s.rooms.prepared(BELVILLE));
    assert!(out.is_empty());
    // A home without a room is ready at once.
    assert!(
        !s.rooms.prepared(EAST_GRACE),
        "East Grace has a hide-only room: one tick too"
    );
    // Belville's room is left first (away for a second), then East Grace's is asked while its
    // door brings him in; without that, the request is dropped.
    s.w.pos = [0.0, 0.0, 0.0];
    let n = s.run_until(|s| s.rooms.room().is_none(), 30);
    assert!(n < 30, "left Belville's room: {n}");
    s.rooms.prepare(EAST_GRACE);
    s.w.pos = table().rooms[14].at;
    let now = s.w.now;
    let mut out = Vec::new();
    with_room_sight!(s.w, None, None, |sight| s.rooms.tick(now, sight, &mut out));
    assert_eq!(s.rooms.prepare_key(), None, "no arrival: dropped");
    s.rooms.prepare(EAST_GRACE);
    let mut out = Vec::new();
    with_room_sight!(s.w, None, Some(EAST_GRACE), |sight| s.rooms.tick(
        now + 100,
        sight,
        &mut out
    ));
    assert!(s.rooms.prepared(EAST_GRACE));
    assert!(
        !s.rooms.prepared(WATSON),
        "Watson's room is in the table; not asked, not ready"
    );
}

#[test]
fn a_home_comes_in_only_through_its_door() {
    // Standing in the Key Lento House's room without the door: nothing is made for him.
    let mut s = Sim::new(&[KEY_LENTO_HOUSE]);
    let r = &table().rooms[5];
    s.w.pos = r.at;
    s.w.here = 0x2bfc01;
    s.run(30);
    assert_eq!(s.rooms.props().len(), 0);
    assert!(s.all.iter().all(|x| matches!(
        x,
        Intent::Offer(Source::Door, _) | Intent::PinInterior(_) | Intent::UnpinInterior(_)
    )));
    assert_eq!(s.entry.inside_home(), None);
}

#[test]
fn a_loaded_saves_flags_replace_the_extras() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    let condo = |s: &Sim| {
        s.rooms
            .extra_list()
            .iter()
            .filter(|e| e.home == VICE_SEVEN_CONDO)
            .count()
    };
    let before = condo(&s);
    s.rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "tv", true);
    let saved = s.rooms.fixtures().lines();
    s.rooms.restore_fixtures(&[]);
    s.run(2);
    assert_eq!(condo(&s), before, "a save without lines: the defaults");
    s.rooms.restore_fixtures(&saved);
    s.run(2);
    assert_eq!(condo(&s), before + 2, "the two TVs listed again");
}

#[test]
fn a_fixture_the_game_cannot_make_is_not_queued_again_every_tick() {
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    s.w.gym_ready = true;
    let model = table()
        .fixtures
        .iter()
        .find(|f| f.home == VICE_SEVEN_CONDO && f.group == 3)
        .unwrap()
        .prop
        .model;
    s.w.unknown.push(model);
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    s.run(20);
    let held = s.rooms.props().len();
    s.run(1000);
    assert_eq!(s.rooms.props().len(), held);
}

#[test]
fn a_gym_groups_hides_wait_for_the_gym() {
    // v7 masks the workout groups through display_flags(.., gym_ready()): with the gym
    // unavailable, a bought bench pack hides nothing (no hovering barbell, no missing table).
    let t = table();
    let Some((ri, bit)) = t.rooms.iter().enumerate().find_map(|(i, r)| {
        r.group_hides
            .iter()
            .find(|h| {
                pandamart_homes::fixture::FIXTURE_GROUPS[usize::from(h.3)].starts_with("workout:")
            })
            .map(|h| (i, h.3))
    }) else {
        panic!("a home with a workout group's hides");
    };
    let home = t.rooms[ri].home.unwrap();
    let group = pandamart_homes::fixture::FIXTURE_GROUPS[usize::from(bit)];
    let model = t.rooms[ri]
        .group_hides
        .iter()
        .find(|h| h.3 == bit)
        .unwrap()
        .0;
    let mut hidden = Vec::new();
    for gym in [true, false] {
        let mut s = Sim::new(&[home]);
        s.rooms.fixtures_mut().set(home, group, true);
        s.w.gym_ready = gym;
        assert!(s.enter(home) < 600, "{:08x}", home);
        hidden.push(
            s.all
                .iter()
                .any(|x| matches!(x, Intent::HideModel { model: m, .. } if *m == model)),
        );
    }
    assert_eq!(hidden, [true, false], "{group} in {:08x}", home);
}
