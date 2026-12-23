//! Offline Vice Dock parking lot and Northern Airfield hangar. No title calls, no console
//! actions and no file I/O: every effect is an [`Intent`] for the host.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod late;
mod look;
pub use look::*;
mod bays;
pub use bays::*;
mod lot;
pub use lot::*;
mod save;
mod stream;
pub use stream::*;
mod hangar;
pub use hangar::*;
mod pickup;
pub use pickup::*;
mod airport;
pub use airport::*;
pub mod native;

pub use pandamart_vehicles::{Entity, Frame, Guid, Owner, model_key};

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Error {
    /// Another profile, load or actor, or a clock that went backwards.
    Stale,
    /// A save file that is torn, altered or written by something else. Nothing is overwritten.
    Damaged,
    /// A v7 record of a registered car. Those paths are unreachable from play and not ported.
    Legacy,
    /// The lot or the airfield deed is not owned.
    NotOwned,
    Owned,
    /// Both halves of the lot are already bought.
    Full,
    /// Another park or aircraft request is in progress.
    Busy,
    /// Not an aircraft the hangar takes, or not a lot row.
    Unsupported,
    /// The host cannot deliver aircraft, so nothing is charged.
    Unavailable,
    Payment(pandamart_wallet::Error),
}

/// What the player is told. The host owns the wording and the translation.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Notice {
    NotInVehicle,
    OffLot,
    BoatOrAircraft,
    LotFull,
    SaveFirst,
    Unreadable,
    /// A registered car stays in My Vehicles.
    Registered,
    WriteFailed,
    Parked {
        bay: usize,
    },
    TakenOut,
    CheckingPad,
    AircraftOnPad,
    AircraftUnavailable,
    PadBlocked,
    AircraftAlreadyOut,
    VisitAirfield,
    PadUnconfirmed,
}

/// Every effect on the world. The core never applies one; the host must read back where the
/// core asks for it through the next observation.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    Notice(Notice),
    /// Write [`Lot::cars_text`], read it back with [`Lot::verify`], then call [`Lot::written`]
    /// if a park is waiting for it.
    Persist,
    /// The driver and everyone with him leave.
    LeaveVehicle(Entity),
    /// Still seated after 8 s: clear his tasks and put him here.
    PutPlayer([f32; 3]),
    /// Delete the street cars near this bay that pass [`Bystander::removable`], never `keep`.
    ClearBay {
        bay: usize,
        keep: Option<Entity>,
    },
    /// Mission entity, place, heading, wheels on the ground, frozen, engine off.
    Settle {
        car: Entity,
        at: [f32; 4],
    },
    Invincible(Entity, bool),
    Freeze(Entity, bool),
    /// Mark as no longer needed: an ordinary street car or aircraft from now on.
    Release(Entity),
    /// Mission entity, then delete.
    Delete(Entity),
    /// No new parked street cars this frame.
    SuppressParked,
    RequestModel(u64),
    ReleaseModel(u64),
    /// Start one asynchronous creation; report it under the same `job`.
    Spawn {
        job: u64,
        model: u64,
        at: [f32; 4],
    },
    AddItem(Entity, u32),
    RemoveItem(Entity, u32),
    /// The title's private plate setter.
    Plate(Entity, [u8; 8]),
    Mud(Entity, f32),
    InteriorDirt(Entity, f32),
    Dirt(Entity, f32),
    Fuel(Entity, f32),
    Light {
        car: Entity,
        group: u32,
        on: bool,
    },
    /// The vehicle's private random seed (+0xf8).
    Seed(Entity, u16),
    /// Set on the airfield pad facing [`HEADING`] and settle on the ground.
    PlaceAircraft(Entity),
    /// Slice 4a's tracker removal on an aircraft this core created and still holds.
    CheckTracker(Entity),
    /// The collection marker for a delivered aircraft.
    MarkCollection {
        aircraft: Entity,
        model: u64,
    },
    /// Decline the airport warning. Never an active response or existing stars.
    ClearWarning,
}
