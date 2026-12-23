//! What the room's collision says about a preview (shopfurniture.rs `measured_floor`,
//! `clear_world` and their sampling).
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.

use crate::scene::{GYM, Group};
use crate::{Placement, Point, plan};

/// The preview can move every frame. Ray casts need only keep up with visual feedback, and
/// a sample never authorizes a placement: confirming always reads again.
#[derive(Clone, Default)]
pub struct Sample<K, V>(Option<(u64, K, V)>);

impl<K: PartialEq, V: Copy> Sample<K, V> {
    pub fn get(
        &mut self,
        now: u64,
        key: K,
        confirm: bool,
        moving_ms: u64,
        read: impl FnOnce() -> V,
    ) -> V {
        if !confirm && let Some((at, previous, result)) = &self.0 {
            let ttl = if *previous == key { 400 } else { moving_ms };
            if now.saturating_sub(*at) < ttl {
                return *result;
            }
        }
        let result = read();
        self.0 = Some((now, key, result));
        result
    }
}

/// A complete pose needs up to 14 synchronous queries: spread over ticks while previewing.
#[derive(Clone, Default)]
pub struct Clearance {
    next: usize,
    last: Option<(u64, (Point, f32, f32))>,
    pending: usize,
    errors: [Option<&'static str>; 5],
}

impl Clearance {
    pub fn sample(
        &mut self,
        now: u64,
        key: (Point, f32, f32),
        accept: bool,
        mut read: impl FnMut(usize) -> Option<&'static str>,
    ) -> Option<&'static str> {
        if accept {
            self.errors.fill(None);
            for (i, error) in self.errors.iter_mut().enumerate() {
                *error = read(i);
                if error.is_some() {
                    break;
                }
            }
            self.pending = 0;
            self.next = 0;
            self.last = Some((now, key));
        } else {
            if self.last.is_none_or(|(_, previous)| previous != key) {
                self.pending = 5;
            }
            let elapsed = self.last.map_or(u64::MAX, |(t, _)| now.saturating_sub(t));
            if elapsed >= 400 {
                self.pending = 5;
            }
            if self.pending > 0 && elapsed >= 22 {
                self.errors[self.next] = read(self.next);
                self.next = (self.next + 1) % 5;
                self.pending -= 1;
                self.last = Some((now, key));
            }
        }
        self.errors.iter().copied().flatten().next()
    }
}

/// The floor under a paid piece's pivot, within 26 cm of the guess.
pub fn measured_floor(
    ray: &dyn Fn(Point, Point) -> Option<Point>,
    [x, y, _]: Point,
    guess: f32,
) -> Option<f32> {
    let hit = ray([x, y, guess + 0.29], [x, y, guess - 0.46])?;
    ((hit[2] - guess).abs() <= 0.26).then_some(hit[2])
}

/// Corner `index` (4 is the middle) on a level floor with nothing above it, and the edge to
/// the next corner clear, so a thin partition cannot hide between the rays.
pub fn clear_world(
    ray: &dyn Fn(Point, Point) -> Option<Point>,
    clear: &dyn Fn(Point, Point) -> bool,
    g: &Group,
    p: Placement,
    floor_z: f32,
    index: usize,
) -> Result<(), &'static str> {
    let [x, y, z] = p.at;
    let corners = if g.is_gym() {
        let d = if g.id < GYM + 2 { 0.25 } else { 0.78 };
        [[-d, -d], [d, -d], [d, d], [-d, d]].map(|[a, b]| [x + a, y + b])
    } else {
        plan::footprint(g.shape(p)).map(|[a, b]| [a + plan::ORIGIN[0], b + plan::ORIGIN[1]])
    };
    let h = g.kind.map_or(1.6, plan::height).max(0.20);
    let [a, b] = corners.get(index).copied().unwrap_or([x, y]);
    let Some(floor) = ray([a, b, floor_z + 0.29], [a, b, floor_z - 0.46]) else {
        return Err("Find a level floor.");
    };
    let tolerance = if g.bought() { 0.08 } else { 0.26 };
    if !floor[2].is_finite() || (floor[2] - floor_z).abs() > tolerance {
        return Err("Keep every corner on the floor.");
    }
    if !clear(
        [a, b, floor[2] + 0.09],
        [a, b, (z + h).max(floor[2] + 0.20)],
    ) {
        return Err("Something is in the way.");
    }
    if !g.is_gym() && index < 4 {
        let [a, b] = corners[index];
        let [c, d] = corners[(index + 1) % 4];
        let mid = z + h * 0.5;
        if !clear([a, b, mid], [c, d, mid]) {
            return Err("Keep the furniture clear of walls.");
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn clearance_work_scales_with_sample_rate_instead_of_frame_rate() {
        let mut cache = Clearance::default();
        let mut casts = 0;
        for ms in (0..1000).step_by(16) {
            let pose = ([ms as f32 * 0.001, 1., 2.], 0., 2.);
            cache.sample(ms, pose, false, |_| {
                casts += 1;
                None
            });
        }
        assert_eq!(casts, 32);
        let still = ([0., 1., 2.], 0., 2.);
        let mut steps = Vec::new();
        assert_eq!(
            cache.sample(1000, still, true, |i| {
                steps.push(i);
                (i == 4).then_some("wall")
            }),
            Some("wall")
        );
        assert_eq!(steps, vec![0, 1, 2, 3, 4]);
        assert_eq!(cache.sample(1001, still, true, |_| None), None);
        assert_eq!(cache.sample(1100, still, false, |_| panic!()), None);
    }

    #[test]
    fn preview_samples_are_bounded_but_accept_always_rechecks() {
        let mut sample = Sample::default();
        assert_eq!(sample.get(0, 1, false, 90, || None), None);
        assert_eq!(sample.get(16, 2, false, 90, || panic!()), None);
        assert_eq!(sample.get(90, 2, false, 90, || Some("wall")), Some("wall"));
        assert_eq!(sample.get(489, 2, false, 90, || panic!()), Some("wall"));
        assert_eq!(sample.get(490, 2, false, 90, || None), None);
        assert_eq!(
            sample.get(490, 2, true, 90, || Some("occupied")),
            Some("occupied")
        );
        assert_eq!(sample.get(491, 3, true, 90, || None), None);
        assert_eq!(sample.get(492, 4, false, 0, || Some("gap")), Some("gap"));
    }
}
