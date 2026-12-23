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
    // The roadblocks (shopbribes.rs `makers`, `side_roads`, `patrol_cars_near`).
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    CLEAR_PED_TASKS_IMMEDIATELY = 0x834CDF67555CB075,
    TASK_START_SCENARIO_IN_PLACE_HASH = 0xEDD6EAB0ADB4ABC9,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x9268240B607556B2,
    SET_PED_KEEP_TASK = 0xF043FD1068E2C789,
    SET_PED_RELATIONSHIP_GROUP_HASH = 0x7D62226D37F58B53,
    _GIVE_WEAPON_COLLECTION_TO_PED = 0x338DA2FB7665FB50,
    SET_VEHICLE_ENGINE_ON = 0x3465D18749B305EB,
    SET_SIREN_WITH_NO_DRIVER = 0x4691430DE010F97C,
    SET_VEHICLE_HAS_MUTED_SIRENS = 0xA8F21F3C1960BF50,
    SET_VEHICLE_SIREN = 0xBF8DB1700AE93DC1,
    _SET_VEHICLE_SPECIAL_LIGHTS = 0x1B9107B9A2DDFF65,
    _SET_EMERGENCY_VEHICLE_SIREN_STATE = 0x23E82748BCEE97B8,
    SET_VEHICLE_DOORS_LOCKED = 0xF8A2AA2669087595,
    /// v7's `ON_GROUND`: the table names this address SET_VEHICLE_ON_GROUND_PROPERLY; v7
    /// reads its answer as IS_VEHICLE_ON_GROUND_PROPERLY.
    SET_VEHICLE_ON_GROUND_PROPERLY = 0xFE1F80AD8D9CCCDA,
    SET_VEHICLE_AS_NO_LONGER_NEEDED = 0xBE729DC69D64058B,
    SET_PED_AS_NO_LONGER_NEEDED = 0xC9AB631CDA6A22BD,
    GET_GAMEPLAY_CAM_ROT = 0xA7D6A859FDAD2D4A,
    GET_CLOSEST_VEHICLE_NODE_WITH_HEADING = 0x34DBCCABDC3002B3,
    _IS_LAW_ENFORCEMENT_VEHICLE = 0x1A222320871FDED3,
    GET_VEHICLE_CLASS_FROM_NAME = 0x295D8BE7A3545C70,
    /// The table names this one _CREATE_VEHICLE_FROM_SETUP_ASYNC.
    VI_CREATE_VEHICLE_ASYNC = 0xE964952958DEF7B3,
    /// The table names this one _CREATE_PED_OUTFIT.
    VI_CREATE_PED_FROM_MODEL_ASYNC = 0xC3A8018F37C83A00,
    // The airport warning (shopairport.rs).
    _IS_TRESPASSING_IN_ANY_AREA = 0xC5A271146D698CDF,
    _GET_CRIME_DISPATCH_TYPE_FOR_PLAYER = 0xEBE3619BEB718537,
    GET_WANTED_SCORE = 0xB7E09B7422A029FE,
    _GET_WANTED_INCIDENT_FOR_PED = 0xC6083B9EAAA46238,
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
            Self::DeclineWarning => &[CLEAR_PLAYER_WANTED_LEVEL],
            Self::MissionEntity(_) => &[SET_ENTITY_AS_MISSION_ENTITY],
            Self::Freeze(_, _) => &[FREEZE_ENTITY_POSITION],
            Self::Coords(_, _) => &[SET_ENTITY_COORDS],
            Self::Rotation(_, _) => &[SET_ENTITY_ROTATION],
            Self::Heading(_, _) => &[SET_ENTITY_HEADING],
            Self::Settle(_) => &[FREEZE_ENTITY_POSITION, SET_VEHICLE_ON_GROUND_PROPERLY],
            Self::ClearTasks(_) => &[CLEAR_PED_TASKS_IMMEDIATELY],
            Self::Scenario(_) => &[TASK_START_SCENARIO_IN_PLACE_HASH],
            Self::BlockEvents(_, _) => &[SET_BLOCKING_OF_NON_TEMPORARY_EVENTS],
            Self::KeepTask(_, _) => &[SET_PED_KEEP_TASK],
            Self::Relation(_) => &[SET_PED_RELATIONSHIP_GROUP_HASH],
            Self::Loadout(_) => &[_GIVE_WEAPON_COLLECTION_TO_PED],
            Self::Look { state: Some(_), .. } => &[
                SET_VEHICLE_ENGINE_ON,
                SET_SIREN_WITH_NO_DRIVER,
                SET_VEHICLE_HAS_MUTED_SIRENS,
                SET_VEHICLE_SIREN,
                _SET_VEHICLE_SPECIAL_LIGHTS,
                _SET_EMERGENCY_VEHICLE_SIREN_STATE,
                SET_VEHICLE_DOORS_LOCKED,
            ],
            Self::Look { state: None, .. } => &[
                SET_VEHICLE_ENGINE_ON,
                SET_SIREN_WITH_NO_DRIVER,
                SET_VEHICLE_HAS_MUTED_SIRENS,
                SET_VEHICLE_SIREN,
                _SET_VEHICLE_SPECIAL_LIGHTS,
                SET_VEHICLE_DOORS_LOCKED,
            ],
            Self::Doors(_, _) => &[SET_VEHICLE_DOORS_LOCKED],
            Self::ReleaseCar(_) => &[
                SET_VEHICLE_SIREN,
                _SET_VEHICLE_SPECIAL_LIGHTS,
                SET_VEHICLE_AS_NO_LONGER_NEEDED,
            ],
            Self::ReleaseOfficer(_) => &[SET_PED_AS_NO_LONGER_NEEDED],
            Self::DeleteVehicle(_) => &[DELETE_VEHICLE],
            Self::DeletePed(_) => &[DELETE_PED],
            Self::Status(_) => &[],
        }
    }
}

/// What the host reads to fill a `Sight`, a `Fleet` and a `Maker`. The mission objective, the
/// walk over the vehicle pool (`vehicle_within`, the patrols), the script entity table and the
/// async tasks are not single natives and have no entry of their own.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Wanted,
    Waypoint,
    Vehicle,
    /// The gameplay camera's yaw for the roadblocks.
    Camera,
    /// The entities of the posts and of the borrowed patrols.
    Fleet,
    /// The road nodes of the junction survey.
    Nodes,
    /// The host's maker: the two async creations.
    Maker,
    /// The airport warning's readings.
    Airport,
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
            Self::Camera => &[GET_GAMEPLAY_CAM_ROT],
            Self::Fleet => &[
                DOES_ENTITY_EXIST,
                GET_ENTITY_COORDS,
                GET_PED_IN_VEHICLE_SEAT,
                IS_PED_A_PLAYER,
                IS_PED_DEAD_OR_DYING,
                IS_ENTITY_A_MISSION_ENTITY,
                SET_VEHICLE_ON_GROUND_PROPERLY,
                GET_ENTITY_MODEL,
                _IS_LAW_ENFORCEMENT_VEHICLE,
                GET_VEHICLE_CLASS_FROM_NAME,
            ],
            Self::Nodes => &[GET_CLOSEST_VEHICLE_NODE_WITH_HEADING],
            Self::Maker => &[VI_CREATE_VEHICLE_ASYNC, VI_CREATE_PED_FROM_MODEL_ASYNC],
            Self::Airport => &[
                _IS_TRESPASSING_IN_ANY_AREA,
                _GET_CRIME_DISPATCH_TYPE_FOR_PLAYER,
                GET_WANTED_SCORE,
                _GET_WANTED_INCIDENT_FOR_PED,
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
