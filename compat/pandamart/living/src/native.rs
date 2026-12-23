//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Intent;
pub use pandamart_ship::native::{NativeTable, Unsupported};

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its legacy Addr key.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_ROTATION = 0x3CD34B701F635079,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_ENTITY_BONE_INDEX_BY_NAME = 0x3893EDB145357016,
    GET_WORLD_POSITION_OF_ENTITY_BONE = 0xCB97E35A7D305AF1,
    IS_ENTITY_ATTACHED = 0x40A63F48119529C5,
    GET_ENTITY_COLLISION_DISABLED = 0xF0BA562555D0522C,
    SET_ENTITY_COLLISION = 0xF6BAC47309907DF6,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    SET_ENTITY_INVINCIBLE = 0x3BD903475A3C78C9,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    GET_CHAR_STAT = 0x5BEA2E0B99571F5A,
    SET_CHAR_STAT = 0xC9441974E6FA0BD7,
    STAT_ID_GET_INT = 0x37FD10C1898043D5,
    STAT_ID_SET_INT = 0x6A19A1115B220A20,
    VI_GET_PLAYER_CHARACTER_HASH = 0x6BB683FC651CCE47,
    VI_GET_CLOCK_EPOCH_SECONDS = 0xED1BC94D87027417,
    _INVENTORY_GET_INVENTORY_ID_FROM_PED = 0x5C09919CEC2DCB5D,
    INVENTORY_GET_INVENTORY_ITEM = 0x3B546F7668FF1710,
    ITEMDATABASE_FILLOUT_ITEM_INFO = 0x4023EC4D016F5443,
    _INVENTORY_EQUIP_ITEM_WITH_GUID = 0x7AD89F2F8CBCEE1D,
    _GET_PERSCHAR_OUTFIT = 0x8213FCAC2369AA2B,
    _REMOVE_OUTFIT_COLLECTION_ITEM = 0x015459341C6A1F83,
    IS_META_PED_USING_COMPONENT = 0xB9548C32BD16DC09,
    _IS_PED_WEARING_ITEM_IN_CATEGORY = 0xEF6490AA6C162BBA,
    _GET_EQUIPPED_OUTFIT_FOR_PED = 0xC876053467457493,
    GET_PLAYER_INTERACTION_TARGET_ENTITY = 0x3CD0DB1EC11E0857,
    IS_PED_ON_FOOT = 0x4C80A64DFE011982,
    IS_PED_A_PLAYER = 0x73934974EDACB3CB,
    IS_PED_IN_COMBAT = 0x9959D871B7A60E03,
    GET_PED_RELATIONSHIP_GROUP_HASH = 0x9D26A0FB82422FB7,
    SET_PED_RELATIONSHIP_GROUP_HASH = 0x7D62226D37F58B53,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x9268240B607556B2,
    _GET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x0FCD5772D974C514,
    SET_PED_COMBAT_ATTRIBUTES = 0xF86A1FE660886B8C,
    SET_PED_KEEP_TASK = 0xF043FD1068E2C789,
    TASK_STAND_STILL = 0x126CE6A66E641EC1,
    CLEAR_PED_TASKS_IMMEDIATELY = 0x834CDF67555CB075,
    DELETE_PED = 0x066C9A3A33F10EBF,
    DELETE_OBJECT = 0x78DD3D9C6CE6EBD9,
    VI_CREATE_OBJECT_ASYNC = 0xB5D931480F975EE7,
    VI_CREATE_PED_FROM_MODEL_ASYNC = 0xC3A8018F37C83A00,
    GET_INTERIOR_AT_COORDS = 0xA3B96F8F322C9361,
    GET_INTERIOR_FROM_ENTITY = 0xA89B909E4BE89767,
    IS_INTERIOR_READY = 0x2BA240376BEA9F2D,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    GET_MODEL_DIMENSIONS = 0x2FAB58182347222A,
    PIN_CLOSEST_MAP_ENTITY = 0x75B661AD90CF97DA,
    IS_MAP_ENTITY_PINNED = 0x6AB078F6E00BBE28,
    _GET_PINNED_MAP_ENTITY = 0x447C2625B8CA1D5B,
    IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124,
    INVENTORY_GET_GUID_FROM_ITEMID = 0xE7A37576779202C1,
    _INVENTORY_GET_INVENTORY_ITEM_CHILD = 0xD4C7C4BB3265B7A0,
}

impl Call {
    pub const ALL: [Call; 58] = [
        Call::DOES_ENTITY_EXIST,
        Call::GET_ENTITY_COORDS,
        Call::GET_ENTITY_ROTATION,
        Call::GET_ENTITY_MODEL,
        Call::GET_ENTITY_BONE_INDEX_BY_NAME,
        Call::GET_WORLD_POSITION_OF_ENTITY_BONE,
        Call::IS_ENTITY_ATTACHED,
        Call::GET_ENTITY_COLLISION_DISABLED,
        Call::SET_ENTITY_COLLISION,
        Call::SET_ENTITY_COORDS_NO_OFFSET,
        Call::SET_ENTITY_ROTATION,
        Call::SET_ENTITY_HEADING,
        Call::SET_ENTITY_AS_MISSION_ENTITY,
        Call::SET_ENTITY_INVINCIBLE,
        Call::FREEZE_ENTITY_POSITION,
        Call::GET_CHAR_STAT,
        Call::SET_CHAR_STAT,
        Call::STAT_ID_GET_INT,
        Call::STAT_ID_SET_INT,
        Call::VI_GET_PLAYER_CHARACTER_HASH,
        Call::VI_GET_CLOCK_EPOCH_SECONDS,
        Call::_INVENTORY_GET_INVENTORY_ID_FROM_PED,
        Call::INVENTORY_GET_INVENTORY_ITEM,
        Call::ITEMDATABASE_FILLOUT_ITEM_INFO,
        Call::_INVENTORY_EQUIP_ITEM_WITH_GUID,
        Call::_GET_PERSCHAR_OUTFIT,
        Call::_REMOVE_OUTFIT_COLLECTION_ITEM,
        Call::IS_META_PED_USING_COMPONENT,
        Call::_IS_PED_WEARING_ITEM_IN_CATEGORY,
        Call::_GET_EQUIPPED_OUTFIT_FOR_PED,
        Call::GET_PLAYER_INTERACTION_TARGET_ENTITY,
        Call::IS_PED_ON_FOOT,
        Call::IS_PED_A_PLAYER,
        Call::IS_PED_IN_COMBAT,
        Call::GET_PED_RELATIONSHIP_GROUP_HASH,
        Call::SET_PED_RELATIONSHIP_GROUP_HASH,
        Call::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
        Call::_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
        Call::SET_PED_COMBAT_ATTRIBUTES,
        Call::SET_PED_KEEP_TASK,
        Call::TASK_STAND_STILL,
        Call::CLEAR_PED_TASKS_IMMEDIATELY,
        Call::DELETE_PED,
        Call::DELETE_OBJECT,
        Call::VI_CREATE_OBJECT_ASYNC,
        Call::VI_CREATE_PED_FROM_MODEL_ASYNC,
        Call::GET_INTERIOR_AT_COORDS,
        Call::GET_INTERIOR_FROM_ENTITY,
        Call::IS_INTERIOR_READY,
        Call::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
        Call::GET_SHAPE_TEST_RESULT,
        Call::GET_MODEL_DIMENSIONS,
        Call::PIN_CLOSEST_MAP_ENTITY,
        Call::IS_MAP_ENTITY_PINNED,
        Call::_GET_PINNED_MAP_ENTITY,
        Call::IS_PED_DEAD_OR_DYING,
        Call::INVENTORY_GET_GUID_FROM_ITEMID,
        Call::_INVENTORY_GET_INVENTORY_ITEM_CHILD,
    ];
}

// sdk-integratie: PS5_OL_MAX_SLOTS counts packed input cells, not parameters.
const TRANSPORT_CELLS: usize = 16;

/// Cells the v7 call sites pass, not proposed PS5 signatures.
fn cells(call: Call) -> usize {
    match call {
        Call::VI_CREATE_PED_FROM_MODEL_ASYNC => 13,
        Call::VI_CREATE_OBJECT_ASYNC => 11,
        _ => 8,
    }
}

/// v7 also calls ten raw title functions (ped resolve, outfit copy, fill and request) by
/// image offset. They are not natives: no table can supply them.
const LOOK_HELPERS: &str = "v7 outfit streaming uses raw title functions of its PC image";

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent. Requirements, not an order.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::SetCharStat { .. } => &[SET_CHAR_STAT],
            Self::SetStat { .. } => &[STAT_ID_SET_INT],
            Self::PutWeight { .. } => &[SET_ENTITY_COORDS_NO_OFFSET, SET_ENTITY_ROTATION],
            Self::Collision { .. } => &[SET_ENTITY_COLLISION],
            Self::Chooser(_) => &[],
            Self::Equip { .. } => &[_INVENTORY_EQUIP_ITEM_WITH_GUID],
            Self::Dress { .. } => &[
                _GET_PERSCHAR_OUTFIT,
                _REMOVE_OUTFIT_COLLECTION_ITEM,
                _GET_EQUIPPED_OUTFIT_FOR_PED,
            ],
            Self::AskStand { .. } => &[VI_CREATE_OBJECT_ASYNC],
            Self::DeleteStand { .. } => &[DELETE_OBJECT],
            Self::AskPet { .. } => &[VI_CREATE_PED_FROM_MODEL_ASYNC],
            Self::Heading(..) => &[SET_ENTITY_HEADING],
            Self::MissionEntity(_) => &[SET_ENTITY_AS_MISSION_ENTITY],
            Self::BlockEvents(_) => &[SET_BLOCKING_OF_NON_TEMPORARY_EVENTS],
            Self::SetRelation(..) => &[SET_PED_RELATIONSHIP_GROUP_HASH],
            Self::NoFight(_) => &[SET_PED_COMBAT_ATTRIBUTES],
            Self::Invincible(_) => &[SET_ENTITY_INVINCIBLE],
            Self::Freeze(_) => &[FREEZE_ENTITY_POSITION],
            Self::KeepTask(_) => &[SET_PED_KEEP_TASK],
            Self::StandStill(_) => &[TASK_STAND_STILL],
            Self::ClearTasks(_) => &[CLEAR_PED_TASKS_IMMEDIATELY],
            Self::DeletePet(_) => &[SET_ENTITY_AS_MISSION_ENTITY, DELETE_PED],
        }
    }
}

/// What the host reads to fill the core's sights.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Fitness,
    GymPin,
    Weight,
    Wardrobe,
    Pet,
    Placement,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Fitness => &[
                VI_GET_PLAYER_CHARACTER_HASH,
                VI_GET_CLOCK_EPOCH_SECONDS,
                GET_CHAR_STAT,
                STAT_ID_GET_INT,
            ],
            Self::GymPin => &[
                PIN_CLOSEST_MAP_ENTITY,
                IS_MAP_ENTITY_PINNED,
                _GET_PINNED_MAP_ENTITY,
                IS_PED_DEAD_OR_DYING,
            ],
            Self::Weight => &[
                DOES_ENTITY_EXIST,
                GET_ENTITY_MODEL,
                GET_ENTITY_COORDS,
                GET_ENTITY_ROTATION,
                GET_ENTITY_BONE_INDEX_BY_NAME,
                GET_WORLD_POSITION_OF_ENTITY_BONE,
                IS_ENTITY_ATTACHED,
                GET_ENTITY_COLLISION_DISABLED,
            ],
            Self::Wardrobe => &[
                VI_GET_PLAYER_CHARACTER_HASH,
                _INVENTORY_GET_INVENTORY_ID_FROM_PED,
                INVENTORY_GET_GUID_FROM_ITEMID,
                _INVENTORY_GET_INVENTORY_ITEM_CHILD,
                INVENTORY_GET_INVENTORY_ITEM,
                ITEMDATABASE_FILLOUT_ITEM_INFO,
                IS_META_PED_USING_COMPONENT,
                _IS_PED_WEARING_ITEM_IN_CATEGORY,
                GET_PLAYER_INTERACTION_TARGET_ENTITY,
                IS_PED_ON_FOOT,
            ],
            Self::Pet => &[
                DOES_ENTITY_EXIST,
                GET_ENTITY_MODEL,
                GET_ENTITY_COORDS,
                IS_PED_A_PLAYER,
                GET_PED_RELATIONSHIP_GROUP_HASH,
                _GET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
                GET_ENTITY_COLLISION_DISABLED,
                IS_PED_IN_COMBAT,
                GET_INTERIOR_FROM_ENTITY,
            ],
            Self::Placement => &[
                GET_INTERIOR_AT_COORDS,
                IS_INTERIOR_READY,
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
                GET_MODEL_DIMENSIONS,
            ],
        }
    }
}

pub trait NativeAdapter {
    /// Audit an intent against the table. A real provider would apply it through one
    /// script-tick owner with explicit read, write, verify and release capabilities; none is
    /// installed.
    fn apply(&mut self, intent: Intent) -> Result<(), Unsupported>;
    fn read(&mut self, read: Read) -> Result<(), Unsupported>;
}

fn audit(table: &NativeTable<'_>, calls: &[Call]) -> Result<(), Unsupported> {
    for &call in calls {
        table.lookup(call as u64)?;
        let width = cells(call);
        if width > TRANSPORT_CELLS {
            return Err(Unsupported::NotNative(
                "v7 call site wider than the 16-cell transport",
            ));
        }
    }
    Err(Unsupported::Disconnected)
}

/// Diagnostic refusal only, even when every hash fits and has a handler.
impl NativeAdapter for NativeTable<'_> {
    fn apply(&mut self, intent: Intent) -> Result<(), Unsupported> {
        if matches!(intent, Intent::Dress { .. }) {
            return Err(Unsupported::NotNative(LOOK_HELPERS));
        }
        audit(self, intent.requires())
    }
    fn read(&mut self, read: Read) -> Result<(), Unsupported> {
        audit(self, read.requires())
    }
}
