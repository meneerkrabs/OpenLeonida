//! Offline bribes: clear the wanted level with time to get away, a timed police look-away,
//! and the road to the map marker kept clear until a deadline. Fictional single-player
//! gameplay. No title calls, no console actions and no file of its own.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod rules;
pub use rules::*;
mod traffic;
pub use traffic::*;
mod run;
pub use run::*;
pub mod native;

pub use pandamart_vehicles::{Entity, Frame, Owner};

/// A world place (x, y, z).
pub type Point = [f32; 3];
