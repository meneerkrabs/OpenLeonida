//! Delivery correction and berth recall of shopwater.rs. My Vehicles owns the purchase, fee,
//! driver and spawn. Only a newly deployed, serial-verified personal watercraft is eligible for
//! one automatic correction. An owner can explicitly recall an existing boat to their dock.
//! Nothing here moves the player or spawns a craft; the host applies intents and reads back.
use crate::*;
use pandamart_vehicles::Guid;

/// A live hull of the player's inventory: its GUID words and catalogue spec.
pub type Order = (Guid, u32);
/// Water depth and footprint at a candidate landing: `Some(top)` when clear, else `None`.
pub type Clearance<'a> = dyn FnMut(Point, f32) -> Option<f32> + 'a;

/// A fresh personal delivery arms a correction for this long; a Request within it blocks a recall.
pub const DROP_WINDOW: u64 = 30_000;
/// A first appearance after a Request is watched for this long.
pub const FIRST_APPEARANCE_MS: u64 = 9000;
/// Two dry samples at least this apart, of the same handle within 0.6 m, within 4 s.
pub const DRY_SPACING_MS: u64 = 1_000;
pub const DRY_DRIFT_M: f32 = 0.6;
pub const DRY_SPAN_MS: u64 = 4_000;
/// The readback after a move may differ this much from the landing.
pub const READBACK_M: f32 = 2.0;
/// v7's population type of the game's own personal-vehicle delivery.
pub const DELIVERY_POPULATION: u32 = 8;
/// A recall scans this far around the player for the hull.
pub const RECALL_SCAN_M: f32 = 25_000.0;

pub const BOATS: [(u32, &str); 7] = [
    (0x4100_255f, "dinghy"),
    (0x3699_e536, "marquis"),
    (0x1499_747f, "seashark"),
    (0x090e_2137, "squalo"),
    (0xaa1f_d368, "submersible"),
    (YACHTS[0].key, YACHTS[0].model),
    (YACHTS[1].key, YACHTS[1].model),
];

pub fn catalogue_boat(model: &str) -> bool {
    BOATS
        .iter()
        .any(|(_, name)| model.eq_ignore_ascii_case(name))
}

pub fn boat_spec(key: u32) -> bool {
    BOATS.iter().any(|b| b.0 == key)
}

/// A vehicle near the player, as the clearance of a landing sees it.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Near {
    pub model: u64,
    pub at: Point,
    pub entry: usize,
}

/// What the host observed of one hull on this tick.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Facts {
    pub wet: bool,
    /// GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS; -1 when the game answers nonsense.
    pub seats: i32,
    pub attached: bool,
    /// Any seat from the driver's (-1) up has a ped.
    pub occupied: bool,
    pub speed: f32,
    /// A solid street or bank above the local surface (`on_land` of the map rays).
    pub solid: bool,
    pub mission: bool,
    pub population: u32,
}

impl Facts {
    pub fn unoccupied(&self) -> bool {
        (0..=16).contains(&self.seats) && !self.attached && !self.occupied
    }
    /// An attached, occupied or moving boat cannot be a stranded drop.
    pub fn unattended(&self) -> bool {
        self.unoccupied() && self.speed.abs() <= 0.4
    }
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum Decision {
    Wait,
    Leave,
    Correct,
}

/// A delivery being watched for a correction.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Drop {
    pub born: Option<Entity>,
    pub order: Order,
    pub until: u64,
    dry: Option<(Entity, Point, u64)>,
}

impl Drop {
    pub fn new(order: Order, until: u64) -> Self {
        Self {
            born: None,
            order,
            until,
            dry: None,
        }
    }

    /// Two independent dry checks. Never re-arm on a different handle, an occupied or moving
    /// craft, a wet sample or a later beaching.
    pub fn sample(&mut self, now: u64, h: Entity, pos: Point, eligible: bool) -> Decision {
        if now >= self.until || !eligible || !pos.iter().all(|x| x.is_finite()) {
            return Decision::Leave;
        }
        match self.dry {
            None => {
                self.dry = Some((h, pos, now));
                Decision::Wait
            }
            Some((first, at, t))
                if first != h
                    || dist(pos, at) > DRY_DRIFT_M
                    || now.saturating_sub(t) > DRY_SPAN_MS =>
            {
                Decision::Leave
            }
            Some((_, _, t)) if now < t + DRY_SPACING_MS => Decision::Wait,
            Some(_) => Decision::Correct,
        }
    }
}

/// State kept between registrations so the per-tick paths do not allocate.
#[derive(Default)]
pub struct Watch {
    /// The save generation `refresh` last ran under; a different one drops everything.
    generation: Option<u64>,
    personal: Vec<Order>,
    visits: Visits,
    parked: Vec<Order>,
    waiting: Vec<Drop>,
    active: Vec<Order>,
    scratch: Vec<Order>,
}

/// The Request's visit and the buffer its successor reuses.
#[derive(Default)]
struct Visits {
    current: Option<Visit>,
    pool: Vec<Order>,
}

impl Visits {
    /// Drop the visit, keeping its buffer for the next Request.
    fn drop(&mut self) {
        if let Some(v) = self.current.take() {
            self.pool = v.absent;
        }
    }

    fn update(
        &mut self,
        personal: &[Order],
        listed: &[Order],
        now: u64,
        player: Point,
        away: bool,
        closed: u64,
    ) {
        if !listed.is_empty() {
            if self.current.is_none() {
                let mut absent = std::mem::take(&mut self.pool);
                absent.clear();
                absent.extend_from_slice(listed);
                self.current = Some(Visit {
                    at: player,
                    last: now,
                    absent,
                    samples: 0,
                    dispatch: None,
                });
            }
            let v = self.current.as_mut().expect("just inserted");
            if v.dispatch.is_some() || now.saturating_sub(v.last) > 3000 || dist(v.at, player) > 5.0
            {
                self.drop();
                return;
            }
            v.last = now;
            v.samples = v.samples.saturating_add(1);
            v.absent.retain(|o| listed.contains(o));
        } else if let Some(v) = self.current.as_mut() {
            if !away
                || closed == 0
                || closed < v.last
                || now.saturating_sub(closed) > 4500
                || closed.saturating_sub(v.last) > 3000
                || v.samples < 2
                || dist(v.at, player) > 5.0
            {
                self.drop();
            } else {
                v.dispatch = Some(closed);
                v.absent.retain(|o| personal.contains(o));
            }
        }
    }
}

struct Visit {
    at: Point,
    last: u64,
    samples: u8,
    absent: Vec<Order>,
    dispatch: Option<u64>,
}

/// Which phone screen is open: My Vehicles lists the personal craft, Away closes the app.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Screen {
    MyVehicles,
    Away,
    Other,
}

/// What the world should do with a polled hull.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Correction {
    None,
    /// The title already delivered it in water: associate it for crew and decor without moving
    /// it. `collect` adds it to the map's Boat collection.
    Left {
        yacht: Option<usize>,
        collect: bool,
    },
    /// Move the existing handle to this landing and read it back within [`READBACK_M`].
    Move {
        at: Point,
        yaw: f32,
        location: &'static str,
    },
    /// No clear water nearby: "Request your boat near a marina." Never force a move.
    Refused,
}

impl Watch {
    /// Reset with registration on every save generation or player inventory change.
    pub fn reset(&mut self, generation: u64) {
        if self.generation != Some(generation) {
            self.generation = Some(generation);
            self.personal.clear();
            self.visits.drop();
            self.parked.clear();
            self.waiting.clear();
        }
    }

    /// Supplied after registration validated the inventory, parent, item, property, slot,
    /// vehicle serial and purchase count: `(guid, spec, personal)` of every boat owned. Runs
    /// under the frame's save generation; a new one drops the watch first. Reuses its storage.
    pub fn refresh(&mut self, f: Frame, cars: impl IntoIterator<Item = (Guid, u32, bool)>) {
        self.reset(f.owner.generation);
        let now = f.ms;
        // `parked` still holds the previous registration until the new one is compared.
        self.active.clear();
        self.scratch.clear();
        for (guid, key, personal) in cars {
            if boat_spec(key) {
                if personal {
                    self.active.push((guid, key));
                } else {
                    self.scratch.push((guid, key));
                }
            }
        }
        self.waiting
            .retain(|d| now < d.until && self.active.contains(&d.order));
        // Personal storage can already hold the requested craft: only a copy that was parked
        // last time, is active now and not yet expected arms one correction.
        for i in 0..self.active.len() {
            let order = self.active[i];
            if self.parked.contains(&order)
                && !self.scratch.contains(&order)
                && !self.expects(order.0, order.1)
            {
                self.waiting.push(Drop::new(order, now + DROP_WINDOW));
            }
        }
        std::mem::swap(&mut self.personal, &mut self.active);
        self.active.clear();
        std::mem::swap(&mut self.parked, &mut self.scratch);
        self.scratch.clear();
    }

    /// Personal storage can already hold the requested craft. An ordinary close or a reload
    /// must never arm a boat already parked by the player.
    pub fn phone(
        &mut self,
        f: Frame,
        player: Point,
        screen: Screen,
        listed: &[Order],
        closed: u64,
    ) {
        self.reset(f.owner.generation);
        let now = f.ms;
        if self.personal.is_empty() {
            self.visits.drop();
            return;
        }
        self.scratch.clear();
        if screen == Screen::MyVehicles {
            self.scratch
                .extend(listed.iter().copied().filter(|o| self.personal.contains(o)));
        }
        let Self {
            visits,
            personal,
            scratch,
            ..
        } = self;
        visits.update(
            personal,
            scratch,
            now,
            player,
            screen == Screen::Away,
            closed,
        );
    }

    /// A Request's first appearance of an order that was absent while browsing; the poll's gate.
    pub fn first_appearance(&mut self, order: Order) -> bool {
        let Some(v) = &mut self.visits.current else {
            return false;
        };
        if !v.absent.contains(&order) {
            return false;
        }
        // Seeing a boat while browsing excludes it from this entire request.
        v.absent.retain(|o| *o != order);
        if v.dispatch.is_none() {
            return false;
        }
        self.visits.drop();
        true
    }

    pub fn pending(&self) -> bool {
        !self.waiting.is_empty()
            || self
                .visits
                .current
                .as_ref()
                .is_some_and(|v| !v.absent.is_empty())
    }

    pub fn expects(&self, guid: Guid, key: u32) -> bool {
        self.waiting.iter().any(|d| d.order == (guid, key))
            || self
                .visits
                .current
                .as_ref()
                .is_some_and(|v| v.absent.contains(&(guid, key)))
    }

    pub fn waiting(&self) -> &[Drop] {
        &self.waiting
    }

    /// The delivery watcher's poll of one verified live handle (see [`Polling`]).
    pub fn poll(&mut self, p: &mut Polling) -> Correction {
        let Polling {
            f,
            ready,
            order,
            hull: h,
            player,
            pos,
            facts,
            near,
            clear,
        } = p;
        let (f, ready, order, h, player, pos, facts, near) =
            (*f, *ready, *order, *h, *player, *pos, *facts, *near);
        self.reset(f.owner.generation);
        if !self.waiting.iter().any(|d| d.order == order) {
            if !self.first_appearance(order) {
                return Correction::None;
            }
            // Extra to the live handle, personal inventory, serial, model and item checks.
            if !facts.mission || facts.population != DELIVERY_POPULATION {
                return Correction::None;
            }
            self.waiting
                .push(Drop::new(order, f.ms + FIRST_APPEARANCE_MS));
        }
        let Some(i) = self.waiting.iter().position(|d| d.order == order) else {
            return Correction::None;
        };
        let key = order.1;
        let yacht = YACHTS.iter().position(|y| y.key == key);
        // The first pose can be a placeholder at the player's feet, wet even for the road drop.
        // Verify occupants now, then sample terrain once the game has placed the same hull.
        let first = self.waiting[i].born;
        if first.is_none() {
            self.waiting[i].born = Some(h);
            if facts.unoccupied() {
                return Correction::None;
            }
        }
        let empty = first.is_none_or(|seen| seen == h) && facts.unattended();
        let eligible = empty && facts.solid;
        let decision = self.waiting[i].sample(f.ms, h, pos, eligible);
        if decision == Decision::Wait {
            return Correction::None;
        }
        self.waiting.swap_remove(i);
        if !ready || self.generation != Some(f.owner.generation) {
            return Correction::None;
        }
        if decision == Decision::Leave {
            // The title already delivered it in water: associate the verified yacht for crew
            // and decor without changing its physics.
            let wet = facts.wet && empty && !eligible;
            return Correction::Left {
                yacht: yacht.filter(|_| facts.wet && !eligible),
                collect: wet,
            };
        }
        let size = hull(key);
        let target = landing(player, size, &mut |point, yaw| {
            if near.iter().any(|n| {
                if n.at == pos || flat(n.at, point) >= size.length + 16.0 {
                    return false;
                }
                flat(n.at, point) < size.length + 5.0
                    || YACHTS.iter().any(|y| y.model_key() == n.model)
            }) {
                return None;
            }
            clear(point, yaw)
        });
        let Some((at, yaw, location)) = target else {
            return Correction::Refused;
        };
        if !facts.unattended()
            || !facts.solid
            || self.generation != Some(f.owner.generation)
            || !ready
        {
            return Correction::None;
        }
        Correction::Move { at, yaw, location }
    }

    /// The host moved the handle and read its position back. `Ok` collects and associates.
    pub fn moved(&self, actual: Point, at: Point) -> Result<(), Error> {
        if !actual.iter().all(|n| n.is_finite()) || dist(actual, at) > READBACK_M {
            return Err(Error::Unreadable);
        }
        Ok(())
    }
}

/// One poll of the delivery watcher. `ready` is the save's readiness, `player` and `pos` the
/// player's and the hull's positions, `near` the vehicles around the player and `clear` the
/// host's water-depth and footprint probe.
pub struct Polling<'a, 'c> {
    pub f: Frame,
    pub ready: bool,
    pub order: Order,
    pub hull: Entity,
    pub player: Point,
    pub pos: Point,
    pub facts: Facts,
    pub near: &'a [Near],
    pub clear: &'a mut Clearance<'c>,
}

/// A title delivery on a beach can be flagged wet at z = 2.2. Require a solid street or bank
/// above the local surface before overriding that flag.
pub fn on_land(z: f32, wet: bool, floor: f32, surface: Option<f32>) -> bool {
    if !floor.is_finite() || !(z - 4.0..=z + 0.5).contains(&floor) {
        return false;
    }
    match surface {
        Some(top) => floor >= top && (!wet || (floor > top + 0.3 && z > top + 1.0)),
        None => !wet,
    }
}

/// Half extents with clearance, including the Marquis mast.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Hull {
    pub length: f32,
    pub width: f32,
    pub depth: f32,
    pub height: f32,
}

pub fn hull(key: u32) -> Hull {
    match key {
        0x1499_747f => Hull {
            length: 3.0,
            width: 1.5,
            depth: 1.0,
            height: 3.0,
        },
        0x4100_255f | 0x090e_2137 => Hull {
            length: 7.0,
            width: 3.0,
            depth: 1.8,
            height: 5.0,
        },
        0x3699_e536 => Hull {
            length: 12.0,
            width: 4.0,
            depth: 3.0,
            height: 28.0,
        },
        0xaa1f_d368 => Hull {
            length: 6.0,
            width: 3.0,
            depth: 4.0,
            height: 6.0,
        },
        _ => Hull {
            length: 16.0,
            width: 5.0,
            depth: 3.0,
            height: 12.0,
        },
    }
}

/// Every corner and side of the hull's footprint sounds the same surface (within 0.8 m).
pub fn footprint(
    center: Point,
    yaw: f32,
    size: Hull,
    mut sound: impl FnMut(Point) -> Option<f32>,
) -> bool {
    let surface = center[2];
    let (l, w) = (size.length, size.width);
    [
        (l, 0.0),
        (-l, 0.0),
        (l, w),
        (l, -w),
        (-l, w),
        (-l, -w),
        (0.0, w),
        (0.0, -w),
    ]
    .into_iter()
    .all(|(f, r)| {
        sound(on_boat(center, yaw, [f, r, 0.0])).is_some_and(|top| (top - surface).abs() <= 0.8)
    })
}

/// The surveyed berths take precedence only if nearby and currently usable. Otherwise look
/// outwards from shore in twelve directions, never at a street node.
pub fn landing(
    player: Point,
    size: Hull,
    clear: &mut Clearance,
) -> Option<(Point, f32, &'static str)> {
    let mut try_point = |mut p: Point, yaw: f32, name: &'static str| {
        p[2] = clear(p, yaw)? + 0.5;
        Some((p, yaw, name))
    };
    for b in &BERTHS {
        let p = [b.boat[0], b.boat[1], 0.0];
        if flat(player, p) <= BERTH_PREFER_M
            && let Some(found) = try_point(p, b.boat[2].to_radians(), b.name)
        {
            return Some(found);
        }
    }
    for d in [
        size.length + 7.0,
        size.length + 20.0,
        size.length + 38.0,
        size.length + 60.0,
    ] {
        for i in 0..12 {
            let yaw = (i as f32 * 30.0).to_radians();
            let p = [player[0] - yaw.sin() * d, player[1] + yaw.cos() * d, 0.0];
            if let Some(found) = try_point(p, yaw, "the waterfront") {
                return Some(found);
            }
        }
    }
    None
}

// Panda Key's south pier (shopislandport.rs, IslandScout 20261216-095108-997, metres).
const DOCK: [f32; 2] = [-7665.0, -5660.0];
const HINGE: f32 = 0.67334;
const LENGTH: f32 = HINGE + 11.231;
const GANGWAY_STEP: f32 = LENGTH - 0.09;
const PONTOON_ROW: f32 = 1.850_586;
const PIER_TOP: f32 = 1.03;
const PIER_WIDTH: f32 = 4.4375;
/// Seaward edge of the three spans and three pontoon rows.
pub const PIER_END: [f32; 3] = [
    DOCK[0],
    DOCK[1] - 3.0 * GANGWAY_STEP - 3.0 * PONTOON_ROW,
    PIER_TOP,
];
const ISLAND_SITE: Point = [-7632.90, -5617.07, 3.12];
const ISLAND_RADIUS: f32 = 65.0;

/// Restrict owner cleanup at sea to the actual gangway and pontoon decks: NPC positions are near
/// waist height, swimmers and boats passing beside the pier are outside this volume.
pub fn on_dock([x, y, z]: Point) -> bool {
    let dx = (x - DOCK[0]).abs();
    let dy = DOCK[1] - y;
    let head = 3.0 * GANGWAY_STEP;
    (PIER_TOP..=PIER_TOP + 2.0).contains(&z)
        && ((dx <= 0.90 && (0.0..=head).contains(&dy))
            || (dx <= PIER_WIDTH && (head..=head + 3.0 * PONTOON_ROW).contains(&dy)))
}

pub fn at_island(player: Point) -> bool {
    player.iter().all(|v| v.is_finite())
        && (0.0..=15.0).contains(&player[2])
        && (flat(player, ISLAND_SITE) <= ISLAND_RADIUS || on_dock(player))
}

/// Both inventory identity words and the two trailing tie words must match; a zero tie is no tie.
pub fn same_boat(inv: u32, id: Guid, tie: (u32, Guid)) -> bool {
    inv == tie.0 && id[2..] != [0; 2] && id[2..] == tie.1[2..]
}

/// Broadside to the tip of the pier: keep even the widest hull outside the pontoon. A busy or
/// shallow berth is never a reason to force a move.
pub fn dock_berth(size: Hull, clear: &mut Clearance) -> Option<(Point, f32)> {
    let [x, y, _] = PIER_END;
    let yaw = std::f32::consts::FRAC_PI_2;
    for margin in [1.0, 4.0, 9.0] {
        let p = [x, y - size.width - margin, 0.0];
        if let Some(z) = clear(p, yaw).filter(|z| z.is_finite()) {
            return Some(([p[0], p[1], z + 0.5], yaw));
        }
    }
    None
}

/// One live hull near the player, as a recall candidate.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Seen {
    pub handle: Entity,
    pub at: Point,
    pub entry: usize,
    pub model: u64,
    pub unattended: bool,
    /// The inventory id and live tie words behind `same_boat`.
    pub tie: Option<(u32, Guid)>,
}

/// What an explicit recall decided. `Leave` keeps the normal Request intact.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Recall {
    Leave,
    Move { hull: Entity, at: Point, yaw: f32 },
}

/// The owner's explicit Call valet action: the catalogue spec and model of the craft, whether
/// the Panda Key dock is owned, the last Request's time, the player, the active purchase's GUID
/// words, the live hulls near the player, whether the yacht is busy (crew, decor or a settle)
/// and the host's water probe.
pub struct Valet<'a, 'c> {
    pub f: Frame,
    pub key: u32,
    pub model: u64,
    pub has_dock: bool,
    pub last_request_ms: u64,
    pub player: Point,
    pub in_vehicle: bool,
    /// The player's inventory id and the active purchase's GUID words.
    pub inventory: u32,
    pub purchase: Option<Guid>,
    pub pool: &'a [Seen],
    pub busy: bool,
    pub clear: &'a mut Clearance<'c>,
}

/// Only called by the owner's explicit Call valet action, never by a world tick or the stock
/// phone. `Leave` keeps the normal Request intact.
pub fn recall(v: &mut Valet) -> Recall {
    let Valet {
        f,
        key,
        model,
        has_dock,
        last_request_ms,
        player,
        in_vehicle,
        inventory,
        purchase,
        pool,
        busy,
        clear,
    } = v;
    let (
        f,
        key,
        model,
        has_dock,
        last_request_ms,
        player,
        in_vehicle,
        inventory,
        purchase,
        pool,
        busy,
    ) = (
        *f,
        *key,
        *model,
        *has_dock,
        *last_request_ms,
        *player,
        *in_vehicle,
        *inventory,
        *purchase,
        *pool,
        *busy,
    );
    if !boat_spec(key)
        || !has_dock
        || (last_request_ms != 0 && f.ms.saturating_sub(last_request_ms) < DROP_WINDOW)
        || !at_island(player)
        || in_vehicle
        || (yacht_of(key).is_some() && busy)
    {
        return Recall::Leave;
    }
    let Some(id) = purchase else {
        return Recall::Leave;
    };
    // Match both inventory identity words as well as the exact model. A garage entry alone,
    // an ambiguous tie or an unstreamed boat cannot authorize a recall.
    let mut matches = pool.iter().filter(|s| {
        s.model == model
            && s.handle != [0; 2]
            && s.tie.is_some_and(|t| same_boat(inventory, id, t))
            && flat(s.at, player) <= RECALL_SCAN_M
    });
    let Some(seen) = matches.next() else {
        return Recall::Leave;
    };
    if matches.next().is_some() || !seen.unattended {
        return Recall::Leave;
    }
    let size = hull(key);
    let entry = seen.entry;
    let Some((at, yaw)) = dock_berth(size, &mut |p, heading| {
        if pool
            .iter()
            .any(|s| s.entry != entry && flat(p, s.at) < size.length + 16.0)
        {
            return None;
        }
        clear(p, heading)
    }) else {
        return Recall::Leave;
    };
    Recall::Move {
        hull: seen.handle,
        at,
        yaw,
    }
}
