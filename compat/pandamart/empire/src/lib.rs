//! Offline drug empire: seven operations gated by business ownership, supplies turned into
//! timed stock, the stock carried in the Stash Bag, six buyers or a cheaper local sale,
//! distance bonus, loss on death or arrest and unpaid proceeds. Fictional single-player
//! gameplay. No title calls, no console actions and no file of its own.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod sites;
pub use sites::*;
mod rules;
pub use rules::*;
pub mod bag;
pub use bag::*;
mod run;
pub use run::*;
pub mod native;

pub use pandamart_vehicles::{Frame, Owner};

/// A world place (x, y, z).
pub type Point = [f32; 3];
