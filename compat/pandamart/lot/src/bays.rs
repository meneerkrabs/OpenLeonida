// Adapted from PandaMart v7 shoplot.rs.
use crate::Entity;

pub const FIRST_BAYS: usize = 50;
pub const MOST_BAYS: usize = 100;
/// Bay 0 at the south-west corner of the Vice Dock car park.
pub const ORIGIN: [f32; 3] = [-60.85, 17.16, 1.95];
const CAR_H: f32 = 243.4;
const ROW_DIR: f32 = 333.4;
const STEP: f32 = 3.0;
const ROW_STEP: f32 = 9.0;
const PER_ROW: usize = 17;

/// GTA degrees, north = 0, counter-clockwise.
pub(crate) fn dir(h: f32) -> [f32; 2] {
    let r = h.to_radians();
    [-r.sin(), r.cos()]
}

/// Bay `k`: x, y, ground z, heading.
pub fn bay(k: usize) -> [f32; 4] {
    let (r, i) = (k / PER_ROW, k % PER_ROW);
    let (u, v) = (dir(ROW_DIR), dir(ROW_DIR - 90.0));
    let h = if r % 2 == 1 {
        (CAR_H + 180.0).rem_euclid(360.0)
    } else {
        CAR_H
    };
    let (a, b) = (STEP * i as f32, ROW_STEP * r as f32);
    [
        ORIGIN[0] + u[0] * a + v[0] * b,
        ORIGIN[1] + u[1] * a + v[1] * b,
        ORIGIN[2],
        h,
    ]
}

/// Within the rectangle of all 100 bays and 4 m.
pub fn on_lot(p: [f32; 3]) -> bool {
    let edge = 4.0;
    let (u, v) = (dir(ROW_DIR), dir(ROW_DIR - 90.0));
    let (dx, dy) = (p[0] - ORIGIN[0], p[1] - ORIGIN[1]);
    let (a, b) = (dx * u[0] + dy * u[1], dx * v[0] + dy * v[1]);
    let rows = MOST_BAYS.div_ceil(PER_ROW);
    a > -edge
        && a < STEP * (PER_ROW - 1) as f32 + edge
        && b > -edge
        && b < ROW_STEP * (rows - 1) as f32 + edge
        && (p[2] - ORIGIN[2]).abs() < 6.0
}

pub fn middle() -> [f32; 3] {
    let (a, b) = (bay(0), bay(MOST_BAYS - 1));
    [(a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0, a[2]]
}

/// Flat distance.
pub(crate) fn flat(a: [f32; 3], b: [f32; 3]) -> f32 {
    (a[0] - b[0]).hypot(a[1] - b[1])
}

pub(crate) fn xyz(p: [f32; 4]) -> [f32; 3] {
    [p[0], p[1], p[2]]
}

/// A vehicle the host found near a bay it is about to fill.
#[derive(Clone, Copy, Debug)]
pub struct Bystander {
    pub handle: Entity,
    pub at: [f32; 3],
    pub mission: bool,
    /// Tied to an inventory, or the tie could not be read.
    pub owned: bool,
    pub driver: bool,
}

impl Bystander {
    /// v7 `clear_bay`: only an empty, unowned street car within 2.6 m of the bay, never the
    /// car being parked nor one within 1 m of it.
    pub fn removable(&self, k: usize, keep: Option<(Entity, [f32; 3])>) -> bool {
        k < MOST_BAYS
            && self.handle != [0; 2]
            && flat(self.at, xyz(bay(k))) <= 2.6
            && (self.at[2] - ORIGIN[2]).abs() < 6.0
            && keep.is_none_or(|(h, at)| h != self.handle && flat(at, self.at) >= 1.0)
            && !self.mission
            && !self.owned
            && !self.driver
    }
}
