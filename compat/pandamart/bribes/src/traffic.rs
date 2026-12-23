//! shopbribes.rs `drive_path`, `Plan::in_traffic`, `seats`, `protected` and `sweep`: which
//! vehicles may be taken off the road ahead.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Entity, Point};

/// Radius of one sweep around the player.
pub const SWEEP_RADIUS: f32 = 90.0;
pub const SWEEP_MS: u64 = 500;
/// The most vehicles one sweep looks at.
pub const SWEEP_MOST: usize = 256;
const AHEAD: f32 = 760.0;
const LANE: f32 = 14.0;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Occupant {
    pub ped: Entity,
    pub player: bool,
    pub mission: bool,
}

/// A vehicle as the host read it this tick. A flag the host cannot read is reported set.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Vehicle {
    pub car: Entity,
    pub pos: Point,
    /// A mission entity.
    pub mission: bool,
    /// Driver, then the three passenger seats.
    pub seats: [Option<Occupant>; 4],
}

/// The host's view of the vehicles near the player.
pub trait TrafficAdapter {
    /// The `index`th vehicle of this tick's snapshot; `None` ends it.
    fn vehicle(&mut self, index: usize) -> Option<Vehicle>;
}

pub(crate) fn finite(p: Point) -> bool {
    p.iter().all(|v| v.is_finite())
}

pub(crate) fn flat(a: Point, b: Point) -> f32 {
    (a[0] - b[0]).hypot(a[1] - b[1])
}

/// The far end of the stretch kept clear: along the direction driven since the last sweep,
/// else the vehicle's heading (radians), else toward the marker.
pub(crate) fn drive_end(
    pos: Point,
    to: Point,
    previous: Option<Point>,
    heading: Option<f32>,
) -> Point {
    let direction = if let Some(p) = previous.filter(|&p| (2.0..=80.0).contains(&flat(p, pos))) {
        (p[0] - pos[0]).atan2(pos[1] - p[1])
    } else {
        heading
            .filter(|h| h.is_finite())
            .unwrap_or_else(|| (pos[0] - to[0]).atan2(to[1] - pos[1]))
    };
    let (s, c) = direction.sin_cos();
    let length = flat(pos, to).min(AHEAD);
    [pos[0] - s * length, pos[1] + c * length, pos[2]]
}

/// In the lane of the stretch `a` to `b`: up to 70 m ahead, or just behind.
pub(crate) fn in_traffic(a: Point, b: Point, p: Point) -> bool {
    let length = flat(a, b);
    if !finite(p) || length.is_nan() || length < 0.01 {
        return false;
    }
    let dot = (p[0] - a[0]) * (b[0] - a[0]) + (p[1] - a[1]) * (b[1] - a[1]);
    let t = (dot / (length * length)).clamp(0.0, 1.0);
    let on: Point = core::array::from_fn(|i| a[i] + t * (b[i] - a[i]));
    if flat(p, on) > LANE || length * t > 70.0 || (p[2] - on[2]).abs() > 5.0 {
        return false;
    }
    t > 0.0 || dot >= -5.0 * length
}

/// The driver to remove with the car, if it may be taken: somebody drives it, it is not his
/// own, and neither it nor anyone in it is a player or belongs to a mission.
pub(crate) fn removable(v: &Vehicle, me: Entity, mine: Option<Entity>) -> Option<Entity> {
    if v.car == [0; 2] || Some(v.car) == mine || v.mission {
        return None;
    }
    if v.seats
        .iter()
        .flatten()
        .any(|o| o.ped == me || o.player || o.mission)
    {
        return None;
    }
    v.seats[0].map(|o| o.ped).filter(|&p| p != [0; 2])
}
