//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Intent;
pub use pandamart_ship::native::{NativeTable, Unsupported};

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its legacy Addr key.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    IS_WAYPOINT_ACTIVE = 0x3954A11BDFD4E440,
    _GET_WAYPOINT_COORDS = 0x3C0878C4D64CF2F8,
    GET_PLAYER_WANTED_LEVEL = 0xF6740262543ACD06,
    GET_MAX_WANTED_LEVEL = 0x1D4867B52FB3052E,
    SET_MAX_WANTED_LEVEL = 0x11DC91E6D75B42D3,
    VI_RAISE_PLAYER_WANTED_LEVEL = 0x88C97E5E37D82C5F,
    CLEAR_PLAYER_WANTED_LEVEL = 0x6D738559B1B46693,
    CLEAR_RECORD = 0xDE5E897C76041647,
    ABSOLVE_CRIMES = 0x86C2F731EA528E4D,
    _ABSOLVE_PED_FROM_WITNESSES = 0x18C604751D80CE34,
    ABSOLVE_RECOGNITION = 0x765EEACC6CBCDD50,
    END_LAW_RESPONSE = 0x9016459C981FF906,
    SET_POLICE_IGNORE_PLAYER = 0x3CDC5451252F7504,
    _SET_DISABLE_PLAYER_WANTED_LEVEL = 0xC6E004E4798B2EC7,
    SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME = 0x03D84ECC9F9C8B14,
    SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME = 0x6F1E15F3E06E2BBB,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    IS_PED_A_PLAYER = 0x73934974EDACB3CB,
    IS_ENTITY_A_MISSION_ENTITY = 0xB24B442EEC7E6F09,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    DELETE_PED = 0x066C9A3A33F10EBF,
    DELETE_VEHICLE = 0x73B58F071DF56F62,
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::ClearWanted => &[
                VI_RAISE_PLAYER_WANTED_LEVEL,
                CLEAR_PLAYER_WANTED_LEVEL,
                CLEAR_RECORD,
                ABSOLVE_CRIMES,
                _ABSOLVE_PED_FROM_WITNESSES,
                ABSOLVE_RECOGNITION,
                END_LAW_RESPONSE,
            ],
            Self::Hold {
                quiet_traffic: false,
            }
            | Self::Release { .. } => &[
                SET_MAX_WANTED_LEVEL,
                SET_POLICE_IGNORE_PLAYER,
                _SET_DISABLE_PLAYER_WANTED_LEVEL,
            ],
            Self::Hold {
                quiet_traffic: true,
            } => &[
                SET_MAX_WANTED_LEVEL,
                SET_POLICE_IGNORE_PLAYER,
                _SET_DISABLE_PLAYER_WANTED_LEVEL,
                SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME,
                SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME,
            ],
            Self::RemoveTraffic { .. } => {
                &[SET_ENTITY_AS_MISSION_ENTITY, DELETE_PED, DELETE_VEHICLE]
            }
            Self::Status(_) => &[],
        }
    }
}

/// What the host reads to fill a `Sight` and a `Vehicle`. The mission objective and the walk
/// over the vehicle pool are not single natives and have no entry here.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Wanted,
    Waypoint,
    Vehicle,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[
                PLAYER_PED_ID,
                GET_ENTITY_COORDS,
                GET_ENTITY_HEADING,
                IS_PED_IN_ANY_VEHICLE,
                GET_VEHICLE_PED_IS_USING,
            ],
            Self::Wanted => &[GET_PLAYER_WANTED_LEVEL, GET_MAX_WANTED_LEVEL],
            Self::Waypoint => &[IS_WAYPOINT_ACTIVE, _GET_WAYPOINT_COORDS],
            Self::Vehicle => &[
                GET_ENTITY_COORDS,
                GET_PED_IN_VEHICLE_SEAT,
                IS_PED_A_PLAYER,
                IS_ENTITY_A_MISSION_ENTITY,
            ],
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
