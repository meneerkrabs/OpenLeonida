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
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    IS_PED_A_PLAYER = 0x73934974EDACB3CB,
    IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124,
    IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298,
    SET_WAYPOINT = 0x43D5F41AED047FF0,
    IS_WAYPOINT_ACTIVE = 0x3954A11BDFD4E440,
    _GET_WAYPOINT_COORDS = 0x3C0878C4D64CF2F8,
    CREATE_MODEL_HIDE = 0x04C3BBD9F967B74C,
    REMOVE_MODEL_HIDE = 0x8909DEC5C0C7567A,
    IS_MODEL_IN_CDIMAGE = 0x8E930071290C4928,
    IS_MODEL_A_PED = 0x292E82253C0F6216,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x9268240B607556B2,
    SET_PED_KEEP_TASK = 0xF043FD1068E2C789,
    SET_PED_RELATIONSHIP_GROUP_HASH = 0x7D62226D37F58B53,
    SET_ENTITY_INVINCIBLE = 0x3BD903475A3C78C9,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    REQUEST_COLLISION_AT_COORD = 0x9D5FCC36F5C8DF0E,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    SET_ENTITY_COLLISION = 0xF6BAC47309907DF6,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    SET_PED_DESIRED_HEADING = 0xD557018F55A58131,
    TASK_GO_STRAIGHT_TO_COORD = 0xB0E190742894A84B,
    TASK_TURN_PED_TO_FACE_COORD = 0xF53C7A8EE2256CF5,
    GET_ENTITY_BONE_INDEX_BY_NAME = 0x3893EDB145357016,
    GET_WORLD_POSITION_OF_ENTITY_BONE = 0xCB97E35A7D305AF1,
    DELETE_PED = 0x066C9A3A33F10EBF,
    DELETE_OBJECT = 0x78DD3D9C6CE6EBD9,
    VI_CREATE_OBJECT_ASYNC = 0xB5D931480F975EE7,
    VI_CREATE_PED_FROM_MODEL_ASYNC = 0xC3A8018F37C83A00,
    /// No PS5 handler (the frame dedupe of the carried bag is skipped without it).
    GET_FRAME_COUNT = 0x030EFF3E882056A7,
    /// No PS5 handler: the only required CORE gap. The gym and the circuits wait for ground.
    GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD = 0x9CE61954D5D63565,
    _INVENTORY_GET_INVENTORY_ID_FROM_PED = 0x5C09919CEC2DCB5D,
    _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID = 0x0368842118780FA2,
    INVENTORY_GET_INVENTORY_ITEM = 0x3B546F7668FF1710,
    ADD_REQUEST = 0xFE42D314AE5BFD32,
    MOVE_REQUEST = 0x6B17F62D4AAF7658,
    REMOVE_REQUEST = 0x57630A15EAAA0AC4,
    REQUEST_OUTCOME = 0xB16211843394CBCF,
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::HideModel { .. } => &[CREATE_MODEL_HIDE],
            Self::UnhideModel { .. } => &[REMOVE_MODEL_HIDE],
            Self::MissionEntity(_) => &[SET_ENTITY_AS_MISSION_ENTITY],
            Self::BlockEvents(_) => &[SET_BLOCKING_OF_NON_TEMPORARY_EVENTS],
            Self::KeepTask(_) => &[SET_PED_KEEP_TASK],
            Self::Invincible(_) => &[SET_ENTITY_INVINCIBLE],
            Self::Freeze(_, _) => &[FREEZE_ENTITY_POSITION],
            Self::Put(_, _) => &[REQUEST_COLLISION_AT_COORD, SET_ENTITY_COORDS_NO_OFFSET],
            Self::Heading(_, _) => &[SET_ENTITY_HEADING, SET_PED_DESIRED_HEADING],
            Self::Walk(_, _) => &[TASK_GO_STRAIGHT_TO_COORD],
            Self::Face(_, _, _) => &[TASK_TURN_PED_TO_FACE_COORD],
            Self::BagCollision(_, _) => &[SET_ENTITY_COLLISION],
            Self::CarryBag { .. } => &[SET_ENTITY_ROTATION, SET_ENTITY_COORDS_NO_OFFSET],
            Self::DeletePed(_) => &[DELETE_PED],
            Self::DeleteProp(_) => &[DELETE_OBJECT],
            Self::Relation(_, _) => &[SET_PED_RELATIONSHIP_GROUP_HASH],
            Self::Waypoint(_) => &[SET_WAYPOINT, IS_WAYPOINT_ACTIVE, _GET_WAYPOINT_COORDS],
            Self::RefreshMarkers | Self::Offer(_) | Self::Status(_) => &[],
        }
    }
}

/// What the host reads to fill a `Sight`, a `Peds`, a `PedMaker` or a `Bank`.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Peds,
    Models,
    Ground,
    Frames,
    Bones,
    Waypoint,
    Bank,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[PLAYER_PED_ID, GET_ENTITY_COORDS, IS_PED_IN_ANY_VEHICLE],
            Self::Peds => &[
                DOES_ENTITY_EXIST,
                GET_ENTITY_MODEL,
                IS_PED_A_PLAYER,
                IS_PED_DEAD_OR_DYING,
                VI_CREATE_PED_FROM_MODEL_ASYNC,
            ],
            Self::Models => &[IS_MODEL_IN_CDIMAGE, IS_MODEL_A_PED, VI_CREATE_OBJECT_ASYNC],
            Self::Ground => &[GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD],
            Self::Frames => &[GET_FRAME_COUNT],
            Self::Bones => &[
                GET_ENTITY_BONE_INDEX_BY_NAME,
                GET_WORLD_POSITION_OF_ENTITY_BONE,
            ],
            Self::Waypoint => &[IS_WAYPOINT_ACTIVE, _GET_WAYPOINT_COORDS],
            Self::Bank => &[
                _INVENTORY_GET_INVENTORY_ID_FROM_PED,
                _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID,
                INVENTORY_GET_INVENTORY_ITEM,
                ADD_REQUEST,
                MOVE_REQUEST,
                REMOVE_REQUEST,
                REQUEST_OUTCOME,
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
