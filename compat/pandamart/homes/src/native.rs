//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Intent;
pub use pandamart_ship::native::{NativeTable, Unsupported};

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its legacy Addr key.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    SET_ENTITY_VISIBLE = 0x37B27ED0E86B4B03,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    GET_INTERIOR_AT_COORDS = 0xA3B96F8F322C9361,
    GET_INTERIOR_FROM_ENTITY = 0xA89B909E4BE89767,
    PIN_INTERIOR_IN_MEMORY = 0x4097FE9742C2CC15,
    UNPIN_INTERIOR = 0x7EB09FAAF802E5F4,
    IS_INTERIOR_READY = 0x2BA240376BEA9F2D,
    REQUEST_COLLISION_AT_COORD = 0x9D5FCC36F5C8DF0E,
    NEW_LOAD_SCENE_START_SPHERE = 0x40D0E830AEC0755A,
    IS_LOAD_SCENE_LOADED = 0xA3F8F868F6F608E4,
    NEW_LOAD_SCENE_STOP = 0x63C1863CA574FEE6,
    _REQUEST_DOOR_FLAGS = 0x395269F19E3F424E,
    _SET_DOOR_OPEN_RATIO = 0xD86113579EC79365,
    CREATE_MODEL_HIDE = 0x04C3BBD9F967B74C,
    REMOVE_MODEL_HIDE = 0x8909DEC5C0C7567A,
    ACTIVATE_INTERIOR_ENTITY_SET = 0xEE3128C6E8B2F554,
    DEACTIVATE_INTERIOR_ENTITY_SET = 0xF85AE000CC47E5D3,
    VI_CREATE_OBJECT_ASYNC = 0xB5D931480F975EE7,
    PLACE_OBJECT_ON_GROUND_PROPERLY = 0x11DF055CA757AF15,
    DELETE_OBJECT = 0x78DD3D9C6CE6EBD9,
    DELETE_PED = 0x066C9A3A33F10EBF,
    SET_PED_AS_NO_LONGER_NEEDED = 0xC9AB631CDA6A22BD,
    SET_PED_RELATIONSHIP_GROUP_HASH = 0x7D62226D37F58B53,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x9268240B607556B2,
    _GET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x0FCD5772D974C514,
    CLEAR_PED_TASKS_IMMEDIATELY = 0x834CDF67555CB075,
    CLEAR_PED_TASKS = 0xE9500D321E10C3ED,
    SET_PED_KEEP_TASK = 0xF043FD1068E2C789,
    SET_PED_FLEE_ATTRIBUTES = 0x837128368F5D2EEC,
    SET_ENTITY_INVINCIBLE = 0x3BD903475A3C78C9,
    TASK_START_SCENARIO_IN_PLACE_HASH = 0xEDD6EAB0ADB4ABC9,
    TASK_START_SCENARIO_AT_POSITION = 0xCB50C32EB2E09E03,
    SET_PED_SHOULD_PLAY_NORMAL_SCENARIO_EXIT = 0xB0D524675C56D663,
    ADD_TO_CLOCK_TIME = 0x88FE2CC95483DAE3,
    SET_ENTITY_HEALTH = 0x742054EA53D89812,
    CLEAR_PED_BLOOD_DAMAGE = 0x5A5BA7E8701DD98A,
    CLEAR_PED_ENV_DIRT = 0x597BAD5A9A7A26AA,
    CLEAR_PED_WETNESS = 0x255BC181638DF889,
    _RESTORE_PED_STAMINA = 0x76405DE098A97F2F,
    SET_PED_SWEAT = 0xA69C82E0D84FBFA0,
    IS_MODEL_IN_CDIMAGE = 0x8E930071290C4928,
    _INITIATE_SCREEN_FADE_OUT = 0xF9D89F596FC8A650,
    _REVOKE_SCREEN_FADE_OUT = 0x4CEEDCC24AA10604,
    /// No PS5 handler. The host supplies the monotonic `Frame.ms` instead; nothing requires it.
    GET_GAME_TIMER = 0x582C0998B0981713,
}

// sdk-integratie: PS5_OL_MAX_SLOTS counts packed input cells, not parameters.
const TRANSPORT_CELLS: usize = 16;

/// Cells the v7 call sites pass, not proposed PS5 signatures (shopentry.rs:736, shoprooms.rs:5649).
fn cells(call: Call) -> usize {
    match call {
        Call::SET_ENTITY_COORDS => 9,
        Call::VI_CREATE_OBJECT_ASYNC => 11,
        Call::TASK_START_SCENARIO_AT_POSITION => 11,
        _ => 8,
    }
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent. These are requirements, not a
    /// call order.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::PinInterior(_) => &[PIN_INTERIOR_IN_MEMORY],
            Self::UnpinInterior(_) => &[UNPIN_INTERIOR],
            Self::Put(..) => &[
                REQUEST_COLLISION_AT_COORD,
                SET_ENTITY_COORDS,
                SET_ENTITY_HEADING,
            ],
            Self::LoadScene(..) => &[NEW_LOAD_SCENE_START_SPHERE],
            Self::Collision(_) => &[REQUEST_COLLISION_AT_COORD],
            Self::StopScene => &[NEW_LOAD_SCENE_STOP],
            Self::Freeze(..) => &[FREEZE_ENTITY_POSITION],
            Self::DoorFlags { .. } => &[_REQUEST_DOOR_FLAGS],
            Self::DoorRatio { .. } => &[_SET_DOOR_OPEN_RATIO],
            Self::AskProp { .. } => &[VI_CREATE_OBJECT_ASYNC],
            Self::PlaceProp { .. } => &[
                SET_ENTITY_COORDS_NO_OFFSET,
                SET_ENTITY_HEADING,
                SET_ENTITY_ROTATION,
                PLACE_OBJECT_ON_GROUND_PROPERLY,
                FREEZE_ENTITY_POSITION,
            ],
            Self::DeleteProp(_) => &[DELETE_OBJECT],
            Self::HideModel { .. } => &[CREATE_MODEL_HIDE],
            Self::UnhideModel { .. } => &[REMOVE_MODEL_HIDE],
            Self::Strip(..) => &[
                SET_ENTITY_VISIBLE,
                FREEZE_ENTITY_POSITION,
                SET_ENTITY_COORDS_NO_OFFSET,
            ],
            Self::Restore(..) => &[SET_ENTITY_COORDS_NO_OFFSET, SET_ENTITY_VISIBLE],
            Self::EntitySet { on: true, .. } => &[ACTIVATE_INTERIOR_ENTITY_SET],
            Self::EntitySet { on: false, .. } => &[DEACTIVATE_INTERIOR_ENTITY_SET],
            Self::AskStaff { .. } => &[TASK_START_SCENARIO_IN_PLACE_HASH],
            Self::StaffHeading(..) => &[SET_ENTITY_HEADING],
            Self::BlockEvents(..) => &[SET_BLOCKING_OF_NON_TEMPORARY_EVENTS],
            Self::KeepTask(_) => &[SET_PED_KEEP_TASK],
            Self::FleeAttributes(_) => &[SET_PED_FLEE_ATTRIBUTES],
            Self::Invincible(_) => &[SET_ENTITY_INVINCIBLE],
            Self::Scenario { .. } => &[TASK_START_SCENARIO_IN_PLACE_HASH],
            Self::NormalExit(_) => &[SET_PED_SHOULD_PLAY_NORMAL_SCENARIO_EXIT],
            Self::ClearTasks(..) => &[CLEAR_PED_TASKS, CLEAR_PED_TASKS_IMMEDIATELY],
            Self::MissionEntity(_) => &[SET_ENTITY_AS_MISSION_ENTITY],
            Self::DeleteStaff(_) | Self::DeleteAmbient(_) => &[
                SET_ENTITY_AS_MISSION_ENTITY,
                DELETE_PED,
                SET_PED_AS_NO_LONGER_NEEDED,
            ],
            Self::SetRelation(..) => &[SET_PED_RELATIONSHIP_GROUP_HASH],
            Self::AddClock(..) => &[ADD_TO_CLOCK_TIME],
            Self::Heal(_) | Self::Meal(_) => &[SET_ENTITY_HEALTH, ADD_TO_CLOCK_TIME],
            Self::CleanUp(_) => &[
                CLEAR_PED_BLOOD_DAMAGE,
                CLEAR_PED_ENV_DIRT,
                CLEAR_PED_WETNESS,
            ],
            Self::RestoreStamina(_) => &[_RESTORE_PED_STAMINA],
            Self::Sweat(..) => &[SET_PED_SWEAT],
            Self::Train => &[],
            Self::Lie { .. } => &[TASK_START_SCENARIO_AT_POSITION],
            Self::FadeOut => &[_INITIATE_SCREEN_FADE_OUT],
            Self::FadeRevoke => &[_REVOKE_SCREEN_FADE_OUT],
            Self::BedCamera { .. } | Self::Chooser(_) | Self::Offer(..) | Self::Status(_) => &[],
        }
    }
}

/// What the host reads to fill a `Sight` for the core.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Shell,
    Scene,
    Door,
    Pool,
    People,
    Life,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[
                GET_ENTITY_COORDS,
                GET_ENTITY_HEADING,
                GET_INTERIOR_FROM_ENTITY,
                DOES_ENTITY_EXIST,
            ],
            Self::Shell => &[
                GET_INTERIOR_AT_COORDS,
                GET_INTERIOR_FROM_ENTITY,
                IS_INTERIOR_READY,
            ],
            Self::Scene => &[IS_LOAD_SCENE_LOADED],
            Self::Door => &[_REQUEST_DOOR_FLAGS, _SET_DOOR_OPEN_RATIO],
            Self::Pool => &[DOES_ENTITY_EXIST, IS_MODEL_IN_CDIMAGE],
            Self::People => &[
                DOES_ENTITY_EXIST,
                GET_ENTITY_COORDS,
                SET_PED_RELATIONSHIP_GROUP_HASH,
                _GET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
                GET_GAME_TIMER,
            ],
            Self::Life => &[GET_GAME_TIMER],
        }
    }
}

pub trait NativeAdapter {
    /// Audit an intent against the table. A real provider would apply it through one script-tick
    /// owner with explicit read, write, verify and release capabilities; none is installed.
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
        audit(self, intent.requires())
    }
    fn read(&mut self, read: Read) -> Result<(), Unsupported> {
        audit(self, read.requires())
    }
}
