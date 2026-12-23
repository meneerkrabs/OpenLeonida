//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Intent, Make};
pub use pandamart_ship::native::{NativeTable, Unsupported};

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its legacy Addr key.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    _GET_DEFAULT_ITEM_SLOT_INFO = 0xA827E8BD9BAD4E2C,
    INVENTORY_GET_GUID_FROM_ITEMID = 0xE7A37576779202C1,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    REQUEST_MODEL = 0x9DB903CF05D701C5,
    SET_MODEL_AS_NO_LONGER_NEEDED = 0xD742B065B5269106,
    VI_CREATE_VEHICLE_ASYNC = 0xE964952958DEF7B3,
    VI_CREATE_PED_FROM_MODEL_ASYNC = 0xC3A8018F37C83A00,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    SET_VEHICLE_ON_GROUND_PROPERLY = 0xFE1F80AD8D9CCCDA,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    SET_VEHICLE_ENGINE_ON = 0x3465D18749B305EB,
    SET_PED_INTO_VEHICLE = 0x61E3F9C208A4F29D,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x9268240B607556B2,
    SET_PED_RELATIONSHIP_GROUP_HASH = 0x7D62226D37F58B53,
    SET_VEHICLE_STRONG = 0x36077FC254CEAAEA,
    SET_VEHICLE_TYRES_CAN_BURST = 0xCAEF901A142F5B16,
    SET_ENTITY_INVINCIBLE = 0x3BD903475A3C78C9,
    STOP_BRINGING_VEHICLE_TO_HALT = 0x0225E7D183F9CCF4,
    SET_VEHICLE_HANDBRAKE = 0x3B1668EF6E41AE51,
    TASK_VEHICLE_DRIVE_TO_COORD = 0x9A6288581D5D55D0,
    CLEAR_PED_TASKS = 0xE9500D321E10C3ED,
    BRING_VEHICLE_TO_HALT = 0x61CD95DFD9F4170F,
    SET_VEHICLE_FORWARD_SPEED = 0x60ED09180606D50B,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    TASK_LEAVE_ANY_VEHICLE = 0xC090DDB8AFB2AB20,
    SET_PED_AS_NO_LONGER_NEEDED = 0xC9AB631CDA6A22BD,
    SET_VEHICLE_AS_NO_LONGER_NEEDED = 0xBE729DC69D64058B,
    DELETE_PED = 0x066C9A3A33F10EBF,
    DELETE_VEHICLE = 0x73B58F071DF56F62,
    REQUEST_COLLISION_AT_COORD = 0x9D5FCC36F5C8DF0E,
    SET_FOCUS_POS_AND_VEL = 0x99BABF1DDA091077,
    CLEAR_FOCUS = 0x1B6C104179335083,
    SET_ENTITY_HEALTH = 0x742054EA53D89812,
    SET_PED_FLEE_ATTRIBUTES = 0x837128368F5D2EEC,
    SET_PED_COMBAT_ATTRIBUTES = 0xF86A1FE660886B8C,
    SET_PED_COMBAT_ABILITY = 0xC94D0257389DD3F2,
    _SET_PED_ACCURACY_PROFILE = 0x9B68CBAF97FBC591,
    SET_PED_ACCURACY = 0xE2B62149851047A3,
    _0xD4074D363491668F = 0xD4074D363491668F,
    _GIVE_WEAPON_COLLECTION_TO_PED = 0x338DA2FB7665FB50,
    _GET_PED_CURRENT_HELD_WEAPON = 0xA8FED2547BDA3A0F,
    GET_BEST_PED_WEAPON = 0x7477751D7B7C1671,
    SET_CURRENT_PED_WEAPON = 0xAB6883F352096D4D,
    IS_PED_IN_COMBAT = 0x9959D871B7A60E03,
    TASK_COMBAT_PED = 0xF8453B7B0E991B7B,
    /// v7 gymmotion `BONE_INDEX` and `BONE_POSITION`: the medics' head sight lines.
    GET_ENTITY_BONE_INDEX_BY_NAME = 0x3893EDB145357016,
    GET_WORLD_POSITION_OF_ENTITY_BONE = 0xCB97E35A7D305AF1,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_HEALTH = 0x158C3F087DC97878,
    GET_ENTITY_MAX_HEALTH = 0x92E8F3C3EA28A89F,
    IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124,
    GET_INTERIOR_FROM_ENTITY = 0xA89B909E4BE89767,
    IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298,
    VI_GET_PLAYER_CHARACTER_HASH = 0x6BB683FC651CCE47,
    _INVENTORY_GET_INVENTORY_ID_FROM_PED = 0x5C09919CEC2DCB5D,
    IS_WAYPOINT_ACTIVE = 0x3954A11BDFD4E440,
    _GET_WAYPOINT_COORDS = 0x3C0878C4D64CF2F8,
    GET_CLOSEST_VEHICLE_NODE_WITH_HEADING = 0x34DBCCABDC3002B3,
    GET_SAFE_COORD_FOR_PED = 0x75BE663549E37178,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD = 0x9CE61954D5D63565,
    GET_WATER_HEIGHT = 0xD77EC09603574DC0,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_ENTITY_SPEED = 0x5ACC207E04945AEF,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    IS_ENTITY_IN_WATER = 0x53BB98DC221A3EDA,
    IS_ENTITY_IN_AIR = 0xB68DFF497791C813,
    GET_ENTITY_FORWARD_VECTOR = 0xA44F6468DBED263F,
    IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS = 0xA6F8F9EADD35F464,
    GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS = 0xEA19D1F9563AA0E3,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    IS_VEHICLE_SEAT_FREE = 0x355B131B1FAD3E4E,
    IS_PED_IN_VEHICLE = 0xD86446245C11B5F8,
    HAS_MODEL_LOADED = 0x622A2E49ED7C4747,
    IS_MODEL_IN_CDIMAGE = 0x8E930071290C4928,
    IS_MODEL_A_PED = 0x292E82253C0F6216,
    GET_MODEL_DIMENSIONS = 0x2FAB58182347222A,
    IS_PED_A_PLAYER = 0x73934974EDACB3CB,
    IS_WEAPON_VALID = 0xA30CCB4C6C838EE9,
    HAS_PED_GOT_WEAPON = 0x770BD74372134FD0,
    IS_PED_CARRYING_WEAPON = 0x2BD74AAD0D65E791,
    GET_PED_AMMO_TYPE_FROM_WEAPON = 0xCD94608B80152C74,
    GET_PED_AMMO_BY_TYPE = 0xAA86B93EC62DDFCE,
    GET_MAX_AMMO = 0x85DF36CC23E9EDD3,
    SET_PED_AMMO_BY_TYPE = 0xEE189281A02E1E0F,
    VI_GIVE_ITEM_TO_PED_ASYNC = 0xF6B90B9A3B4F8493,
    INVENTORY_GET_INVENTORY_ITEM = 0x3B546F7668FF1710,
    ITEMDATABASE_FILLOUT_ITEM_INFO = 0x4023EC4D016F5443,
    ADD_REQUEST = 0xFE42D314AE5BFD32,
    REQUEST_OUTCOME = 0xB16211843394CBCF,
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Request(_) => &[REQUEST_MODEL],
            Self::Release(_) => &[SET_MODEL_AS_NO_LONGER_NEEDED],
            Self::Spawn {
                make: Make::Vehicle,
                ..
            } => &[VI_CREATE_VEHICLE_ASYNC],
            Self::Spawn { .. } => &[VI_CREATE_PED_FROM_MODEL_ASYNC],
            Self::Mission(_) => &[SET_ENTITY_AS_MISSION_ENTITY],
            Self::OnGround(_) => &[SET_VEHICLE_ON_GROUND_PROPERLY],
            Self::Freeze(..) => &[FREEZE_ENTITY_POSITION],
            Self::Engine(..) => &[SET_VEHICLE_ENGINE_ON],
            Self::Seat { .. } => &[SET_PED_INTO_VEHICLE],
            Self::BlockEvents(..) => &[SET_BLOCKING_OF_NON_TEMPORARY_EVENTS],
            Self::Ally(_) => &[SET_PED_RELATIONSHIP_GROUP_HASH],
            Self::Reinforce(..) => &[
                SET_VEHICLE_STRONG,
                SET_VEHICLE_TYRES_CAN_BURST,
                SET_ENTITY_INVINCIBLE,
            ],
            Self::Protect(..) => &[SET_ENTITY_INVINCIBLE],
            Self::Drive { .. } => &[
                STOP_BRINGING_VEHICLE_TO_HALT,
                SET_VEHICLE_HANDBRAKE,
                SET_VEHICLE_ENGINE_ON,
                TASK_VEHICLE_DRIVE_TO_COORD,
            ],
            Self::Halt { .. } => &[CLEAR_PED_TASKS, BRING_VEHICLE_TO_HALT],
            Self::Handbrake(..) => &[SET_VEHICLE_HANDBRAKE],
            Self::Unstick(_) => &[
                STOP_BRINGING_VEHICLE_TO_HALT,
                SET_VEHICLE_HANDBRAKE,
                SET_VEHICLE_ENGINE_ON,
            ],
            Self::ForwardSpeed(..) => &[SET_VEHICLE_FORWARD_SPEED],
            Self::Place { .. } => &[SET_ENTITY_COORDS_NO_OFFSET, SET_ENTITY_ROTATION],
            Self::LeaveVehicle(_) => &[TASK_LEAVE_ANY_VEHICLE],
            Self::NoLongerNeeded(_) => {
                &[SET_PED_AS_NO_LONGER_NEEDED, SET_VEHICLE_AS_NO_LONGER_NEEDED]
            }
            Self::Delete(_) => &[DELETE_PED, DELETE_VEHICLE],
            Self::RequestCollision(_) => &[REQUEST_COLLISION_AT_COORD],
            Self::Focus(_) => &[SET_FOCUS_POS_AND_VEL],
            Self::ClearFocus => &[CLEAR_FOCUS],
            Self::SetHealth(..) => &[SET_ENTITY_HEALTH],
            Self::EquipMedic(_) => &[
                SET_ENTITY_INVINCIBLE,
                SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
                SET_PED_FLEE_ATTRIBUTES,
                SET_PED_COMBAT_ATTRIBUTES,
                SET_PED_COMBAT_ABILITY,
                _SET_PED_ACCURACY_PROFILE,
                SET_PED_ACCURACY,
                _0xD4074D363491668F,
                _GIVE_WEAPON_COLLECTION_TO_PED,
                SET_PED_RELATIONSHIP_GROUP_HASH,
                GET_BEST_PED_WEAPON,
            ],
            Self::CheckWeapon(_) => &[
                _GET_PED_CURRENT_HELD_WEAPON,
                GET_BEST_PED_WEAPON,
                SET_CURRENT_PED_WEAPON,
            ],
            Self::Cover { .. } => &[IS_PED_IN_COMBAT, TASK_COMBAT_PED],
            Self::RemoveMedic(_) => &[SET_ENTITY_INVINCIBLE, DELETE_PED],
            Self::HomeHandoff { .. } => &[
                REQUEST_COLLISION_AT_COORD,
                SET_ENTITY_COORDS,
                SET_ENTITY_HEADING,
            ],
            // Deliveries go through `Loadout`, audited as `Read::Weapons` and `Read::Closet`.
            Self::Dealer(_) | Self::Prompt(..) | Self::Status(_) => &[],
        }
    }
}

/// What the host reads for a `Sight`, `World` and `Loadout`.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Waypoint,
    Road,
    Scene,
    /// `World::ground`: landing pads, the home handoff and lane recovery need it.
    Ground,
    Entity,
    Model,
    /// The rescue scan (`World::person`, `in_combat`, `is_player`, `dead_or_dying`, `mod_actor`,
    /// `head`, `ray`): the pool, combat, the head bones and the sight lines.
    Attackers,
    Weapons,
    Closet,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[
                PLAYER_PED_ID,
                GET_ENTITY_COORDS,
                GET_ENTITY_HEALTH,
                GET_ENTITY_MAX_HEALTH,
                IS_PED_DEAD_OR_DYING,
                GET_INTERIOR_FROM_ENTITY,
                IS_PED_IN_ANY_VEHICLE,
                VI_GET_PLAYER_CHARACTER_HASH,
                _INVENTORY_GET_INVENTORY_ID_FROM_PED,
            ],
            Self::Waypoint => &[IS_WAYPOINT_ACTIVE, _GET_WAYPOINT_COORDS],
            Self::Road => &[
                GET_CLOSEST_VEHICLE_NODE_WITH_HEADING,
                GET_SAFE_COORD_FOR_PED,
            ],
            Self::Scene => &[
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
                GET_WATER_HEIGHT,
            ],
            Self::Ground => &[GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD],
            Self::Entity => &[
                DOES_ENTITY_EXIST,
                GET_ENTITY_MODEL,
                GET_ENTITY_COORDS,
                GET_ENTITY_SPEED,
                GET_ENTITY_HEADING,
                IS_ENTITY_IN_WATER,
                IS_ENTITY_IN_AIR,
                GET_ENTITY_FORWARD_VECTOR,
                IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS,
                GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS,
                GET_PED_IN_VEHICLE_SEAT,
                IS_VEHICLE_SEAT_FREE,
                IS_PED_IN_VEHICLE,
            ],
            Self::Model => &[
                HAS_MODEL_LOADED,
                IS_MODEL_IN_CDIMAGE,
                IS_MODEL_A_PED,
                GET_MODEL_DIMENSIONS,
            ],
            Self::Attackers => &[
                GET_ENTITY_MODEL,
                GET_ENTITY_COORDS,
                IS_PED_IN_COMBAT,
                IS_PED_A_PLAYER,
                IS_PED_DEAD_OR_DYING,
                GET_ENTITY_BONE_INDEX_BY_NAME,
                GET_WORLD_POSITION_OF_ENTITY_BONE,
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
            ],
            Self::Weapons => &[
                IS_WEAPON_VALID,
                HAS_PED_GOT_WEAPON,
                IS_PED_CARRYING_WEAPON,
                GET_PED_AMMO_TYPE_FROM_WEAPON,
                GET_PED_AMMO_BY_TYPE,
                GET_MAX_AMMO,
                SET_PED_AMMO_BY_TYPE,
                VI_GIVE_ITEM_TO_PED_ASYNC,
            ],
            Self::Closet => &[
                INVENTORY_GET_INVENTORY_ITEM,
                ITEMDATABASE_FILLOUT_ITEM_INFO,
                ADD_REQUEST,
                REQUEST_OUTCOME,
                INVENTORY_GET_GUID_FROM_ITEMID,
                _GET_DEFAULT_ITEM_SLOT_INFO,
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
