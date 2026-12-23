//! Offline home furniture: Pandakea's preview, buy on place, move, store and reset, saved
//! per home. No title calls, no console actions and no persistence of its own: every effect
//! is an [`Intent`] for the host's single script-tick owner, money goes through the
//! [`pandamart_wallet::Wallet`], and the save lines are the host's to write.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

pub mod departments;
pub mod editor;
pub mod layout;
pub mod native;
pub mod plan;
pub mod probe;
pub mod props;
pub mod scene;

pub use editor::{Furniture, Input, Island, Notice, ProductRequest, Request, Sight, View};
pub use layout::{Layout, Placement};
pub use pandamart_homes::{Entity, Point, Prop};
pub use scene::{BELVILLE, GYM_SITE, KEY, MANSION, base_kind, claims, fixture_pose, movable_extra};

/// Everything the world may ask of the host, in v7 call order. The host validates each one
/// again before applying it and reads its effect back.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// The editor takes or gives back the pad.
    Capture(bool),
    /// VI_CREATE_OBJECT_ASYNC under the core's request id; the host reports the outcome.
    AskProp {
        id: u32,
        prop: Prop,
    },
    DeleteProp(Entity),
    /// SET_ENTITY_COLLISION: off while previewed (flags 0, 1), on when confirmed (1, 1).
    PropCollision(Entity, bool),
    /// SET_ENTITY_COORDS_NO_OFFSET.
    MoveProp(Entity, Point),
    /// SET_ENTITY_ROTATION: tilt and heading in degrees, after SET_ENTITY_HEADING of the
    /// same heading where v7 calls both (a prop landing).
    TurnProp {
        entity: Entity,
        tilt: f32,
        heading: f32,
    },
    /// PLACE_OBJECT_ON_GROUND_PROPERLY.
    GroundProp(Entity),
    /// FREEZE_ENTITY_POSITION.
    FreezeProp(Entity),
    /// CREATE_MODEL_HIDE / REMOVE_MODEL_HIDE of a piece of fixed map decor.
    HideModel {
        at: Point,
        radius: f32,
        model: u64,
    },
    UnhideModel {
        at: Point,
        radius: f32,
        model: u64,
    },
    /// DRAW_LIGHT_WITH_RANGE over the selection, once a frame for the next 250 ms.
    Light {
        at: Point,
        color: [u8; 3],
    },
    /// v7's `LIGHT_UNTIL.store(0)`: stop drawing the highlight now, whether or not the
    /// 250 ms of the last `Light` have passed.
    LightOff,
}
