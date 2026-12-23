//! Offline homes and garages: ways in, streamed doors, the rooms' maker, switchable
//! fixtures and their packs, staffed posts, bed, fridge and shower, the main home's
//! cash stash and the clearance of ambient guards. No title calls, no console actions
//! and no persistence of its own: every effect is an [`Intent`] for the host's single
//! script-tick owner.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

pub mod doors;
pub mod entry;
pub mod fixture;
pub mod life;
pub mod native;
pub mod packs;
pub mod palmer;
pub mod pile;
pub mod room;
pub mod staff;
pub mod stash;
pub mod way;

pub use pandamart_vehicles::{Entity, Frame, Guid, Owner};

/// A world place (x, y, z).
pub type Point = [f32; 3];
/// A place with the heading to face there (degrees, 0 north, counter-clockwise).
pub type Place = [f32; 4];

/// The prompt source a line goes through (shopprompt.rs: the nearest spot's line shows).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Source {
    Door,
    Home,
    Staff,
    Stash,
}

/// A prompt line, rendered by the host. Data, not text: the core never formats in a tick.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Line {
    /// "Hold Y   Enter {home}" at its door.
    Enter(usize),
    Entering(usize),
    /// "Hold Y   Leave {home}" where he came in.
    Leave(usize),
    Leaving(usize),
    /// "Hold Y   Sleep" or "Hold Y   Sleep and save" (his own bed).
    Sleep {
        save: bool,
    },
    Eat,
    Shower,
    WorkOut,
    /// The wake chooser: the time now, the hour he would wake at.
    Choose {
        hour: u32,
        minute: u32,
        wake: u32,
    },
    Staff(Service),
    /// "Hold Y   Stash $100,000" or "Hold Y   Take $1,000,000".
    Stash {
        stash: bool,
        amount: u32,
    },
    Counting,
    Notice(Notice),
}

/// What a staffed post does for the player (shopstaff.rs `line`).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Service {
    /// "Hold Y   Have a meal": the fridge's Eat.
    Meal,
    /// "Hold Y   Tidy up": the housekeeper while the home's cook is hired.
    Tidy,
    /// "Hold Y   Get ready": the butler's meal, clean-up and stamina.
    Ready,
}

impl Service {
    pub fn line(self) -> &'static str {
        match self {
            Self::Meal => "Hold Y   Have a meal",
            Self::Tidy => "Hold Y   Tidy up",
            Self::Ready => "Hold Y   Get ready",
        }
    }
    /// The line shown after the service.
    pub fn done(self) -> Notice {
        match self {
            Self::Meal => Notice::Meal { restored: true },
            Self::Tidy => Notice::Tidy,
            Self::Ready => Notice::Ready { takings: None },
        }
    }
}

/// A result line shown for a while (shophome.rs NOTICE, shopstaff.rs, shopstash.rs).
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Notice {
    /// "You slept until {wake}." or "You slept {hours} hours."
    Slept {
        wake: Option<u32>,
        hours: u32,
    },
    Ate {
        restored: bool,
    },
    Showered,
    WorkedOut {
        minutes: u32,
    },
    GotUp,
    GameSaved,
    Meal {
        restored: bool,
    },
    Tidy,
    /// "You are ready." with the butler's estimate of the takings (None: the books were busy).
    Ready {
        takings: Option<i64>,
    },
    /// The butler declined: a workout is under way.
    GymBusy,
    /// "{moved} stashed. Stash: {amount}." / "Not stashed."
    Stashed {
        moved: u32,
        amount: u64,
    },
    /// "{moved} taken. Stash: {amount}." / "Nothing taken: your accounts are full."
    Taken {
        moved: u32,
        amount: u64,
        full: bool,
    },
}

/// A status line for the phone or menu (larp_hle::settings::shop::status).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Status {
    HomeLoading,
    /// "{home} is your main home." with the stash there (0: nothing yet).
    MainHome {
        way: usize,
        amount: u64,
    },
    AlreadyMain(usize),
    NotYourHome,
    BuyFirst(usize),
    InProgress,
    /// "{pack} installed" or "{pack} {price}": the Customize row's listing.
    Customize(usize),
    Paying {
        pack: usize,
        way: usize,
    },
    Added {
        pack: usize,
        way: usize,
    },
    Bought {
        pack: usize,
        way: usize,
    },
    Butler {
        cost: Option<u32>,
    },
    Installed {
        pack: usize,
        way: usize,
    },
    NotBought {
        pack: usize,
        way: usize,
        why: Blocked,
    },
}

/// What blocks a pack (shoppacks.rs `blocked`).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Blocked {
    GymUnavailable,
    NeedsFirst(usize),
}

/// A prop the rooms' maker is asked for (shoprooms.rs Extra).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Prop {
    pub model: u64,
    pub at: Point,
    pub heading: f32,
    /// Left where it is put; else dropped onto the surface below.
    pub nosnap: bool,
    /// Tipped over about its own x axis (degrees).
    pub tilt: f32,
}

/// Everything the world may ask of the host, in v7 call order. The host validates each one
/// again before applying it and reads its effect back.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// PIN_INTERIOR_IN_MEMORY / UNPIN_INTERIOR of a shell.
    PinInterior(u32),
    UnpinInterior(u32),
    /// REQUEST_COLLISION_AT_COORD, SET_ENTITY_COORDS (nine cells) and SET_ENTITY_HEADING.
    /// A jump: not one of the game's actions at a fixture.
    Put(Entity, Place),
    Freeze(Entity, bool),
    /// REQUEST_COLLISION_AT_COORD of a place.
    Collision(Point),
    /// NEW_LOAD_SCENE_START_SPHERE of the door area (radius) and NEW_LOAD_SCENE_STOP.
    LoadScene(Point, f32),
    StopScene,
    /// The door registry's lock bit (REQUEST_DOOR_FLAGS: id, request 1, mask 1, value) and the
    /// open ratio (SET_DOOR_OPEN_RATIO: id, ratio, 0, mode 2).
    DoorFlags {
        door: u64,
        locked: bool,
    },
    DoorRatio {
        door: u64,
        open: f32,
    },
    /// VI_CREATE_OBJECT_ASYNC of a prop at its place, under the core's request id (the host
    /// reports the entity it made for that id); PLACE_ON_GROUND (unless nosnap) and the
    /// heading of one made; DELETE_OBJECT of one let go.
    AskProp {
        id: u32,
        prop: Prop,
    },
    PlaceProp {
        entity: Entity,
        prop: Prop,
    },
    DeleteProp(Entity),
    /// CREATE_MODEL_HIDE / REMOVE_MODEL_HIDE about a room's middle.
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
    /// A shell's own object taken out (40 m below where it stood, unseen, held) and put back.
    Strip(Entity, Point),
    Restore(Entity, Point),
    /// ACTIVATE_SET / DEACTIVATE_SET of a shell's entity set.
    EntitySet {
        interior: u32,
        set: u32,
        on: bool,
    },
    /// The Native module's ped task at a post (heading in radians in its task cell).
    AskStaff {
        post: usize,
        model: u64,
        at: Point,
        heading: f32,
    },
    StaffHeading(Entity, f32),
    BlockEvents(Entity, bool),
    KeepTask(Entity),
    FleeAttributes(Entity),
    Invincible(Entity),
    /// TASK_START_SCENARIO_IN_PLACE_HASH of the lower-cased name (joaat).
    Scenario {
        entity: Entity,
        name: &'static str,
    },
    /// The scenario's own exit, and CLEAR_PED_TASKS (the flag: clear at once).
    NormalExit(Entity),
    ClearTasks(Entity, bool),
    MissionEntity(Entity),
    DeleteStaff(Entity),
    /// SET_PED_RELATIONSHIP_GROUP_HASH of a site's guard to the owner's ally group, or back
    /// to its original.
    SetRelation(Entity, u32),
    /// The vacate of a shell's ambient occupant: SET_ENTITY_AS_MISSION_ENTITY, DELETE_PED,
    /// and SET_PED_AS_NO_LONGER_NEEDED when it stays. Also the Watson compound's own guards
    /// (DELETE_PED).
    DeleteAmbient(Entity),
    /// ADD_TO_CLOCK_TIME (hours, minutes), SET_ENTITY_HEALTH to the maximum, the three
    /// CLEAR_PED_* calls, _RESTORE_PED_STAMINA and SET_PED_SWEAT.
    AddClock(u32, u32),
    Heal(Entity),
    /// A meal or a drink (shophome.rs `meal`/`drink`): the fridge's Eat, 15 minutes on and
    /// health full. The line it answers is shown by the core.
    Meal(Entity),
    CleanUp(Entity),
    RestoreStamina(Entity),
    Sweat(Entity, f32),
    /// The stamina rank's gain, once an in-game day (slice 6b's fitness core answers).
    Train,
    /// TASK_START_SCENARIO_AT_POSITION on a mattress: the recline or the lying type.
    Lie {
        entity: Entity,
        at: Point,
        heading: f32,
        recline: bool,
        sit: bool,
    },
    /// _INITIATE_SCREEN_FADE_OUT (800 ms) and _REVOKE_SCREEN_FADE_OUT, keyed by the thread.
    FadeOut,
    FadeRevoke,
    /// The set camera while he lies: four places to try and where it looks.
    BedCamera {
        places: [Point; 4],
        look: Point,
    },
    /// The wake chooser shown or gone.
    Chooser(bool),
    /// The prompt source's line this tick; `None` withdraws it.
    Offer(Source, Option<(f32, Line)>),
    Status(Status),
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

/// "8:00 pm" from 20, 0 (shophome.rs clock_text).
pub fn clock_text(h: u32, m: u32) -> String {
    let h12 = if h.is_multiple_of(12) { 12 } else { h % 12 };
    format!("{h12}:{m:02} {}", if h < 12 { "am" } else { "pm" })
}

/// "minutes" / "minute" (shopconfig::count).
pub fn count(n: u32, one: &'static str, many: &'static str) -> String {
    if n == 1 {
        format!("1 {one}")
    } else {
        format!("{n} {many}")
    }
}

/// A pack's name inside a sentence: its first letter small, unless its first word is all
/// capitals ("TV").
pub fn lower(name: &str) -> String {
    let first = name.split(' ').next().unwrap_or("");
    if first.len() > 1 && first.chars().all(|c| c.is_ascii_uppercase()) {
        return name.to_owned();
    }
    let mut c = name.chars();
    c.next().map_or_else(String::new, |f| {
        f.to_lowercase().collect::<String>() + c.as_str()
    })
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

/// Flat distance (x, y).
pub fn flat(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

/// Distance in three axes (shoprooms.rs `dist`).
pub fn dist(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2) + (a[2] - b[2]).powi(2)).sqrt()
}

/// Flat distance from a place with a heading.
pub fn flat4(a: Point, b: Place) -> f32 {
    flat(a, [b[0], b[1], b[2]])
}

/// Heading (degrees, 0 north, counter-clockwise as the title's) that faces along (dx, dy).
pub fn heading(dx: f32, dy: f32) -> f32 {
    (-dx).atan2(dy).to_degrees().rem_euclid(360.0)
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Error {
    Unknown,
    NotOwned,
    Installed,
    Busy,
    Stale,
    Payment(pandamart_wallet::Error),
}
