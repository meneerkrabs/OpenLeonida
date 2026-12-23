//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Intent;
pub use pandamart_ship::native::{NativeTable, Unsupported};

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its legacy Addr key.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    SET_ENTITY_COLLISION = 0xF6BAC47309907DF6,
    DRAW_LIGHT_WITH_RANGE = 0xF206D80B2D261FB3,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    PLACE_OBJECT_ON_GROUND_PROPERLY = 0x11DF055CA757AF15,
    CREATE_MODEL_HIDE = 0x04C3BBD9F967B74C,
    REMOVE_MODEL_HIDE = 0x8909DEC5C0C7567A,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD = 0x9CE61954D5D63565,
    GET_FRAME_COUNT = 0x030EFF3E882056A7,
    GET_GAMEPLAY_CAM_ROT = 0xA7D6A859FDAD2D4A,
    VI_CREATE_OBJECT_ASYNC = 0xB5D931480F975EE7,
    DELETE_OBJECT = 0x78DD3D9C6CE6EBD9,
    IS_MODEL_IN_CDIMAGE = 0x8E930071290C4928,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
}

// sdk-integratie: PS5_OL_MAX_SLOTS counts packed input cells, not parameters.
const TRANSPORT_CELLS: usize = 16;

/// Cells the v7 call sites pass, not proposed PS5 signatures.
fn cells(call: Call) -> usize {
    match call {
        Call::VI_CREATE_OBJECT_ASYNC => 11,
        _ => 8,
    }
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent. Requirements, not an order.
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            // The pad is the host's own input layer.
            Self::Capture(_) => &[],
            Self::AskProp { .. } => &[VI_CREATE_OBJECT_ASYNC, IS_MODEL_IN_CDIMAGE],
            Self::DeleteProp(_) => &[DELETE_OBJECT],
            Self::PropCollision(..) => &[SET_ENTITY_COLLISION],
            Self::MoveProp(..) => &[SET_ENTITY_COORDS_NO_OFFSET],
            Self::TurnProp { .. } => &[SET_ENTITY_ROTATION],
            Self::GroundProp(_) => &[PLACE_OBJECT_ON_GROUND_PROPERLY],
            Self::FreezeProp(_) => &[FREEZE_ENTITY_POSITION],
            Self::HideModel { .. } => &[CREATE_MODEL_HIDE],
            Self::UnhideModel { .. } => &[REMOVE_MODEL_HIDE],
            // v7 also reads GET_FRAME_COUNT, which has no handler: the host draws once a frame
            // from its own counter.
            Self::Light { .. } => &[DRAW_LIGHT_WITH_RANGE],
            // The host's own drawing loop stops; v7 zeroes LIGHT_UNTIL.
            Self::LightOff => &[],
        }
    }
}

/// What the host reads to fill a `Sight` for the core.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    Camera,
    Pool,
    Probe,
    Ground,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[GET_ENTITY_COORDS],
            Self::Camera => &[GET_GAMEPLAY_CAM_ROT],
            Self::Pool => &[DOES_ENTITY_EXIST, GET_ENTITY_MODEL],
            Self::Probe => &[
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
            ],
            Self::Ground => &[GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD],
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
        if cells(call) > TRANSPORT_CELLS {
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
