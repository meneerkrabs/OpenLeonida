//! The yacht in the world: recognizing his yacht, the settle window, crew at their deck spots,
//! deck packs and the bartender's line. Every effect is an intent for the host.
mod common;
use common::*;
use pandamart_vehicles::model_key;
use pandamart_yachts::*;

const ME: Entity = [7, 9];
const YAK: Entity = [0x11, 0x22];
const BERTH: Point = [BERTHS[0].boat[0], BERTHS[0].boat[1], 0.5];
const ABOARD: Point = [BERTH[0] + 5.0, BERTH[1] + 2.0, 3.2];
/// Open water near the berth, outside its 3 m spot.
const OPEN: Point = [BERTH[0] + 60.0, BERTH[1] + 60.0, 0.5];

/// One tick's observations.
#[derive(Default)]
struct Stage {
    ready: bool,
    maker: u32,
    me: Entity,
    player: Point,
    pressed: bool,
    spawn: bool,
    poses: Vec<(Entity, Pose)>,
    near: Vec<Sighted>,
    made: Vec<(usize, Entity)>,
    props: Vec<(usize, u64, Point, Entity)>,
}

impl Stage {
    fn new() -> Self {
        Self {
            ready: true,
            maker: 1,
            me: ME,
            player: ABOARD,
            spawn: true,
            ..Self::default()
        }
    }
    /// The Yakuruna (yacht 0) in the pool.
    fn yacht(self, handle: Entity, at: Point, heading: f32, driver: Option<Entity>) -> Self {
        self.model(0, handle, at, heading, driver)
    }
    fn model(
        mut self,
        y: usize,
        handle: Entity,
        at: Point,
        heading: f32,
        driver: Option<Entity>,
    ) -> Self {
        let pose = Pose { at, heading };
        self.poses.push((handle, pose));
        self.near.push(Sighted {
            handle,
            pose,
            entry: 3,
            model: YACHTS[y].model_key(),
            driver,
        });
        self
    }
    fn sight(&self) -> Sight<'_> {
        Sight {
            ready: self.ready,
            maker: self.maker,
            me: self.me,
            player: self.player,
            near: &self.near,
            poses: &self.poses,
            made: &self.made,
            props: &self.props,
            spawn_allowed: self.spawn,
            pressed: self.pressed,
        }
    }
}

fn tick(w: &mut World, h: &Hired, s: &Stage, ms: u64) -> Vec<Intent> {
    let mut out = Vec::new();
    w.tick(at(ms), h, &s.sight(), &mut out);
    out
}

fn hired(crew: &[usize], decks: &[usize]) -> Hired {
    let mut h = Hired::new(OWNER);
    h.observe(&[YACHTS[0].key]);
    for &r in crew {
        h.bits.crew[0] |= 1 << r;
    }
    for &p in decks {
        h.bits.decks[0] |= 1 << p;
    }
    h
}

#[test]
fn his_yacht_is_the_one_he_drives_and_a_matching_model_alone_never_moves_anything() {
    let h = Hired::new(OWNER);
    let mut w = World::default();
    // Nobody owns a yacht: a Yakuruna moored nearby is ignored.
    let stage = Stage::new().yacht(YAK, OPEN, 0.0, None);
    assert_eq!(tick(&mut w, &h, &stage, 0), vec![Intent::Offer(None)]);
    assert_eq!(w.his, None);
    // An owned model without him in the driver's seat is still not his.
    let h = hired(&[], &[]);
    assert_eq!(tick(&mut w, &h, &stage, 1000), vec![Intent::Offer(None)]);
    assert_eq!(w.his, None);
    // In its driver's seat: his yacht. No intent follows from that alone.
    let stage = Stage::new().yacht(YAK, BERTH, 0.0, Some(ME));
    assert_eq!(tick(&mut w, &h, &stage, 2000), vec![Intent::Offer(None)]);
    assert_eq!(w.his, Some((YAK, 0)));
    assert_eq!(w.his_yacht(), Some(YAK));
    assert!(!w.busy(), "his yacht alone does not block a recall");
    // Someone else drives a second one of his model: left alone, his stays his.
    let stage = Stage::new().yacht(YAK, BERTH, 0.0, Some(ME)).yacht(
        [0x33, 0x44],
        [BERTH[0] + 40.0, BERTH[1], 0.5],
        0.0,
        Some([1, 1]),
    );
    assert_eq!(tick(&mut w, &h, &stage, 3000), vec![Intent::Offer(None)]);
    assert_eq!(w.his, Some((YAK, 0)));
    // His handle is gone (stored or deleted): nothing is held.
    let stage = Stage::new();
    assert_eq!(tick(&mut w, &h, &stage, 4000), vec![Intent::Offer(None)]);
    assert_eq!(w.his, None);
    assert!(!w.busy());
    // On a berth's very spot at any time: the game puts his own back there.
    let stage = Stage::new().yacht(YAK, BERTH, 0.0, None);
    assert_eq!(tick(&mut w, &h, &stage, 5000), vec![Intent::Offer(None)]);
    assert_eq!(w.his, Some((YAK, 0)));
}

#[test]
fn crew_are_made_within_80m_attached_at_their_spots_and_let_go_beyond_160m() {
    let h = hired(&[0, 2], &[]);
    let mut w = World::default();
    let stage = Stage::new().yacht(YAK, BERTH, 0.0, Some(ME));
    // One missing member per tick, at its deck spot in the world, facing its turn from the bow.
    let out = tick(&mut w, &h, &stage, 0);
    assert_eq!(
        out[0],
        Intent::MakeCrew {
            role: 0,
            at: YACHTS[0].on(BERTH, 0.0, [11.6, 0.0, 2.97]),
            heading: 180.0
        }
    );
    assert_eq!(out[1], Intent::Offer(None));
    assert_eq!(w.crew.len(), 1);
    assert!(w.crew[0].pending());
    // The scan only runs once a second, but the crew loop runs every tick.
    let out = tick(&mut w, &h, &stage, 16);
    assert!(
        matches!(out[0], Intent::MakeCrew { role: 2, .. }),
        "{out:?}"
    );
    assert_eq!(w.crew.len(), 2);
    let out = tick(&mut w, &h, &stage, 32);
    assert_eq!(out, vec![Intent::Offer(None)], "nothing else to make");
    // Both made: attached once, in the hull's frame (x right, y forward, z up), no scenario.
    let mut stage = stage;
    stage.made = vec![(0, [0x101, 1]), (2, [0x102, 2])];
    stage.poses.push((
        [0x101, 1],
        Pose {
            at: ABOARD,
            heading: 0.0,
        },
    ));
    stage.poses.push((
        [0x102, 2],
        Pose {
            at: ABOARD,
            heading: 0.0,
        },
    ));
    let out = tick(&mut w, &h, &stage, 48);
    assert!(
        out.contains(&Intent::AttachCrew {
            role: 0,
            entity: [0x101, 1],
            hull: YAK,
            offset: [0.0, 11.6, 2.97],
            turn: 180.0
        }),
        "{out:?}"
    );
    assert!(out.contains(&Intent::AttachCrew {
        role: 2,
        entity: [0x102, 2],
        hull: YAK,
        offset: [-1.75, -7.8, 3.12],
        turn: 270.0
    }));
    assert!(w.crew.iter().all(|m| m.set_up));
    let out = tick(&mut w, &h, &stage, 64);
    assert_eq!(out, vec![Intent::Offer(None)], "attached once");
    assert!(w.is_mod_actor([0x101, 1]) && !w.is_mod_actor(ME));
    // Between 80 and 160 m: kept, nothing made.
    stage.player = [ABOARD[0] + 100.0, ABOARD[1], ABOARD[2]];
    assert_eq!(tick(&mut w, &h, &stage, 1000), vec![Intent::Offer(None)]);
    assert_eq!(w.crew.len(), 2);
    // Beyond 160 m: let go, deleted through the host.
    stage.player = [ABOARD[0] + 170.0, ABOARD[1], ABOARD[2]];
    let out = tick(&mut w, &h, &stage, 2000);
    assert!(out.contains(&Intent::DeleteCrew {
        role: 0,
        entity: [0x101, 1]
    }));
    assert!(out.contains(&Intent::DeleteCrew {
        role: 2,
        entity: [0x102, 2]
    }));
    assert!(w.crew.is_empty());
    // Back aboard: made again.
    stage.player = ABOARD;
    assert!(matches!(
        tick(&mut w, &h, &stage, 3000)[0],
        Intent::MakeCrew { role: 0, .. }
    ));
    // A role no longer hired is let go even beside the yacht.
    let h2 = hired(&[2], &[]);
    stage.made = vec![(0, [0x201, 3])];
    stage.poses.push((
        [0x201, 3],
        Pose {
            at: ABOARD,
            heading: 0.0,
        },
    ));
    tick(&mut w, &h, &stage, 3016);
    let out = tick(&mut w, &h2, &stage, 3032);
    assert!(out.contains(&Intent::DeleteCrew {
        role: 0,
        entity: [0x201, 3]
    }));
    // No room in the script entity table: nothing is asked.
    stage.spawn = false;
    assert_eq!(tick(&mut w, &h2, &stage, 3048), vec![Intent::Offer(None)]);
}

#[test]
fn a_failed_or_timed_out_creation_is_dropped_and_tried_again_and_a_new_maker_takes_over() {
    let h = hired(&[2], &[]);
    let mut w = World::default();
    let mut stage = Stage::new().yacht(YAK, BERTH, 0.0, Some(ME));
    assert!(matches!(
        tick(&mut w, &h, &stage, 0)[0],
        Intent::MakeCrew { role: 2, .. }
    ));
    // The task finished without an entity: dropped here (v7 keeps a stale mate), asked again.
    stage.made = vec![(2, [0; 2])];
    assert_eq!(tick(&mut w, &h, &stage, 16), vec![Intent::Offer(None)]);
    assert!(w.crew.is_empty());
    assert_eq!(tick(&mut w, &h, &stage, 1015), vec![Intent::Offer(None)]);
    stage.made.clear();
    assert!(matches!(
        tick(&mut w, &h, &stage, 1016)[0],
        Intent::MakeCrew { role: 2, .. }
    ));
    // Thirty seconds without an answer: dropped and asked again a second later.
    assert_eq!(
        tick(&mut w, &h, &stage, 31_016),
        vec![Intent::Offer(None)],
        "not yet"
    );
    assert_eq!(w.crew.len(), 1);
    assert_eq!(tick(&mut w, &h, &stage, 31_017), vec![Intent::Offer(None)]);
    assert!(w.crew.is_empty());
    assert_eq!(tick(&mut w, &h, &stage, 32_016), vec![Intent::Offer(None)]);
    assert!(matches!(
        tick(&mut w, &h, &stage, 32_017)[0],
        Intent::MakeCrew { role: 2, .. }
    ));
    // Made, then the maker thread changes: the crew is taken over as a mission entity.
    stage.made = vec![(2, [0x301, 4])];
    stage.poses.push((
        [0x301, 4],
        Pose {
            at: ABOARD,
            heading: 0.0,
        },
    ));
    let out = tick(&mut w, &h, &stage, 32_033);
    assert!(out.contains(&Intent::AttachCrew {
        role: 2,
        entity: [0x301, 4],
        hull: YAK,
        offset: [-1.75, -7.8, 3.12],
        turn: 270.0
    }));
    assert!(!out.contains(&Intent::MissionEntity([0x301, 4])));
    stage.maker = 2;
    let out = tick(&mut w, &h, &stage, 32_048);
    assert!(out.contains(&Intent::MissionEntity([0x301, 4])));
    assert!(
        !out.iter().any(|i| matches!(i, Intent::AttachCrew { .. })),
        "no second attach"
    );
    assert_eq!(tick(&mut w, &h, &stage, 32_064), vec![Intent::Offer(None)]);
}

#[test]
fn deck_packs_are_asked_attached_with_collision_and_released_with_the_pack() {
    let h = hired(&[], &[0, 2]);
    let mut w = World::default();
    let stage = Stage::new().yacht(YAK, BERTH, std::f32::consts::FRAC_PI_2, Some(ME));
    // The sun deck's two sunbeds and the lounge table, in the yacht's frame, heading from its bow.
    let out = tick(&mut w, &h, &stage, 0);
    let sunbed = model_key("mint_yacht_sunbed_01a");
    let table = model_key("mint_yacht_coffee_table_01d");
    assert!(out.contains(&Intent::AskProp {
        pack: 0,
        model: sunbed,
        at: YACHTS[0].on(BERTH, std::f32::consts::FRAC_PI_2, [8.40, -0.15, 2.50]),
        heading: 180.0
    }));
    assert!(out.contains(&Intent::AskProp {
        pack: 2,
        model: table,
        at: YACHTS[0].on(BERTH, std::f32::consts::FRAC_PI_2, [-5.10, 0.0, 2.20]),
        heading: 180.0
    }));
    assert_eq!(w.decor.len(), 3);
    assert_eq!(
        tick(&mut w, &h, &stage, 16),
        vec![Intent::Offer(None)],
        "asked once"
    );
    // Made by the rooms' maker: frozen off and attached with collision, offset x right y forward.
    let mut stage = stage;
    for (i, d) in w.decor.iter().enumerate() {
        stage
            .props
            .push((d.pack, d.model, d.at, [0x400 + i as u64, 1]));
    }
    let out = tick(&mut w, &h, &stage, 32);
    for (i, d) in w.decor.iter().enumerate() {
        let prop = DECKS[0]
            .iter()
            .find(|p| pandamart_vehicles::model_key(p.model) == d.model && p.place == d.place)
            .unwrap();
        assert!(
            out.contains(&Intent::AttachProp {
                pack: d.pack,
                entity: [0x400 + i as u64, 1],
                hull: YAK,
                offset: prop.place,
                turn: prop.heading
            }),
            "{d:?}"
        );
    }
    assert!(w.decor.iter().all(|d| d.attached));
    assert_eq!(tick(&mut w, &h, &stage, 48), vec![Intent::Offer(None)]);
    // Far away with nothing to keep: released. (The hysteresis keeps them between 80 and 160 m.)
    stage.player = [ABOARD[0] + 170.0, ABOARD[1], ABOARD[2]];
    let out = tick(&mut w, &h, &stage, 2000);
    assert_eq!(
        out.iter()
            .filter(|i| matches!(i, Intent::ReleaseProp { .. }))
            .count(),
        3
    );
    assert!(w.decor.is_empty());
    // Back aboard: asked again. Then the dining table takes the lounge table's spot: the
    // lounge prop is released and the dining table asked in its place.
    stage.player = ABOARD;
    tick(&mut w, &h, &stage, 3000);
    assert_eq!(w.decor.len(), 3);
    let h2 = hired(&[], &[0, 1]);
    let dining = model_key("mint_yacht_dining_table_01a");
    let out = tick(&mut w, &h2, &stage, 3016);
    assert_eq!(
        out.iter()
            .filter(|i| matches!(i, Intent::ReleaseProp { model, .. } if *model == table))
            .count(),
        1
    );
    assert_eq!(
        out.iter()
            .filter(|i| matches!(i, Intent::AskProp { model, .. } if *model == dining))
            .count(),
        1
    );
    assert_eq!(w.decor.len(), 3);
}

#[test]
fn the_bartenders_line_needs_a_made_bartender_within_two_metres_and_the_held_key() {
    let h = hired(&[1], &[]);
    let mut w = World::default();
    let mut stage = Stage::new().yacht(YAK, BERTH, 0.0, Some(ME));
    // Beside the bartender's post: the line is offered; the key is not held.
    stage.player = YACHTS[0].on(BERTH, 0.0, [-7.5, 0.0, 3.12]);
    tick(&mut w, &h, &stage, 0);
    stage.made = vec![(1, [0x501, 1])];
    let bar = YACHTS[0].on(BERTH, 0.0, [-7.5, 1.0, 3.12]);
    stage.poses.push((
        [0x501, 1],
        Pose {
            at: bar,
            heading: 0.0,
        },
    ));
    stage.player = [bar[0], bar[1] - 1.5, bar[2]];
    let out = tick(&mut w, &h, &stage, 16);
    assert!(out.contains(&Intent::Offer(Some(Line::Drink(1.5)))));
    assert!(!out.contains(&Intent::Drink));
    // The deck rocks: 2.4 m up still counts, 2.6 m does not.
    stage.player = [bar[0], bar[1] - 1.5, bar[2] + 2.4];
    assert!(tick(&mut w, &h, &stage, 32).contains(&Intent::Offer(Some(Line::Drink(1.5)))));
    stage.player = [bar[0], bar[1] - 1.5, bar[2] + 2.6];
    assert_eq!(tick(&mut w, &h, &stage, 48), vec![Intent::Offer(None)]);
    // Under two metres is beside him; two metres sharp is not (v7's strict test).
    stage.player = [bar[0], bar[1] - 1.99, bar[2]];
    assert!(
        matches!(tick(&mut w, &h, &stage, 64)[0], Intent::Offer(Some(Line::Drink(d))) if d < 2.0)
    );
    stage.player = [bar[0], bar[1] - 2.0, bar[2]];
    assert_eq!(tick(&mut w, &h, &stage, 80), vec![Intent::Offer(None)]);
    // The key held beside him: one drink and a four-second notice, no second drink meanwhile.
    stage.player = [bar[0], bar[1] - 1.0, bar[2]];
    stage.pressed = true;
    let out = tick(&mut w, &h, &stage, 96);
    assert_eq!(out.iter().filter(|i| **i == Intent::Drink).count(), 1);
    assert!(
        matches!(out[0], Intent::Offer(Some(Line::Drink(d))) if d < 1.1),
        "{out:?}"
    );
    assert!(
        !out.contains(&Intent::Notice(Notice::Drink)),
        "the notice starts next tick"
    );
    assert_eq!(w.notice, Some((Notice::Drink, 96 + DRINK_NOTICE_MS)));
    let out = tick(&mut w, &h, &stage, 112);
    assert!(!out.contains(&Intent::Drink), "the notice has the line");
    assert!(out.contains(&Intent::Notice(Notice::Drink)));
    assert!(out.contains(&Intent::Offer(None)));
    stage.pressed = false;
    assert!(
        tick(&mut w, &h, &stage, 96 + DRINK_NOTICE_MS - 1).contains(&Intent::Notice(Notice::Drink))
    );
    // The notice over, the line is his again (the key is no longer held).
    assert!(matches!(
        tick(&mut w, &h, &stage, 96 + DRINK_NOTICE_MS)[0],
        Intent::Offer(Some(Line::Drink(_)))
    ));
    assert!(w.notice.is_none());
}

#[test]
fn a_notice_runs_six_seconds_from_its_first_tick_and_withdraws_the_line() {
    let h = hired(&[], &[]);
    let mut w = World::default();
    w.announce(
        1,
        Notice::Pickup {
            location: BERTHS[0].name,
            metres: 42,
        },
        0,
    );
    let stage = Stage::new();
    let out = tick(&mut w, &h, &stage, 10_000);
    assert_eq!(
        out,
        vec![
            Intent::Notice(Notice::Pickup {
                location: BERTHS[0].name,
                metres: 42
            }),
            Intent::Offer(None)
        ]
    );
    assert_eq!(
        w.notice,
        Some((
            Notice::Pickup {
                location: BERTHS[0].name,
                metres: 42
            },
            16_000
        ))
    );
    assert!(
        tick(&mut w, &h, &stage, 15_999).contains(&Intent::Notice(Notice::Pickup {
            location: BERTHS[0].name,
            metres: 42
        }))
    );
    assert_eq!(tick(&mut w, &h, &stage, 16_000), vec![Intent::Offer(None)]);
    assert!(w.notice.is_none());
    // A crew member's line is never offered over a notice.
}

#[test]
fn nothing_ticks_while_the_save_is_unready_and_a_new_generation_drops_everything() {
    let h = hired(&[0], &[0]);
    let mut w = World::default();
    let mut stage = Stage::new().yacht(YAK, BERTH, 0.0, Some(ME));
    stage.ready = false;
    assert_eq!(tick(&mut w, &h, &stage, 0), vec![]);
    assert_eq!(w.his, None);
    stage.ready = true;
    assert!(tick(&mut w, &h, &stage, 16).len() >= 2);
    assert_eq!(w.his, Some((YAK, 0)));
    assert_eq!(w.crew.len(), 1);
    assert_eq!(w.decor.len(), 2);
    // A new save generation: the world starts empty; nothing of the old yacht is held.
    let mut next = Frame {
        owner: Owner {
            generation: 2,
            ..OWNER
        },
        ms: 32,
    };
    let mut out = Vec::new();
    w.tick(next, &h, &stage.sight(), &mut out);
    // The same tick starts empty, then re-acquires his yacht and asks for the crew again.
    assert_eq!(w.his, Some((YAK, 0)));
    assert!(
        out.iter()
            .any(|i| matches!(i, Intent::MakeCrew { role: 0, .. }))
    );
    next.ms = 48;
    out.clear();
    w.tick(next, &h, &stage.sight(), &mut out);
    assert_eq!(w.his, Some((YAK, 0)), "the generation is stable now");
}

#[test]
fn a_verified_delivery_associates_the_yacht_and_the_settle_window_reacquires_a_new_handle() {
    let h = hired(&[], &[]);
    let mut w = World::default();
    // The watch read the move back: his yacht, with the settle window after our own move.
    w.associate(1, YAK, 0, 1000, true);
    assert_eq!(
        (w.his, w.settle),
        (
            Some((YAK, 0)),
            Some(Settle {
                hull: YAK,
                y: 0,
                t0: 1000
            })
        )
    );
    assert!(w.busy());
    // The game gives a moved yacht a new pool entry: within 25 m of the berth, and within the
    // window, the new handle is his and the settle follows it. A driver is not needed.
    let moved: Entity = [0x55, 0x66];
    let stage = Stage {
        player: ABOARD,
        ..Stage::new().yacht(moved, [BERTH[0] + 10.0, BERTH[1], 0.5], 0.0, Some([1, 1]))
    };
    assert_eq!(w.his, Some((YAK, 0)));
    tick(&mut w, &h, &stage, 1500);
    assert_eq!(w.his, Some((moved, 0)));
    assert_eq!(w.settle.map(|s| s.hull), Some(moved));
    // A model of his beyond the window without a tie is never taken for his.
    tick(&mut w, &h, &stage, 31_500);
    assert!(w.settle.is_none(), "the window closed");
    let stranger: Entity = [0x77, 0x88];
    let stage = Stage::new().yacht(
        stranger,
        [BERTH[0] + 10.0, BERTH[1], 0.5],
        0.0,
        Some([1, 1]),
    );
    tick(&mut w, &h, &stage, 32_600);
    assert_eq!(
        w.his, None,
        "his was gone with the window; the stranger is not his"
    );
    // On a berth's very spot, a yacht of his model is his at any time: the game puts it back.
    let stage = Stage::new().yacht(stranger, BERTH, 0.0, None);
    assert_eq!(tick(&mut w, &h, &stage, 33_700), vec![Intent::Offer(None)]);
    assert_eq!(w.his, Some((stranger, 0)));
    // Left in water by the title: associated without a settle window.
    let mut w = World::default();
    w.associate(1, YAK, 0, 1000, false);
    assert_eq!(w.settle, None);
    assert_eq!(w.his, Some((YAK, 0)));
    // A vanished settle hull is kept 15 s for the new entry, then dropped.
    let mut w = World::default();
    w.associate(1, YAK, 0, 1000, true);
    assert_eq!(
        tick(&mut w, &h, &Stage::new(), 16_000),
        vec![Intent::Offer(None)]
    );
    assert!(w.settle.is_some());
    tick(&mut w, &h, &Stage::new(), 17_000);
    assert!(w.settle.is_none());
}

#[test]
fn the_dibnah_spots_and_turns_follow_its_own_table() {
    let mut h = Hired::new(OWNER);
    h.observe(&[YACHTS[1].key]);
    h.bits.crew[1] = 0b111;
    let dib: Entity = [0x90, 0x91];
    // A Yakuruna in the pool is not his: he owns the Dibnah.
    let mut w = World::default();
    let yak = Stage::new().yacht(YAK, BERTH, 0.0, Some(ME));
    assert_eq!(tick(&mut w, &h, &yak, 0), vec![Intent::Offer(None)]);
    assert_eq!(w.his, None);
    let stage = Stage::new().model(1, dib, BERTH, 0.0, Some(ME));
    let out = tick(&mut w, &h, &stage, 1000);
    assert!(
        matches!(out[0], Intent::MakeCrew { role: 0, at, heading: 180.0 } if at == YACHTS[1].on(BERTH, 0.0, [10.25, 0.0, 2.77])),
        "{out:?}"
    );
    assert_eq!(w.his, Some((dib, 1)));
    let mut stage = stage;
    stage.made = vec![(0, [0x91, 0x92])];
    stage.poses.push((
        [0x91, 0x92],
        Pose {
            at: ABOARD,
            heading: 0.0,
        },
    ));
    let out = tick(&mut w, &h, &stage, 32);
    assert!(
        out.contains(&Intent::AttachCrew {
            role: 0,
            entity: [0x91, 0x92],
            hull: dib,
            offset: [0.0, 10.25, 2.77],
            turn: 180.0
        }),
        "{out:?}"
    );
}
