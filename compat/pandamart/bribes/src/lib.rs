//! Offline bribes: clear the wanted level with time to get away, a timed police look-away,
//! the road to the map marker kept clear (traffic off it, police vans across the side roads)
//! until a deadline, and the airport warning declined for the owner of the airfield deed.
//! Fictional single-player gameplay. No title calls, no console actions and no file of its own.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod airport;
pub use airport::*;
mod blocks;
pub use blocks::*;
mod rules;
pub use rules::*;
mod traffic;
pub use traffic::*;
mod run;
pub use run::*;
pub mod native;

pub use pandamart_vehicles::{Entity, Frame, Owner, model_key};

/// A world place (x, y, z).
pub type Point = [f32; 3];
/// No entity.
pub const NOBODY: Entity = [0; 2];
