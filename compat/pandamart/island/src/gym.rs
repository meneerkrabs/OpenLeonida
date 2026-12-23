//! Panda Key's outdoor gym (shopislandgym.rs). The ordinary room maker publishes these
//! stations to the same game exercises and lift controls as the home gyms: the four native
//! stations on the cleared ground west of the terrace, and the bar that gymmotion pairs
//! with the bench. The ground is sampled only on arrival, so a missing collision tile delays
//! the whole set instead of floating a bar above a bench on unloaded terrain.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::deed::GYM;
use crate::{Point, Prop, Sites, dist, model_key};
use std::sync::OnceLock;

// The cleared ground west of the terrace measured 3.1 to 3.3 m in
// IslandScout 095108. Leave the south side open for the swing approaches.
pub const CENTRE: Point = [-7653.20, -5608.85, 3.2];
pub const GYM_PIECES: [&str; 4] = [
    "prop_am_weight_bell_01b",
    "prop_am_weight_bell_01d",
    "prop_am_gym_treadmill_01a",
    "prop_am_weight_bench_01a",
];
pub const STATIONS: [[f32; 2]; 4] = [
    [-7654.75, -5610.35], // 35 lb
    [-7651.65, -5610.35], // 53 lb
    [-7651.65, -5607.35], // treadmill
    [-7656.25, -5607.35], // bench, with space to mount the treadmill from the west
];
pub const BAR: &str = "prop_am_barbell_benchpress_castiron_01a";
pub const PIECES: usize = 5;
/// The stations' props are made while he is within this of the centre (hysteresis: 25 m in,
/// 28 m once loaded).
pub const NEAR: f32 = 25.0;
pub const KEEP: f32 = 28.0;
/// The site's radius: 30 m.
pub const SITE_RADIUS: f32 = 30.0;
const RETRY_MS: u64 = 500;

/// Whether a model is one of the mod's gym pieces (shoprooms.rs `gym_piece`).
pub fn gym_piece(model: u64) -> bool {
    static MODELS: OnceLock<[u64; 4]> = OnceLock::new();
    MODELS
        .get_or_init(|| GYM_PIECES.map(model_key))
        .contains(&model)
}

/// The four stations and the bar, each on the ground under it, `None` while any sample is
/// missing or outside the 2.65 to 3.65 m band.
pub fn layout(mut ground: impl FnMut(Point) -> Option<f32>) -> Option<Vec<Prop>> {
    let mut pieces = Vec::with_capacity(PIECES);
    for (name, [x, y]) in GYM_PIECES.into_iter().zip(STATIONS) {
        let z = ground([x, y, 10.0])?;
        if !(2.65..=3.65).contains(&z) {
            return None;
        }
        // Match the home stations' 10 cm clearance before ground placement.
        pieces.push(Prop {
            model: model_key(name),
            at: [x, y, z + 0.10],
            heading: 0.0,
            nosnap: false,
            tilt: 0.0,
        });
    }
    // gymmotion pairs the separate weight with the bench's requested
    // position. Only the bench snaps down, leaving the bar on its supports.
    let [x, y, z] = pieces[3].at;
    pieces.push(Prop {
        model: model_key(BAR),
        at: [x + 0.03, y + 0.57, z + 0.86],
        heading: 0.0,
        nosnap: true,
        tilt: 0.0,
    });
    Some(pieces)
}

pub fn nearby(pos: Point, interior: bool, loaded: bool) -> bool {
    !interior && dist(pos, CENTRE) < if loaded { KEEP } else { NEAR }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Gym {
    generation: Option<u64>,
    made: usize,
    retry: u64,
}

impl Gym {
    pub fn loaded(&self) -> bool {
        self.generation.is_some()
    }
    pub fn made(&self) -> usize {
        self.made
    }

    /// One maker tick with the player's world position. `wanted` is v7's: nearby, the gym's
    /// pieces available this session, the save ready and the workout area bought.
    #[allow(clippy::too_many_arguments)]
    pub fn tick(
        &mut self,
        now: u64,
        pos: Point,
        interior: bool,
        wanted: bool,
        generation: u64,
        ground: &dyn Fn(Point) -> Option<f32>,
        sites: &mut Sites,
    ) {
        let loaded = self.generation.is_some();
        let wanted = nearby(pos, interior, loaded) && wanted;
        if loaded && (!wanted || self.generation != Some(generation)) {
            sites.remove(GYM);
            self.generation = None;
            self.made = 0;
            self.retry = 0;
            return;
        }
        if !wanted {
            return;
        }
        if !loaded {
            if now < self.retry {
                return;
            }
            // Sample only on arrival. A missing collision tile delays the whole
            // set so the bar cannot float above a bench on unloaded terrain.
            let Some(pieces) = layout(ground) else {
                self.retry = now.saturating_add(RETRY_MS);
                return;
            };
            sites.set(GYM, CENTRE, SITE_RADIUS, pieces);
            self.generation = Some(generation);
        }
        let made = sites.made(GYM);
        if made != self.made {
            self.made = made;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn four_native_stations_fit_with_room_for_both_swings() {
        let pieces = layout(|_| Some(3.2)).unwrap();
        assert_eq!(pieces.len(), PIECES);
        assert_eq!(PIECES, 5);
        for (i, station) in pieces[..4].iter().enumerate() {
            assert!(gym_piece(station.model));
            assert!(!station.nosnap);
            assert!(station.at[0] < -7648.0);
            assert!(pieces[..i].iter().all(|p| dist(station.at, p.at) > 2.9));
        }
        assert_eq!(pieces[0].model, 0x97e3_6ecf_6715_b6d0);
        assert_eq!(pieces[1].model, 0xd9d0_32f5_4ab9_474c);
        assert_eq!(pieces[2].model, 0x8c70_002e_3fc3_f2a3);
        assert_eq!(pieces[3].model, 0xb824_137e_01b6_1cbe);
        assert!(!gym_piece(model_key(BAR)));
    }

    #[test]
    fn bench_and_bar_share_the_same_ground_measurement() {
        let pieces =
            layout(|[x, y, _]| Some(if [x, y] == STATIONS[3] { 3.27 } else { 3.1 })).unwrap();
        let bench = pieces[3];
        let bar = pieces[4];
        assert!(bar.nosnap);
        assert_eq!(bar.model, 0xddfe_43f3_0d1a_8276);
        for (i, offset) in [0.03, 0.57, 0.86].into_iter().enumerate() {
            assert!((bar.at[i] - bench.at[i] - offset).abs() < 0.001);
        }
        assert!((bar.at[2] - (3.27 + 0.96)).abs() < 0.001);
    }

    #[test]
    fn wait_for_all_four_ground_samples_and_yield_slots_inside_the_villa() {
        for bad in [None, Some(0.0), Some(f32::NAN), Some(6.0)] {
            assert!(
                layout(|[x, y, _]| if [x, y] == STATIONS[2] {
                    bad
                } else {
                    Some(3.2)
                })
                .is_none()
            );
        }
        assert!(nearby(CENTRE, false, false));
        assert!(!nearby(CENTRE, true, true));
        let edge = [CENTRE[0] - 26.0, CENTRE[1], CENTRE[2]];
        assert!(!nearby(edge, false, false));
        assert!(nearby(edge, false, true));
    }

    #[test]
    fn equipment_retires_on_leaving_or_another_save_and_waits_for_ground() {
        let mut g = Gym::default();
        let mut sites = Sites::default();
        let flat = |_: Point| Some(3.2);
        // Not his, or not ready: nothing.
        g.tick(0, CENTRE, false, false, 1, &flat, &mut sites);
        assert!(sites.all().is_empty());
        g.tick(0, CENTRE, false, true, 1, &flat, &mut sites);
        assert_eq!(sites.expected(GYM), PIECES);
        assert_eq!(sites.get(GYM).unwrap().radius, 30.0);
        assert_eq!(g.generation, Some(1));
        // Follows the host's made count.
        sites.report(GYM, 3);
        g.tick(100, CENTRE, false, true, 1, &flat, &mut sites);
        assert_eq!(g.made(), 3);
        // In the villa the set yields its slots; back outside it returns.
        g.tick(200, CENTRE, true, true, 1, &flat, &mut sites);
        assert!(sites.all().is_empty());
        assert_eq!(g, Gym::default());
        g.tick(300, CENTRE, false, true, 1, &flat, &mut sites);
        assert_eq!(sites.expected(GYM), PIECES);
        // Leaving retires it; the 28 m hysteresis keeps it a little longer.
        let far = [CENTRE[0] - 29.0, CENTRE[1], CENTRE[2]];
        g.tick(400, far, false, true, 1, &flat, &mut sites);
        assert!(sites.all().is_empty());
        // A missing ground sample delays the whole set half a second at a time.
        let missing = |p: Point| {
            if p[..2] == STATIONS[1] {
                None
            } else {
                Some(3.2)
            }
        };
        g.retry = 0;
        g.tick(500, CENTRE, false, true, 1, &missing, &mut sites);
        assert!(sites.all().is_empty());
        assert_eq!(g.retry, 1_000);
        g.tick(999, CENTRE, false, true, 1, &flat, &mut sites);
        assert!(sites.all().is_empty());
        g.tick(1_000, CENTRE, false, true, 1, &flat, &mut sites);
        assert_eq!(sites.expected(GYM), PIECES);
        // Another save retires it at once, whatever the deed.
        g.tick(1_100, CENTRE, false, true, 2, &flat, &mut sites);
        assert!(sites.all().is_empty());
        assert_eq!(g, Gym::default());
    }
}
