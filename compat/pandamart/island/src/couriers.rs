//! The couriers (shopislandcouriers.rs). Each operation sends its own bag once the owner
//! sells all stock from the phone: travel to the island is simulated (two seconds per km
//! while off screen, all leaving together), and the last stretch is a real ped walking from
//! the south landing through the open hall to the safe with the duffel. Pending money
//! remains in the save until the bag is inside; only the deposit clears the order. The walk
//! itself is the title's task; the raised aisle carries the root, level, at most 65 ms of
//! progress per frame and never a caught-up pause. The vault's own pieces follow the mansion
//! through the room maker; the safe is ready once all thirteen stand.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::deed::{Deeds, complete};
use crate::island::IslandView;
use crate::piles::Piles;
use crate::scenery::vault_layout;
use crate::{Entity, Intent, PedMaker, Peds, Point, RESERVE_FOR_GAME, Sites, dist, model_key};
use core::f32::consts::{PI, TAU};
use pandamart_empire::COUNT;

pub const SAFE_SITE: u32 = 0x504d_4953;
/// The cash drop at the back of the vault; the porter stops half a metre south of it.
pub const SAFE: Point = [-7632.70, -5595.65, 3.45];
pub const PORTERS: [&str; 3] = [
    "cmp_hotel_m_00",
    "s_m_x_aa_barstaffformal_00",
    "s_f_x_aa_barstaffformal_00",
];
// The gym duffel keeps its straps upright while carried. The two inventory
// bags collapse even with their object origins frozen above the ground.
pub const BAG: &str = "prop_am_bag_player_duffle_gym_02a";
// Stay just left of centre through both openings. The bag hangs on the right.
pub const BEACH: Point = [SAFE[0] - 0.10, -5617.1, 2.08];
// Centre of the southernmost raised floor panel. Let the native walker
// start on the actual deck, without locking its gait to the sand beneath it.
pub const LANDING: Point = [SAFE[0] - 0.28, -5609.602, SAFE[2]];
pub const STOP: Point = [LANDING[0], SAFE[1] - 0.52, SAFE[2]];
/// The porter's root above the deck.
pub const ROOT: f32 = 1.02;
const STRAP: f32 = 0.585;
pub const TILT: f32 = -0.20;
/// The duffel's origin is 13.9 cm above its base (IslandBuy 104527).
pub const BAG_LIFT: f32 = 0.139;

/// The duffel's model key, hashed once.
pub fn bag_key() -> u64 {
    static KEY: std::sync::OnceLock<u64> = std::sync::OnceLock::new();
    *KEY.get_or_init(|| model_key(BAG))
}

pub const LOAD_DEADLINE_MS: u64 = 15_000;
pub const WALK_DEADLINE_MS: u64 = 32_000;
pub const DEPOSIT_MS: u64 = 3_850;
pub const DEPOSIT_DEADLINE_MS: u64 = 8_000;
pub const LEAVE_DEADLINE_MS: u64 = 14_000;
/// The retry after a trip stopped before its deposit, and after one that deposited.
pub const RETRY_MS: u64 = 3_000;
pub const RETRY_SOON_MS: u64 = 500;
/// The maker checks four times a second, ten times while a trip is on.
pub const CHECK_MS: u64 = 400;
pub const TRIP_MS: u64 = 80;
/// The bag is carried again 4 ms after each frame callback.
pub const FRAME_MS: u64 = 4;
/// The vault is within this of the safe, and the player within 140 m for it to be made.
pub const VAULT_RADIUS: f32 = 175.0;
pub const NEAR: f32 = 140.0;
/// The first 71 pieces include the continuous entrance, aisle and steps.
pub const MANSION_READY: usize = 71;
/// The vault's pieces are asked for this long after the villa floor.
pub const VAULT_DELAY_MS: u64 = 1_500;

/// 0 to 1 over 450 to 1850 ms, smooth-stepped.
pub fn progress(elapsed: u64) -> f32 {
    let u = (elapsed.saturating_sub(450) as f32 / 1_400.0).min(1.0);
    u * u * (3.0 - 2.0 * u)
}

/// The strap pivots at the palm. Swing the bag body out past the
/// knee instead of offsetting the entire handle away from the fingers.
pub fn carried(hand: Point, pitch: f32) -> Point {
    let [x, y, z] = hand;
    [
        x - 0.045 - STRAP * pitch.sin(),
        y,
        (z + 0.015 - STRAP * pitch.cos()).max(SAFE[2] + 0.14),
    ]
}

/// From the grip to the pile's top: clear the near edge of the pile, then lower onto its surface.
pub fn handoff(grip: Point, end: Point, elapsed: u64) -> Point {
    let t = progress(elapsed);
    let mut p: Point = core::array::from_fn(|i| grip[i] + (end[i] - grip[i]) * t);
    p[2] += (2.0 * (end[2] - grip[2]).max(0.0) + 0.60) * t * (1.0 - t);
    p
}

/// Where the duffel is set down: the top of the bundles standing in the vault.
pub fn drop_point(piles: &Piles) -> Point {
    let [x, y, z] = piles.drop_point();
    [x, y, z + BAG_LIFT]
}

/// The vault's pieces through the room maker (shopislandcouriers.rs `Vault`).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Vault {
    pub expected: usize,
    start_after: u64,
}

impl Vault {
    /// Whether the vault stands: all its pieces made. Re-entry starts the delay again,
    /// never a second copy of the vault.
    pub fn sync(&mut self, wanted: bool, now: u64, sites: &mut Sites) -> bool {
        if !wanted {
            self.start_after = 0;
        } else if self.expected == 0 {
            if self.start_after == 0 {
                self.start_after = now.saturating_add(VAULT_DELAY_MS);
            }
            if now < self.start_after {
                return false;
            }
        }
        if wanted != (self.expected != 0) {
            let pieces: Vec<_> = if wanted {
                vault_layout()
                    .into_iter()
                    .map(|(name, at, heading)| crate::Prop {
                        model: model_key(name),
                        at,
                        heading,
                        nosnap: true,
                        tilt: 0.0,
                    })
                    .collect()
            } else {
                Vec::new()
            };
            self.expected = pieces.len();
            sites.set(
                SAFE_SITE,
                SAFE,
                if wanted { VAULT_RADIUS } else { 0.0 },
                pieces,
            );
        }
        // The site manager re-asks for unloaded pieces and checks live
        // handles. Keep money pending until the vault itself is back.
        self.expected > 0 && sites.made(SAFE_SITE) == self.expected
    }
}

/// When each operation's bag leaves: all leave together, two seconds per km from the
/// operation to the island. Reloading restarts only the unpaid trips.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Schedule {
    generation: u64,
    pub due: [u64; COUNT],
}

impl Schedule {
    pub fn next(
        &mut self,
        generation: u64,
        pending: [i64; COUNT],
        now: u64,
        origins: &[Point; COUNT],
    ) -> Option<usize> {
        if self.generation != generation {
            self.generation = generation;
            self.due.fill(0);
        }
        for (i, amount) in pending.into_iter().enumerate() {
            if amount <= 0 {
                self.due[i] = 0;
            } else if self.due[i] == 0 {
                let [x, y, ..] = origins[i];
                let metres = (x - BEACH[0]).hypot(y - BEACH[1]);
                self.due[i] = now.saturating_add((metres * 2.0).round() as u64);
            }
        }
        (0..COUNT)
            .filter(|&i| self.due[i] > 0 && self.due[i] <= now)
            .min_by_key(|&i| self.due[i])
    }
}

/// Only support the narrow route across the raised panels. The native
/// direct walk otherwise tracks the sand up to 1.6 m below them.
pub fn over_floor([x, y, z]: Point) -> bool {
    (x - LANDING[0]).abs() <= 1.45
        && (LANDING[1] - 0.75..=SAFE[1] + 0.35).contains(&y)
        && (1.6..=5.0).contains(&z)
}

/// The porter is frozen on the raised floor. A walk task alone can animate
/// the legs while the body still faces the cash. Turn in place toward the
/// south landing (pi radians), then verify the actual facing on each step.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Departure {
    pub since: u64,
    pub from: f32,
    pub walking: bool,
}

impl Departure {
    pub const TURN_MS: u64 = 550;

    pub fn heading(self, now: u64) -> f32 {
        let t = (now.saturating_sub(self.since) as f32 / Self::TURN_MS as f32).min(1.0);
        let from = self.from.rem_euclid(TAU);
        from + (PI - from) * t * t * (3.0 - 2.0 * t)
    }

    pub fn aligned(self, now: u64, facing: f32) -> bool {
        now.saturating_sub(self.since) >= Self::TURN_MS && facing.cos() < -0.98
    }
}

/// Both ends are on the same level. The collision mesh under this strip
/// follows the sand, so let the walking task animate the limbs while the
/// raised aisle carries the root. Never catch up a pause in a single frame.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Aisle {
    pub y: f32,
    last_ms: u64,
}

impl Aisle {
    pub fn advance(&mut self, leg: &Leg, now: u64, facing: f32) -> Point {
        let dt = now.saturating_sub(self.last_ms).min(65) as f32 * 0.001;
        self.last_ms = now;
        let step = 1.34 * dt;
        match leg {
            Leg::Walking => self.y = (self.y + step).min(STOP[1] - 0.55),
            Leg::Leaving(exit) if exit.walking && exit.aligned(now, facing) => {
                self.y = (self.y - step).max(LANDING[1]);
            }
            _ => {}
        }
        [LANDING[0], self.y, SAFE[2] + ROOT]
    }
}

/// Bone transforms can trail a reposition by a frame. Choose the hand
/// relative to the closer of the two hips, never add a second correction.
pub fn grip(mut hand: Point, before: Point, after: Point) -> Option<Point> {
    let old = (hand[2] - before[2] + 0.1).abs();
    let new = (hand[2] - after[2] + 0.1).abs();
    if old + 0.02 < new {
        hand[2] += after[2] - before[2];
    }
    (dist(hand, after) < 1.1).then_some(hand)
}

/// Measure raw and applied heights independently, including skipped calls (diagnostic).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Travel {
    pub samples: u32,
    pub low: f32,
    pub high: f32,
    last: f32,
    pub jump: f32,
}

impl Travel {
    pub fn sample(&mut self, z: f32) {
        if self.samples == 0 {
            self.low = z;
            self.high = z;
        } else {
            self.jump = self.jump.max((self.last - z).abs());
            self.low = self.low.min(z);
            self.high = self.high.max(z);
        }
        self.last = z;
        self.samples += 1;
    }
}

pub fn near_stop([x, y, z]: Point) -> bool {
    (z - STOP[2] - 1.0).abs() < 0.5
        && (x - STOP[0]).hypot(y - STOP[1]) < 0.68
        && (x - SAFE[0]).hypot(y - SAFE[1]) < 1.30
}

pub fn in_hall([x, y, z]: Point) -> bool {
    (x - SAFE[0]).abs() < 2.4
        && (SAFE[1] - 12.0..=SAFE[1] + 0.55).contains(&y)
        && (z - SAFE[2] - 1.0).abs() < 1.25
}

/// The visible trip's phase. Only the deposit clears the order.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Leg {
    Loading,
    Walking,
    Depositing(u64, Point),
    Leaving(Departure),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Request {
    pub task: u64,
    pub since: u64,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Trip {
    pub generation: u64,
    pub op: usize,
    pub amount: i64,
    pub model: u64,
    pub request: Option<Request>,
    pub ped: Entity,
    /// The right hand's bone index (0: none found, which cancels the trip).
    pub hand: u64,
    pub bag_request: Option<Request>,
    pub bag: Entity,
    pub leg: Leg,
    pub deadline: u64,
    pub cancelled: bool,
    pub aisle: Aisle,
    pub travel: Travel,
    pub applied: Travel,
    last_frame: Option<u32>,
    pub gaps: u32,
}

impl Trip {
    /// Starts a trip: asks the room maker for the duffel on the beach. `None` when the
    /// table cannot take it, the game offers the duffel as loot or no porter model is about.
    fn start(
        view: &IslandView,
        op: usize,
        variation: usize,
        now: u64,
        maker: &mut dyn PedMaker,
        table: Option<(i32, u32)>,
        lootable: bool,
    ) -> Option<Self> {
        let allowed = table.is_none_or(|(used, capacity)| {
            capacity == 0 || used < capacity as i32 - RESERVE_FOR_GAME
        });
        let model = (0..PORTERS.len())
            .map(|i| model_key(PORTERS[(op + variation + i) % PORTERS.len()]))
            .find(|&m| maker.ped_model(m))?;
        if maker.maker().is_none() || !allowed || lootable {
            return None;
        }
        let bag_request = maker
            .ask(bag_key(), [BEACH[0], BEACH[1], BEACH[2], 90.0])
            .map(|task| Request { task, since: now })?;
        Some(Self {
            generation: view.generation,
            op,
            amount: view.pending[op],
            model,
            request: None,
            ped: [0; 2],
            hand: 0,
            bag_request: Some(bag_request),
            bag: [0; 2],
            leg: Leg::Loading,
            deadline: now.saturating_add(LOAD_DEADLINE_MS),
            cancelled: false,
            aisle: Aisle {
                y: LANDING[1],
                last_ms: now,
            },
            travel: Travel::default(),
            applied: Travel::default(),
            last_frame: None,
            gaps: 0,
        })
    }

    fn porter(&self, ped: Entity, peds: &Peds<'_>) -> bool {
        ped != [0; 2]
            && (peds.exists)(ped)
            && (peds.model_of)(ped) == Some(self.model)
            && !(peds.is_player)(ped)
    }

    fn live_bag(&self, peds: &Peds<'_>) -> bool {
        self.bag != [0; 2]
            && (peds.exists)(self.bag)
            && (peds.model_of)(self.bag) == Some(bag_key())
    }

    /// Polls the ped request; a late result after the trip stopped is still retired.
    fn poll(&mut self, maker: &mut dyn PedMaker, now: u64) {
        // v7's room maker owns a late duffel too and deletes it.
        if self.cancelled
            && let Some(r) = self.bag_request
            && let Some((bag, status)) = maker.poll(r.task, r.since, now)
        {
            self.bag_request = None;
            if matches!(status, 5..=7) {
                self.bag = bag;
            }
        }
        let Some(r) = self.request else { return };
        if let Some((ped, status)) = maker.poll(r.task, r.since, now) {
            self.request = None;
            self.cancelled |= status != 5 || ped == [0; 2];
            if matches!(status, 5..=7) {
                self.ped = ped;
            }
        }
    }

    fn remove(&mut self, peds: &Peds<'_>, me: Entity, out: &mut Vec<Intent>) {
        // Never delete a recycled handle or the player.
        if self.live_bag(peds) {
            out.push(Intent::DeleteProp(self.bag));
        }
        self.bag = [0; 2];
        if self.ped != me && self.porter(self.ped, peds) {
            out.push(Intent::MissionEntity(self.ped));
            if self.leg != Leg::Loading {
                out.push(Intent::Freeze(self.ped, false));
            }
            out.push(Intent::DeletePed(self.ped));
        }
        self.ped = [0; 2];
    }

    fn begin_walk(&mut self, peds: &Peds<'_>, now: u64, out: &mut Vec<Intent>) {
        let ped = self.ped;
        out.push(Intent::MissionEntity(ped));
        out.push(Intent::BlockEvents(ped));
        out.push(Intent::KeepTask(ped));
        out.push(Intent::Invincible(ped));
        self.hand = ["ph_r_hand", "skel_r_hand"]
            .into_iter()
            .find_map(|bone| (peds.bone_index)(ped, bone))
            .unwrap_or(0);
        if self.hand == 0 {
            self.cancelled = true;
            return;
        }
        // Start above the solid panel before the walk task begins.
        out.push(Intent::Freeze(ped, true));
        out.push(Intent::Put(
            ped,
            [LANDING[0], LANDING[1], LANDING[2] + ROOT],
        ));
        out.push(Intent::Walk(ped, STOP));
        self.deadline = now.saturating_add(WALK_DEADLINE_MS);
        self.leg = Leg::Walking;
    }

    /// Per frame: the carried bag follows the hand. `frame` is GET_FRAME_COUNT (0: no
    /// counter); a duplicate frame is skipped without postponing the next. Returns when the
    /// next frame is due (`None`: the trip is over).
    fn carry(
        &mut self,
        frame: u32,
        until: u64,
        peds: &Peds<'_>,
        now: u64,
        out: &mut Vec<Intent>,
    ) -> Option<u64> {
        if self.leg == Leg::Loading {
            return Some(until);
        }
        if frame != 0
            && let Some(old) = self.last_frame.replace(frame)
        {
            if frame == old {
                return Some(until);
            }
            self.gaps += u32::from(frame.wrapping_sub(old) > 1);
        }
        // Duplicate callbacks must not postpone the next frame.
        let until = now.saturating_add(FRAME_MS);
        if !self.porter(self.ped, peds) {
            return Some(until);
        }
        let before = (peds.coords)(self.ped);
        if !over_floor(before) {
            self.cancelled = true;
            return Some(until);
        }
        let leaving = matches!(self.leg, Leg::Leaving(_));
        let facing = if leaving {
            (peds.heading)(self.ped)
        } else {
            0.0
        };
        let at = self.aisle.advance(&self.leg, now, facing);
        out.push(Intent::Put(self.ped, at));
        if let Leg::Leaving(exit) = self.leg {
            out.push(Intent::Heading(self.ped, exit.heading(now)));
        }
        let root = (peds.coords)(self.ped);
        if self.leg == Leg::Walking || leaving {
            self.travel.sample(before[2]);
            self.applied.sample(root[2]);
        }
        if leaving || dist(root, SAFE) >= 24.0 || !self.live_bag(peds) {
            return Some(until);
        }
        let Some(hand) =
            (peds.bone_pos)(self.ped, self.hand).and_then(|hand| grip(hand, before, root))
        else {
            return Some(until);
        };
        let (pitch, point) = match self.leg {
            Leg::Depositing(start, target) => {
                let elapsed = now.saturating_sub(start);
                let pitch = TILT * (1.0 - progress(elapsed));
                (pitch, handoff(carried(hand, pitch), target, elapsed))
            }
            _ => (TILT, carried(hand, TILT)),
        };
        out.push(Intent::CarryBag {
            bag: self.bag,
            at: point,
            pitch,
        });
        Some(until)
    }

    /// One maker tick. Returning false ends the visible trip. Only the deposit clears the order.
    #[allow(clippy::too_many_arguments)]
    fn advance(
        &mut self,
        peds: &Peds<'_>,
        me: Entity,
        player: Point,
        now: u64,
        target: Point,
        maker: &mut dyn PedMaker,
        out: &mut Vec<Intent>,
    ) -> bool {
        if self.cancelled || now >= self.deadline {
            return false;
        }
        if self.ped != [0; 2]
            && (!self.porter(self.ped, peds) || (peds.dead)(self.ped) || self.ped == me)
        {
            return false;
        }
        if let Leg::Leaving(exit) = &mut self.leg {
            if !exit.walking {
                let facing = (peds.heading)(self.ped);
                if exit.aligned(now, facing) {
                    out.push(Intent::Walk(self.ped, LANDING));
                    exit.walking = true;
                }
            }
            let walking = dist((peds.coords)(self.ped), LANDING) > 1.4;
            return walking;
        }
        // The duffel: made by the room maker, kept until the deposit, collision off.
        if let Some(r) = self.bag_request {
            let Some((entity, status)) = maker.poll(r.task, r.since, now) else {
                return true;
            };
            self.bag_request = None;
            if status != 5 || entity == [0; 2] {
                return false;
            }
            self.bag = entity;
            out.push(Intent::BagCollision(self.bag, false));
        }
        if !self.live_bag(peds) {
            // Never hand a recycled handle back to the maker for deletion.
            self.bag = [0; 2];
            return false;
        }
        if self.ped == [0; 2] {
            if self.request.is_some() || dist(player, LANDING) < 2.5 {
                return true;
            }
            let Some(thread) = maker.maker() else {
                return false;
            };
            let _ = thread;
            let Some(task) = maker.ask(self.model, [LANDING[0], LANDING[1], LANDING[2], 0.0])
            else {
                return false;
            };
            self.request = Some(Request { task, since: now });
            return true;
        }
        let at = (peds.coords)(self.ped);
        match self.leg {
            Leg::Loading => self.begin_walk(peds, now, out),
            Leg::Walking if near_stop(at) && in_hall(player) => {
                out.push(Intent::Face(self.ped, target, 1_400));
                self.leg = Leg::Depositing(now, target);
                self.deadline = now.saturating_add(DEPOSIT_DEADLINE_MS);
            }
            Leg::Depositing(start, _) => {
                // Collecting the previous delivery can lower the pile
                // under the bag. Recheck the visible stack on maker ticks.
                self.leg = Leg::Depositing(start, target);
                if now < start.saturating_add(DEPOSIT_MS) {
                    return true;
                }
                let bag = (peds.coords)(self.bag);
                if !in_hall(player) || !near_stop(at) || dist(bag, target) >= 0.05 {
                    return true;
                }
                // Deposited: the island's ledger takes the amount (the caller applies it).
                self.leg = Leg::Leaving(Departure {
                    since: now,
                    from: (peds.heading)(self.ped),
                    walking: false,
                });
                self.travel = Travel::default();
                self.deadline = now.saturating_add(LEAVE_DEADLINE_MS);
                out.push(Intent::DeleteProp(self.bag));
                self.bag = [0; 2];
                out.push(Intent::Face(self.ped, LANDING, Departure::TURN_MS));
            }
            _ => {}
        }
        true
    }

    /// Slots the display reserves for us: the ped (or his request) and the bag still out.
    pub fn occupied_slots(&self) -> usize {
        let ped = self.ped != [0; 2] || self.request.is_some();
        let bag = self.bag != [0; 2] && !self.cancelled && !matches!(self.leg, Leg::Leaving(_));
        usize::from(ped) + usize::from(bag)
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Service {
    pub vault: Vault,
    pub schedule: Schedule,
    pub trip: Option<Trip>,
    retry: u64,
    check: u64,
    variation: usize,
    /// The generation the safe is ready in (`None`: not ready).
    pub ready: Option<u64>,
    next_frame: Option<u64>,
}

/// The host's readings for the couriers.
#[derive(Clone, Copy)]
pub struct CourierSight<'a> {
    pub now: u64,
    pub me: Entity,
    pub pos: Point,
    pub generation: u64,
    pub deeds: Deeds,
    pub peds: Peds<'a>,
    /// The script entity table, when it could be read (shoprooms.rs `spawn_allowed`).
    pub table: Option<(i32, u32)>,
    /// The game offers the duffel as loot (shoprooms.rs `lootable`).
    pub lootable: bool,
    /// The mansion's pieces standing (shoprooms.rs `site_made(MANSION)`).
    pub mansion_made: usize,
    /// The operation spots, for the travel time.
    pub origins: &'a [Point; COUNT],
}

impl Service {
    pub fn is_courier(&self, ped: Entity) -> bool {
        ped != [0; 2] && self.trip.as_ref().is_some_and(|t| t.ped == ped)
    }

    /// Whether the safe stands for this generation.
    pub fn safe_ready(&self, generation: u64) -> bool {
        self.ready == Some(generation)
    }

    pub fn active(&self) -> bool {
        self.next_frame.is_some()
    }

    /// The cash display reserves two entries for us. Do not reserve them a second time
    /// while the existing porter and bag already occupy the slots.
    pub fn occupied_slots(&self) -> usize {
        self.trip.as_ref().map_or(0, Trip::occupied_slots)
    }

    /// On every script frame: the carried duffel follows the hand while the trip is his.
    pub fn frame(
        &mut self,
        frame: u32,
        now: u64,
        generation: u64,
        peds: &Peds<'_>,
        out: &mut Vec<Intent>,
    ) {
        let Some(until) = self.next_frame else {
            return;
        };
        if now < until {
            return;
        }
        // v7 leaves the next frame due while the safe is away: carry on when it is back.
        let ready = self.safe_ready(generation);
        if let Some(t) = self.trip.as_mut()
            && ready
            && t.generation == generation
        {
            self.next_frame = t.carry(frame, until, peds, now, out);
        }
    }

    /// On the room maker's own script callback. The schedule runs offshore
    /// too, but creation, walking and payment require a loaded mansion. Returns the deposit
    /// to apply to the ledger, once.
    #[allow(clippy::too_many_arguments)]
    pub fn tick(
        &mut self,
        s: &CourierSight<'_>,
        view: Option<IslandView>,
        piles: &Piles,
        maker: &mut dyn PedMaker,
        sites: &mut Sites,
        out: &mut Vec<Intent>,
    ) -> Option<(usize, i64, u64)> {
        if s.now < self.check {
            return None;
        }
        self.check = s.now
            + if self.trip.is_some() {
                TRIP_MS
            } else {
                CHECK_MS
            };
        let owned = complete(true, s.deeds);
        let generation = s.generation;
        let view = view.filter(|_| owned);
        let next = view.as_ref().and_then(|v| {
            self.schedule
                .next(v.generation, v.pending, s.now, s.origins)
        });
        let near = owned && dist(s.pos, SAFE) < NEAR && s.mansion_made >= MANSION_READY;
        let present = self.vault.sync(near, s.now, sites);
        let ready = present;
        self.ready = ready.then_some(generation);
        let target = drop_point(piles);
        let mut deposit = None;
        if let Some(mut trip) = self.trip.take() {
            // A short contention on the empire lock isn't an order cancellation.
            // Poll the request even after leaving to retire any late ped.
            trip.poll(maker, s.now);
            let leaving = matches!(trip.leg, Leg::Leaving(_));
            trip.cancelled |= !ready
                || generation != trip.generation
                || (trip.ped != [0; 2] && trip.ped == s.me)
                || (!leaving
                    && view
                        .as_ref()
                        .is_some_and(|v| v.pending[trip.op] != trip.amount));
            let was_leaving = leaving;
            let was_loading = trip.leg == Leg::Loading;
            let keep = trip.advance(&s.peds, s.me, s.pos, s.now, target, maker, out);
            if !was_leaving && matches!(trip.leg, Leg::Leaving(_)) {
                self.schedule.due[trip.op] = 0;
                deposit = Some((trip.op, trip.amount, trip.generation));
            }
            if !keep {
                trip.cancelled = true;
                trip.remove(&s.peds, s.me, out);
                self.next_frame = None;
                if trip.request.is_none() && trip.bag_request.is_none() {
                    self.retry =
                        s.now
                            .saturating_add(if was_leaving { RETRY_SOON_MS } else { RETRY_MS });
                    return deposit;
                }
            }
            // Frames run from the first step until the trip is removed: they also turn the
            // porter and carry him back to the landing after the deposit.
            if was_loading && trip.leg == Leg::Walking {
                self.next_frame = Some(0);
            }
            self.trip = Some(trip);
        } else if ready
            && s.now >= self.retry
            && in_hall(s.pos)
            && let (Some(view), Some(op)) = (view, next)
        {
            self.trip = Trip::start(&view, op, self.variation, s.now, maker, s.table, s.lootable);
            self.variation = self.variation.wrapping_add(1) % PORTERS.len();
            self.retry = s.now.saturating_add(RETRY_MS);
        }
        deposit
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::piles::HEIGHT;
    use core::f32::consts::FRAC_PI_2;

    fn top_point(level: f32) -> Point {
        [SAFE[0], SAFE[1], SAFE[2] + BAG_LIFT + HEIGHT * level]
    }

    #[test]
    fn departure_turns_either_way_to_face_the_south_landing() {
        assert_eq!(LANDING[0], STOP[0]);
        const { assert!(LANDING[1] < STOP[1]) };
        for from in [0.0, 0.4, -0.4, TAU - 0.4, PI, -PI] {
            let exit = Departure {
                since: 100,
                from,
                walking: false,
            };
            let start = from.rem_euclid(TAU);
            assert_eq!(exit.heading(100), start);
            let halfway = exit.heading(100 + Departure::TURN_MS / 2);
            assert!((halfway - (start + PI) * 0.5).abs() < 0.001);
            let end = 100 + Departure::TURN_MS;
            assert!((exit.heading(end) - PI).abs() < 0.001);
            assert!(!exit.aligned(end - 1, PI));
            assert!(exit.aligned(end, -PI));
        }
    }

    #[test]
    fn no_exit_step_until_the_walk_task_and_facing_agree() {
        let mut aisle = Aisle {
            y: STOP[1] - 0.55,
            last_ms: 999,
        };
        let exit = Departure {
            since: 100,
            from: 0.0,
            walking: false,
        };
        let start = aisle.y;
        assert_eq!(aisle.advance(&Leg::Leaving(exit), 1_000, PI)[1], start);
        let walking = Leg::Leaving(Departure {
            walking: true,
            ..exit
        });
        assert_eq!(aisle.advance(&walking, 1_016, 0.0)[1], start);
        assert_eq!(aisle.advance(&walking, 1_032, FRAC_PI_2)[1], start);
        let step = aisle.advance(&walking, 1_048, PI);
        assert!(step[1] < start && step[2] == SAFE[2] + ROOT);
        assert_eq!(aisle.advance(&walking, 1_064, 0.0), step);
        assert!(aisle.advance(&walking, 1_080, -PI)[1] < step[1]);
    }

    #[test]
    fn raised_aisle_stays_level_both_ways_and_does_not_skip_after_pause() {
        for interval in [8, 16, 33, 50] {
            let mut aisle = Aisle {
                y: LANDING[1],
                last_ms: 0,
            };
            let mut y = LANDING[1];
            let mut t = 0;
            for _ in 0..(11_000 / interval) {
                t += interval;
                let p = aisle.advance(&Leg::Walking, t, 0.0);
                assert!(over_floor(p) && p[1] >= y && p[2] == SAFE[2] + ROOT);
                y = p[1];
            }
            let drop = aisle.advance(&Leg::Depositing(t, SAFE), t + 4_000, 0.0);
            assert!(near_stop(drop));
            t += 4_000;
            let returning = Leg::Leaving(Departure {
                since: t,
                from: 0.0,
                walking: true,
            });
            let south = PI;
            assert_eq!(aisle.advance(&returning, t + 500, south), drop);
            let after_pause = aisle.advance(&returning, t + 60_000, south);
            assert!((drop[1] - after_pause[1]).abs() < 0.09);
            t += 60_000;
            for _ in 0..(11_000 / interval) {
                t += interval;
                let p = aisle.advance(&returning, t, south);
                assert!(over_floor(p) && p[1] <= y && p[2] == drop[2]);
                y = p[1];
            }
            assert_eq!(y, LANDING[1]);
        }
    }

    #[test]
    fn native_walk_starts_on_the_south_landing_and_stays_in_the_aisle() {
        assert!((LANDING[1] - (-5602.2 - 4.0 * 1.850_586)).abs() < 0.001);
        assert_eq!(LANDING[2], STOP[2]);
        assert!(!near_stop([STOP[0], STOP[1], BEACH[2] + ROOT]));
        let mut stats = Travel::default();
        for z in [4.48, 4.46, 4.47, 4.45] {
            stats.sample(z);
        }
        assert_eq!((stats.samples, stats.low, stats.high), (4, 4.45, 4.48));
        assert!((stats.jump - 0.02).abs() < 0.001);
    }

    #[test]
    fn carry_accepts_either_bone_update_order_only_in_the_walkway() {
        let old = [LANDING[0], LANDING[1], 2.86];
        let pos = [old[0], old[1], 4.47];
        assert!(over_floor(pos) && over_floor(old));
        assert!(!over_floor(BEACH));
        assert!(!over_floor([old[0] + 2.0, old[1], 3.0]));
        let hand = [old[0] + 0.4, old[1], 4.39];
        assert_eq!(grip(hand, old, pos), Some(hand));
        let prior = [hand[0], hand[1], 2.78];
        assert!(dist(grip(prior, old, pos).unwrap(), hand) < 0.001);
        assert!(grip([0.0; 3], old, pos).is_none());
    }

    #[test]
    fn strap_stays_in_the_palm_as_the_bag_tilts() {
        let palm = [0.45, 0.0, 4.34];
        for pitch in [TILT, TILT / 2.0, 0.0] {
            let [x, y, z] = carried(palm, pitch);
            assert!((x + STRAP * pitch.sin() - (palm[0] - 0.045)).abs() < 0.001);
            assert_eq!(y, palm[1]);
            assert!((z + STRAP * pitch.cos() - (palm[2] + 0.015)).abs() < 0.001);
        }
        assert!(carried(palm, TILT)[0] > palm[0]);
        assert!(carried([0.0, 0.0, SAFE[2]], TILT)[2] > SAFE[2]);
    }

    #[test]
    fn orders_travel_in_parallel_and_the_nearest_arrives_first() {
        let mut schedule = Schedule::default();
        let origins = pandamart_empire::OPS.map(|o| [o.spot[0], o.spot[1], o.spot[2]]);
        let mut order = [0; COUNT];
        order[1] = 2_000;
        order[4] = 3_000;
        assert_eq!(schedule.next(8, order, 500, &origins), None);
        assert_eq!(schedule.due[4], 500 + 6_742);
        assert!(schedule.due[4] < schedule.due[1]);
        assert_eq!(schedule.next(8, order, 10_000, &origins), Some(4));
        // A failed spawn or unloaded mansion cannot reset elapsed travel.
        assert_eq!(schedule.next(8, order, 35_000, &origins), Some(4));
        order[4] = 0;
        assert_eq!(schedule.next(8, order, 35_100, &origins), Some(1));
        assert_eq!(schedule.due[4], 0);
        assert_eq!(schedule.next(9, order, 35_200, &origins), None);
        assert_eq!(schedule.next(9, [0; COUNT], 80_000, &origins), None);
        // Two seconds a kilometre: the Palmer dock is 3371 m from the beach.
        let metres = (origins[4][0] - BEACH[0]).hypot(origins[4][1] - BEACH[1]);
        assert!((metres - 3_370.8).abs() < 0.1, "{metres}");
    }

    #[test]
    fn the_bag_clears_the_pile_and_lands_in_the_vault() {
        let hand = [STOP[0] + 0.42, STOP[1], STOP[2] + 0.28];
        for level in 0..=6 {
            let end = top_point(level as f32);
            assert_eq!(handoff(hand, end, 400), hand);
            assert!(handoff(hand, end, 1_150)[2] > end[2]);
            assert_eq!(handoff(hand, end, 1_850), end);
            assert_eq!(handoff(hand, end, 3_850), end);
        }
        let piles = Piles::default();
        let [x, y, z] = drop_point(&piles);
        assert!((-7635.1..-7630.3).contains(&x));
        assert!((-5600.9..-5595.1).contains(&y));
        assert!(z > SAFE[2]);
    }

    #[test]
    fn route_passes_through_open_centre_and_requires_actual_arrival() {
        assert_eq!(LANDING[0], STOP[0]);
        assert!((BEACH[0] + 7632.8).abs() < 0.001);
        const { assert!(BEACH[1] < -5615.0 && STOP[1] > -5600.0) };
        assert!(!near_stop(BEACH));
        assert!(!in_hall(BEACH));
        assert!(!in_hall(crate::deed::LANDING));
        assert!(in_hall([-7632.0, -5597.0, 4.45]));
        assert!(!near_stop([STOP[0], STOP[1], STOP[2] - 0.5]));
        assert!(!near_stop([STOP[0], STOP[1] - 1.5, STOP[2] + 1.0]));
        assert!(near_stop([STOP[0], STOP[1], STOP[2] + 1.0]));
        let cells = crate::walk_cells([12, 34], STOP);
        assert_eq!(&cells[..2], &[12, 34]);
        let back = [
            f32::from_bits(cells[2] as u32),
            f32::from_bits((cells[2] >> 32) as u32),
            f32::from_bits(cells[3] as u32),
        ];
        for i in 0..3 {
            assert!((back[i] - STOP[i]).abs() < 0.001);
        }
        assert_eq!(cells[4] >> 32, 30_000);
        assert_eq!(f32::from_bits(cells[4] as u32), 1.0);
        assert!(cells[7..].iter().all(|&c| c == 0));
        assert_eq!(cells[5], 1);
    }

    #[test]
    fn vault_waits_for_the_villa_floor_and_all_thirteen_pieces() {
        let mut v = Vault::default();
        let mut sites = Sites::default();
        assert!(!v.sync(true, 10_000, &mut sites));
        assert!(sites.all().is_empty());
        assert!(!v.sync(true, 11_499, &mut sites));
        assert!(!v.sync(true, 11_500, &mut sites));
        assert_eq!(sites.expected(SAFE_SITE), 13);
        assert_eq!(sites.get(SAFE_SITE).unwrap().radius, VAULT_RADIUS);
        sites.report(SAFE_SITE, 12);
        assert!(!v.sync(true, 11_600, &mut sites));
        sites.report(SAFE_SITE, 13);
        assert!(v.sync(true, 11_700, &mut sites));
        // Leaving retires it; re-entry starts the delay again, never a second copy.
        assert!(!v.sync(false, 11_800, &mut sites));
        assert!(sites.all().is_empty());
        assert!(!v.sync(true, 11_900, &mut sites));
        assert!(sites.all().is_empty());
        assert!(!v.sync(true, 13_399, &mut sites));
        assert!(!v.sync(true, 13_400, &mut sites));
        assert_eq!(sites.all().len(), 1);
        assert_eq!(sites.expected(SAFE_SITE), 13);
    }
}
