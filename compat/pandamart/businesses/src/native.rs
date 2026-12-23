//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Intent;
pub use pandamart_ship::native::{NativeTable, Unsupported};

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its legacy Addr key.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298,
    VI_GET_CLOCK_EPOCH_SECONDS = 0xED1BC94D87027417,
    /// Unnamed in v7 (`_0x5729033625EDA6F2`); business.rs reads it as "a cutscene plays".
    _IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2,
    BLIP_ADD_FOR_COORDS = 0x09692FFDAAB262AC,
    REMOVE_BLIP = 0xB8555AB50D3C3625,
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent.
    pub fn requires(self) -> &'static [Call] {
        match self {
            Self::RefreshMarkers => &[Call::REMOVE_BLIP, Call::BLIP_ADD_FOR_COORDS],
            Self::Offer(_) | Self::Status(_) => &[],
        }
    }
}

/// What the host reads to fill a `Sight`.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Clock,
    Cutscene,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[PLAYER_PED_ID, GET_ENTITY_COORDS, IS_PED_IN_ANY_VEHICLE],
            Self::Clock => &[VI_GET_CLOCK_EPOCH_SECONDS],
            Self::Cutscene => &[_IS_CUTSCENE_PLAYING],
        }
    }
}

pub trait NativeAdapter {
    /// Audit only. A real provider would apply through one script-tick owner with explicit
    /// read, write, verify and release capabilities; none is installed.
    fn apply(&mut self, intent: Intent) -> Result<(), Unsupported>;
    fn read(&mut self, read: Read) -> Result<(), Unsupported>;
}

fn audit(table: &NativeTable<'_>, calls: &[Call]) -> Result<(), Unsupported> {
    for &call in calls {
        table.lookup(call as u64)?;
    }
    Err(Unsupported::Disconnected)
}

/// Diagnostic refusal only, even when every hash has a handler.
impl NativeAdapter for NativeTable<'_> {
    fn apply(&mut self, intent: Intent) -> Result<(), Unsupported> {
        audit(self, intent.requires())
    }
    fn read(&mut self, read: Read) -> Result<(), Unsupported> {
        audit(self, read.requires())
    }
}
