//! Offline Services: the shared chauffeur and helicopter booking, PandaMed Platinum and the
//! roadside dealer truck with its window shop. Weapons, ammunition and clothes are fictional
//! single-player story-mode gameplay, modelled as inventory counts. No title calls, no
//! console actions and no file of its own: every effect is an [`Intent`] for the host.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod air_pure;
mod convoy;
mod curb;
mod dealer;
mod flight;
mod intent;
mod med;
pub mod native;
mod rescue;
mod road;
mod service;
mod truck;
mod world;

pub use dealer::*;
pub use flight::FlightPhase;
pub use intent::*;
pub use med::*;
pub use pandamart_island::Deeds;
pub use road::Phase as RidePhase;
pub use service::*;
pub use truck::VisitPhase;
pub use world::*;

pub use pandamart_vehicles::{Entity, Frame, Owner};

/// A world place (x, y, z).
pub type Point = [f32; 3];
/// "No entity", as in v7.
pub const NONE: Entity = [0; 2];

pub(crate) fn flat(a: Point, b: Point) -> f32 {
    (b[0] - a[0]).hypot(b[1] - a[1])
}
/// Distance in the three axes.
pub(crate) fn slant(a: Point, b: Point) -> f32 {
    (b[0] - a[0]).hypot(b[1] - a[1]).hypot(b[2] - a[2])
}
pub(crate) fn valid(p: Point) -> bool {
    p.iter().all(|v| v.is_finite() && v.abs() < 100_000.0)
}
/// Heading (radians, counter-clockwise) from `a` to `b`.
pub(crate) fn bearing(a: Point, b: Point) -> f32 {
    (a[0] - b[0]).atan2(b[1] - a[1])
}
