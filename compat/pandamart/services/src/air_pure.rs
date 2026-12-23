//! shopair.rs: flight path, landing search, touchdown and parachute decisions. The surveyed
//! Panda Key helipad (slice 9) is the first candidate when its deed is owned: the island
//! core's pad, site and dock decide where, and the slab under the skids is sounded by ray.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::flight::Flight;
use crate::world::Ray;
use crate::{Entity, Point as Pos, World, clear, flat as distance};
use pandamart_island::deed::{Deeds, HELIPAD, RADIUS, SITE};
use pandamart_island::scenery::{PAD, on_dock};

pub(crate) fn heading(a: Pos, b: Pos) -> f32 {
    (a[0] - b[0]).atan2(b[1] - a[1])
}

pub(crate) fn cruise_z(a: Pos, b: Pos) -> f32 {
    // Map markers often carry no useful ground height. The actual touchdown
    // height comes from streamed collision only, after the aircraft arrives.
    300.0f32
        .max(a[2] + 120.0)
        .max(b[2].clamp(0.0, 400.0) + 100.0)
}

pub(crate) fn valid_route(a: Pos, b: Pos) -> bool {
    a.into_iter()
        .chain(b)
        .all(|v| v.is_finite() && v.abs() <= 30_000.0)
        && (-10.0..=500.0).contains(&a[2])
        && (100.0..=25_000.0).contains(&distance(a, b))
}

/// Stop within the distance left. Limit each step after a hitch or pause.
pub(crate) fn advance(speed: &mut f32, left: f32, limit: f32, accel: f32, dt: f32) -> f32 {
    *speed = (*speed + accel * dt)
        .min(limit)
        .min((2.0 * accel * left).sqrt());
    (*speed * dt).min(left)
}

pub(crate) fn vertical(f: &mut Flight, z: f32, speed: f32, dt: f32) -> bool {
    let dz = z - f.pos[2];
    let d = advance(&mut f.speed, dz.abs(), speed, 6.0, dt);
    f.pos[2] += d.copysign(dz);
    d >= dz.abs()
}

pub(crate) fn horizontal(f: &mut Flight, to: Pos, limit: f32, dt: f32) -> bool {
    let left = distance(f.pos, to);
    if left <= 0.05 {
        f.pos[0] = to[0];
        f.pos[1] = to[1];
        return true;
    }
    let turn = (heading(f.pos, to) - f.heading + std::f32::consts::PI)
        .rem_euclid(std::f32::consts::TAU)
        - std::f32::consts::PI;
    f.heading += turn.clamp(-0.9 * dt, 0.9 * dt);
    if turn.abs() > 0.2 {
        return false;
    }
    let d = advance(&mut f.speed, left, limit, 8.0, dt);
    f.pos[0] += (to[0] - f.pos[0]) * (d / left);
    f.pos[1] += (to[1] - f.pos[1]) * (d / left);
    d >= left
}

pub(crate) fn candidate(origin: Pos, pickup: bool, i: usize) -> Pos {
    if i == 0 && !pickup {
        return origin;
    }
    let k = if pickup { i } else { i - 1 };
    let angle = k as f32 * 2.399_963_1;
    let radius = if pickup {
        13.0 + 6.0 * (k / 8) as f32
    } else {
        14.0 + 12.0 * (k / 10) as f32
    };
    [
        origin[0] + radius * angle.cos(),
        origin[1] + radius * angle.sin(),
        origin[2],
    ]
}

/// The surveyed pad within reach of the caller or the course.
pub(crate) const PAD_REACH: f32 = 55.0;

/// v7 `owned_pad` and `island_candidate`: the surveyed pad is the first candidate when its deed is owned and
/// the caller is on the island, on its dock or within 55 m of the pad (a drop-off only within
/// 55 m of its course). The ordinary site checks still apply to it.
pub(crate) fn owned_pad(origin: Pos, pickup: bool, deeds: Deeds) -> Option<Pos> {
    let d = distance(origin, PAD);
    let in_range = if pickup {
        distance(origin, SITE) <= RADIUS || on_dock(origin) || d <= PAD_REACH
    } else {
        d <= PAD_REACH
    };
    (deeds.owned(HELIPAD) && in_range).then_some(PAD)
}

/// v7 `island_surface`: a site on the owned pad stands on its slab, above the soil.
pub(crate) fn island_surface(at: Pos, deeds: Deeds) -> bool {
    distance(at, PAD) < 0.5 && deeds.owned(HELIPAD)
}

/// v7 `slab_height`: the ground native can return the soil below the spawned platform. Sound
/// the slab itself with a short ray at the pad's height, excluding the aircraft, and accept
/// only physical support within 0.20 m of it.
pub(crate) fn slab_height(w: &mut impl World, x: f32, y: f32, heli: Entity) -> Option<f32> {
    let z = PAD[2];
    match w.ray([x, y, z + 0.5], [x, y, z - 0.25], heli, crate::SOUNDING) {
        // Nothing under the skid (the slab not made or streamed), or no result: no pad.
        Ray::First(_, p) => ((p[2] - z).abs() <= 0.20).then_some(p[2]),
        Ray::Clear | Ray::Unfinished => None,
    }
}

/// v7 `supported_pad`: the centre and all eight skid samples stand on the slab.
pub(crate) fn supported_pad(
    [x, y, z]: Pos,
    mut floor: impl FnMut(f32, f32) -> Option<f32>,
) -> bool {
    let mut supported = |u, v| floor(u, v).is_some_and(|h| (h - z).abs() <= 0.20);
    supported(x, y)
        && (0..8).all(|j| {
            let (s, c) = (j as f32 * std::f32::consts::FRAC_PI_4).sin_cos();
            supported(x + c * 2.6, y + s * 2.6)
        })
}

/// v7 `wait_for_pad`: the island's panels stream individually. Give the first probe 5.5 s
/// before the search moves on; never reset the grace on an unsuccessful probe.
pub(crate) fn wait_for_pad(trial: usize, since: u64, now: u64) -> bool {
    trial == 0 && now.saturating_sub(since) < 5500
}

// Preserve the original close search (centre, then ten points per ring).
// Farther out, sample in arcs of four so the game can stream the terrain
// around each arc before testing it. Return (pad to check, streaming focus).
pub(crate) const LOCAL_PROBES: usize = 71;

pub(crate) fn landing_probe(origin: Pos, trial: usize) -> (Pos, Pos) {
    if trial < LOCAL_PROBES {
        return (candidate(origin, false, trial), origin);
    }

    // Ring r has 4*r points, with 2*r*(r-1) points before it. Start at
    // r=4 (98 m), where the local search ended. Adjacent samples remain
    // about 38 m apart even on distant rings. Stagger alternate rings.
    let n = (trial - LOCAL_PROBES) as u128 + 24;
    let ring = (1 + 2 * n).isqrt().div_ceil(2);
    let index = n - 2 * ring * (ring - 1);
    let radius = 24.0 * ring as f32 + 2.0;
    let step = std::f32::consts::TAU / (4 * ring) as f32;
    let at = |i: f32| {
        let angle = (i + 0.5 * (ring % 2) as f32) * step;
        let (sin, cos) = angle.sin_cos();
        [
            origin[0] + radius * cos,
            origin[1] + radius * sin,
            origin[2],
        ]
    };
    (at(index as f32), at((index / 4 * 4) as f32 + 1.5))
}

// Twelve local rings reach 79 m. Continue with the same 98 m and
// larger arcs as the drop-off search. Never probe underneath the caller.
pub(crate) const PICKUP_LOCAL: usize = 12 * 8;

pub(crate) fn pickup_probe(origin: Pos, trial: usize) -> (Pos, Pos) {
    if trial < PICKUP_LOCAL {
        (candidate(origin, true, trial), origin)
    } else {
        landing_probe(origin, trial - PICKUP_LOCAL + LOCAL_PROBES)
    }
}

pub(crate) fn dry_exit(z: f32, floor: f32, water: Option<f32>) -> bool {
    (-0.12..=1.25).contains(&(z - floor)) && water.is_none_or(|w| w.is_finite() && w <= floor - 0.4)
}

// Open airfields may lack both road and pedestrian nodes. Only accept low,
// flat ground with two complete rings of dry samples well beyond the rotor.
pub(crate) fn open_field(z: f32, mut dry_height: impl FnMut(f32, f32) -> Option<f32>) -> bool {
    (0.5..=5.0).contains(&z)
        && (0..8).all(|j| {
            let (s, c) = (j as f32 * std::f32::consts::FRAC_PI_4).sin_cos();
            [11.0, 23.0]
                .into_iter()
                .all(|r| dry_height(c * r, s * r).is_some_and(|h| (h - z).abs() <= 0.65))
        })
}

pub(crate) fn walkable(site: Pos, path: Pos) -> bool {
    distance(site, path) <= 8.0 && (site[2] - path[2]).abs() <= 1.5
}

pub(crate) fn near_road(site: Pos, road: Pos) -> bool {
    distance(site, road) <= 45.0 && (site[2] - road[2]).abs() <= 3.0
}

// A grant is asynchronous. Only a positive inventory count confirms it,
// and a slow response must never cause a second request on this flight.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Parachute {
    Checking,
    Requested,
    Carried,
    Issued,
    Unconfirmed,
}

impl Parachute {
    pub(crate) fn pending(self) -> bool {
        matches!(self, Self::Checking | Self::Requested)
    }

    pub(crate) fn check(&mut self, count: Option<i64>, expired: bool, give: impl FnOnce() -> bool) {
        if !self.pending() {
            return;
        }
        if count.is_some_and(|n| n > 0) {
            *self = if *self == Self::Requested {
                Self::Issued
            } else {
                Self::Carried
            };
        } else if expired {
            *self = Self::Unconfirmed;
        } else if *self == Self::Checking && count == Some(0) {
            *self = if give() {
                Self::Requested
            } else {
                Self::Unconfirmed
            };
        }
    }
}

// Allow walking time for pickups beyond the original 150 m boundary.
pub(crate) fn pickup_expired(initial: f32, remaining: f32, elapsed: u64) -> bool {
    remaining > initial + 150.0 || elapsed > 120_000 + (initial * 1000.0) as u64
}

// Hold from outside the rotor disk. The first open pickup is 13 m away.
pub(crate) fn can_board(from: Pos, site: Pos) -> bool {
    distance(from, site) <= 15.0 && (from[2] - site[2]).abs() < 3.0
}

pub(crate) fn touchdown_ok(expected: Pos, actual: Pos, raised: bool) -> bool {
    if raised {
        distance(expected, actual) <= 0.5 && (expected[2] - actual[2]).abs() <= 0.20
    } else {
        walkable(expected, actual) && distance(expected, actual) <= 1.5
    }
}

/// shopair.rs `handoff_clear`: the home door is above dry ground with room for the patient.
pub(crate) fn handoff_clear(w: &mut impl World, [x, y, z]: Pos, patient: Entity) -> bool {
    let Some(floor) = w.ground([x, y, z + 1.5]) else {
        return false;
    };
    if !dry_exit(z, floor, w.water([x, y, floor + 1.0])) {
        return false;
    }
    [(0., 0.), (0.32, 0.), (-0.32, 0.), (0., 0.32), (0., -0.32)]
        .into_iter()
        .all(|(dx, dy)| {
            clear(
                w,
                [x + dx, y + dy, floor + 0.16],
                [x + dx, y + dy, floor.max(z) + 2.0],
                patient,
            )
        })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::flat as distance;
    #[test]
    fn emergency_exit_rejects_elevated_obstacles_drops_water_and_bad_samples() {
        assert!(dry_exit(2.06, 1.92, None));
        assert!(dry_exit(2.06, 2., Some(0.)));
        assert!(!dry_exit(2.06, 2.65, None));
        assert!(!dry_exit(2.06, 0.3, None));
        assert!(!dry_exit(2.06, 2., Some(1.98)));
        assert!(!dry_exit(2.06, 2., Some(f32::NAN)));
        assert!(!dry_exit(2.06, f32::NAN, None));
    }

    #[test]
    fn a_parachute_is_given_only_once_and_confirmed_by_inventory() {
        let mut state = Parachute::Checking;
        for unknown in [None, Some(-1)] {
            state.check(unknown, false, || panic!("inventory is not ready"));
            assert!(state.pending());
        }
        state.check(Some(0), false, || true);
        assert_eq!(state, Parachute::Requested);
        state.check(Some(0), false, || panic!("duplicate request"));
        assert!(state.pending());
        state.check(Some(1), false, || panic!("already issued"));
        assert_eq!(state, Parachute::Issued);
        assert!(!state.pending());
    }

    #[test]
    fn existing_and_unconfirmed_parachutes_are_left_alone() {
        let mut owned = Parachute::Checking;
        owned.check(Some(1), false, || {
            panic!("would replace the player's parachute")
        });
        assert_eq!(owned, Parachute::Carried);
        for accepted in [false, true] {
            let mut state = Parachute::Checking;
            state.check(Some(0), false, || accepted);
            state.check(Some(0), true, || panic!("no retry on timeout or rejection"));
            assert_eq!(state, Parachute::Unconfirmed);
        }
    }

    #[test]
    fn landing_search_keeps_expanding_and_streams_each_arc() {
        let here = [-5552.098, -6568.8457, 0.0];
        for i in 0..71 {
            assert_eq!(landing_probe(here, i), (candidate(here, false, i), here));
        }
        let mut prev = 86.0;
        for i in 71..10_000 {
            let (spot, focus) = landing_probe(here, i);
            let radius = distance(here, spot);
            assert!(radius >= prev - 0.002 && radius <= prev + 24.002);
            assert!(distance(focus, spot) < 60.0);
            assert_eq!(focus, landing_probe(here, i - (i - 71) % 4).1);
            prev = radius;
        }
        assert!((distance(here, landing_probe(here, 71).0) - 98.0).abs() < 0.01);
        assert!(prev > 1500.0);
    }

    #[test]
    fn board_from_the_pickup_without_walking_under_the_rotor() {
        let pad = [13.0, 0.0, 3.3];
        assert!(can_board([0.0, 0.0, 4.3], pad));
        assert!(!can_board([-3.0, 0.0, 4.3], pad));
        assert!(!can_board([0.0, 0.0, 8.0], pad));
    }

    #[test]
    fn open_fields_require_two_dry_level_rings_near_sea_level() {
        assert!(open_field(3.3, |_, _| Some(3.45)));
        assert!(!open_field(10.0, |_, _| Some(10.0)));
        assert!(!open_field(3.3, |x, _| (x < 22.0).then_some(3.3)));
        assert!(!open_field(3.3, |_, y| Some(if y == 11.0 {
            1.0
        } else {
            3.3
        })));
        assert!(!open_field(3.3, |_, _| Some(f32::NAN)));
    }

    /// Land and every addition: the island core's `Deeds` as a full record.
    fn everything() -> Deeds {
        let mut d = Deeds::default();
        for key in pandamart_island::deed::ROWS {
            d.buy(key);
        }
        d
    }

    #[test]
    fn the_island_pad_requires_its_own_purchase_and_a_near_caller() {
        use pandamart_island::deed::{DOCK, GYM, KEY, MANSION, SECURITY};
        let site = SITE;
        let pad = PAD;
        let all = everything();
        let mut land_only = Deeds::default();
        for key in [KEY, MANSION, DOCK, SECURITY, GYM] {
            land_only.buy(key);
        }
        assert!(all.owned(HELIPAD));
        assert!(!land_only.owned(HELIPAD) && !Deeds::default().owned(HELIPAD));
        assert_eq!(owned_pad(site, false, Deeds::default()), None);
        assert_eq!(owned_pad(site, true, land_only), None);
        assert_eq!(owned_pad(site, true, all), Some(pad));
        // The player's current distance is checked on each approach.
        assert_eq!(owned_pad(pad, true, all), Some(pad));
        let pier = [-7665.0, -5699.0, 2.0];
        assert!(on_dock(pier) && distance(pier, pad) > PAD_REACH);
        assert_eq!(owned_pad(pier, true, all), Some(pad));
        assert_eq!(owned_pad(pier, true, land_only), None);
        assert_eq!(
            owned_pad([site[0] + 59.0, site[1], site[2]], true, all),
            Some(pad)
        );
        assert_eq!(owned_pad(pad, false, all), Some(pad));
        assert_eq!(owned_pad([0.0; 3], false, all), None);
        assert!(island_surface(pad, all));
        assert!(!island_surface(pad, land_only));
        assert!(!island_surface([pad[0] + 0.6, pad[1], pad[2]], all));
    }

    #[test]
    fn a_paid_pad_needs_its_slab_under_the_centre_and_every_skid() {
        let pad = PAD;
        let mut samples = 0;
        assert!(supported_pad(pad, |_, _| {
            samples += 1;
            Some(pad[2])
        }));
        assert_eq!(samples, 9);
        for missing in 0..9 {
            let mut i = 0;
            assert!(!supported_pad(pad, |_, _| {
                i += 1;
                (i != missing + 1).then_some(pad[2])
            }));
        }
        // The soil below the slab is not support.
        assert!(!supported_pad(pad, |_, _| Some(2.3)));
        let expected = [pad[0], pad[1], pad[2] + 1.2];
        let soil = [pad[0], pad[1], 2.3 + 1.2];
        assert!(touchdown_ok(expected, expected, true));
        assert!(!touchdown_ok(expected, soil, true));
        assert!(touchdown_ok(expected, soil, false));
        assert!(!touchdown_ok(
            expected,
            [pad[0] + 0.6, pad[1], expected[2]],
            true
        ));
    }

    #[test]
    fn the_first_pad_probe_waits_for_the_slab_with_a_deadline() {
        assert!(wait_for_pad(0, 1000, 1000));
        assert!(wait_for_pad(0, 1000, 6499));
        assert!(!wait_for_pad(0, 1000, 6500));
        assert!(!wait_for_pad(1, 1000, 3500));
    }
}
