//! The rooms the mod makes from the title's own props (shoprooms.rs): the text table, and
//! the rooms' maker: which room the player is in, its props asked one a tick inside the
//! entity-table guard and let go when he leaves, the shell's own objects taken out and put
//! back, its entity sets switched, and a home's switchable fixtures and stash pile made as
//! extras while he is in it. Every effect is an [`Intent`]; the host lists the pools, reads
//! the shells and reports every creation's outcome.
use crate::doors::terrace;
use crate::fixture::{Fixtures, display_flags, group_bit};
use crate::way::*;
use crate::*;
use pandamart_vehicles::model_key;
use std::sync::OnceLock;

/// How far beyond a room's circle he may go before he is out of it.
pub const LEAVE_MARGIN: f32 = 2.5;
/// The title's table of entities registered with scripts holds 400 and is shared with the
/// game's own scripts; the title stops when it is full (run 179: 250 props made, then its
/// assert). A request goes out only while this many stay free.
pub const RESERVE_FOR_GAME: i32 = 120;
/// A creation still out after this is Late: the visit goes on without it.
pub const LATE_MS: u64 = 6000;
/// A late task is kept and polled up to this, then given up.
pub const GIVE_UP_MS: u64 = 120_000;
/// A creation refused at once (no entity) is asked again within this, up to six tries.
pub const REFUSED_MS: u64 = 400;
pub const TRIES: u32 = 6;
/// The deletes are checked this long after DELETE_OBJECT.
pub const DELETE_CHECK_MS: u64 = 1500;
/// The maker thread's liveness is read every this often.
pub const MAKER_CHECK_MS: u64 = 2000;
/// The world began with the player inside a home's room: he goes to its door, not before.
pub const WORLD_START_MS: u64 = 20_000;
/// Props go into a shell that is there, or after this in the room anyway.
pub const NOT_READY_MS: u64 = 8000;
/// The room the player is out of is torn down after this.
pub const AWAY_MS: u64 = 1000;
/// A room asked for by its door is "in" until the player arrives, or this passes.
pub const PREPARE_MS: u64 = 20_000;

/// The rooms the mod makes (shoprooms.txt, design\\all-homes.txt revision 4). On the PC
/// LARP_ROOMS_FILE replaces the built-in table; here the table is the built-in one.
pub const BUILT_IN: &str = include_str!("../shoprooms.txt");

/// The text table, one item per line, `#` comments (shoprooms.rs `parse`):
/// `room <name> <x> <y> <z> <radius> [private] [home <key hex>] [enter <x> <y> <z> <heading>]`,
/// `prop <model name | 0x64-bit key> <x> <y> <z> <heading> [nosnap] [group <name> | unless <name>]`,
/// `hide <model> [radius] [map] [group <name>]`, `setoff <set hash>` / `seton <set hash>`.
#[derive(Clone, Debug, PartialEq)]
pub struct Room {
    pub name: String,
    /// The middle of the room and how far from it the player counts as in.
    pub at: Point,
    pub radius: f32,
    /// The shell's own objects hidden while the player is in (`hide <model> [radius]`).
    pub hides: Vec<(u64, f32)>,
    /// `hide <model> <radius> map`: a map building's model, hidden by CREATE_MODEL_HIDE.
    pub maphides: Vec<(u64, f32)>,
    /// `hide ... group <name>`: hidden only while the home has that group.
    pub group_hides: Vec<(u64, f32, bool, u8)>,
    /// The shell's entity sets switched while the player is in: hash and whether on.
    pub sets: Vec<(u32, bool)>,
    /// The mod-made home (or garage) this room is: its door leads to `enter`.
    pub home: Option<u32>,
    pub enter: Option<Place>,
    /// The props always made for the room.
    pub props: Vec<Prop>,
    /// The shell's own people hidden while he is in (`private`).
    pub private: bool,
}

/// A switchable fixture of a home (a `group` prop of its room): made only while the home's
/// flags have the group on (`installed`), or while it is off (`unless`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Fixture {
    pub home: u32,
    pub group: u8,
    pub installed: bool,
    pub prop: Prop,
}

fn hexnum(v: &str) -> Option<u64> {
    u64::from_str_radix(v.trim().trim_start_matches("0x"), 16).ok()
}

/// A model is its 64-bit key (MurmurHash3_x64_128 low half, seed 0, of the lower-cased
/// name) or its name, hashed here.
fn model(word: &str) -> Option<u64> {
    if word.starts_with("0x") {
        hexnum(word)
    } else {
        Some(model_key(&word.to_ascii_lowercase()))
    }
}

/// The rooms of the table and the homes' switchable fixtures in it (shoprooms.rs `parse`).
pub fn parse(text: &str) -> (Vec<Room>, Vec<Fixture>) {
    let mut rooms: Vec<Room> = Vec::new();
    let mut fixtures: Vec<Fixture> = Vec::new();
    for line in text.lines() {
        let line = line.split('#').next().unwrap_or("").trim();
        let w: Vec<&str> = line.split_whitespace().collect();
        let f = |i: usize| w.get(i).and_then(|v| v.parse::<f32>().ok());
        match w.first().copied() {
            Some("room") => {
                let (Some(name), Some(x), Some(y), Some(z), Some(r)) =
                    (w.get(1), f(2), f(3), f(4), f(5))
                else {
                    continue;
                };
                let mut room = Room {
                    name: name.replace('_', " "),
                    at: [x, y, z],
                    radius: r,
                    hides: Vec::new(),
                    maphides: Vec::new(),
                    group_hides: Vec::new(),
                    sets: Vec::new(),
                    home: None,
                    enter: None,
                    props: Vec::new(),
                    private: false,
                };
                let mut k = 6;
                while k < w.len() {
                    match w[k] {
                        "private" => room.private = true,
                        "home" => {
                            room.home = w.get(k + 1).and_then(|v| hexnum(v)).map(|v| v as u32);
                            k += 1;
                        }
                        "enter" => {
                            if let (Some(a), Some(b), Some(c), Some(d)) =
                                (f(k + 1), f(k + 2), f(k + 3), f(k + 4))
                            {
                                room.enter = Some([a, b, c, d]);
                            }
                            k += 4;
                        }
                        _ => {}
                    }
                    k += 1;
                }
                rooms.push(room);
            }
            Some(kind @ ("setoff" | "seton")) => {
                if let (Some(room), Some(h)) = (rooms.last_mut(), w.get(1).and_then(|v| hexnum(v)))
                {
                    room.sets.push((h as u32, kind == "seton"));
                }
            }
            Some("hide") => {
                let Some(m) = w.get(1).and_then(|m| model(m)) else {
                    continue;
                };
                let Some(room) = rooms.last_mut() else {
                    continue;
                };
                let r = f(2).unwrap_or(room.radius);
                let map = w[2..].contains(&"map");
                let group = w
                    .iter()
                    .position(|t| *t == "group")
                    .and_then(|i| w.get(i + 1))
                    .and_then(|g| group_bit(g));
                match group {
                    Some(b) => room.group_hides.push((m, r, map, b)),
                    None if map => room.maphides.push((m, r)),
                    None => room.hides.push((m, r)),
                }
            }
            Some("prop") => {
                let Some(m) = w.get(1).and_then(|m| model(m)) else {
                    continue;
                };
                let (Some(room), Some(x), Some(y), Some(z), Some(h)) =
                    (rooms.last_mut(), f(2), f(3), f(4), f(5))
                else {
                    continue;
                };
                let nosnap = w[6..].contains(&"nosnap");
                let rule = w[6..].windows(2).find_map(|pair| match pair[0] {
                    "group" => Some((true, group_bit(pair[1])?)),
                    "unless" => Some((false, group_bit(pair[1])?)),
                    _ => None,
                });
                let prop = Prop {
                    model: m,
                    at: [x, y, z],
                    heading: h,
                    nosnap,
                    tilt: 0.0,
                };
                match (rule, room.home) {
                    // A switchable fixture of a home: made as an extra.
                    (Some((installed, group)), Some(home)) => fixtures.push(Fixture {
                        home,
                        group,
                        installed,
                        prop,
                    }),
                    _ => room.props.push(prop),
                }
            }
            _ => {}
        }
    }
    (rooms, fixtures)
}

/// The table read once: the rooms, the fixtures, and the rooms' `enter` places bound to
/// their ways (shopentry.rs `Way::inside` leads into a furnished room).
pub struct Tables {
    pub rooms: Vec<Room>,
    pub fixtures: Vec<Fixture>,
    /// Per way: its room's `enter`, in place of the way's own place inside.
    pub enter: [Option<Place>; WAYS.len()],
}

impl std::fmt::Debug for Tables {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Tables")
            .field("rooms", &self.rooms.len())
            .field("fixtures", &self.fixtures.len())
            .finish()
    }
}

pub fn table() -> &'static Tables {
    static TABLES: OnceLock<Tables> = OnceLock::new();
    TABLES.get_or_init(|| {
        let (rooms, fixtures) = parse(BUILT_IN);
        let mut enter = [None; WAYS.len()];
        for r in &rooms {
            if let (Some(home), Some(e)) = (r.home, r.enter)
                && let Some(i) = way_of(home)
            {
                enter[i] = Some(e);
            }
        }
        Tables {
            rooms,
            fixtures,
            enter,
        }
    })
}

/// The place inside of a mod-made home whose room is in the table (`room ... home <key>
/// enter x y z h`), in place of the way's own.
pub fn home_inside(key: u32) -> Option<Place> {
    table()
        .rooms
        .iter()
        .find(|r| r.home == Some(key))
        .and_then(|r| r.enter)
}

/// Whether room `r` is a garage's (bound to a way that is no mod-made home): a single-level
/// shell (Domestic Timbers, 7th Avenue).
pub fn garage_room(r: &Room) -> bool {
    r.home
        .is_some_and(|h| WAYS.iter().any(|w| w.key == h && !is_home(w)))
}

/// Where a prop is asked for. The title makes an object with its box's bottom at the asked
/// height and files it under the interior it is made in. So in a garage's room a prop is
/// made 0.4 m nearer the room's middle and 0.05 to 1.2 m above its floor, then moved to its
/// own place once made. Elsewhere: its own place.
pub fn make_spot(rooms: &[Room], at: Point) -> Point {
    let Some(r) = rooms
        .iter()
        .find(|r| garage_room(r) && dist([r.at[0], r.at[1], 0.0], [at[0], at[1], 0.0]) < r.radius)
    else {
        return at;
    };
    let (dx, dy) = (r.at[0] - at[0], r.at[1] - at[1]);
    let d = (dx * dx + dy * dy).sqrt();
    let k = if d > 0.01 { 0.4f32.min(d) / d } else { 0.0 };
    [
        at[0] + dx * k,
        at[1] + dy * k,
        at[2].clamp(r.at[2] + 0.05, r.at[2] + 1.2),
    ]
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum PropState {
    Asked,
    Making,
    /// Still being made 6 s on: the visit no longer waits for it, but its task stays
    /// pinned and polled, and its result is placed or deleted.
    Late,
    Made,
    Failed,
    Deleted,
}

/// One prop of the maker.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Made {
    pub id: u32,
    pub model: u64,
    pub at: Point,
    pub heading: f32,
    pub nosnap: bool,
    pub tilt: f32,
    pub since: u64,
    pub entity: Entity,
    pub state: PropState,
    /// The room it belongs to (deleted when the player leaves it).
    pub room: Option<usize>,
    /// A room prop's visit number; an extra's time (u64::MAX while wanted).
    pub until: u64,
    /// The script thread that made it (it alone may delete it), and the tries so far.
    pub thread: u32,
    pub tries: u32,
    /// Another module's prop for a home: that home's key and its channel (0 the stash
    /// pile, 1 a switchable fixture).
    pub extra: Option<u32>,
    pub channel: u8,
}

impl Made {
    pub fn prop(&self) -> Prop {
        Prop {
            model: self.model,
            at: self.at,
            heading: self.heading,
            nosnap: self.nosnap,
            tilt: self.tilt,
        }
    }
}

/// The host's readings for one maker tick.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub me: Entity,
    pub pos: Point,
    /// The calling script thread, the thread the host resolved as the maker (its program
    /// may create), and whether the current maker's thread is still active.
    pub thread: u32,
    pub maker: Option<u32>,
    pub maker_alive: bool,
    /// The home the player came into through its door, and the one he is going into.
    pub inside: Option<u32>,
    pub arriving: Option<u32>,
    /// GET_INTERIOR_AT_COORDS of a place and IS_INTERIOR_READY of it: (interior, ready).
    pub shell: &'a dyn Fn(Point) -> (u32, bool),
    /// DOES_ENTITY_EXIST.
    pub exists: &'a dyn Fn(Entity) -> bool,
    /// The script entity table (in use, capacity), when it could be read.
    pub table: Option<(i32, u32)>,
    /// Finished creations: `(prop, entity)`; `[0; 2]` for one that gave no entity.
    pub made: &'a [(u32, Entity)],
    /// Creations finished with a fault or cancelled, and ones refused at once.
    pub faulted: &'a [u32],
    pub refused: &'a [u32],
    /// Asked models the game does not have (IS_MODEL_IN_CDIMAGE false).
    pub unknown: &'a [u64],
    /// The gym's pieces are available this session.
    pub gym_ready: bool,
    /// Live objects of the object pool near the player: handle, model, place.
    pub objects: &'a [(Entity, u64, Point)],
    /// The world began with this many of the room's prop models already in it.
    pub orphans: u32,
    /// A ray down from a metre above a place found ground within 7 m.
    pub ground: &'a dyn Fn(Point) -> bool,
}

impl Default for Sight<'_> {
    fn default() -> Self {
        Self {
            me: [0; 2],
            pos: [0.0; 3],
            thread: 0,
            maker: None,
            maker_alive: false,
            inside: None,
            arriving: None,
            shell: &|_| (0, false),
            exists: &|_| false,
            table: None,
            made: &[],
            faulted: &[],
            refused: &[],
            unknown: &[],
            gym_ready: false,
            objects: &[],
            orphans: 0,
            ground: &|_| false,
        }
    }
}

/// A prop another module wants in a home while the player is in it (shoprooms.rs `Extra`):
/// the home, its channel (0 the stash pile, 1 a switchable fixture) and the prop.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Extra {
    pub home: u32,
    pub channel: u8,
    pub prop: Prop,
}

/// Whether another module makes this prop of a home's room itself (the furniture editor,
/// v7 `furniture::base_kind` and `is_movable`): `None` for a room prop, else the extra's
/// channel.
pub type Claim = fn(&Room, Option<u8>, &Prop) -> bool;

#[derive(Default)]
pub struct Rooms {
    /// Props the maker leaves to another module.
    claim: Option<Claim>,
    /// Whether the built-in extras were listed once (a fresh save's flags).
    extras_init: bool,
    /// The maker: the script thread whose program may create.
    pub maker: Option<u32>,
    props: Vec<Made>,
    /// The room the props are for.
    pub room: Option<usize>,
    cycles: u32,
    away_since: Option<u64>,
    entered: u64,
    next_scan: u64,
    maker_checked: u64,
    pub made: u32,
    pub failed: u32,
    pub deleted: u32,
    pub refused: u32,
    /// Props asked to go: entity, model, when (checked 1.5 s later).
    going: Vec<(Entity, u64, u64)>,
    /// The shell's own objects taken out: handle and where it stood; put back on leaving.
    stripped: Vec<(Entity, Point)>,
    strip_at: Vec<u64>,
    ready_at: Option<u64>,
    /// The hides of this visit: the room's own and those of the home's groups that are on.
    hides: Vec<(u64, f32)>,
    maphides: Vec<(u64, f32)>,
    /// Maker threads found gone: their props are taken over by the next maker.
    dead_threads: Vec<u32>,
    stopped: bool,
    /// The script entity table refuses requests now.
    pub guard_refusing: bool,
    /// A room asked for by its door (index, when the making began).
    prepare: Option<(usize, Option<u64>)>,
    /// The room whose props are all made or given up (index + 1; 0 none).
    ready_room: u64,
    /// The world began with the player inside this home's room; when (ms) he is put at its
    /// door (0: done).
    began_in: Option<(usize, u64)>,
    next_id: u32,
    /// The home whose fixture flags changed while he is inside.
    hides_dirty: Option<u32>,
    /// The extras wanted per home and channel.
    extras: Vec<Extra>,
    /// The homes' switchable fixture flags (per save).
    fixtures: Fixtures,
}

fn gone(p: &Made, room: Option<usize>, now: u64) -> bool {
    match p.room {
        Some(r) => room != Some(r),
        None => now >= p.until,
    }
}

fn live(p: &Made, now: u64) -> bool {
    matches!(
        p.state,
        PropState::Asked | PropState::Making | PropState::Made | PropState::Late
    ) && p.until > now
}

/// Static props use a visit number; the door waits on them.
pub fn visit_furnished(props: &[Made], room: usize, visit: u64) -> bool {
    !props.iter().any(|p| {
        matches!(p.state, PropState::Asked | PropState::Making)
            && match p.room {
                Some(i) => i == room && p.until == visit,
                None => false,
            }
    })
}

/// The homes the built-in table has fixtures for.
fn t_homes() -> Vec<u32> {
    let mut homes: Vec<u32> = Vec::new();
    for f in &table().fixtures {
        if !homes.contains(&f.home) {
            homes.push(f.home);
        }
    }
    homes
}

impl Rooms {
    pub fn fixtures(&self) -> &Fixtures {
        &self.fixtures
    }

    /// The fixture flags; a change inside a home marks its hides dirty.
    pub fn fixtures_mut(&mut self) -> &mut Fixtures {
        &mut self.fixtures
    }

    /// For the entry: the player has asked to go into home `key`: its room's props are made
    /// now, before he is moved (no props appear in his view).
    pub fn prepare(&mut self, key: u32) {
        if let Some(i) = table().rooms.iter().position(|r| r.home == Some(key)) {
            self.prepare = Some((i, None));
        }
    }

    /// Drop only the timed-out door request. Another room may have been requested since.
    pub fn cancel_prepare(&mut self, key: u32) {
        if self
            .prepare
            .is_some_and(|(i, _)| table().rooms.get(i).and_then(|r| r.home) == Some(key))
        {
            self.prepare = None;
        }
    }

    /// Leave the claimed props to their owner from the next room visit and extras pass on.
    /// The host keeps that module's entities out of `Sight::objects`.
    pub fn set_claim(&mut self, claim: Claim) {
        self.claim = Some(claim);
    }

    /// The extras listed (diagnostics and tests).
    pub fn extra_list(&self) -> &[Extra] {
        &self.extras
    }

    pub fn extra_count(&self) -> usize {
        self.extras.len()
    }

    /// The maker thread, if resolved.
    pub fn maker(&self) -> Option<u32> {
        self.maker
    }

    /// A save's `f` lines were read: the flags replaced, the fixture extras of every home
    /// listed again at the next tick and the hides of the home he is in worked out again
    /// (shoprooms.rs `restore_fixtures`).
    pub fn restore_fixtures(&mut self, lines: &[String]) {
        self.fixtures.restore(lines);
        self.extras_init = false;
        self.hides_dirty = self.room.and_then(|i| table().rooms[i].home);
    }

    /// The room he is in, if any.
    pub fn room(&self) -> Option<usize> {
        self.room
    }

    /// The room index asked for by a door, if any (diagnostics and tests).
    pub fn prepare_key(&self) -> Option<usize> {
        self.prepare.map(|p| p.0)
    }

    /// Whether home `key`'s room is ready (its props made or given up); true for a home with
    /// no room.
    pub fn prepared(&self, key: u32) -> bool {
        let Some(i) = table().rooms.iter().position(|r| r.home == Some(key)) else {
            return true;
        };
        self.ready_room == i as u64 + 1
    }

    /// A home's fixture flags changed while he is inside: its group hides worked out again.
    pub fn hides_dirty(&mut self, home: u32) {
        self.hides_dirty = Some(home);
    }

    /// The props `home` should have while the player is in it, from now on, on a channel
    /// (shoprooms.rs `set_extras`): 0 the stash's pile, 1 the home's switchable fixtures.
    pub fn set_extras(&mut self, home: u32, channel: u8, list: &[Prop]) {
        self.extras
            .retain(|e| !(e.home == home && e.channel == channel));
        self.extras.extend(list.iter().map(|prop| Extra {
            home,
            channel,
            prop: *prop,
        }));
    }

    /// The grouped props visible at the home, as its channel-1 extras (shoprooms.rs
    /// `fixtures_to_extras`).
    pub fn fixtures_to_extras(&mut self, home: u32, gym: bool) {
        let flags = display_flags(self.fixtures.flags(home), gym);
        let list: Vec<Prop> = table()
            .fixtures
            .iter()
            .filter(|f| f.home == home && (flags >> f.group & 1 != 0) == f.installed)
            .map(|f| f.prop)
            .collect();
        self.set_extras(home, 1, &list);
    }

    pub fn props(&self) -> &[Made] {
        &self.props
    }

    pub fn is_our_prop(&self, e: Entity) -> bool {
        self.props
            .iter()
            .any(|p| p.entity == e && p.state == PropState::Made)
    }

    /// The maker's tick, every 100 ms: the room he is in, its props, hides and sets, then the
    /// extras. The host validates every intent again before applying it.
    pub fn tick(&mut self, now: u64, sight: &Sight, out: &mut Vec<Intent>) {
        if sight.me == [0; 2] {
            self.next_scan = now + 100;
            return;
        }
        if now < self.next_scan {
            return;
        }
        self.next_scan = now + 100;
        if !self.extras_init {
            // The built-in table's fixtures with a fresh save's flags, as v7's table() does.
            self.extras_init = true;
            let homes: Vec<u32> = t_homes();
            for h in homes {
                self.fixtures_to_extras(h, sight.gym_ready);
            }
        }
        let thread = sight.thread;
        // The maker: the thread whose program has the object task type (the host resolved it).
        if self.maker.is_none()
            && !self.stopped
            && let Some(m) = sight.maker.filter(|m| !self.dead_threads.contains(m))
        {
            self.maker = Some(m);
        }
        self.rooms(now, sight, out);
        self.sync_extras(now, sight);
        // The deletes, 1.5 s on: gone, or refused.
        if self.going.iter().any(|g| now >= g.2 + DELETE_CHECK_MS) {
            let mut gone_n = 0;
            let mut left = 0;
            self.going.retain(|g| {
                if now < g.2 + DELETE_CHECK_MS {
                    return true;
                }
                if (sight.exists)(g.0) {
                    left += 1;
                } else {
                    gone_n += 1;
                }
                false
            });
            self.deleted += gone_n;
            self.refused += left;
        }
        // The maker's script thread still there? (every 2 s)
        if let Some(m) = self.maker
            && now >= self.maker_checked + MAKER_CHECK_MS
        {
            self.maker_checked = now;
            if !sight.maker_alive {
                self.dead_threads.push(m);
                self.maker = None;
            }
        }
        let mine = self.maker == Some(thread)
            || self.props.iter().any(|p| {
                p.thread == thread
                    && matches!(
                        p.state,
                        PropState::Making | PropState::Late | PropState::Made
                    )
            });
        // The new maker takes over the props of a gone one (SET_ENTITY_AS_MISSION_ENTITY
        // makes the calling script their owner), so they can be deleted.
        if self.maker == Some(thread) {
            for p in self
                .props
                .iter_mut()
                .filter(|p| p.state == PropState::Made && self.dead_threads.contains(&p.thread))
            {
                out.push(Intent::MissionEntity(p.entity));
                p.thread = thread;
            }
        }
        if mine && !self.stopped {
            self.making(now, sight, out);
        }
        // The door waits on this visit. Hide-only rooms are ready at once.
        if let Some(i) = self.room {
            self.ready_room = if visit_furnished(&self.props, i, u64::from(self.cycles)) {
                i as u64 + 1
            } else {
                0
            };
        }
    }

    /// Which room he is in, its props asked, the shell's hides and sets (shoprooms.rs `rooms`).
    fn rooms(&mut self, now: u64, sight: &Sight, out: &mut Vec<Intent>) {
        let pos = sight.pos;
        let t = table();
        // A save loaded with the player inside a home's room (the first 20 s of the world).
        // The props are not in the save, and the title itself moves him out about 4 s after
        // the load: he is put at the home's door instead.
        if now < WORLD_START_MS
            && self.room.is_none()
            && self.began_in.is_none()
            && let Some(i) = (0..t.rooms.len()).find(|&i| {
                t.rooms[i].home.is_some() && dist(pos, t.rooms[i].at) < t.rooms[i].radius
            })
        {
            self.began_in = Some((i, WORLD_START_MS));
        }
        // Done once the door has been used.
        if self.began_in.is_some_and(|b| b.1 != 0)
            && (self.room.is_some() || self.prepare.is_some())
        {
            out.push(Intent::Freeze(sight.me, false));
            self.began_in = self.began_in.map(|b| (b.0, 0));
        }
        // Put at the door, and again every 2 s until he is there (up to 40 s), 60 s at most.
        if let Some((i, at)) = self.began_in.filter(|b| b.1 != 0 && now >= b.1) {
            let door = t.rooms[i].home.and_then(way_of).map(|w| WAYS[w].door());
            if at == WORLD_START_MS && dist(pos, t.rooms[i].at) < t.rooms[i].radius {
                // Still in the room (a story safehouse the title keeps him in): nothing to do.
                self.began_in = Some((i, 0));
            } else if let Some(door) = door {
                let there = flat(pos, [door[0], door[1], door[2]]) < 5.0;
                if there {
                    // Held still until the ground under the door is there.
                    if (sight.ground)([door[0], door[1], door[2]]) || now > 60_000 {
                        out.push(Intent::Freeze(sight.me, false));
                        self.began_in = Some((i, 0));
                    } else {
                        out.push(Intent::Freeze(sight.me, true));
                        self.began_in = Some((i, now + 1000));
                    }
                } else if now > 60_000 {
                    self.began_in = Some((i, 0));
                } else {
                    out.push(Intent::Put(sight.me, door));
                    out.push(Intent::Freeze(sight.me, true));
                    self.began_in = Some((i, now + 2000));
                }
            } else {
                self.began_in = Some((i, 0));
            }
        }
        let prep_now = self.prepare.map(|p| p.0);
        // The room he is in stays his until he is LEAVE_MARGIN beyond its circle. A room
        // bound to a home comes only through its door (prepare), not by walking near.
        let active = sight.inside;
        let arriving = sight.arriving;
        let visiting = |r: &Room| {
            !r.home.is_some_and(needs_ready_room) || active == r.home || arriving == r.home
        };
        let mut inside = self.room.filter(|&i| {
            i < t.rooms.len()
                && visiting(&t.rooms[i])
                && (dist(pos, t.rooms[i].at) < t.rooms[i].radius + LEAVE_MARGIN
                    || (t.rooms[i].home == Some(PENTHOUSE) && terrace(pos)))
        });
        if inside.is_none() {
            inside = (0..t.rooms.len()).find(|&i| {
                let r = &t.rooms[i];
                dist(pos, r.at) < r.radius
                    && visiting(r)
                    && (r.home.is_none()
                        || self.room == Some(i)
                        || prep_now == Some(i)
                        || (r.home.is_some_and(needs_ready_room) && active == r.home))
            });
        }
        // A room asked for by its door is "in" until the player arrives (or 20 s pass).
        if let Some((i, since)) = self.prepare.as_mut() {
            let t0 = *since.get_or_insert(now);
            if self.room == Some(*i) || !visiting(&t.rooms[*i]) || now > t0 + PREPARE_MS {
                self.prepare = None;
            } else if inside.is_none() {
                inside = Some(*i);
            }
        }
        match (self.room, inside) {
            (None, Some(i)) => {
                let r = &t.rooms[i];
                let (shell, ready) = (sight.shell)(r.at);
                // Props only into a shell that is there (ready), or after 8 s in the room anyway.
                let since = *self.away_since.get_or_insert(now);
                if !ready && (r.home.is_some_and(needs_ready_room) || now < since + NOT_READY_MS) {
                    return;
                }
                self.cycles += 1;
                let visit = u64::from(self.cycles);
                let mut id = self.next_id;
                let claim = self.claim;
                for p in r
                    .props
                    .iter()
                    .filter(|&p| !claim.is_some_and(|c| c(r, None, p)))
                {
                    self.props.push(Made {
                        id,
                        model: p.model,
                        at: p.at,
                        heading: p.heading,
                        nosnap: p.nosnap,
                        tilt: p.tilt,
                        since: now,
                        entity: [0; 2],
                        state: PropState::Asked,
                        room: Some(i),
                        until: visit,
                        thread: 0,
                        tries: 0,
                        extra: None,
                        channel: 0,
                    });
                    id = id.wrapping_add(1);
                }
                self.next_id = id;
                self.room = Some(i);
                self.away_since = None;
                self.entered = now;
                // The hides of this visit: the room's own and those of the home's groups on.
                self.hides = r.hides.clone();
                self.maphides = r.maphides.clone();
                // The gym's groups as displayed: off while the gym is unavailable this session.
                let flags =
                    display_flags(self.fixtures.flags(r.home.unwrap_or(0)), sight.gym_ready);
                for h in &r.group_hides {
                    if flags >> h.3 & 1 == 1 {
                        if h.2 {
                            self.maphides.push((h.0, h.1));
                        } else {
                            self.hides.push((h.0, h.1));
                        }
                    }
                }
                self.strip(sight, out);
                for &(model, radius) in &self.maphides {
                    out.push(Intent::HideModel {
                        at: r.at,
                        radius,
                        model,
                    });
                }
                // Again every 2 s for 60 s: a shell that was not ready when he came is
                // stripped as it streams in.
                self.strip_at = (1..=30).map(|k| now + k * 2000).collect();
                self.ready_at = ready.then_some(now);
                if !r.sets.is_empty() {
                    for &(set, on) in &r.sets {
                        out.push(Intent::EntitySet {
                            interior: shell,
                            set,
                            on,
                        });
                    }
                }
            }
            // Not away while its door is still bringing him in.
            (Some(i), None) if t.rooms[i].home.is_some() && sight.arriving == t.rooms[i].home => {
                self.away_since = None;
            }
            (Some(i), None) => {
                let since = *self.away_since.get_or_insert(now);
                if now >= since + AWAY_MS {
                    self.ready_room = 0;
                    let r = &t.rooms[i];
                    let (shell, _) = (sight.shell)(r.at);
                    for &(model, radius) in &self.maphides {
                        out.push(Intent::UnhideModel {
                            at: r.at,
                            radius,
                            model,
                        });
                    }
                    for (h, was) in self.stripped.drain(..) {
                        if (sight.exists)(h) {
                            out.push(Intent::Restore(h, was));
                        }
                    }
                    self.strip_at.clear();
                    self.maphides.clear();
                    if !r.sets.is_empty() {
                        for &(set, on) in &r.sets {
                            out.push(Intent::EntitySet {
                                interior: shell,
                                set,
                                on: !on,
                            });
                        }
                    }
                    self.room = None;
                    self.away_since = None;
                }
            }
            (Some(i), Some(_)) => {
                self.away_since = None;
                // The home's fixture flags changed while he is inside: its group hides worked
                // out again and applied now. A group turned off gives its objects back.
                let dirty = self.hides_dirty.take();
                if let Some(home) = dirty.filter(|h| t.rooms[i].home == Some(*h)) {
                    let r = &t.rooms[i];
                    let mut hides = r.hides.clone();
                    let mut maphides = r.maphides.clone();
                    let flags = display_flags(self.fixtures.flags(home), sight.gym_ready);
                    for h in &r.group_hides {
                        if flags >> h.3 & 1 == 1 {
                            if h.2 {
                                maphides.push((h.0, h.1));
                            } else {
                                hides.push((h.0, h.1));
                            }
                        }
                    }
                    let fewer = self.hides.iter().any(|h| !hides.contains(h));
                    if fewer {
                        for (h, was) in self.stripped.drain(..) {
                            if (sight.exists)(h) {
                                out.push(Intent::Restore(h, was));
                            }
                        }
                    }
                    for &(model, radius) in &self.maphides {
                        out.push(Intent::UnhideModel {
                            at: r.at,
                            radius,
                            model,
                        });
                    }
                    self.hides = hides;
                    self.maphides = maphides;
                    self.strip(sight, out);
                    for &(model, radius) in &self.maphides {
                        out.push(Intent::HideModel {
                            at: r.at,
                            radius,
                            model,
                        });
                    }
                }
                // A room not ready at the first passes: passes go on until it is (two minutes
                // at most) and for 10 s after.
                if self.strip_at.is_empty()
                    && self.ready_at.is_none()
                    && now < self.entered + 120_000
                {
                    self.strip_at.push(now + 2000);
                }
                if let Some(k) = self.strip_at.iter().position(|&t| now >= t) {
                    self.strip_at.remove(k);
                    self.strip(sight, out);
                    if self.ready_at.is_none() {
                        let (shell, ready) = (sight.shell)(t.rooms[i].at);
                        if shell != 0 && ready {
                            self.ready_at = Some(now);
                            while self.strip_at.len() < 6 {
                                let last = self.strip_at.last().copied().unwrap_or(now);
                                self.strip_at.push(last + 2000);
                            }
                        }
                    }
                    // The map hides made again until 10 s after the room's interior is ready.
                    if self.ready_at.is_none_or(|t| now < t + 10_000) {
                        let r = &t.rooms[i];
                        for &(model, radius) in &self.maphides {
                            out.push(Intent::UnhideModel {
                                at: r.at,
                                radius,
                                model,
                            });
                            out.push(Intent::HideModel {
                                at: r.at,
                                radius,
                                model,
                            });
                        }
                    }
                }
            }
            (None, None) => self.away_since = None,
        }
    }

    /// Takes out the shell's own objects of the hide lines (shoprooms.rs `strip`): those in
    /// the object pool within each line's radius of the room's middle, each by its handle.
    fn strip(&mut self, sight: &Sight, out: &mut Vec<Intent>) {
        let Some(r) = self.room.map(|i| &table().rooms[i]) else {
            return;
        };
        if self.hides.is_empty() {
            return;
        }
        for &(h, model, at) in sight.objects {
            if !self
                .hides
                .iter()
                .any(|x| x.0 == model && dist(at, r.at) < x.1)
                || at[2] < r.at[2] - 20.0
            {
                continue;
            }
            // The room's own props may be of a hidden model: never taken (by handle once
            // made, and by being at a prop's own spot while made).
            if h == [0; 2]
                || self.stripped.iter().any(|x| x.0 == h)
                || self.props.iter().any(|q| q.entity == h)
                || self
                    .props
                    .iter()
                    .any(|q| q.model == model && dist(q.at, at) < 0.15)
            {
                continue;
            }
            out.push(Intent::Strip(h, at));
            self.stripped.push((h, at));
        }
    }

    /// The extras of the home he is in against the props made for them: missing ones asked,
    /// unwanted ones sent away (shoprooms.rs `sync_extras`). The pile (channel 0) and the
    /// fixtures (channel 1) of the home he is in; an unavailable gym leaves its pieces out.
    fn sync_extras(&mut self, now: u64, sight: &Sight) {
        let home = sight.inside;
        // Wanted: the extras of the home he is in, the gym's pieces only while the gym is
        // available this session.
        let gym = sight.gym_ready;
        let claim = self.claim;
        let claimed = |e: &Extra| {
            claim.is_some_and(|c| {
                table()
                    .rooms
                    .iter()
                    .find(|r| r.home == Some(e.home))
                    .is_some_and(|r| c(r, Some(e.channel), &e.prop))
            })
        };
        let wanted = |e: &Extra| {
            Some(e.home) == home
                && !(e.channel == 1 && !gym && gym_piece(e.prop.model))
                && !claimed(e)
        };
        // A live extra no longer wanted (he left, the group went off, the gym is out) is sent
        // away: its until is now.
        // A failed extra stays in the list until it is no longer wanted: v7 asks such a
        // prop again every tick, which grows the list without bound.
        let held = |p: &Made| live(p, now) || (p.state == PropState::Failed && p.until > now);
        for p in self.props.iter_mut().filter(|p| p.extra.is_some()) {
            if held(p)
                && !self.extras.iter().any(|e| {
                    // The claim is the dearest test: last.
                    p.extra == Some(e.home)
                        && e.channel == p.channel
                        && e.prop.model == p.model
                        && e.prop.at == p.at
                        && wanted(e)
                })
            {
                p.until = now;
            }
        }
        let mut id = self.next_id;
        for e in self.extras.iter().filter(|e| wanted(e)) {
            let (k, w) = (e.home, e.prop);
            if !self
                .props
                .iter()
                .any(|p| p.extra.is_some() && held(p) && p.model == w.model && p.at == w.at)
            {
                self.props.push(Made {
                    id,
                    model: w.model,
                    at: w.at,
                    heading: w.heading,
                    nosnap: w.nosnap,
                    tilt: w.tilt,
                    since: now,
                    entity: [0; 2],
                    state: PropState::Asked,
                    room: None,
                    until: u64::MAX,
                    thread: 0,
                    tries: 0,
                    extra: Some(k),
                    channel: e.channel,
                });
                id = id.wrapping_add(1);
            }
        }
        self.next_id = id;
        self.props
            .retain(|p| p.extra.is_none() || p.state != PropState::Failed || p.until > now);
    }

    /// Polls, deletes when the room is left, and one new creation per call inside the
    /// entity-table guard (shoprooms.rs `props`).
    fn making(&mut self, now: u64, sight: &Sight, out: &mut Vec<Intent>) {
        let thread = sight.thread;
        let mut refused_here = false;
        let active = self.room;
        let visit = u64::from(self.cycles);
        // Polls.
        for p in self.props.iter_mut().filter(|p| {
            matches!(p.state, PropState::Making | PropState::Late) && p.thread == thread
        }) {
            let made = sight
                .made
                .iter()
                .find(|(id, _)| *id == p.id)
                .map(|(_, e)| *e);
            let faulted = sight.faulted.contains(&p.id);
            let refused = sight.refused.contains(&p.id);
            let done = made.is_some() || faulted || refused;
            // 6 s at most: a model that does not stream skips its prop (never blocks); its
            // task is kept and polled (Late) up to 120 s.
            if !done && p.state == PropState::Making && now > p.since + LATE_MS {
                p.state = PropState::Late;
                self.failed += 1;
                continue;
            }
            if p.state == PropState::Late {
                if !done && now <= p.since + GIVE_UP_MS {
                    continue;
                }
                let entity = made.unwrap_or([0; 2]);
                let exists = entity != [0; 2] && (sight.exists)(entity);
                if !exists {
                    p.state = PropState::Failed;
                } else if (active.is_some() && active == p.room && p.until == visit)
                    || (p.room.is_none() && p.until > now)
                {
                    out.push(Intent::PlaceProp {
                        entity,
                        prop: p.prop(),
                    });
                    p.entity = entity;
                    p.state = PropState::Made;
                    self.made += 1;
                    self.failed -= 1;
                } else {
                    out.push(Intent::DeleteProp(entity));
                    self.going.push((entity, p.model, now));
                    p.state = PropState::Deleted;
                }
                continue;
            }
            if !done {
                continue;
            }
            let entity = made.unwrap_or([0; 2]);
            let exists = entity != [0; 2] && (sight.exists)(entity);
            if !faulted && !refused && exists {
                out.push(Intent::PlaceProp {
                    entity,
                    prop: p.prop(),
                });
                p.entity = entity;
                p.state = PropState::Made;
                self.made += 1;
            } else if !faulted && entity == [0; 2] && now < p.since + REFUSED_MS && p.tries < TRIES
            {
                // Refused at once (no instance on this thread may own entities): asked
                // again, on another thread.
                refused_here = true;
                p.state = PropState::Asked;
            } else {
                p.state = PropState::Failed;
                self.failed += 1;
            }
        }
        // Deletes when the room is left (also of props asked but not made).
        let room = self.room;
        if self
            .props
            .iter()
            .any(|p| matches!(p.state, PropState::Made | PropState::Asked) && gone(p, room, now))
        {
            for p in self
                .props
                .iter_mut()
                .filter(|p| p.state == PropState::Made && p.thread == thread && gone(p, room, now))
            {
                out.push(Intent::DeleteProp(p.entity));
                self.going.push((p.entity, p.model, now));
                p.state = PropState::Deleted;
            }
            for p in self
                .props
                .iter_mut()
                .filter(|p| p.state == PropState::Asked && gone(p, room, now))
            {
                p.state = PropState::Deleted;
            }
            // What is still being made stays (its result is deleted when it lands).
            self.props
                .retain(|p| !matches!(p.state, PropState::Deleted | PropState::Failed));
        }
        if refused_here {
            if let Some(m) = self.maker.take() {
                self.dead_threads.push(m);
            }
            return;
        }
        if self.maker != Some(thread) {
            return;
        }
        // Props whose model the game does not have are skipped.
        for p in self
            .props
            .iter_mut()
            .filter(|p| p.state == PropState::Asked && p.tries == 0)
        {
            if sight.unknown.contains(&p.model) {
                p.state = PropState::Failed;
                self.failed += 1;
            }
        }
        // The guard on the title's table of script entities: a request goes out only while
        // the entries in use, our requests still out and this one leave RESERVE_FOR_GAME free.
        // Furniture (a room's own props) goes before another module's props (the pile).
        let room_first = self
            .props
            .iter()
            .position(|p| p.state == PropState::Asked && (p.extra.is_none() || p.channel == 1))
            .or_else(|| self.props.iter().position(|p| p.state == PropState::Asked));
        if let (Some(_), Some((in_use, capacity))) = (room_first, sight.table) {
            if capacity > 0 && in_use + 1 > capacity as i32 - RESERVE_FOR_GAME {
                self.guard_refusing = true;
                return;
            }
            self.guard_refusing = false;
        }
        // One new creation per call.
        if let Some(p) = room_first.and_then(|i| self.props.get_mut(i)) {
            let mut prop = p.prop();
            prop.at = make_spot(&table().rooms, p.at);
            out.push(Intent::AskProp { id: p.id, prop });
            p.since = now;
            p.thread = thread;
            p.tries += 1;
            p.state = PropState::Making;
        }
    }
}

/// The gym's pieces (shoprooms.rs `GYM_PIECES`): an unavailable gym leaves them out.
pub const GYM_PIECES: [&str; 4] = [
    "prop_am_weight_bell_01b",
    "prop_am_weight_bell_01d",
    "prop_am_gym_treadmill_01a",
    "prop_am_weight_bench_01a",
];

pub fn gym_piece(model: u64) -> bool {
    static KEYS: OnceLock<[u64; 4]> = OnceLock::new();
    let keys = KEYS.get_or_init(|| GYM_PIECES.map(model_key));
    keys.contains(&model)
}
