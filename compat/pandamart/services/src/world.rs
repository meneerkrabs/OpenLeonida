//! Host readings. Adapter traits only: nothing here can change the game.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Entity, Point};

/// One tick's readings of the player. The host fills it; the core never asks the title.
#[derive(Clone, Copy, Debug)]
pub struct Sight {
    pub frame: crate::Frame,
    pub pos: Point,
    /// Indoors, in a mod-made room or aboard the cruise ship.
    pub interior: bool,
    pub in_any_vehicle: bool,
    pub dead: bool,
    pub health: i32,
    pub max_health: i32,
    /// The map waypoint, when one is set.
    pub waypoint: Option<Point>,
    /// The save is restored.
    pub ready: bool,
    /// Clock standing still, cutscene or character switch: timers wait.
    pub paused: bool,
    /// The script pool has room for another spawn.
    pub can_spawn: bool,
    /// A held Y on the line this channel offered last tick.
    pub pressed: Option<crate::Channel>,
    /// The phone or another menu is on screen.
    pub menu_open: bool,
    pub camera_yaw: f32,
    /// VI_GET_PLAYER_CHARACTER_HASH.
    pub character: u32,
}

#[derive(Clone, Copy, Debug)]
pub struct Body {
    pub model: &'static str,
    pub pos: Point,
    pub speed: f32,
    /// Radians.
    pub heading: f32,
    pub dead: bool,
    pub in_water: bool,
    pub in_air: bool,
    pub forward: Point,
    pub at_lights: bool,
    /// Passenger seats of a vehicle.
    pub seats: i32,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Probe {
    Clear,
    Hit(Point),
    /// Unfinished or unavailable: never permission for anything.
    Unknown,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Spawned {
    Pending,
    Ready(Entity),
    Failed,
}

/// Probe mask of v7 for map and fixed objects (people and traffic are not walls).
pub const FIXED: u64 = 1 | 16;
pub const TRAFFIC: u64 = 2;
pub const EVERYTHING: u64 = 511;

pub trait World {
    /// Closest vehicle node and its heading in degrees.
    fn road_node(&mut self, at: Point) -> Option<(Point, f32)>;
    fn safe_coord(&mut self, at: Point) -> Option<Point>;
    fn probe(&mut self, a: Point, b: Point, ignore: Entity, mask: u64) -> Probe;
    fn ground(&mut self, at: Point) -> Option<f32>;
    fn water(&mut self, at: Point) -> Option<f32>;
    /// `None` when the vehicle census is unavailable.
    fn vehicle_within(&mut self, at: Point, radius: f32) -> Option<bool>;
    /// `None` when the handle no longer exists.
    fn body(&mut self, e: Entity) -> Option<Body>;
    /// Seat -1 is the driver.
    fn occupant(&mut self, car: Entity, seat: i32) -> Entity;
    fn seat_free(&mut self, car: Entity, seat: i32) -> bool;
    fn seated(&mut self, ped: Entity, car: Entity) -> bool;
    fn model_ready(&mut self, model: &'static str) -> bool;
    /// The model is shipped with the game and is a ped.
    fn ped_model(&mut self, model: &'static str) -> bool;
    /// The outcome of an [`Intent::Spawn`](crate::Intent::Spawn).
    fn spawned(&mut self, ticket: u64) -> Spawned;
    /// Model bounds; `None` when unavailable.
    fn dimensions(&mut self, model: &'static str) -> Option<(Point, Point)>;
    /// People positively identified as fighting the patient or the medics, never the
    /// player or staff. With `prior`, only those already confirmed. Returns the count.
    fn attackers(
        &mut self,
        me: Entity,
        origin: Point,
        team: &[Entity],
        prior: Option<&[Entity]>,
        out: &mut [Entity; THREATS],
    ) -> usize;
}

pub const THREATS: usize = 8;

/// A request the host dispatched. Its meaning stays with the adapter.
pub type Request = u64;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Poll {
    Pending,
    Done,
    Refused,
    /// The record is gone: only the inventory can say what happened.
    Gone,
}

/// The inventory of the current protagonist. The provider pins the owner and dispatches
/// each request at most once; `None` or `false` means nothing was dispatched.
pub trait Loadout {
    fn ready(&mut self) -> bool;
    fn weapon_valid(&mut self, weapon: u32) -> bool;
    fn has_weapon(&mut self, weapon: u32) -> bool;
    /// The ammunition type a weapon fires.
    fn ammo_type(&mut self, weapon: u32) -> u32;
    /// The game's cap for the ammunition of this weapon.
    fn max_ammo(&mut self, weapon: u32) -> Option<u32>;
    fn ammo(&mut self, ammo: u32) -> Option<u32>;
    /// Whether the character's own closet holds the garment; `None` when the closet cannot
    /// be told apart.
    fn garment_owned(&mut self, character: u32, garment: u32) -> Option<bool>;
    fn garment_ready(&mut self, garment: u32) -> bool;
    fn give_weapon(&mut self, weapon: u32) -> Option<Request>;
    fn add_garment(&mut self, character: u32, garment: u32) -> Option<Request>;
    fn set_ammo(&mut self, ammo: u32, total: u32) -> bool;
    fn poll(&mut self, request: Request) -> Poll;
    fn parachutes(&mut self) -> Option<u32>;
    fn give_parachute(&mut self) -> bool;
}

pub(crate) fn access_clear(w: &mut impl World, a: Point, b: Point, ignore: Entity) -> bool {
    w.probe(a, b, ignore, FIXED) == Probe::Clear
}
pub(crate) fn clear(w: &mut impl World, a: Point, b: Point, ignore: Entity) -> bool {
    w.probe(a, b, ignore, EVERYTHING) == Probe::Clear
}
/// The handle still names a live entity of the model we asked for.
pub(crate) fn belongs(w: &mut impl World, e: Entity, model: &str) -> bool {
    e != crate::NONE && w.body(e).is_some_and(|b| b.model == model)
}
