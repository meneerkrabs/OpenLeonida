#![allow(dead_code, unused_imports)]

use pandamart_homes::*;
use pandamart_wallet::{Funds, Wallet};

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};

pub fn at(ms: u64) -> Frame {
    Frame { owner: OWNER, ms }
}

pub fn funded(cash: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme: 0 }).unwrap()
}

pub fn funded_with(cash: u32, buckme: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme }).unwrap()
}

/// A save's state lines.
pub fn lines(text: &str) -> Vec<String> {
    text.lines().map(str::to_owned).collect()
}

pub fn offers(out: &[Intent], source: Source) -> Vec<Option<(f32, Line)>> {
    out.iter()
        .filter_map(|i| match i {
            Intent::Offer(s, l) if *s == source => Some(*l),
            _ => None,
        })
        .collect()
}

pub fn last_offer(out: &[Intent], source: Source) -> Option<Option<(f32, Line)>> {
    offers(out, source).last().copied()
}

pub fn has(out: &[Intent], i: Intent) -> bool {
    out.contains(&i)
}

pub fn shells_of(pos: Point) -> Option<(Point, u32)> {
    SHELLS
        .get_or_init(|| {
            WAYS.iter()
                .enumerate()
                .map(|(i, w)| {
                    let p = w.inside();
                    (
                        [p[0], p[1], p[2]],
                        KNOWN
                            .get(i)
                            .copied()
                            .flatten()
                            .unwrap_or(0x100_0000 + i as u32),
                    )
                })
                .collect()
        })
        .iter()
        .find(|(p, _)| flat(*p, pos) < 60.0 && (p[2] - pos[2]).abs() < 30.0)
        .copied()
}

/// A shell at each way's inside place (the ids are the ones the logs name where known, else
/// invented for the test), built from the ways the first time.
static SHELLS: std::sync::OnceLock<Vec<(Point, u32)>> = std::sync::OnceLock::new();

/// The shells the logs name, by way index.
const KNOWN: [Option<u32>; 34] = {
    let mut k = [None; 34];
    k[18] = Some(0x2a7801); // Pegassi Penthouse
    k[24] = Some(0x9ea01); // Vice Seven Condo
    k[31] = Some(0x53f01); // Vice Seven Sky Loft
    k[32] = Some(0x38701); // Star Point
    k[33] = Some(0x99a01); // Little Cuba Upstairs
    k[28] = Some(0x504d0101); // Belville
    k[29] = Some(0x60901); // East Grace
    k[30] = Some(0x18101); // Gellhorn Motor Lodge
    k
};

pub fn shell_of_way(i: usize) -> u32 {
    SHELLS.get_or_init(|| {
        WAYS.iter()
            .enumerate()
            .map(|(i, w)| {
                let p = w.inside();
                (
                    [p[0], p[1], p[2]],
                    KNOWN
                        .get(i)
                        .copied()
                        .flatten()
                        .unwrap_or(0x100_0000 + i as u32),
                )
            })
            .collect()
    })[i]
        .1
}

/// The fake host: every reading the cores ask for, and the effect of every intent, as a
/// script tick's owner would apply them. Nothing here is the title; it is the contract.
#[derive(Default)]
pub struct World {
    pub now: u64,
    pub me: Entity,
    pub pos: Point,
    pub in_vehicle: bool,
    pub owned: Vec<u32>,
    pub ready: bool,
    pub pressed: bool,
    pub any_game_prompt: bool,
    pub gym_ready: bool,
    pub gym_set_live: bool,
    pub ready_interiors: Vec<u32>,
    pub here: u32,
    pub belville_shell: u32,
    pub scene_ok: bool,
    pub scene_loaded: bool,
    pub thread: u32,
    pub maker: Option<u32>,
    pub maker_alive: bool,
    /// Live objects the host made for us: entity, model, place.
    pub objects: Vec<(Entity, u64, Point)>,
    pub deleted: Vec<Entity>,
    /// Objects made since the last step, by request id.
    pub made: Vec<(u32, Entity)>,
    pub faulted: Vec<u32>,
    pub refused: Vec<u32>,
    pub unknown: Vec<u64>,
    /// Models the host cannot stream: asks for them are never answered.
    pub slow: Vec<u64>,
    /// Whether the next ask is refused at once (no instance on this thread may own entities).
    pub refuse_next: bool,
    /// Every request refused at once so far.
    pub refused_total: u32,
    pub next_entity: u64,
    pub ground: bool,
    pub table: Option<(i32, u32)>,
    pub table_used: i32,
    // Staff.
    pub staff_made: Vec<(usize, Entity)>,
    pub staff_faulted: Vec<usize>,
    /// Whether the next staff task fails (the host's task returns no entity).
    pub staff_fault_next: bool,
    pub staff_faulted_total: u32,
    /// A staff task that never lands (the title's creation under way).
    pub staff_hold: bool,
    /// The interior the staff are read in (None: the player's).
    pub staff_interior: Option<u32>,
    pub staff: Vec<Entity>,
    pub scenarios: Vec<Entity>,
    pub spawn_allowed: bool,
    // Life.
    pub on_foot: bool,
    pub wanted: bool,
    pub in_combat: bool,
    pub interaction_target: bool,
    pub faded_out: bool,
    pub writes: u64,
    pub clock: (u32, u32),
    pub health: i32,
    pub max_health: u32,
    pub stamina: f32,
    pub max_stamina: f32,
    pub b_down: bool,
    pub chooser: [bool; 4],
    pub beds: Vec<(u64, Point, bool)>,
    // Stash.
    pub stash_pile_made: bool,
    // Applied intents of the last step, for the tests.
    pub applied: Vec<Intent>,
}

impl World {
    pub fn new(owned: &[u32]) -> Self {
        Self {
            me: [1, 1],
            thread: 77,
            maker: Some(77),
            maker_alive: true,
            ready: true,
            on_foot: true,
            ground: true,
            max_health: 200,
            health: 100,
            max_stamina: 100.0,
            stamina: 40.0,
            table: Some((0, 256)),
            spawn_allowed: true,
            scene_ok: true,
            owned: owned.to_vec(),
            ready_interiors: (0..WAYS.len()).map(shell_of_way).collect(),
            ..Self::default()
        }
    }

    pub fn enter_shell(&mut self, shell: u32) {
        self.here = shell;
    }

    pub fn interior_at(&self, p: Point) -> u32 {
        shells_of(p).map_or(0, |(_, s)| s)
    }

    pub fn interior_ready(&self, i: u32) -> bool {
        self.ready_interiors.contains(&i)
    }

    pub fn count(&self, key: u32) -> bool {
        self.owned.contains(&key)
    }

    pub fn exists(&self, e: Entity) -> bool {
        self.objects.iter().any(|(x, _, _)| *x == e) || self.staff.contains(&e)
    }

    /// The host applies one intent as the script tick would, and reads its effect back.
    fn apply(&mut self, i: Intent) {
        self.applied.push(i);
        match i {
            Intent::Put(e, p) => {
                if e == self.me {
                    self.pos = [p[0], p[1], p[2]];
                    self.here = self.interior_at(self.pos);
                }
            }
            Intent::AskProp { id, prop } => {
                if self.unknown.contains(&prop.model) || self.slow.contains(&prop.model) {
                    return;
                }
                // Refused at once: no instance on this thread may own entities (the next ask).
                if self.refuse_next {
                    self.refuse_next = false;
                    self.refused.push(id);
                    self.refused_total += 1;
                    return;
                }
                self.next_entity += 1;
                let e = [3, self.next_entity];
                self.objects.push((e, prop.model, prop.at));
                self.made.push((id, e));
                self.table_used += 1;
            }
            Intent::PlaceProp { entity, prop } => {
                if let Some(o) = self.objects.iter_mut().find(|(x, _, _)| *x == entity) {
                    o.2 = prop.at;
                }
            }
            Intent::DeleteProp(e) => {
                self.objects.retain(|(x, _, _)| *x != e);
                self.deleted.push(e);
            }
            Intent::Strip(e, at) => {
                if let Some(o) = self.objects.iter_mut().find(|(x, _, _)| *x == e) {
                    o.2 = at;
                }
            }
            Intent::Restore(e, at) => {
                if let Some(o) = self.objects.iter_mut().find(|(x, _, _)| *x == e) {
                    o.2 = at;
                }
            }
            Intent::AskStaff { post, .. } => {
                if !self.spawn_allowed {
                    return;
                }
                if self.staff_fault_next {
                    self.staff_fault_next = false;
                    self.staff_faulted.push(post);
                    self.staff_faulted_total += 1;
                    return;
                }
                self.next_entity += 1;
                let e = [5, self.next_entity];
                self.staff.push(e);
                if !self.staff_hold {
                    self.staff_made.push((post, e));
                }
            }
            Intent::DeleteStaff(e) => {
                self.staff.retain(|x| *x != e);
                self.scenarios.retain(|x| *x != e);
            }
            Intent::Scenario { entity, .. } => self.scenarios.push(entity),
            Intent::NormalExit(e) | Intent::ClearTasks(e, _) => self.scenarios.retain(|x| *x != e),
            Intent::DeleteAmbient(e) => self.staff.retain(|x| *x != e),
            Intent::FadeOut => self.faded_out = true,
            Intent::FadeRevoke => self.faded_out = false,
            Intent::Chooser(on) => self.chooser = [on; 4],
            Intent::Heal(e) => {
                if e == self.me {
                    self.health = self.max_health as i32;
                }
            }
            Intent::RestoreStamina(e) => {
                if e == self.me {
                    self.stamina = self.max_stamina;
                }
            }
            Intent::Meal(e) => {
                if e == self.me {
                    self.health = self.max_health as i32;
                }
            }
            Intent::AddClock(h, m) => {
                let total = (self.clock.0 * 60 + self.clock.1 + h * 60 + m) % (24 * 60);
                self.clock = (total / 60, total % 60);
            }
            _ => {}
        }
    }

    /// One 100 ms step of the script tick: the host answers every intent. The results of the
    /// previous step were read by the cores before this call, so they are dropped here and
    /// this step's effects are what the next step reads.
    pub fn step(&mut self, out: Vec<Intent>) -> Vec<Intent> {
        self.applied.clear();
        // A refusal the core has now read: the host's object task moves to another thread, as
        // v7's maker does when a thread may not own entities.
        if !self.refused.is_empty() {
            self.thread += 1;
            self.maker = Some(self.thread);
        }
        self.made.clear();
        self.staff_made.clear();
        self.faulted.clear();
        self.staff_faulted.clear();
        self.refused.clear();
        self.now += 100;
        for i in out {
            self.apply(i);
        }
        std::mem::take(&mut self.applied)
    }

    pub fn doors(&self) -> &'static [pandamart_homes::doors::LiveDoor] {
        &[]
    }
}

/// The host's readings for one step, with the closures kept alive for the body:
/// `with_entry_sight!(world, |sight| core.tick(frame, sight, ...))`.
macro_rules! with_entry_sight {
    ($w:expr, $body:expr) => {{
        let interior_at = |p: pandamart_homes::Point| $w.interior_at(p);
        let interior_ready = |i: u32| $w.interior_ready(i);
        let count = |k: u32| $w.count(k);
        let door_status = |_: &pandamart_homes::doors::Door,
                           _: &[pandamart_homes::Intent]|
         -> Option<pandamart_homes::doors::DoorStatus> { None };
        let sight = pandamart_homes::entry::Sight {
            me: $w.me,
            pos: $w.pos,
            in_vehicle: $w.in_vehicle,
            interior_at: &interior_at,
            interior_of_me: $w.here,
            interior_ready: &interior_ready,
            scene_loaded: $w.scene_loaded,
            scene_ok: $w.scene_ok,
            count: &count,
            ready: $w.ready,
            pressed: $w.pressed,
            gym_set_live: $w.gym_set_live,
            any_game_prompt: $w.any_game_prompt,
            belville_shell: $w.belville_shell,
            doors: $w.doors(),
            door_status: &door_status,
        };
        $body(&sight)
    }};
}

macro_rules! with_room_sight {
    ($w:expr, $inside:expr, $arriving:expr, $body:expr) => {{
        let shell = |p: pandamart_homes::Point| {
            let s = $w.interior_at(p);
            (s, s != 0 && $w.interior_ready(s))
        };
        let exists = |e: pandamart_homes::Entity| $w.exists(e);
        let ground = |_: pandamart_homes::Point| $w.ground;
        let sight = pandamart_homes::room::Sight {
            me: $w.me,
            pos: $w.pos,
            thread: $w.thread,
            maker: $w.maker,
            maker_alive: $w.maker_alive,
            inside: $inside,
            arriving: $arriving,
            shell: &shell,
            exists: &exists,
            table: $w.table.map(|(used, cap)| (used + $w.table_used, cap)),
            made: &$w.made,
            faulted: &$w.faulted,
            refused: &$w.refused,
            unknown: &$w.unknown,
            gym_ready: $w.gym_ready,
            objects: &$w.objects,
            orphans: 0,
            ground: &ground,
        };
        $body(&sight)
    }};
}

macro_rules! with_staff_sight {
    ($w:expr, $room_home:expr, $inside:expr, $body:expr) => {{
        let exists = |e: pandamart_homes::Entity| $w.exists(e);
        let interior_of = |_: pandamart_homes::Entity| $w.staff_interior.unwrap_or($w.here);
        let using_scenario = |e: pandamart_homes::Entity| $w.scenarios.contains(&e);
        let books: Option<&[(u32, bool, u32)]> = None;
        let sight = pandamart_homes::staff::Sight {
            me: $w.me,
            pos: $w.pos,
            maker: $w.maker,
            room_home: $room_home,
            inside: $inside,
            here: $w.here,
            exists: &exists,
            interior_of: &interior_of,
            using_scenario: &using_scenario,
            made: &$w.staff_made,
            faulted: &$w.staff_faulted,
            spawn_allowed: $w.spawn_allowed,
            gym_set_live: $w.gym_set_live,
            health: $w.health,
            max_health: $w.max_health,
            books,
        };
        $body(&sight)
    }};
}

pub(crate) use with_entry_sight;
pub(crate) use with_room_sight;
pub(crate) use with_staff_sight;

use pandamart_homes::entry::Entry;
use pandamart_homes::room::Rooms;
use pandamart_homes::way::*;

/// Entry and rooms driven together, 100 ms a step, with the host applying every intent.
pub struct Sim {
    pub w: World,
    pub entry: Entry,
    pub rooms: Rooms,
    pub staff: pandamart_homes::staff::Staff,
    pub deeds: Deeds,
    pub all: Vec<Intent>,
    pub trace: bool,
}

impl Sim {
    pub fn new(owned: &[u32]) -> Self {
        let mut w = World::new(owned);
        w.now = 0;
        Self {
            w,
            entry: Entry::default(),
            rooms: Rooms::default(),
            staff: pandamart_homes::staff::Staff::default(),
            deeds: Deeds::default(),
            all: Vec::new(),
            trace: false,
        }
    }
    /// The home of the room he is in.
    pub fn room_home(&self) -> Option<u32> {
        self.rooms
            .room()
            .and_then(|i| pandamart_homes::room::table().rooms[i].home)
    }
    pub fn at(&mut self, pos: Point) {
        self.w.pos = pos;
        self.w.here = self.w.interior_at(pos);
    }
    pub fn step(&mut self) -> Vec<Intent> {
        let now = self.w.now;
        let mut out = Vec::new();
        with_entry_sight!(self.w, |sight| self.entry.tick(
            at(now),
            sight,
            &self.deeds,
            &mut self.rooms,
            &mut out
        ));
        let inside = self.entry.inside_home();
        let arriving = self.entry.entering_home();
        with_room_sight!(self.w, inside, arriving, |sight| self
            .rooms
            .tick(now, sight, &mut out));
        let room_home = self.room_home();
        let fixtures = self.rooms.fixtures();
        with_staff_sight!(self.w, room_home, inside, |sight| self
            .staff
            .tick(now, sight, fixtures, &mut out));
        let applied = self.w.step(out);
        if self.trace {
            println!("{} {:?} {:?}", now, self.entry.at, applied);
        }
        self.all.extend_from_slice(&applied);
        applied
    }
    pub fn run(&mut self, steps: usize) {
        for _ in 0..steps {
            self.step();
        }
    }
    pub fn run_until(&mut self, done: impl Fn(&Sim) -> bool, max: usize) -> usize {
        let mut n = 0;
        while !done(self) && n < max {
            self.step();
            n += 1;
        }
        n
    }
    /// Enter the owned home through its door (the approach threshold) and wait until the
    /// visit is Inside.
    pub fn enter(&mut self, key: u32) -> usize {
        let d = WAYS[way_of(key).unwrap()].door();
        self.at([d[0], d[1], d[2] + 0.7]);
        self.step();
        self.w.pressed = true;
        let n = self.run_until(|s| matches!(s.entry.at, Where::Entering { .. }), 10);
        self.w.pressed = false;
        let m = self.run_until(|s| matches!(s.entry.at, Where::Inside { .. }), 600);
        n + m
    }
}

pub fn entering(s: &Sim) -> bool {
    matches!(s.entry.at, Where::Entering { .. })
}
pub fn inside(s: &Sim) -> bool {
    matches!(s.entry.at, Where::Inside { .. })
}
pub fn leaving(s: &Sim) -> bool {
    matches!(s.entry.at, Where::Leaving { .. })
}
pub fn outside(s: &Sim) -> bool {
    s.entry.at == Where::Outside
}
