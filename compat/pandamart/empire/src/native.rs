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
    IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124,
    IS_PLAYER_BEING_ARRESTED = 0x9C3A7C8B37E7C516,
    IS_PED_BEING_ARRESTED = 0xBA0129776F5F60C5,
    IS_PED_CUFFED = 0x436EF97A8B1AA64C,
    _INVENTORY_GET_INVENTORY_ID_FROM_PED = 0x5C09919CEC2DCB5D,
    _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID = 0x0368842118780FA2,
    INVENTORY_GET_GUID_FROM_ITEMID = 0xE7A37576779202C1,
    INVENTORY_GET_INVENTORY_ITEM = 0x3B546F7668FF1710,
    ADD_REQUEST = 0xFE42D314AE5BFD32,
    MOVE_REQUEST = 0x6B17F62D4AAF7658,
    REMOVE_REQUEST = 0x57630A15EAAA0AC4,
    REQUEST_OUTCOME = 0xB16211843394CBCF,
    GET_PLAYER_WANTED_LEVEL = 0xF6740262543ACD06,
    /// The native table names this hash SET_PLAYER_WANTED_LEVEL.
    VI_RAISE_PLAYER_WANTED_LEVEL = 0x88C97E5E37D82C5F,
    BLIP_ADD_FOR_COORDS = 0x09692FFDAAB262AC,
    REMOVE_BLIP = 0xB8555AB50D3C3625,
    VI_CREATE_OBJECT_ASYNC = 0xB5D931480F975EE7,
    DELETE_OBJECT = 0x78DD3D9C6CE6EBD9,
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Pile { .. } => &[VI_CREATE_OBJECT_ASYNC, DELETE_OBJECT],
            Self::RaiseWanted(_) => &[GET_PLAYER_WANTED_LEVEL, VI_RAISE_PLAYER_WANTED_LEVEL],
            Self::RefreshMarkers => &[REMOVE_BLIP, BLIP_ADD_FOR_COORDS],
            Self::Offer(_) | Self::Status(_) => &[],
        }
    }
}

/// What the host reads to fill a `Sight`, and what a `BagAdapter` needs.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Clock,
    Law,
    Count,
    BagTree,
    BagRequest,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[PLAYER_PED_ID, GET_ENTITY_COORDS, IS_PED_IN_ANY_VEHICLE],
            Self::Clock => &[VI_GET_CLOCK_EPOCH_SECONDS],
            Self::Law => &[
                IS_PED_DEAD_OR_DYING,
                IS_PLAYER_BEING_ARRESTED,
                IS_PED_BEING_ARRESTED,
                IS_PED_CUFFED,
            ],
            Self::Count => &[
                _INVENTORY_GET_INVENTORY_ID_FROM_PED,
                _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID,
            ],
            Self::BagTree => &[INVENTORY_GET_GUID_FROM_ITEMID, INVENTORY_GET_INVENTORY_ITEM],
            Self::BagRequest => &[ADD_REQUEST, MOVE_REQUEST, REMOVE_REQUEST, REQUEST_OUTCOME],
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
