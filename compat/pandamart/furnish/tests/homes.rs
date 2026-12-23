//! The homes core's maker and the editor in one home: with `claims` set, each prop is made
//! by exactly one of them.
mod common;
use common::*;
use pandamart_furnish::claims;
use pandamart_homes::Intent;
use pandamart_homes::room::{Rooms, Sight, table};
use pandamart_homes::way::VICE_SEVEN_CONDO;

fn asked(rooms: &mut Rooms, player: [f32; 3]) -> Vec<(u64, [f32; 3])> {
    let shell = |_: [f32; 3]| (1, true);
    let exists = |_| true;
    let mut out = Vec::new();
    let mut made = Vec::new();
    let mut seen = Vec::new();
    for i in 0..600u64 {
        out.clear();
        let sight = Sight {
            me: [7, 9],
            pos: player,
            thread: 1,
            maker: Some(1),
            maker_alive: true,
            inside: Some(VICE_SEVEN_CONDO),
            shell: &shell,
            exists: &exists,
            made: &made,
            gym_ready: true,
            ..Sight::default()
        };
        rooms.tick(1000 + i * 100, &sight, &mut out);
        made.clear();
        for intent in &out {
            if let Intent::AskProp { id, prop } = *intent {
                made.push((id, [u64::from(id) + 100, 1]));
                seen.push((prop.model, prop.at));
            }
        }
    }
    seen
}

#[test]
fn every_prop_of_a_furnished_home_is_made_once() {
    let mut w = World::at(VICE_SEVEN_CONDO, 0);
    let mut plain = Rooms::default();
    plain.fixtures_mut().set(VICE_SEVEN_CONDO, "tv", true);
    plain.fixtures_mut().set(VICE_SEVEN_CONDO, "wardrobe", true);
    let all = asked(&mut plain, w.player);

    let mut rooms = Rooms::default();
    rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "tv", true);
    rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "wardrobe", true);
    rooms.set_claim(claims);
    let shell = asked(&mut rooms, w.player);
    assert!(shell.len() < all.len());

    w.extras = rooms.extra_list().to_vec();
    w.run(200);
    let furniture: Vec<_> = w
        .furniture
        .props()
        .iter()
        .map(|p| (p.prop.model, p.prop.at))
        .collect();
    assert!(!furniture.is_empty());
    for p in &furniture {
        assert!(!shell.contains(p), "made twice: {p:?}");
    }
    for p in &all {
        assert!(
            shell.contains(p) || furniture.iter().any(|f| f.0 == p.0),
            "made by neither: {p:?} of {}",
            table().rooms[room_of(VICE_SEVEN_CONDO)].name
        );
    }
    assert_eq!(all.len(), shell.len() + furniture.len());
}
