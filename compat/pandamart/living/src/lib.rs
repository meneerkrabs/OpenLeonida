//! Offline home living: the daily stamina gain and the pinned gym weight, the
//! protagonist's own wardrobe and each home's pets. No title calls, no console actions and
//! no persistence of its own: every game effect is an [`Intent`] for the host's single
//! script-tick owner, and save lines are handed to the host.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

pub mod fitness;
pub mod garments;
pub mod gym;
pub mod house;
pub mod native;
pub mod passive;
pub mod pets;
pub mod space;
pub mod species;
pub mod spots;
pub mod wardrobe;

pub use pandamart_homes::{Entity, Guid, Point};

/// Everything the core may ask of the host, in v7 call order. The host validates each one
/// again before applying it and reads its effect back.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// SET_CHAR_STAT (character hash, index, value).
    SetCharStat {
        character: u32,
        index: i32,
        value: i32,
    },
    /// STAT_ID_SET_INT of the saved stat.
    SetStat {
        id: [u64; 2],
        value: i32,
    },
    /// SET_ENTITY_COORDS_NO_OFFSET and SET_ENTITY_ROTATION (radians, order 2) of the weight.
    PutWeight {
        entity: Entity,
        at: Point,
        radians: Point,
    },
    /// SET_ENTITY_COLLISION.
    Collision {
        entity: Entity,
        on: bool,
    },
    /// The wardrobe chooser shown or gone.
    Chooser(bool),
    /// _INVENTORY_EQUIP_ITEM_WITH_GUID (inventory, GUID, on, reason 0).
    Equip {
        inventory: u32,
        guid: Guid,
    },
    /// Stream `item` onto the live protagonist from a copy of his outfit; story equipment and
    /// unknown items stay. With `refresh`, first take the other ordinary tops
    /// ([`wardrobe::other_tops`]) out of the copy, and fail unless `item` is in it and no
    /// other ordinary top is left. The host answers with [`wardrobe::Wardrobe::queued`].
    Dress {
        ped: Entity,
        body: u32,
        item: u32,
        refresh: bool,
    },
    /// VI_CREATE_OBJECT_ASYNC of the bird's side table (snapped to the floor).
    AskStand {
        home: u32,
        model: u64,
        at: Point,
        heading: f32,
    },
    DeleteStand {
        home: u32,
    },
    /// VI_CREATE_PED_FROM_MODEL_ASYNC under the core's request id. [x, y, z, degrees]; the
    /// task's own heading cell takes radians.
    AskPet {
        id: u32,
        model: u64,
        at: [f32; 4],
    },
    /// SET_ENTITY_HEADING.
    Heading(Entity, f32),
    /// SET_ENTITY_AS_MISSION_ENTITY.
    MissionEntity(Entity),
    /// SET_BLOCKING_OF_NON_TEMPORARY_EVENTS.
    BlockEvents(Entity),
    /// SET_PED_RELATIONSHIP_GROUP_HASH of this one animal.
    SetRelation(Entity, u32),
    /// SET_PED_COMBAT_ATTRIBUTES (always fight: off).
    NoFight(Entity),
    Invincible(Entity),
    Freeze(Entity),
    KeepTask(Entity),
    /// TASK_STAND_STILL for ever.
    StandStill(Entity),
    /// CLEAR_PED_TASKS_IMMEDIATELY.
    ClearTasks(Entity),
    /// DELETE_PED (after SET_ENTITY_AS_MISSION_ENTITY).
    DeletePet(Entity),
}

/// joaat of the lower-cased ASCII text.
pub use pandamart_homes::joaat;
