//! Offline Panda Key: the outdoor deed and its five additions, the reversible scenery, the
//! roving patrol, the outdoor gym, the walk-in vault and its cash display, the couriers that
//! carry each operation's bulk sale to the safe and the hold that collects it into BuckMe.
//! Fictional single-player gameplay. No title calls, no console actions and no file of its
//! own: every effect is an [`Intent`] for the host's single script-tick owner.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

pub mod clear;
pub mod collect;
pub mod couriers;
pub mod deed;
pub mod guards;
pub mod gym;
pub mod island;
pub mod native;
pub mod pay;
pub mod piles;
pub mod scenery;

pub use pandamart_vehicles::{Frame, Owner, model_key};

pub use collect::{Phase, Visit};
pub use couriers::{Leg, Service};
pub use deed::Deeds;
pub use guards::Team;
pub use island::{Bank, CollectSight, Island, IslandView, Ledger, Sight, Transfer};
pub use pay::{Payment, Receipt};
pub use piles::Piles;

/// A world place (x, y, z).
pub type Point = [f32; 3];
/// An entity handle as the title's natives take it.
pub type Entity = [u64; 2];
/// No entity.
pub const NOBODY: Entity = [0; 2];

/// Every mod prop takes one entry of the script entity table; a request is refused while it
/// would leave fewer than this free (shoprooms.rs `RESERVE_FOR_GAME`).
pub const RESERVE_FOR_GAME: i32 = 120;

/// A prop another module wants in the world (shoprooms.rs `Extra`): its model key, origin,
/// heading in degrees, whether it is left where it is put and its tilt about its own x axis.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Prop {
    pub model: u64,
    pub at: Point,
    pub heading: f32,
    pub nosnap: bool,
    pub tilt: f32,
}

impl Prop {
    pub fn fixed(model: &str, at: Point, heading: f32) -> Self {
        Self {
            model: model_key(model),
            at,
            heading,
            nosnap: true,
            tilt: 0.0,
        }
    }
}

/// The state of a prop the maker was asked for (shoprooms.rs `PropState`).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum PropState {
    Asked,
    Making,
    Late,
    Made,
    Failed,
    Deleted,
}

/// One prop of the maker as the host reports it.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Made {
    pub model: u64,
    pub at: Point,
    pub entity: Entity,
    pub state: PropState,
    /// The site it belongs to (a site's props stay while the player is within its radius).
    pub site: Option<u32>,
    /// Until when it is wanted (u64::MAX while the site is wanted).
    pub until: u64,
}

/// A place outside the homes whose props are made while the player is within a radius of
/// its middle (shoprooms.rs `set_site` / `set_site_extras`): key, middle, radius and the
/// props wanted. The host makes and deletes them; the core only says what it wants.
#[derive(Clone, Debug, PartialEq)]
pub struct Site {
    pub key: u32,
    pub at: Point,
    /// Flat radius in metres; 0 removes the site.
    pub radius: f32,
    pub props: Vec<Prop>,
    /// How many of its props the host last reported standing in the world.
    pub made: usize,
}

/// The sites the core wants now (shoprooms.rs `SITES`, `EXTRAS` and `SITE_MADE`).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Sites {
    list: Vec<Site>,
}

impl Sites {
    pub fn get(&self, key: u32) -> Option<&Site> {
        self.list.iter().find(|s| s.key == key)
    }
    pub fn all(&self) -> &[Site] {
        &self.list
    }
    /// The props of site `key` are `props` from now on; an empty list with radius 0 retires it.
    pub fn set(&mut self, key: u32, at: Point, radius: f32, props: Vec<Prop>) {
        // v7 keeps the made count while a list changes (the villa's skirt on entering).
        let made = self.made(key).min(props.len());
        self.list.retain(|s| s.key != key);
        if radius > 0.0 && !props.is_empty() {
            self.list.push(Site {
                key,
                at,
                radius,
                props,
                made,
            });
        }
    }
    pub fn remove(&mut self, key: u32) {
        self.list.retain(|s| s.key != key);
    }
    /// How many props of site `key` stand in the world (shoprooms.rs `site_made`).
    pub fn made(&self, key: u32) -> usize {
        self.get(key).map_or(0, |s| s.made)
    }
    pub fn expected(&self, key: u32) -> usize {
        self.get(key).map_or(0, |s| s.props.len())
    }
    /// The host's count of a site's props that were made.
    pub fn report(&mut self, key: u32, made: usize) {
        if let Some(s) = self.list.iter_mut().find(|s| s.key == key) {
            s.made = made;
        }
    }
}

/// Everything the world may ask of the host, in v7 call order. The host validates each one
/// again before applying it and reads its effect back.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// CREATE_MODEL_HIDE (x, y, z, radius, model, 1, 0) about a zone's middle.
    HideModel {
        at: Point,
        radius: f32,
        model: u64,
    },
    /// REMOVE_MODEL_HIDE (x, y, z, radius, model, 0): the exact centre, radius and key the
    /// hide was set with.
    UnhideModel {
        at: Point,
        radius: f32,
        model: u64,
    },
    /// SET_ENTITY_AS_MISSION_ENTITY (1, 1).
    MissionEntity(Entity),
    /// SET_BLOCKING_OF_NON_TEMPORARY_EVENTS (1).
    BlockEvents(Entity),
    /// SET_PED_KEEP_TASK (1).
    KeepTask(Entity),
    /// SET_ENTITY_INVINCIBLE (1).
    Invincible(Entity),
    Freeze(Entity, bool),
    /// SET_ENTITY_COORDS_NO_OFFSET (x, y, z, 1, 1, 1, 0): a jump, not a walk.
    Put(Entity, Point),
    /// SET_ENTITY_HEADING and SET_PED_DESIRED_HEADING (radians).
    Heading(Entity, f32),
    /// TASK_GO_STRAIGHT_TO_COORD at 1 m/s for 40 s toward a place (the walker's twelve cells).
    Walk(Entity, Point),
    /// TASK_TURN_TO_FACE_COORD of a place within a time (ms).
    Face(Entity, Point, u64),
    /// SET_ENTITY_COLLISION (0, 1, 0) of the duffel, so it never blocks the porter.
    BagCollision(Entity, bool),
    /// SET_ENTITY_ROTATION (pitch, 0, 90 degrees) and SET_ENTITY_COORDS_NO_OFFSET of the duffel.
    CarryBag {
        bag: Entity,
        at: Point,
        pitch: f32,
    },
    DeletePed(Entity),
    /// DELETE_OBJECT of a prop the room maker made for the core (the porter's duffel, once
    /// the deposit is done).
    DeleteProp(Entity),
    /// SET_PED_RELATIONSHIP_GROUP_HASH of a site's guard to the owner's ally group for its
    /// tier (shopguards.rs `post_tier`).
    Relation(Entity, usize),
    /// SET_WAYPOINT of the landing (the owner's opt-in navigation action).
    Waypoint(Point),
    /// The island's markers changed (shopmap.rs `refresh`): blips to remove and add again.
    RefreshMarkers,
    /// The prompt source's line this tick; `None` withdraws it.
    Offer(Option<(f32, Line)>),
    /// A status line for the phone or menu.
    Status(Status),
}

/// A prompt line, rendered by the host. Data, not text: the core never formats in a tick.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Line {
    /// "Hold Y   Collect $1,200 from the vault".
    Collect(i64),
    /// "Counting the cash."
    Counting,
    /// "The vault is empty." / "The vault is empty. Cash is on the way."
    Empty { on_way: bool },
    /// "Release Y to collect from the vault."
    Release,
    /// "Payment busy. Try again in a moment." (a hold that outlived its deadline).
    Busy,
    /// "Waiting for your business deposit."
    BusinessBusy,
    /// "Waiting for the bank."
    Waiting,
    /// "{paid} paid into BuckMe." with " Collect the rest later." when `rest` is set.
    Paid { paid: i64, rest: bool },
    /// "{paid} paid into your bank.": a sent receipt for an account other than BuckMe.
    PaidBank { paid: i64, rest: bool },
    /// Why nothing moved: the cash stays in the vault.
    Kept(Kept),
    /// "Deposit unconfirmed. Further pickups are on hold."
    Held,
}

/// Why the vault kept its cash (shopvaultpay.rs, shopislandcollect.rs).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Kept {
    /// "No verified bank account. Cash stays in the vault."
    Unverified,
    /// "BuckMe is full. Cash stays in the vault."
    Full,
    /// "Bank refused the deposit. Cash stays in the vault."
    Refused,
    /// "Deposit refused. Cash stays in the vault." (a sent request's answer).
    DepositRefused,
    /// "BuckMe could not accept the deposit. Cash stays in the vault."
    Unaccepted,
    /// "Vault busy. Try again in a moment."
    Busy,
}

/// A status line for the phone or menu (larp_hle::settings::shop::status).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Status {
    /// "Stock sold. Couriers are taking {total} to your vault."
    Sold(i64),
    /// "Buy the island, mansion, dock, helipad and security first."
    Incomplete,
    /// "{text}": the order's refusal.
    NotSold(&'static str),
    /// "Your helipad is southwest of the island marker." / "The clearing is 31 m south of the
    /// island marker." / the hint when the waypoint could not be verified.
    Marked(&'static str),
    BuyIslandFirst,
    Bought {
        key: u32,
        paid: u32,
    },
    NotBought {
        key: u32,
        why: &'static str,
    },
}

/// The host's ped maker (shoprooms.rs `staff::ask`, shoplottest.rs `poll`) and the script
/// table it reports. A real provider would create through one script-tick owner; none is
/// installed.
pub trait PedMaker {
    /// The maker's thread, when a program may create.
    fn maker(&self) -> Option<u32>;
    /// The script entity table (in use, capacity), when it could be read.
    fn table(&self) -> Option<(i32, u32)>;
    /// Other props still asked for.
    fn waiting(&self) -> usize;
    /// IS_MODEL_IN_CDIMAGE and IS_MODEL_A_PED of a model.
    fn ped_model(&self, model: u64) -> bool;
    /// Asks for a ped of the model at a place (x, y, z, heading in degrees); its request id.
    fn ask(&mut self, model: u64, at: [f32; 4]) -> Option<u64>;
    /// lottest::poll: `None` until the task ends in status 5 (made), 6 or 7, or 30 s pass;
    /// then (entity, status), `[0; 2]` when nothing stands.
    fn poll(&mut self, request: u64, since: u64, now: u64) -> Option<(Entity, u8)>;
}

/// The host's readings of the peds it made (shoprooms.rs, shopguards.rs `heading_rad`).
#[derive(Clone, Copy)]
pub struct Peds<'a> {
    /// DOES_ENTITY_EXIST.
    pub exists: &'a dyn Fn(Entity) -> bool,
    /// GET_ENTITY_MODEL.
    pub model_of: &'a dyn Fn(Entity) -> Option<u64>,
    /// IS_PLAYER.
    pub is_player: &'a dyn Fn(Entity) -> bool,
    /// IS_PED_DEAD_OR_DYING.
    pub dead: &'a dyn Fn(Entity) -> bool,
    /// GET_ENTITY_COORDS.
    pub coords: &'a dyn Fn(Entity) -> Point,
    /// The ped's facing in radians (shopguards.rs `heading_rad`).
    pub heading: &'a dyn Fn(Entity) -> f32,
    /// GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD below a place whose z is the ceiling of the ray
    /// (shoprooms.rs `air::ground`).
    pub ground: &'a dyn Fn(Point) -> Option<f32>,
    /// GET_PED_BONE_INDEX of a lower-cased bone name (shopislandcouriers.rs `BONE_INDEX`).
    pub bone_index: &'a dyn Fn(Entity, &str) -> Option<u64>,
    /// GET_PED_BONE_COORDS of a bone index (`BONE_POSITION`).
    pub bone_pos: &'a dyn Fn(Entity, u64) -> Option<Point>,
}

impl Default for Peds<'_> {
    fn default() -> Self {
        Self {
            exists: &|_| false,
            model_of: &|_| None,
            is_player: &|_| false,
            dead: &|_| false,
            coords: &|_| [0.0; 3],
            heading: &|_| 0.0,
            ground: &|_| None,
            bone_index: &|_, _| None,
            bone_pos: &|_, _| None,
        }
    }
}

/// `$1,800` as v7's shopmoney::money prints it. Outside the tick.
pub fn money(amount: u64) -> String {
    let digits = amount.to_string();
    let mut out = String::with_capacity(digits.len() + digits.len() / 3 + 1);
    out.push('$');
    for (i, c) in digits.chars().enumerate() {
        if i > 0 && (digits.len() - i).is_multiple_of(3) {
            out.push(',');
        }
        out.push(c);
    }
    out
}

/// Flat distance (x, y).
pub fn flat(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

/// Distance in three axes (shoprooms.rs `dist`).
pub fn dist(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2) + (a[2] - b[2]).powi(2)).sqrt()
}

/// A place as natives take it: x and y in the first cell, z in the second (shoprooms.rs `place`).
pub fn place(v: Point) -> [u64; 2] {
    [
        u64::from(v[0].to_bits()) | u64::from(v[1].to_bits()) << 32,
        u64::from(v[2].to_bits()),
    ]
}

/// The twelve cells of TASK_GO_STRAIGHT_TO_COORD as v7 packs them (shopislandcouriers.rs
/// `walk_cells`): the ped, the place, speed 1 and 30 s of walk time in one cell, 40 000 ms
/// of task time, then five zeros. Not a PS5 layout.
pub fn walk_cells(ped: Entity, to: Point) -> [u64; 12] {
    let [xy, z] = place(to);
    let pace = u64::from(1.0f32.to_bits()) | (30_000u64 << 32);
    [
        ped[0],
        ped[1],
        xy,
        z,
        pace,
        1,
        u64::from(40_000.0f32.to_bits()),
        0,
        0,
        0,
        0,
        0,
    ]
}

/// joaat of the lower-cased ASCII text (the title's name hash; shoprooms.rs `joaat`).
pub const fn joaat(text: &str) -> u32 {
    let mut h = 0u32;
    let bytes = text.as_bytes();
    let mut i = 0;
    while i < bytes.len() {
        let c = bytes[i];
        let c = if c.is_ascii_uppercase() { c + 32 } else { c };
        h = h.wrapping_add(c as u32);
        h = h.wrapping_add(h << 10);
        h ^= h >> 6;
        i += 1;
    }
    h = h.wrapping_add(h << 3);
    h ^= h >> 11;
    h.wrapping_add(h << 15)
}
