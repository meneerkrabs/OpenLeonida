//! Offline yachts: catalogue rows, crew and deck packs, delivery correction and berth recall.
//! No title calls, no console actions and no persistence of its own.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod yacht;
pub use yacht::*;
mod hire;
pub use hire::*;
mod water;
pub use water::*;
mod world;
pub use world::*;
pub mod native;
pub use native::*;

pub use pandamart_vehicles::{Entity, Frame, Guid, Owner};

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Error {
    Unknown,
    /// The yacht is not owned, so its crew and deck rows are not for sale yet.
    NotOwned,
    /// Already hired or already in place.
    Hired,
    /// Another purchase is being paid for.
    Busy,
    Stale,
    Payment(pandamart_wallet::Error),
    /// The observed hull does not tie to the player's inventory.
    Identity,
    NotBoat,
    NotIsland,
    /// No live personal hull of that model; the normal Request stays intact.
    NoHull,
    Occupied,
    NoWater,
    /// The move read back more than 2 m from the landing; nothing is associated.
    Unreadable,
    /// Crew, decor, a held hull or a settle is active: no recall.
    Held,
}
