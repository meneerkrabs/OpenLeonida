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
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124,
    IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS = 0xEA19D1F9563AA0E3,
    IS_VEHICLE_SEAT_FREE = 0x355B131B1FAD3E4E,
    IS_PED_GETTING_INTO_A_VEHICLE = 0xA8DDB87144F9D4D4,
    IS_PED_IN_COMBAT = 0x9959D871B7A60E03,
    GET_PED_GROUP_INDEX = 0x4B18598A0E9D1ECC,
    DOES_GROUP_EXIST = 0x060BF4418394F3DD,
    IS_PED_GROUP_MEMBER = 0xCB98EE6E644FE1C7,
    GET_GROUP_SIZE = 0xA35F65BA7219601C,
    GET_PED_AS_GROUP_MEMBER = 0x30DC1268AEBAAB7C,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    IS_MODEL_IN_CDIMAGE = 0x8E930071290C4928,
    IS_MODEL_A_PED = 0x292E82253C0F6216,
    GET_ENTITY_MAX_HEALTH = 0x92E8F3C3EA28A89F,
    _GET_PED_CURRENT_HELD_WEAPON = 0xA8FED2547BDA3A0F,
    GET_BEST_PED_WEAPON = 0x7477751D7B7C1671,
    IS_SCREEN_FADED_OUT = 0x20D007B80AB8D37F,
    IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0,
    IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2,
    VI_GET_CLOCK_EPOCH_SECONDS = 0xED1BC94D87027417,
    GET_INTERIOR_FROM_ENTITY = 0xA89B909E4BE89767,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    VI_CREATE_PED_FROM_MODEL_ASYNC = 0xC3A8018F37C83A00,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    DELETE_PED = 0x066C9A3A33F10EBF,
    SET_PED_AS_NO_LONGER_NEEDED = 0xC9AB631CDA6A22BD,
    SET_PED_RELATIONSHIP_GROUP_HASH = 0x7D62226D37F58B53,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x9268240B607556B2,
    SET_PED_FLEE_ATTRIBUTES = 0x837128368F5D2EEC,
    SET_PED_COMBAT_ATTRIBUTES = 0xF86A1FE660886B8C,
    SET_PED_COMBAT_ABILITY = 0xC94D0257389DD3F2,
    SET_PED_ACCURACY = 0xE2B62149851047A3,
    SET_PED_CONFIG_FLAG = 0x40BE3B9CE6EC01B3,
    SUPPRESS_WITNESSES_FOR_PED = 0xB59B3DEC8EFBB72B,
    SUPPRESS_WITNESS_REPORTS_FOR_PED = 0x69669A8B7D0EE1ED,
    ALL_IGNORE_CRIMES = 0xC1633965659D7DBA,
    _ADD_PED_BEHAVIOR_TAG = 0x5002B783FE5F3AED,
    SET_ENABLE_BUDDY_MODE = 0xBF113FA5B6CEF325,
    SET_ENTITY_MAX_HEALTH = 0x7A68274AE9918309,
    SET_ENTITY_HEALTH = 0x742054EA53D89812,
    _GIVE_WEAPON_COLLECTION_TO_PED = 0x338DA2FB7665FB50,
    CREATE_GROUP = 0xF011E5C26FC8F141,
    SET_PED_AS_GROUP_LEADER = 0xAB9A0431D587E69F,
    SET_GROUP_SEPARATION_RANGE = 0x73011B1BBEFD387A,
    SET_ENABLE_GROUP_FOLLOW = 0x4E6F915D5756A313,
    SET_PED_AS_GROUP_MEMBER = 0x9A24CE4A60CB7F01,
    SET_PED_CAN_TELEPORT_TO_GROUP_LEADER = 0x4C0DB9B8D1D0BDBF,
    REMOVE_PED_FROM_GROUP = 0x04EB943D128BFF80,
    TASK_FOLLOW_TO_OFFSET_OF_ENTITY = 0xCA847381CFB51BD1,
    CLEAR_PED_TASKS = 0xE9500D321E10C3ED,
    TASK_STAND_STILL = 0x126CE6A66E641EC1,
    TASK_START_SCENARIO_IN_PLACE_HASH = 0xEDD6EAB0ADB4ABC9,
    TASK_ENTER_VEHICLE = 0xB92F63573DF1AF55,
    SET_PED_INTO_VEHICLE = 0x61E3F9C208A4F29D,
    TASK_LEAVE_ANY_VEHICLE = 0xC090DDB8AFB2AB20,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    TASK_COMBAT_PED = 0xF8453B7B0E991B7B,
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Offer(_) => &[],
            Self::AskPed { .. } => &[VI_CREATE_PED_FROM_MODEL_ASYNC],
            Self::MissionEntity(..) => &[SET_ENTITY_AS_MISSION_ENTITY],
            Self::DeletePed(..) => &[DELETE_PED],
            Self::NoLongerNeeded(..) => &[SET_PED_AS_NO_LONGER_NEEDED],
            Self::Relationship(..) => &[SET_PED_RELATIONSHIP_GROUP_HASH],
            Self::BlockEvents(..) => &[SET_BLOCKING_OF_NON_TEMPORARY_EVENTS],
            Self::FleeAttributes(..) => &[SET_PED_FLEE_ATTRIBUTES],
            Self::CombatAttribute(..) => &[SET_PED_COMBAT_ATTRIBUTES],
            Self::CombatAbility(..) => &[SET_PED_COMBAT_ABILITY],
            Self::Accuracy(..) => &[SET_PED_ACCURACY],
            Self::ConfigFlag(..) => &[SET_PED_CONFIG_FLAG],
            Self::IgnoreCrimes(..) => &[
                SUPPRESS_WITNESSES_FOR_PED,
                SUPPRESS_WITNESS_REPORTS_FOR_PED,
                ALL_IGNORE_CRIMES,
            ],
            Self::BehaviorTag(..) => &[_ADD_PED_BEHAVIOR_TAG],
            Self::BuddyMode(..) => &[SET_ENABLE_BUDDY_MODE],
            Self::Health(..) => &[SET_ENTITY_MAX_HEALTH, SET_ENTITY_HEALTH],
            Self::Loadout(..) => &[_GIVE_WEAPON_COLLECTION_TO_PED],
            Self::CreateGroup { .. } => &[CREATE_GROUP, SET_PED_AS_GROUP_LEADER],
            Self::SetUpGroup(..) => &[SET_GROUP_SEPARATION_RANGE, SET_ENABLE_GROUP_FOLLOW],
            Self::Join(..) => &[
                SET_PED_AS_GROUP_MEMBER,
                SET_PED_CAN_TELEPORT_TO_GROUP_LEADER,
            ],
            Self::LeaveGroup(..) => &[REMOVE_PED_FROM_GROUP],
            Self::FollowOffset { .. } => &[TASK_FOLLOW_TO_OFFSET_OF_ENTITY],
            Self::ClearTasks(..) => &[CLEAR_PED_TASKS],
            Self::StandStill(..) => &[TASK_STAND_STILL],
            Self::Scenario(..) => &[TASK_START_SCENARIO_IN_PLACE_HASH],
            Self::EnterVehicle { .. } => &[TASK_ENTER_VEHICLE],
            Self::IntoVehicle { .. } => &[SET_PED_INTO_VEHICLE],
            Self::LeaveVehicle(..) => &[TASK_LEAVE_ANY_VEHICLE],
            Self::MoveTo(..) => &[SET_ENTITY_COORDS],
            Self::Combat { .. } => &[TASK_COMBAT_PED],
        }
    }
}

/// What the host reads to answer [`crate::World`] and fill a [`crate::Sight`].
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Ped,
    Vehicle,
    Group,
    Spot,
    Model,
    Duty,
    /// v7 scans the game's ped pool in memory; there is no native.
    PedPool,
    /// The script entity table is a title global.
    EntityTable,
    /// The title's objective line is read from memory.
    Objective,
    /// TASK_PIN / TASK_UNPIN around the async creation.
    TaskPin,
}

impl Read {
    pub fn requires(self) -> Result<&'static [Call], Unsupported> {
        use Call::*;
        Ok(match self {
            Self::Player => &[PLAYER_PED_ID, GET_ENTITY_COORDS, GET_ENTITY_HEADING],
            Self::Ped => &[
                DOES_ENTITY_EXIST,
                IS_PED_DEAD_OR_DYING,
                IS_PED_IN_COMBAT,
                GET_ENTITY_MAX_HEALTH,
                _GET_PED_CURRENT_HELD_WEAPON,
                GET_BEST_PED_WEAPON,
            ],
            Self::Vehicle => &[
                IS_PED_IN_ANY_VEHICLE,
                GET_VEHICLE_PED_IS_USING,
                GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS,
                IS_VEHICLE_SEAT_FREE,
                IS_PED_GETTING_INTO_A_VEHICLE,
            ],
            Self::Group => &[
                GET_PED_GROUP_INDEX,
                DOES_GROUP_EXIST,
                IS_PED_GROUP_MEMBER,
                GET_GROUP_SIZE,
                GET_PED_AS_GROUP_MEMBER,
            ],
            Self::Spot => &[
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
            ],
            Self::Model => &[IS_MODEL_IN_CDIMAGE, IS_MODEL_A_PED],
            Self::Duty => &[
                IS_SCREEN_FADED_OUT,
                IS_PLAYER_SWITCH_IN_PROGRESS,
                IS_CUTSCENE_PLAYING,
                VI_GET_CLOCK_EPOCH_SECONDS,
                GET_INTERIOR_FROM_ENTITY,
                GET_ENTITY_MODEL,
            ],
            Self::PedPool => return Err(Unsupported::NotNative("v7 reads the ped pool")),
            Self::EntityTable => {
                return Err(Unsupported::NotNative("v7 reads the script entity table"));
            }
            Self::Objective => return Err(Unsupported::NotNative("v7 reads the objective text")),
            Self::TaskPin => {
                return Err(Unsupported::NotNative("v7 TASK_PIN is a platform helper"));
            }
        })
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
        audit(self, read.requires()?)
    }
}
