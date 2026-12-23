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
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    IS_ENTITY_IN_WATER = 0x53BB98DC221A3EDA,
    REQUEST_COLLISION_AT_COORD = 0x9D5FCC36F5C8DF0E,
    VI_CREATE_PED_FROM_MODEL_ASYNC = 0xC3A8018F37C83A00,
    VI_CREATE_OBJECT_ASYNC = 0xB5D931480F975EE7,
    DELETE_PED = 0x066C9A3A33F10EBF,
    ATTACH_ENTITY_TO_ENTITY = 0x54F86920946442C7,
    IS_ENTITY_ATTACHED = 0x40A63F48119529C5,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS = 0x9268240B607556B2,
    SET_PED_KEEP_TASK = 0xF043FD1068E2C789,
    SET_PED_FLEE_ATTRIBUTES = 0x837128368F5D2EEC,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    SET_ENTITY_INVINCIBLE = 0x3BD903475A3C78C9,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS = 0xEA19D1F9563AA0E3,
    GET_ENTITY_SPEED = 0x5ACC207E04945AEF,
    IS_ENTITY_A_MISSION_ENTITY = 0xB24B442EEC7E6F09,
    GET_ENTITY_POPULATION_TYPE = 0x492847A4521D779D,
    GET_WATER_HEIGHT = 0xD77EC09603574DC0,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    /// No PS5 handler. The host supplies the monotonic `Frame.ms` instead; nothing requires it.
    GET_GAME_TIMER = 0x582C0998B0981713,
}

// sdk-integratie: PS5_OL_MAX_SLOTS counts packed input cells, not parameters.
const TRANSPORT_CELLS: usize = 16;

/// Cells the v7 call sites pass, not proposed PS5 signatures (shopyacht.rs:1120 and shopentry.rs:736).
fn cells(call: Call) -> usize {
    match call {
        Call::ATTACH_ENTITY_TO_ENTITY => 14,
        Call::VI_CREATE_PED_FROM_MODEL_ASYNC => 13,
        Call::VI_CREATE_OBJECT_ASYNC | Call::SET_ENTITY_COORDS => 9,
        _ => 8,
    }
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent. These are requirements, not a call order.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::RequestCollision(_) => &[REQUEST_COLLISION_AT_COORD],
            Self::MissionEntity(_) => &[SET_ENTITY_AS_MISSION_ENTITY],
            Self::DeleteCrew { .. } => &[DELETE_PED],
            Self::AttachCrew { .. } => &[
                ATTACH_ENTITY_TO_ENTITY,
                SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
                SET_PED_KEEP_TASK,
                SET_PED_FLEE_ATTRIBUTES,
                SET_ENTITY_INVINCIBLE,
            ],
            Self::MakeCrew { .. } => &[VI_CREATE_PED_FROM_MODEL_ASYNC],
            // The rooms' maker owns the pin, the task lifetime and the late cleanup (slice 6a).
            Self::AskProp { .. } => &[VI_CREATE_OBJECT_ASYNC],
            Self::ReleaseProp { .. } | Self::Offer(_) | Self::Drink | Self::Notice(_) => &[],
            Self::AttachProp { .. } => &[FREEZE_ENTITY_POSITION, ATTACH_ENTITY_TO_ENTITY],
        }
    }
}

/// A move of an existing hull to a landing (shopwater.rs move_hull): collision, coordinates, rotation.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct MoveHull {
    pub hull: crate::Entity,
    pub at: crate::Point,
    pub yaw: f32,
}

impl MoveHull {
    pub fn requires(&self) -> &'static [Call] {
        use Call::*;
        &[
            REQUEST_COLLISION_AT_COORD,
            SET_ENTITY_COORDS,
            SET_ENTITY_ROTATION,
            GET_ENTITY_COORDS,
        ]
    }
}

/// What the host reads to fill a `Sight` or `Facts` for the core.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Hull,
    Driver,
    Delivery,
    Water,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[GET_ENTITY_COORDS, GET_ENTITY_HEADING],
            Self::Hull => &[DOES_ENTITY_EXIST, GET_ENTITY_COORDS, GET_ENTITY_HEADING],
            Self::Driver => &[GET_PED_IN_VEHICLE_SEAT],
            Self::Delivery => &[
                IS_ENTITY_A_MISSION_ENTITY,
                GET_ENTITY_POPULATION_TYPE,
                IS_ENTITY_IN_WATER,
                GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS,
                GET_PED_IN_VEHICLE_SEAT,
                IS_ENTITY_ATTACHED,
                GET_ENTITY_SPEED,
                GET_GAME_TIMER,
            ],
            Self::Water => &[
                GET_WATER_HEIGHT,
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
            ],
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
