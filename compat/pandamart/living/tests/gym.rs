use pandamart_living::gym::*;
use pandamart_living::{Intent, Point};
use pandamart_vehicles::model_key;

const ME: [u64; 2] = [1, 2];

fn piece(model: &str, at: Point, id: u64) -> Piece {
    Piece {
        model: model_key(model),
        at,
        entity: [1, id],
    }
}

fn made(p: Piece) -> Made {
    Made { piece: p, room: 3 }
}

fn pinned(p: Piece) -> Gym {
    let mut g = Gym::default();
    g.refresh(ME, p.at, &[p], 0);
    g.request(1, p.model, p.at, 1);
    assert!(g.offer(1, false, 2));
    assert_eq!(g.take(1, [0; 2], 3), Some(p.entity));
    g
}

#[test]
fn only_the_delivered_piece_guards_the_exit() {
    let p = piece(PIECES[0], [1.0, 0.0, 0.0], 20);
    let q = piece(PIECES[1], [1.0, 0.0, 0.0], 21);
    let mut g = Gym::default();
    g.refresh(ME, p.at, &[p, q], 0);
    // The game filled the pin itself.
    g.request(1, p.model, p.at, 1);
    assert!(!g.offer(1, true, 2));
    assert_eq!(g.take(1, [0; 2], 3), None);
    g.request(1, p.model, p.at, 4);
    assert!(g.offer(1, false, 5));
    assert_eq!(g.take(1, [77, 33], 6), None);
    // Too far, an unrelated id reuse, never offered, expired.
    g.request(2, p.model, [9.0, 0.0, 0.0], 7);
    assert!(!g.offer(2, false, 8));
    g.request(2, p.model, p.at, 9);
    g.request(2, 0, p.at, 10);
    assert!(!g.offer(2, false, 11));
    g.request(3, p.model, p.at, 12);
    assert_eq!(g.take(3, [0; 2], 13), None);
    g.request(4, p.model, p.at, 14);
    assert!(g.offer(4, false, 15));
    assert_eq!(g.take(4, [0; 2], 5100), None);
    assert_eq!(g.set_live(), None);

    g.refresh(ME, p.at, &[p, q], 5200);
    g.request(5, q.model, q.at, 5201);
    assert!(g.offer(5, false, 5202));
    assert_eq!(g.take(5, [0; 2], 5203), Some(q.entity));
    assert_eq!(g.set_live(), Some(SetLive::Weight));
    // Walking away ends the set for good.
    g.refresh(ME, [10.0, 0.0, 0.0], &[p, q], 5300);
    g.refresh(ME, p.at, &[p, q], 5301);
    assert_eq!(g.active(), None);
}

#[test]
fn set_ends_at_the_normal_prompt_or_a_character_switch() {
    for (name, line) in [
        (PIECES[0], SetLive::Weight),
        (PIECES[2], SetLive::Treadmill),
        (PIECES[3], SetLive::Bench),
    ] {
        let p = piece(name, [0.0; 3], 1);
        let mut g = pinned(p);
        assert_eq!(g.set_live(), Some(line));
        g.controls(1);
        assert!(g.active().is_some(), "a normal prompt before the lift");
        g.controls(3);
        g.controls(0);
        g.controls(1);
        assert_eq!(g.active().is_some(), name == PIECES[2], "{name}");
        let mut g = pinned(p);
        g.refresh([5, 6], p.at, &[p], 10);
        assert_eq!(g.active(), None);
    }
}

#[test]
fn the_bench_moves_its_bar_and_each_bell_itself() {
    let bench = piece(PIECES[3], [-1027.10, -1011.11, 35.61], 1);
    let bar = piece(BAR, [-1026.87, -1010.59, 36.47], 2);
    let bell = piece(PIECES[0], [-1027.92, -1017.17, 35.61], 3);
    let mill = piece(PIECES[2], [-1028.0, -1014.0, 35.61], 4);
    let mut props = [made(bench), made(bar), made(bell), made(mill)];
    assert_eq!(weight(bench, &props).unwrap().piece, bar);
    assert_eq!(weight(bell, &props).unwrap().piece, bell);
    assert!(weight(mill, &props).is_none());
    props[1].room = 4;
    assert!(weight(bench, &props).is_none());
}

fn sight(at: Point, hands: Option<[Point; 2]>) -> Sight {
    Sight {
        exists: true,
        attached: false,
        player_exists: true,
        at,
        degrees: [0.0; 3],
        collision: true,
        hands,
    }
}

fn frame(m: &mut Motion, now: u64, g: &Gym, props: &[Made], s: &Sight) -> Vec<Intent> {
    let mut out = Vec::new();
    m.frame(now, g, props, s, &mut out);
    out
}

#[test]
fn a_bell_follows_the_grip_and_is_put_back() {
    let p = piece(PIECES[0], [0.0; 3], 1);
    let g = pinned(p);
    let props = [made(p)];
    let mut m = Motion::default();
    assert_eq!(m.wants(&g, &props), Some(p));
    let hands = |z| Some([[-0.1, 0.0, z], [0.1, 0.0, z]]);
    let off = Intent::Collision {
        entity: p.entity,
        on: false,
    };
    let first = frame(&mut m, 10, &g, &props, &sight(p.at, hands(0.24)));
    assert_eq!(first, [off]);
    let free = |h| Sight {
        collision: false,
        ..sight(p.at, h)
    };
    let held = frame(&mut m, 20, &g, &props, &free(hands(0.24)));
    assert!(matches!(held[..], [Intent::PutWeight { .. }]));
    let up = frame(&mut m, 30, &g, &props, &free(hands(0.6)));
    let [Intent::PutWeight { at, .. }] = up[..] else {
        panic!("{up:?}")
    };
    assert!((at[2] - 0.36).abs() < 0.01, "{at:?}");
    // One missing animation frame is ignored; 400 ms apart puts it back.
    let apart = Some([[-1.0, 0.0, 0.5], [1.0, 0.0, 0.5]]);
    assert!(frame(&mut m, 100, &g, &props, &free(apart)).is_empty());
    let back = frame(&mut m, 500, &g, &props, &free(apart));
    let rest = Intent::PutWeight {
        entity: p.entity,
        at: p.at,
        radians: [0.0; 3],
    };
    let on = Intent::Collision {
        entity: p.entity,
        on: true,
    };
    assert_eq!(back, [rest, on]);
    // One attempt per handoff.
    assert_eq!(m.wants(&g, &props), None);
    assert!(frame(&mut m, 600, &g, &props, &free(hands(0.24))).is_empty());
}

#[test]
fn the_bar_needs_a_sustained_grip_and_the_end_of_the_set_restores_it() {
    let bench = piece(PIECES[3], [0.0; 3], 1);
    let bar = piece(BAR, [0.0, 0.57, 0.86], 2);
    let mut g = pinned(bench);
    let props = [made(bench), made(bar)];
    let mut m = Motion::default();
    let s = sight(bar.at, Some([[0.0, 0.57, 0.995], [0.01, 0.57, 0.995]]));
    assert!(frame(&mut m, 100, &g, &props, &s).is_empty());
    assert!(frame(&mut m, 200, &g, &props, &s).is_empty());
    assert_eq!(frame(&mut m, 280, &g, &props, &s).len(), 1);
    let free = Sight {
        collision: false,
        ..s
    };
    // Let go before the first move: the collision comes back at once.
    let gone = Sight {
        hands: None,
        ..free
    };
    assert_eq!(frame(&mut m, 285, &g, &props, &gone).len(), 1);
    assert!(frame(&mut m, 286, &g, &props, &s).is_empty());
    assert_eq!(frame(&mut m, 470, &g, &props, &s).len(), 1);
    assert_eq!(frame(&mut m, 480, &g, &props, &free).len(), 1);
    g.controls(3);
    g.controls(1);
    assert_eq!(m.wants(&g, &props), Some(bar));
    assert_eq!(frame(&mut m, 500, &g, &props, &free).len(), 2);
    assert_eq!(m.wants(&g, &props), None);
}

#[test]
fn an_attached_deleted_or_already_moved_weight_is_left_alone() {
    let p = piece(PIECES[1], [0.0; 3], 1);
    let props = [made(p)];
    let g = pinned(p);
    let hands = Some([[-0.1, 0.0, 0.27], [0.1, 0.0, 0.27]]);
    let good = sight(p.at, hands);
    let free = Sight {
        collision: false,
        ..good
    };
    let attached = Sight {
        attached: true,
        ..free
    };
    let deleted = Sight {
        exists: false,
        ..free
    };
    let put = |i: &Intent| matches!(i, Intent::PutWeight { .. });
    for gone in [attached, deleted] {
        let mut m = Motion::default();
        frame(&mut m, 10, &g, &props, &good);
        frame(&mut m, 20, &g, &props, &free);
        let out = frame(&mut m, 30, &g, &props, &gone);
        assert!(!out.iter().any(put), "{out:?}");
    }
    // Moved by the title before the grip: yield.
    let mut m = Motion::default();
    frame(&mut m, 10, &g, &props, &good);
    let moved = Sight {
        at: [0.2, 0.0, 0.0],
        ..good
    };
    assert!(!frame(&mut m, 20, &g, &props, &moved).iter().any(put));
    // Collision that will not go off: give up.
    let mut m = Motion::default();
    frame(&mut m, 10, &g, &props, &good);
    let out = frame(&mut m, 20, &g, &props, &good);
    let on = Intent::Collision {
        entity: p.entity,
        on: true,
    };
    assert_eq!(out, [on]);
}

#[test]
fn grip_geometry() {
    let rest = Pose {
        at: [0.0; 3],
        radians: [0.0, 0.0, 1.24],
    };
    for (held, hands) in [
        (false, [[-0.039, -0.009, 0.135], [-0.019, -0.009, 0.137]]),
        (true, [[-0.028, -0.292, 0.256], [-0.028, -0.291, 0.256]]),
    ] {
        let t = pose(rest, 0.0, hands, held).unwrap();
        assert_eq!(t.radians, rest.radians);
        assert!((t.at[2] + SHAFT_HEIGHT - hands[0][2]).abs() < 0.012);
    }
    let apart = [[0.018, -0.454, 0.152], [-0.120, -0.118, 0.049]];
    assert!(pose(rest, 0.0, apart, true).is_none());
    let nan = [[-0.1, f32::NAN, 1.0], [0.1, f32::NAN, 1.0]];
    assert!(pose(rest, 0.24, nan, true).is_none());
}

#[test]
fn a_load_puts_a_held_weight_back_if_it_still_exists() {
    // v7 resets the Gym alone on a load (shoprooms.rs); its next frame sees the set gone and
    // restores the held weight's pose and collision when the prop still exists.
    let p = piece(PIECES[0], [0.0; 3], 1);
    let g = pinned(p);
    let props = [made(p)];
    let mut m = Motion::default();
    let hands = |z| Some([[-0.1, 0.0, z], [0.1, 0.0, z]]);
    let free = |h| Sight {
        collision: false,
        ..sight(p.at, h)
    };
    assert_eq!(
        frame(&mut m, 10, &g, &props, &sight(p.at, hands(0.24))),
        [Intent::Collision {
            entity: p.entity,
            on: false
        }]
    );
    frame(&mut m, 20, &g, &props, &free(hands(0.24)));
    frame(&mut m, 30, &g, &props, &free(hands(0.6)));
    let mut out = Vec::new();
    m.reset(&free(hands(0.6)), &mut out);
    assert_eq!(
        out,
        [
            Intent::PutWeight {
                entity: p.entity,
                at: p.at,
                radians: [0.0; 3]
            },
            Intent::Collision {
                entity: p.entity,
                on: true
            }
        ]
    );
    // Nothing is lifted now: no frame says anything, and the handoff is not attempted again.
    assert!(frame(&mut m, 40, &g, &props, &free(hands(0.6))).is_empty());
    assert_eq!(m.wants(&g, &props), None);
    // A weight deleted by the load is left alone.
    let mut m2 = Motion::default();
    frame(&mut m2, 10, &g, &props, &sight(p.at, hands(0.24)));
    frame(&mut m2, 20, &g, &props, &free(hands(0.24)));
    frame(&mut m2, 30, &g, &props, &free(hands(0.6)));
    let mut out = Vec::new();
    m2.reset(
        &Sight {
            exists: false,
            ..free(hands(0.6))
        },
        &mut out,
    );
    assert!(out.is_empty(), "{out:?}");
}
