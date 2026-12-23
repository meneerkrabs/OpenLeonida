//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Intent;
pub use pandamart_ship::native::{NativeTable, Unsupported};

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its legacy Addr key.
/// The names are v7 aliases; the table's label for a hash can differ (`IS_PLANE`).
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_ENTITY_SPEED = 0x5ACC207E04945AEF,
    GET_INTERIOR_FROM_ENTITY = 0xA89B909E4BE89767,
    IS_ENTITY_A_MISSION_ENTITY = 0xB24B442EEC7E6F09,
    IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    IS_PED_IN_VEHICLE = 0xD86446245C11B5F8,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    IS_PED_ON_FOOT = 0x4C80A64DFE011982,
    IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124,
    IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2,
    IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0,
    IS_VEHICLE_SEAT_FREE = 0x355B131B1FAD3E4E,
    GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS = 0xEA19D1F9563AA0E3,
    IS_THIS_MODEL_A_BOAT = 0xA48BC4EA86630383,
    IS_HELI = 0x6241EB3F464A92E9,
    IS_PLANE = 0xB9874E62FB539C94,
    IS_MODEL_IN_CDIMAGE = 0x8E930071290C4928,
    GET_MODEL_DIMENSIONS = 0x2FAB58182347222A,
    REQUEST_MODEL = 0x9DB903CF05D701C5,
    HAS_MODEL_LOADED = 0x622A2E49ED7C4747,
    SET_MODEL_AS_NO_LONGER_NEEDED = 0xD742B065B5269106,
    VI_CREATE_VEHICLE_ASYNC = 0xE964952958DEF7B3,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    SET_VEHICLE_ON_GROUND_PROPERLY = 0xFE1F80AD8D9CCCDA,
    SET_VEHICLE_ENGINE_ON = 0x3465D18749B305EB,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    SET_ENTITY_INVINCIBLE = 0x3BD903475A3C78C9,
    SET_VEHICLE_AS_NO_LONGER_NEEDED = 0xBE729DC69D64058B,
    DELETE_VEHICLE = 0x73B58F071DF56F62,
    TASK_LEAVE_ANY_VEHICLE = 0xC090DDB8AFB2AB20,
    CLEAR_PED_TASKS_IMMEDIATELY = 0x834CDF67555CB075,
    SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME = 0xC729E2B501205689,
    _GET_MOD_ITEMS_ON_VEHICLE = 0xA94B764BC661FD57,
    _ADD_MOD_ITEM_TO_VEHICLE = 0xF8D9720AB9633C40,
    _REMOVE_MOD_ITEM_FROM_VEHICLE = 0xBAF45734DD937C4E,
    _GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE = 0x5F92584040AFFA8B,
    GET_VEHICLE_DIRT_LEVEL = 0x08DEC77710F86AAA,
    SET_VEHICLE_DIRT_LEVEL = 0x116EA2F58A73CB9F,
    _GET_MUD_LEVEL = 0x0A701377E82B5CF3,
    _SET_MUD_LEVEL_FOR_VEHICLE = 0x9B34CD75B2EA1B68,
    _GET_INTERIOR_DIRT_LEVEL = 0x5F025CB9FDEB6D7D,
    _SET_INTERIOR_DIRT_LEVEL = 0x5575CDEB38C8B5A0,
    _SET_PETROL_LEVEL_FRACTION = 0x27AF2B2CB362AC7B,
    PETROL = 0x9D3825FF88C2ACF0,
    _GET_LIGHTS_STATE = 0x67AB7A0838693A63,
    _SET_LIGHTS_STATE = 0x322DBCF7D628E999,
    _GET_VEHICLE_WINDOW_TINT = 0x7B4F18B61EF608EC,
    GET_VEHICLE_PLATE_TYPE = 0x326D86CE4371B078,
    IS_VEHICLE_EXTRA_TURNED_ON = 0xDAE82BAE3137EEBD,
    IS_VEHICLE_A_CONVERTIBLE = 0x4393C2F18484220C,
    GET_CONVERTIBLE_ROOF_STATE = 0xB0FD0B996326BA85,
    GET_VEHICLE_BODY_HEALTH = 0x81CC3E91BDEEC47A,
    IS_VEHICLE_TYRE_BURST = 0x0522993D57192214,
    GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD = 0x9CE61954D5D63565,
    GET_WATER_HEIGHT = 0xD77EC09603574DC0,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    AIRPORT_AREA = 0xC5A271146D698CDF,
    AIRPORT_DISPATCH = 0xEBE3619BEB718537,
    CLEAR_PLAYER_WANTED_LEVEL = 0x6D738559B1B46693,
}

// sdk-integratie: PS5_OL_MAX_SLOTS counts packed input cells, not parameters.
const TRANSPORT_CELLS: usize = 16;

/// Cells the v7 call sites pass, not proposed PS5 signatures.
fn cells(call: Call) -> usize {
    match call {
        Call::VI_CREATE_VEHICLE_ASYNC => 14,
        Call::SET_ENTITY_COORDS => 9,
        _ => 8,
    }
}

/// What the host reads to fill an observation.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Read {
    Player,
    /// The vehicle under Hold Y.
    Seat,
    Look,
    Bystanders,
    Field,
    Apron,
    Police,
}

impl Read {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::Player => &[PLAYER_PED_ID, GET_ENTITY_COORDS, GET_ENTITY_HEADING],
            Self::Seat => &[
                IS_PED_IN_ANY_VEHICLE,
                GET_VEHICLE_PED_IS_USING,
                IS_PED_IN_VEHICLE,
                GET_PED_IN_VEHICLE_SEAT,
                GET_ENTITY_SPEED,
                GET_ENTITY_COORDS,
                GET_ENTITY_MODEL,
                IS_THIS_MODEL_A_BOAT,
                IS_HELI,
                IS_PLANE,
            ],
            Self::Look => &[
                _GET_MOD_ITEMS_ON_VEHICLE,
                _GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE,
                GET_VEHICLE_DIRT_LEVEL,
                _GET_MUD_LEVEL,
                _GET_INTERIOR_DIRT_LEVEL,
                PETROL,
                _GET_LIGHTS_STATE,
                _GET_VEHICLE_WINDOW_TINT,
                GET_VEHICLE_PLATE_TYPE,
                IS_VEHICLE_EXTRA_TURNED_ON,
                IS_VEHICLE_A_CONVERTIBLE,
                GET_CONVERTIBLE_ROOF_STATE,
                GET_VEHICLE_BODY_HEALTH,
                IS_VEHICLE_TYRE_BURST,
            ],
            Self::Bystanders => &[
                GET_ENTITY_COORDS,
                IS_ENTITY_A_MISSION_ENTITY,
                GET_PED_IN_VEHICLE_SEAT,
            ],
            Self::Field => &[
                IS_CUTSCENE_PLAYING,
                IS_PLAYER_SWITCH_IN_PROGRESS,
                IS_PED_DEAD_OR_DYING,
                IS_PED_ON_FOOT,
                GET_INTERIOR_FROM_ENTITY,
                DOES_ENTITY_EXIST,
                GET_ENTITY_MODEL,
                IS_MODEL_IN_CDIMAGE,
                HAS_MODEL_LOADED,
                GET_MODEL_DIMENSIONS,
                GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS,
                IS_VEHICLE_SEAT_FREE,
            ],
            Self::Apron => &[
                GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD,
                GET_WATER_HEIGHT,
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
            ],
            Self::Police => &[AIRPORT_AREA, AIRPORT_DISPATCH],
        }
    }
}

impl Intent {
    /// The v7 IDs a host needs before it may apply this intent. Requirements, not a call order.
    /// `Err` names a v7 effect that has no native at all.
    pub fn requires(self) -> Result<&'static [Call], &'static str> {
        use Call::*;
        Ok(match self {
            Self::Notice(_) | Self::Persist | Self::MarkCollection { .. } => &[],
            Self::Plate(..) => return Err("v7 plate_put calls private title functions"),
            Self::Seed(..) => return Err("v7 writes the vehicle's +0xf8 word directly"),
            Self::LeaveVehicle(_) => &[TASK_LEAVE_ANY_VEHICLE, GET_PED_IN_VEHICLE_SEAT],
            Self::PutPlayer(_) => &[CLEAR_PED_TASKS_IMMEDIATELY, SET_ENTITY_COORDS],
            Self::ClearBay { .. } => &[SET_ENTITY_AS_MISSION_ENTITY, DELETE_VEHICLE],
            Self::Settle { .. } => &[
                SET_ENTITY_AS_MISSION_ENTITY,
                SET_ENTITY_COORDS_NO_OFFSET,
                SET_ENTITY_ROTATION,
                SET_VEHICLE_ON_GROUND_PROPERLY,
                FREEZE_ENTITY_POSITION,
                SET_VEHICLE_ENGINE_ON,
            ],
            Self::Invincible(..) => &[SET_ENTITY_INVINCIBLE],
            Self::Freeze(..) => &[FREEZE_ENTITY_POSITION],
            Self::Release(_) => &[SET_VEHICLE_AS_NO_LONGER_NEEDED],
            Self::Delete(_) => &[SET_ENTITY_AS_MISSION_ENTITY, DELETE_VEHICLE],
            Self::SuppressParked => &[SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME],
            Self::RequestModel(_) => &[REQUEST_MODEL],
            Self::ReleaseModel(_) => &[SET_MODEL_AS_NO_LONGER_NEEDED],
            Self::Spawn { .. } => &[VI_CREATE_VEHICLE_ASYNC],
            Self::AddItem(..) => &[_ADD_MOD_ITEM_TO_VEHICLE],
            Self::RemoveItem(..) => &[_REMOVE_MOD_ITEM_FROM_VEHICLE],
            Self::Mud(..) => &[_SET_MUD_LEVEL_FOR_VEHICLE],
            Self::InteriorDirt(..) => &[_SET_INTERIOR_DIRT_LEVEL],
            Self::Dirt(..) => &[SET_VEHICLE_DIRT_LEVEL],
            Self::Fuel(..) => &[_SET_PETROL_LEVEL_FRACTION],
            Self::Light { .. } => &[_SET_LIGHTS_STATE],
            Self::PlaceAircraft(_) => &[
                SET_ENTITY_AS_MISSION_ENTITY,
                SET_ENTITY_ROTATION,
                SET_VEHICLE_ON_GROUND_PROPERLY,
            ],
            Self::CheckTracker(_) => &[
                _GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE,
                _REMOVE_MOD_ITEM_FROM_VEHICLE,
            ],
            Self::ClearWarning => &[CLEAR_PLAYER_WANTED_LEVEL],
        })
    }
}

pub trait NativeAdapter {
    /// Audit against the table. No provider that dispatches is installed.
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
        audit(self, intent.requires().map_err(Unsupported::NotNative)?)
    }
    fn read(&mut self, read: Read) -> Result<(), Unsupported> {
        audit(self, read.requires())
    }
}
