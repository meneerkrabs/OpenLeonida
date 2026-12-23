mod common;
use common::*;
use pandamart_lot::*;

struct Flat {
    occupied: Option<bool>,
    wall: bool,
    water: Option<f32>,
}
impl Apron for Flat {
    fn ground(&mut self, _: f32, _: f32, _: f32) -> Option<f32> {
        Some(PAD[2])
    }
    fn water(&mut self, _: [f32; 3]) -> Option<f32> {
        self.water
    }
    fn occupied(&mut self, _: [f32; 3], _: f32) -> Option<bool> {
        self.occupied
    }
    fn clear(&mut self, _: [f32; 3], _: [f32; 3]) -> bool {
        !self.wall
    }
}
const FREE: Flat = Flat {
    occupied: Some(false),
    wall: false,
    water: None,
};
const PLANE: Entity = [42, 1];

fn field() -> Field {
    Field {
        me: OWNER.actor,
        player: PICKUP,
        able: true,
        deliverable: true,
        in_image: true,
        loaded: true,
        size: Some(([-3.0, -8.0, -1.0], [4.0, 4.0, 1.0])),
        spawn_allowed: true,
    }
}
fn plane(empty: bool) -> Aircraft {
    Aircraft {
        handle: PLANE,
        model: model_key("mammatus"),
        at: [PAD[0], PAD[1], PAD[2] + 1.0],
        empty,
    }
}
fn hangar() -> Hangar {
    Hangar::restore("a fac10001 1 cb7d618d\n").unwrap()
}
fn tick(
    d: &mut Dispatch,
    ms: u64,
    field: Field,
    seen: &[Aircraft],
    spawned: Option<Spawned>,
) -> Vec<Intent> {
    let mut apron = FREE;
    let mut out = Vec::new();
    d.tick(
        at(ms),
        &hangar(),
        &field,
        seen,
        spawned,
        &mut apron,
        &mut out,
    )
    .unwrap();
    out
}
fn deliver(d: &mut Dispatch, t: u64) {
    d.request(at(t), &hangar(), MAMMATUS).unwrap();
    let out = tick(d, t, field(), &[], None);
    assert!(out.contains(&Intent::RequestModel(model_key("mammatus"))));
    let out = tick(d, t + 1, field(), &[], None);
    let [Intent::Spawn { job, at, .. }] = out[..] else {
        panic!("{out:?}");
    };
    assert_eq!((at[0], at[1], at[3]), (PAD[0], PAD[1], HEADING));
    let done = Some(Spawned {
        job,
        car: Some(PLANE),
    });
    let out = tick(d, t + 2, field(), &[plane(true)], done);
    assert_eq!(out, [Intent::PlaceAircraft(PLANE)]);
    let out = tick(d, t + 3, field(), &[plane(true)], done);
    assert_eq!(
        out,
        [
            Intent::MarkCollection {
                aircraft: PLANE,
                model: model_key("mammatus")
            },
            Intent::ReleaseModel(model_key("mammatus")),
            Intent::Notice(Notice::AircraftOnPad),
        ]
    );
}

#[test]
fn one_request_one_aircraft_held_then_released_when_empty() {
    let mut d = Dispatch::new(OWNER);
    deliver(&mut d, 0);
    assert_eq!(d.held().collect::<Vec<_>>(), [PLANE]);
    assert_eq!(
        tick(&mut d, 4, field(), &[plane(true)], None),
        [Intent::CheckTracker(PLANE)]
    );
    assert!(tick(&mut d, 1503, field(), &[plane(true)], None).is_empty());
    d.request(at(1503), &hangar(), MAMMATUS).unwrap();
    assert_eq!(d.request(at(1503), &hangar(), MAMMATUS), Err(Error::Busy));
    assert_eq!(
        tick(&mut d, 1503, field(), &[plane(true)], None),
        [Intent::Notice(Notice::AircraftAlreadyOut)]
    );
    // Occupied at the minute: kept five more seconds.
    assert!(
        !tick(&mut d, 60_003, field(), &[plane(false)], None).contains(&Intent::Release(PLANE))
    );
    assert!(tick(&mut d, 65_003, field(), &[plane(true)], None).contains(&Intent::Release(PLANE)));
    assert!(tick(&mut d, 70_000, field(), &[plane(true)], None).is_empty());
    // Destroyed: it can be requested again.
    d.request(at(70_000), &hangar(), MAMMATUS).unwrap();
    assert!(
        tick(&mut d, 70_000, field(), &[], None).contains(&Intent::Notice(Notice::CheckingPad))
    );
}

#[test]
fn requests_need_an_owned_aircraft_and_refusals_release_the_model_once() {
    let mut d = Dispatch::new(OWNER);
    assert_eq!(d.request(at(0), &hangar(), SWIFT), Err(Error::NotOwned));
    assert_eq!(
        d.request(at(0), &hangar(), AIRLINER),
        Err(Error::Unsupported)
    );
    let queued = [
        (
            Field {
                player: PAD,
                ..field()
            },
            Notice::VisitAirfield,
        ),
        (
            Field {
                able: false,
                ..field()
            },
            Notice::VisitAirfield,
        ),
        (
            Field {
                deliverable: false,
                ..field()
            },
            Notice::AircraftUnavailable,
        ),
    ];
    for (f, why) in queued {
        d.request(at(0), &hangar(), MAMMATUS).unwrap();
        assert_eq!(tick(&mut d, 0, f, &[], None), [Intent::Notice(why)]);
    }
    for (f, ms, why) in [
        (
            Field {
                spawn_allowed: false,
                ..field()
            },
            1,
            Notice::AircraftUnavailable,
        ),
        (
            Field {
                loaded: false,
                ..field()
            },
            20_001,
            Notice::AircraftUnavailable,
        ),
        (
            Field {
                me: [1, 1],
                ..field()
            },
            1,
            Notice::AircraftUnavailable,
        ),
        (
            Field {
                size: None,
                ..field()
            },
            1,
            Notice::AircraftUnavailable,
        ),
    ] {
        let mut d = Dispatch::new(OWNER);
        d.request(at(0), &hangar(), MAMMATUS).unwrap();
        tick(&mut d, 0, field(), &[], None);
        assert_eq!(
            tick(&mut d, ms, f, &[], None),
            [
                Intent::ReleaseModel(model_key("mammatus")),
                Intent::Notice(why)
            ]
        );
    }
}

#[test]
fn a_blocked_or_unknown_apron_never_creates() {
    let (lo, hi) = field().size.unwrap();
    for mut apron in [
        Flat {
            occupied: Some(true),
            ..FREE
        },
        Flat {
            occupied: None,
            ..FREE
        },
        Flat { wall: true, ..FREE },
        Flat {
            water: Some(PAD[2]),
            ..FREE
        },
    ] {
        assert_eq!(clear_pad(&mut apron, lo, hi), Err(Notice::PadBlocked));
    }
    let mut free = FREE;
    assert!(clear_pad(&mut free, lo, hi).is_ok());
    assert_eq!(footprint(lo, hi), Some((10.0, 1.08)));
    assert_eq!(footprint([-30.0, -36.0, -4.0], [30.0, 36.0, 8.0]), None);
    assert_eq!(footprint([f32::NAN, -3.0, -1.0], [2.0, 3.0, 2.0]), None);
    let [x, y, z] = PAD;
    assert!(nearby(PICKUP));
    for p in [
        PAD,
        [x, y + 24.0, z],
        [x + 81.0, y, z],
        [x, y + 30.0, z + 8.0],
    ] {
        assert!(!nearby(p));
    }
}

#[test]
fn an_unconfirmed_or_late_aircraft() {
    let mut d = Dispatch::new(OWNER);
    d.request(at(0), &hangar(), MAMMATUS).unwrap();
    tick(&mut d, 0, field(), &[], None);
    tick(&mut d, 1, field(), &[], None);
    let far = Aircraft {
        at: [0.0; 3],
        ..plane(true)
    };
    let done = Some(Spawned {
        job: 1,
        car: Some(PLANE),
    });
    let out = tick(&mut d, 2, field(), &[far], done);
    assert!(out.contains(&Intent::Notice(Notice::PadUnconfirmed)));
    // Held, but never tracker-checked or collected.
    assert!(tick(&mut d, 1600, field(), &[far], None).is_empty());

    let mut d = Dispatch::new(OWNER);
    d.request(at(0), &hangar(), MAMMATUS).unwrap();
    tick(&mut d, 0, field(), &[], None);
    tick(&mut d, 1, field(), &[], None);
    assert!(
        tick(&mut d, 31_002, field(), &[], None)
            .contains(&Intent::Notice(Notice::AircraftUnavailable))
    );
    assert_eq!(
        tick(&mut d, 31_003, field(), &[], done),
        [Intent::Delete(PLANE)]
    );
    assert!(tick(&mut d, 31_004, field(), &[], done).is_empty());
    let stale = Frame {
        owner: Owner {
            generation: 2,
            ..OWNER
        },
        ms: 40_000,
    };
    assert_eq!(d.request(stale, &hangar(), MAMMATUS), Err(Error::Stale));
}
