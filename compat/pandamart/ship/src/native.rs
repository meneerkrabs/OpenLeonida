//! Host-only contract. Hashes and handlers are metadata, never callable pointers.
// IDs: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use std::collections::BTreeMap;

/// Fourth argument of v7 crates/modsig/src/table.rs native(...), NOT its Addr key.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(u64)]
pub enum Call {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    IS_WAYPOINT_ACTIVE = 0x3954A11BDFD4E440,
    _GET_WAYPOINT_COORDS = 0x3C0878C4D64CF2F8,
    GET_WATER_HEIGHT = 0xD77EC09603574DC0,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    REQUEST_MODEL = 0x9DB903CF05D701C5,
    HAS_MODEL_LOADED = 0x622A2E49ED7C4747,
    VI_CREATE_VEHICLE_ASYNC = 0xE964952958DEF7B3,
    SET_ENTITY_VISIBLE = 0x37B27ED0E86B4B03,
    VI_CREATE_OBJECT_ASYNC = 0xB5D931480F975EE7,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    VI_CREATE_PED_FROM_MODEL_ASYNC = 0xC3A8018F37C83A00,
    ATTACH_ENTITY_TO_ENTITY = 0x54F86920946442C7,
    SET_VEHICLE_FORWARD_SPEED = 0x60ED09180606D50B,
    SET_BOAT_ANCHOR = 0xFA46D9A65154FBB0,
    SET_VEHICLE_MAX_SPEED = 0xD264EE6C33562751,
    SET_ENTITY_MAX_SPEED = 0x92685101D5F8B3BF,
    SET_BOAT_LOW_LOD_ANCHOR_DISTANCE = 0xAAF295601CD9EACD,
    IS_ENTITY_IN_WATER = 0x53BB98DC221A3EDA,
    REQUEST_COLLISION_AT_COORD = 0x9D5FCC36F5C8DF0E,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    CREATE_SCENARIO_POINT_HASH_ATTACHED_TO_ENTITY = 0x658BF9B286B54EC8,
    TASK_USE_SCENARIO_POINT = 0xB4957DE3332519CD,
    _DELETE_SCENARIO_POINT = 0xB0A5FD7C7E6B7201,
    CREATE_CAMERA = 0x15B993B9A8320786,
    SET_CAM_COORD = 0x611B6219061182BE,
    POINT_CAM_AT_COORD = 0xE3C5BF3D6B74C6CB,
    SET_CAM_FOV = 0x77262BD6D89991A6,
    SET_CAM_ACTIVE = 0x9EC7FF3778D6A435,
    RENDER_SCRIPT_CAMS = 0x1B6BD1B0CCD7EE98,
    ATTACH_CAM_TO_ENTITY = 0x904F5A6D023F2080,
    POINT_CAM_AT_ENTITY = 0xF8B2C59E03D79819,
    DESTROY_CAM = 0x2802AEBAB1981F49,
    _INITIATE_SCREEN_FADE_OUT = 0xF9D89F596FC8A650,
    IS_SCREEN_FADED_OUT = 0x20D007B80AB8D37F,
    _REVOKE_SCREEN_FADE_OUT = 0x4CEEDCC24AA10604,
    DELETE_VEHICLE = 0x73B58F071DF56F62,
    DELETE_OBJECT = 0x78DD3D9C6CE6EBD9,
    DELETE_PED = 0x066C9A3A33F10EBF,
    GET_FRAME_COUNT = 0x030EFF3E882056A7,
    GET_FRAME_TIME = 0xEB31C3C7A18DFDD6,
    GET_GAME_TIMER = 0x582C0998B0981713,
    GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD = 0x9CE61954D5D63565,
}

/// Entity IDs here are logical host IDs, not game handles. Four-coordinate
/// placements are [x, y, z, degrees]. These are requirements, not a call order.
#[derive(Debug, Clone, Copy)]
pub enum Effect {
    ReadPlayer,
    ReadWaypoint,
    Sound(super::Point),
    Place { entity: u32, at: [f32; 4] },
    SpawnVehicle([f32; 4]),
    SpawnHull([f32; 4]),
    SpawnCrew([f32; 4]),
    Attach { child: u32, parent: u32 },
    Steer { speed: f32, anchor: bool },
    Door { entity: u32, degrees: f32 },
    Teleport([f32; 4]),
    Animate { actor: u32, scenario: u64 },
    Camera { plate: Option<u32> },
    Fade(bool),
    Cleanup,
    FrameClock,
    GroundNormal([f32; 3]),
    AsyncTaskPin,
}

impl Effect {
    pub fn requires(self) -> &'static [Call] {
        use Call::*;
        match self {
            Self::ReadPlayer => &[PLAYER_PED_ID, GET_ENTITY_COORDS, GET_ENTITY_HEADING],
            Self::ReadWaypoint => &[IS_WAYPOINT_ACTIVE, _GET_WAYPOINT_COORDS],
            Self::Sound(..) => &[
                GET_WATER_HEIGHT,
                START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
                GET_SHAPE_TEST_RESULT,
            ],
            Self::Place { .. } => &[
                SET_ENTITY_COORDS_NO_OFFSET,
                SET_ENTITY_HEADING,
                SET_ENTITY_ROTATION,
            ],
            Self::SpawnVehicle(..) => &[
                REQUEST_MODEL,
                HAS_MODEL_LOADED,
                VI_CREATE_VEHICLE_ASYNC,
                SET_ENTITY_VISIBLE,
            ],
            Self::SpawnHull(..) => &[
                REQUEST_MODEL,
                HAS_MODEL_LOADED,
                VI_CREATE_OBJECT_ASYNC,
                FREEZE_ENTITY_POSITION,
            ],
            Self::SpawnCrew(..) => &[VI_CREATE_PED_FROM_MODEL_ASYNC],
            Self::Attach { .. } => &[ATTACH_ENTITY_TO_ENTITY],
            Self::Steer { .. } => &[
                SET_VEHICLE_FORWARD_SPEED,
                SET_BOAT_ANCHOR,
                SET_VEHICLE_MAX_SPEED,
                SET_ENTITY_MAX_SPEED,
                SET_BOAT_LOW_LOD_ANCHOR_DISTANCE,
                IS_ENTITY_IN_WATER,
            ],
            Self::Door { .. } => &[SET_ENTITY_ROTATION],
            Self::Teleport(..) => &[
                REQUEST_COLLISION_AT_COORD,
                SET_ENTITY_COORDS,
                SET_ENTITY_HEADING,
            ],
            Self::Animate { .. } => &[
                CREATE_SCENARIO_POINT_HASH_ATTACHED_TO_ENTITY,
                TASK_USE_SCENARIO_POINT,
                _DELETE_SCENARIO_POINT,
            ],
            Self::Camera { .. } => &[
                CREATE_CAMERA,
                SET_CAM_COORD,
                POINT_CAM_AT_COORD,
                SET_CAM_FOV,
                SET_CAM_ACTIVE,
                RENDER_SCRIPT_CAMS,
                ATTACH_CAM_TO_ENTITY,
                POINT_CAM_AT_ENTITY,
                DESTROY_CAM,
            ],
            Self::Fade(..) => &[
                _INITIATE_SCREEN_FADE_OUT,
                IS_SCREEN_FADED_OUT,
                _REVOKE_SCREEN_FADE_OUT,
            ],
            Self::Cleanup => &[DELETE_VEHICLE, DELETE_OBJECT, DELETE_PED],
            Self::FrameClock => &[GET_FRAME_COUNT, GET_FRAME_TIME, GET_GAME_TIMER],
            Self::GroundNormal(..) => &[GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD],
            Self::AsyncTaskPin => &[],
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Unsupported {
    BadTable,
    UnknownHash(u64),
    NoHandler(u64),
    TooWide(Call, usize),
    NotNative(&'static str),
    Disconnected,
}

pub trait NativeAdapter {
    type Reply;
    fn apply(&mut self, effect: Effect) -> Result<Self::Reply, Unsupported>;
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Binding<'a> {
    pub handler: u64,
    pub label: &'a str,
    pub verification: &'a str,
}

/// Read once for an offline audit. The TSV is not embedded in the library.
pub struct NativeTable<'a>(BTreeMap<u64, Binding<'a>>);

impl<'a> NativeTable<'a> {
    pub fn parse(tsv: &'a str) -> Result<Self, Unsupported> {
        use Unsupported::BadTable;
        let hex = |s: &str| {
            let digits = s.strip_prefix("0x").ok_or(BadTable)?;
            if !digits.bytes().all(|b| b.is_ascii_hexdigit()) {
                return Err(BadTable);
            }
            u64::from_str_radix(digits, 16).map_err(|_| BadTable)
        };
        let mut lines = tsv.lines();
        if lines.next() != Some("joaat-hash\tnaam\tps5_handler\tbron\tverificatie\topmerkingen") {
            return Err(BadTable);
        }
        let mut table = BTreeMap::new();
        for line in lines {
            let mut fields = line.split('\t');
            let [
                Some(id),
                Some(label),
                Some(raw),
                Some(_),
                Some(verification),
                Some(_),
                None,
            ] = std::array::from_fn(|_| fields.next())
            else {
                return Err(BadTable);
            };
            if id.len() != 18 {
                return Err(BadTable);
            }
            let hash = hex(id)?;
            let handler = if raw.is_empty() { 0 } else { hex(raw)? };
            if table
                .insert(
                    hash,
                    Binding {
                        handler,
                        label,
                        verification,
                    },
                )
                .is_some()
            {
                return Err(BadTable);
            }
        }
        Ok(Self(table))
    }

    pub fn lookup(&self, hash: u64) -> Result<Binding<'a>, Unsupported> {
        match self.0.get(&hash) {
            None => Err(Unsupported::UnknownHash(hash)),
            Some(b) if b.handler == 0 => Err(Unsupported::NoHandler(hash)),
            Some(b) => Ok(*b),
        }
    }
}

// sdk-integratie: PS5_OL_MAX_SLOTS counts packed input cells, not parameters.
const TRANSPORT_CELLS: usize = 16;

/// Diagnostic refusal only, even when every hash fits and has a handler.
impl NativeAdapter for NativeTable<'_> {
    type Reply = ();
    fn apply(&mut self, effect: Effect) -> Result<(), Unsupported> {
        use Call::*;
        if matches!(effect, Effect::AsyncTaskPin) {
            return Err(Unsupported::NotNative("v7 TASK_PIN is a platform helper"));
        }
        for &call in effect.requires() {
            self.lookup(call as u64)?;
            // Counts from v7 call sites, not proposed PS5 signatures.
            let cells = match call {
                VI_CREATE_VEHICLE_ASYNC | ATTACH_ENTITY_TO_ENTITY => 14,
                VI_CREATE_PED_FROM_MODEL_ASYNC | TASK_USE_SCENARIO_POINT => 13,
                VI_CREATE_OBJECT_ASYNC | CREATE_SCENARIO_POINT_HASH_ATTACHED_TO_ENTITY => 11,
                SET_ENTITY_COORDS => 9,
                _ => continue,
            };
            if cells > TRANSPORT_CELLS {
                return Err(Unsupported::TooWide(call, cells));
            }
        }
        Err(Unsupported::Disconnected)
    }
}
