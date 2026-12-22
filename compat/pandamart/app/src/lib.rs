// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
//! Offline v7 shop. Nothing here registers a tile or grants an item.
#![forbid(unsafe_code)]
mod catalog;
pub use catalog::*;
mod gps;
pub use gps::*;
mod detail;
pub use detail::*;
mod navigation;
pub use navigation::*;
mod lot;
pub use lot::*;
mod words;
pub use words::*;
