//! Offline businesses: deeds, upgrade tiers, elapsed in-game days paid into BuckMe,
//! storefront collection of arrears and the holds around pauses, missions and cutscenes.
//! No title calls, no console actions and no persistence of its own: deeds, paid-through
//! dates and arrears live in the [wallet](pandamart_wallet) sidecar.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod stores;
pub use stores::*;
mod books;
pub use books::*;
pub mod native;

pub use pandamart_vehicles::{Frame, Owner};

/// A world place (x, y, z).
pub type Point = [f32; 3];

/// joaat of the lower-cased ASCII text (the title's name hash).
pub const fn joaat(text: &str) -> u32 {
    let bytes = text.as_bytes();
    let (mut h, mut i) = (0u32, 0);
    while i < bytes.len() {
        h = h.wrapping_add(bytes[i].to_ascii_lowercase() as u32);
        h = h.wrapping_add(h << 10);
        h ^= h >> 6;
        i += 1;
    }
    h = h.wrapping_add(h << 3);
    h ^= h >> 11;
    h.wrapping_add(h << 15)
}
