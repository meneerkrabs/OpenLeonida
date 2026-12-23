//! shopguards.rs `maker_tick`, `poll`, `slot_step`, `make`, `configure`, `behave`,
//! `join`, `follow_task`, `spot_near`, `assist` and `Regroup`.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::*;
use std::collections::VecDeque;

const STEP_MS: u64 = 250;
const TASK_MS: u64 = 30_000;
const REGROUP_MS: u32 = 3_000;
/// The game keeps this many of the script entity table free.
pub const RESERVE_FOR_GAME: u32 = 120;
/// joaat("rel_player_ally").
pub const REL_PLAYER_ALLY: u32 = 0xa448_ef1c;
/// joaat("buddy_on_mission") and joaat("buddy_force_armed").
pub const TAGS: [u32; 2] = [0xe0d2_835f, 0xc078_c60e];
/// The wait pose, "stand_police_guard".
pub const WAIT_POSE: u32 = 0x7973_21eb;
/// AlwaysFight, DisableFlee, AlwaysFlee, UseCover, LeaveVehicles, EquipBest, DriveBys.
pub const COMBAT: [(u8, bool); 7] = [
    (7, true),
    (43, true),
    (8, false),
    (102, true),
    (75, true),
    (6, true),
    (61, true),
];
/// DontInfluenceWantedLevel, NeverLeavesGroup, CantWitnessCrimes.
pub const FLAGS: [u16; 3] = [7, 222, 113];

/// Read-only answers of the host's single script-tick owner. Nothing here may write.
pub trait World {
    fn exists(&mut self, e: Entity) -> bool;
    fn dead(&mut self, e: Entity) -> bool;
    fn coords(&mut self, e: Entity) -> Point;
    /// Radians.
    fn heading(&mut self, e: Entity) -> f32;
    fn vehicle_of(&mut self, ped: Entity) -> Option<Entity>;
    fn passengers(&mut self, vehicle: Entity) -> u32;
    fn seat_free(&mut self, vehicle: Entity, seat: u32) -> bool;
    fn getting_in(&mut self, ped: Entity) -> bool;
    /// In combat with `target`; `None`: with anyone.
    fn in_combat(&mut self, ped: Entity, target: Option<Entity>) -> bool;
    /// The player's existing group; `None` when he has none (a zero handle is none).
    fn group_of(&mut self, ped: Entity) -> Option<Group>;
    /// `false` for a group that no longer exists.
    fn is_member(&mut self, ped: Entity, group: Group) -> bool;
    /// 0 for a group that no longer exists.
    fn group_size(&mut self, group: Group) -> u32;
    /// `None` for a group that no longer exists.
    fn group_member(&mut self, group: Group, index: u32) -> Option<Entity>;
    /// Whether a world ray from `a` to `b` hits something.
    fn ray_hit(&mut self, a: Point, b: Point) -> bool;
    /// The model is in the image and is a ped.
    fn ped_model(&mut self, model: u64) -> bool;
    fn max_health(&mut self, ped: Entity) -> i32;
    /// Held or best weapon hash, 0 with neither.
    fn weapon(&mut self, ped: Entity) -> u32;
    /// The `index`th ped of the pool, for the fight check.
    fn person(&mut self, index: usize) -> Option<Entity>;
}

/// One maker tick's readings.
#[derive(Clone, Copy, Debug)]
pub struct Sight {
    pub frame: Frame,
    /// The save is restored.
    pub ready: bool,
    /// The maker thread; none: nothing happens.
    pub maker: Option<u32>,
    pub world_ms: u64,
    pub player_dead: bool,
    pub faded_out: bool,
    pub switching: bool,
    pub cutscene: bool,
    /// The title shows an objective that is not a line of the mod's.
    pub objective: bool,
    pub places: Places,
    /// The script entity table: in use and size.
    pub table: Option<(u32, u32)>,
}

/// Everything the guards may ask of the host, in v7 call order. The host validates each one
/// again before applying it. Every ped named is one the host made for a [`Intent::AskPed`],
/// except the player as leader or target and a confirmed attacker as a target.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// The prompt source's line; `None` withdraws it.
    Offer(Option<Notice>),
    /// The async ped creation; answer with [`Guards::made`].
    AskPed {
        request: u32,
        model: u64,
        at: Point,
        /// Radians.
        heading: f32,
    },
    MissionEntity(Entity),
    DeletePed(Entity),
    /// SET_PED_AS_NO_LONGER_NEEDED: a dead guard is the game's to remove.
    NoLongerNeeded(Entity),
    Relationship(Entity, u32),
    BlockEvents(Entity, bool),
    FleeAttributes(Entity),
    CombatAttribute(Entity, u8, bool),
    CombatAbility(Entity, u8),
    Accuracy(Entity, u8),
    ConfigFlag(Entity, u16),
    /// Witnesses and witness reports suppressed, and everybody ignores his crimes.
    IgnoreCrimes(Entity),
    BehaviorTag(Entity, u32),
    BuddyMode(Entity),
    /// SET_ENTITY_MAX_HEALTH then SET_ENTITY_HEALTH.
    Health(Entity, i32),
    Loadout(Entity, u32),
    CreateGroup {
        leader: Entity,
    },
    /// Separation range 300 m and group follow on, once a group.
    SetUpGroup(Group),
    /// SET_PED_AS_GROUP_MEMBER and the leader teleport.
    Join(Entity, Group),
    LeaveGroup(Entity),
    FollowOffset {
        ped: Entity,
        leader: Entity,
        offset: Point,
        speed: f32,
        timeout_ms: u32,
        persist: bool,
    },
    ClearTasks(Entity),
    StandStill(Entity),
    Scenario(Entity, u32),
    EnterVehicle {
        ped: Entity,
        vehicle: Entity,
        seat: u32,
    },
    IntoVehicle {
        ped: Entity,
        vehicle: Entity,
        seat: u32,
    },
    LeaveVehicle(Entity),
    MoveTo(Entity, Point),
    Combat {
        ped: Entity,
        target: Entity,
    },
}

#[derive(Clone, Copy, Debug, Default)]
struct Regroup {
    sample: Option<(u64, f32)>,
    retry_at: u64,
}

impl Regroup {
    fn due(&mut self, now: u64, distance: f32, free_on_foot: impl FnOnce() -> bool) -> bool {
        if now < self.retry_at || !(8.0..=60.0).contains(&distance) || !free_on_foot() {
            self.sample = None;
            return false;
        }
        let (since, previous) = *self.sample.get_or_insert((now, distance));
        if now.saturating_sub(since) < 1_000 {
            return false;
        }
        if previous - distance >= 0.75 {
            self.sample = Some((now, distance));
            return false;
        }
        self.sample = None;
        self.retry_at = now + u64::from(REGROUP_MS) + 2_000;
        true
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
enum Here {
    #[default]
    No,
    Making,
    Yes,
}

#[derive(Clone, Copy, Debug, Default)]
pub(crate) struct Body {
    here: Here,
    ped: Entity,
    request: u32,
    since: u64,
    maker: u32,
    tier: usize,
    retry_at: u64,
    fails: u32,
    arm_at: u64,
    armed_tries: usize,
    member: bool,
    joining: bool,
    joins_failed: u32,
    follow_task: bool,
    group_check_at: u64,
    regroup: Regroup,
    car_since: Option<u64>,
    enter_at: u64,
    seat: Option<u32>,
    leave_at: u64,
    far_since: Option<u64>,
    wait_at: Option<Point>,
    pub(crate) told_wait: bool,
    /// Removal asked: kept, and asked again, until the ped is gone.
    leaving: bool,
}

impl Body {
    /// Ask the host to remove him; the slot keeps him until that is read back.
    fn remove(&mut self, retry_at: u64, wait_at: Option<Point>, out: &mut Vec<Intent>) {
        (self.leaving, self.retry_at, self.wait_at) = (true, retry_at, wait_at);
        delete(self.ped, out);
    }
}

fn delete(ped: Entity, out: &mut Vec<Intent>) {
    out.push(Intent::MissionEntity(ped));
    out.push(Intent::DeletePed(ped));
}

/// What a slot is doing, for the summary's page.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Duty {
    With,
    Waiting,
    Coming,
    OffForMission,
    WaitingOutside,
    WaitingAshore,
}

impl Duty {
    /// v7's words on the summary's page.
    pub fn line(self) -> &'static str {
        match self {
            Self::With => "with you",
            Self::Waiting => "waiting where you left him",
            Self::Coming => "on his way",
            Self::OffForMission => "off duty until the mission ends",
            Self::WaitingOutside => "waiting outside",
            Self::WaitingAshore => "waiting ashore",
        }
    }
}

#[derive(Debug)]
pub struct Guards {
    pub(crate) owner: Owner,
    pub(crate) hired: [Option<usize>; CAP],
    pub(crate) paid_day: i64,
    pub(crate) wait: bool,
    pub(crate) wage_retry: u64,
    pub(crate) lines: VecDeque<Notice>,
    pub(crate) shown: Option<(Notice, u64)>,
    pub(crate) bodies: [Body; CAP],
    pub(crate) reload: bool,
    pub(crate) mission: Option<Mission>,
    pub(crate) place: Option<Place>,
    watch: Watch,
    settle: Settle,
    pub(crate) group: Option<Group>,
    pub(crate) ranged: VecDeque<Group>,
    models: [Option<u64>; 3],
    requests: u32,
    step_at: u64,
    assist_at: u64,
}

impl Guards {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            hired: [None; CAP],
            paid_day: 0,
            wait: false,
            wage_retry: 0,
            lines: VecDeque::with_capacity(8),
            shown: None,
            bodies: [Body::default(); CAP],
            reload: false,
            mission: None,
            place: None,
            watch: Watch::default(),
            settle: Settle::default(),
            group: None,
            ranged: VecDeque::with_capacity(8),
            models: [None; 3],
            requests: 0,
            step_at: 0,
            assist_at: 0,
        }
    }

    pub fn hired(&self) -> [Option<usize>; CAP] {
        self.hired
    }
    pub fn paid_day(&self) -> i64 {
        self.paid_day
    }
    pub fn waiting(&self) -> bool {
        self.wait
    }
    /// The guard's ped in this slot, if one is in the world.
    pub fn ped(&self, slot: usize) -> Option<Entity> {
        let b = self.bodies.get(slot)?;
        (b.here == Here::Yes).then_some(b.ped)
    }
    /// For the host's ambient clearances: never treat one of these as a bystander.
    pub fn owns(&self, ped: Entity) -> bool {
        self.bodies
            .iter()
            .any(|b| b.here == Here::Yes && b.ped == ped)
    }

    pub fn duty(&self, slot: usize) -> Option<Duty> {
        self.hired.get(slot).copied().flatten()?;
        Some(match self.bodies[slot].here {
            Here::Yes if self.wait => Duty::Waiting,
            Here::Yes => Duty::With,
            Here::Making => Duty::Coming,
            Here::No if self.mission.is_some() => Duty::OffForMission,
            Here::No => match self.place {
                Some(Place::Home | Place::BusinessRoom) => Duty::WaitingOutside,
                Some(Place::Yacht | Place::CruiseShip) => Duty::WaitingAshore,
                None => Duty::Coming,
            },
        })
    }

    /// The end of an [`Intent::AskPed`]. A ped nobody waits for any more is deleted.
    pub fn made(
        &mut self,
        f: Frame,
        request: u32,
        ped: Option<Entity>,
        world: &mut impl World,
        out: &mut Vec<Intent>,
    ) {
        out.clear();
        // Never the player, nobody, or a ped a slot already holds.
        let ped =
            ped.filter(|&p| p != [0; 2] && p != f.owner.actor && !self.owns(p) && world.exists(p));
        let slot = self
            .bodies
            .iter()
            .position(|b| b.here == Here::Making && b.request == request);
        let current = f.owner.profile == self.owner.profile
            && f.owner.generation == self.owner.generation
            && !self.reload;
        let Some(i) = slot.filter(|_| current) else {
            if let Some(p) = ped {
                delete(p, out);
            }
            return;
        };
        let now = f.ms;
        let b = &mut self.bodies[i];
        let Some(p) = ped else {
            b.here = Here::No;
            b.fails += 1;
            b.retry_at = now + 5_000 * u64::from(b.fails.min(12));
            return;
        };
        (b.here, b.ped, b.since, b.fails) = (Here::Yes, p, now, 0);
        if self.hired[i] == Some(b.tier) {
            self.configure(i, now, world, out);
        } else {
            // Dismissed while he was being made.
            b.remove(0, None, out);
        }
    }

    fn configure(&mut self, i: usize, now: u64, world: &mut impl World, out: &mut Vec<Intent>) {
        let b = &mut self.bodies[i];
        let (p, tier) = (b.ped, &TIERS[b.tier]);
        out.push(Intent::MissionEntity(p));
        out.push(Intent::Relationship(p, REL_PLAYER_ALLY));
        out.push(Intent::BlockEvents(p, false));
        out.push(Intent::FleeAttributes(p));
        out.extend(COMBAT.map(|(a, on)| Intent::CombatAttribute(p, a, on)));
        out.push(Intent::CombatAbility(p, tier.ability));
        out.push(Intent::Accuracy(p, tier.accuracy));
        out.extend(FLAGS.map(|flag| Intent::ConfigFlag(p, flag)));
        out.push(Intent::IgnoreCrimes(p));
        out.push(Intent::BehaviorTag(p, TAGS[0]));
        out.push(Intent::BuddyMode(p));
        out.push(Intent::BehaviorTag(p, TAGS[1]));
        let most = (world.max_health(p).max(100) as f32 * tier.health).round() as i32;
        out.push(Intent::Health(p, most));
        out.push(Intent::Loadout(p, tier.loadouts[0]));
        (b.arm_at, b.armed_tries) = (now + 2_500, 1);
        (b.member, b.joining, b.joins_failed) = (false, false, 0);
        (b.follow_task, b.group_check_at, b.told_wait) = (false, 0, false);
    }

    /// On the maker thread, every frame or so; steps are 250 ms apart.
    pub fn tick(&mut self, s: &Sight, world: &mut impl World, out: &mut Vec<Intent>) {
        out.clear();
        let Some(maker) = s.maker else { return };
        let owner = s.frame.owner;
        if owner.profile != self.owner.profile || owner.generation != self.owner.generation {
            return;
        }
        let now = s.frame.ms;
        // Creations that never answered.
        for b in &mut self.bodies {
            if b.here == Here::Making && now > b.since + TASK_MS {
                b.here = Here::No;
                if b.maker == maker {
                    b.fails += 1;
                    b.retry_at = now + 5_000 * u64::from(b.fails.min(12));
                }
            }
        }
        if now < self.step_at {
            return;
        }
        self.step_at = now + STEP_MS;
        let me = owner.actor;
        let pos = world.coords(me);
        if self.reload {
            self.reload = false;
            for b in &mut self.bodies {
                if b.here == Here::Yes {
                    // The slot step below asks for the removal.
                    (b.leaving, b.wait_at) = (true, None);
                } else {
                    *b = Body {
                        retry_at: b.retry_at,
                        ..Body::default()
                    };
                }
            }
        }
        for b in &mut self.bodies {
            if b.here == Here::Yes && b.maker != maker {
                out.push(Intent::MissionEntity(b.ped));
                b.maker = maker;
            }
        }
        let companion = self.companion(me, world);
        self.mission = self.watch.read(now, s.cutscene, companion, s.objective);
        self.place = s.places.off(pos);
        let settled = self.settle.read(now, pos);
        let ok = s.ready
            && s.world_ms >= 10_000
            && !s.player_dead
            && !s.faded_out
            && !s.switching
            && self.place.is_none()
            && self.mission.is_none();
        let car = world.vehicle_of(me);
        for i in 0..CAP {
            self.slot_step(i, s, pos, car, ok, settled, maker, world, out);
        }
        self.assist(now, me, pos, world, out);
    }

    /// The slot's body goes at the next step, and its waiting place with it: the next
    /// hire of the slot is made near the player, never at a place left behind.
    pub(crate) fn vacate(&mut self, i: usize) {
        let b = &mut self.bodies[i];
        b.wait_at = None;
        b.leaving |= b.here == Here::Yes;
    }

    /// Someone in his group who is neither him nor a guard: a mission's companion.
    fn companion(&self, me: Entity, world: &mut impl World) -> Option<Entity> {
        let g = self.group?;
        for k in 0..world.group_size(g).min(19) {
            if let Some(m) = world.group_member(g, k)
                && m != [0; 2]
                && m != me
                && !self.owns(m)
                && world.exists(m)
            {
                return Some(m);
            }
        }
        None
    }

    #[allow(clippy::too_many_arguments)]
    fn slot_step(
        &mut self,
        i: usize,
        s: &Sight,
        pos: Point,
        car: Option<Entity>,
        ok: bool,
        settled: bool,
        maker: u32,
        world: &mut impl World,
        out: &mut Vec<Intent>,
    ) {
        let now = s.frame.ms;
        let b = self.bodies[i];
        if b.here == Here::Yes && b.leaving {
            if world.exists(b.ped) {
                delete(b.ped, out);
            } else {
                self.bodies[i] = Body {
                    retry_at: b.retry_at,
                    wait_at: b.wait_at,
                    ..Body::default()
                };
            }
            return;
        }
        if b.here == Here::Yes && self.hired[i] != Some(b.tier) {
            // Not hired any more through a path that missed `vacate`: he goes too.
            if !world.exists(b.ped) {
                self.bodies[i] = Body::default();
            } else if world.dead(b.ped) {
                out.push(Intent::LeaveGroup(b.ped));
                out.push(Intent::NoLongerNeeded(b.ped));
                self.bodies[i] = Body::default();
            } else {
                // A former employee stays friendly until he is gone.
                out.push(Intent::LeaveGroup(b.ped));
                self.bodies[i].remove(0, None, out);
            }
            return;
        }
        match (self.hired[i], b.here) {
            (_, Here::Making) | (None, _) => {}
            (Some(t), Here::No) => {
                if !ok || now < b.retry_at {
                    return;
                }
                if let Some(v) = car {
                    let seats = world.passengers(v).min(15);
                    if !(0..seats).any(|k| world.seat_free(v, k)) {
                        return;
                    }
                }
                if !settled {
                    return;
                }
                let (at, heading) = match b.wait_at.filter(|_| self.wait) {
                    Some(w) if dist(w, pos) < 150.0 => (w, 0.0),
                    Some(_) => return,
                    None => spot_near(s.frame.owner.actor, pos, i, world),
                };
                self.make(i, t, at, heading, now, s.table, maker, world, out);
            }
            (Some(t), Here::Yes) => {
                if !world.exists(b.ped) {
                    // Gone, not dead: made again.
                    self.bodies[i] = Body {
                        retry_at: now + 2_000,
                        wait_at: b.wait_at,
                        ..Body::default()
                    };
                } else if world.dead(b.ped) {
                    self.hired[i] = None;
                    // Else a body left in the group reads as a mission's companion.
                    out.push(Intent::LeaveGroup(b.ped));
                    out.push(Intent::NoLongerNeeded(b.ped));
                    self.bodies[i] = Body::default();
                    self.say(Notice::Killed { tier: t });
                } else if !ok {
                    self.bodies[i].remove(now + 1_000, b.wait_at, out);
                } else {
                    self.behave(i, s.frame.owner.actor, pos, car, now, world, out);
                }
            }
        }
    }

    #[allow(clippy::too_many_arguments)]
    fn make(
        &mut self,
        i: usize,
        t: usize,
        at: Point,
        heading: f32,
        now: u64,
        table: Option<(u32, u32)>,
        maker: u32,
        world: &mut impl World,
        out: &mut Vec<Intent>,
    ) {
        let pending = self
            .bodies
            .iter()
            .filter(|b| b.here == Here::Making)
            .count() as u64;
        if let Some((used, cap)) = table
            && u64::from(used) + pending + 1 + u64::from(RESERVE_FOR_GAME) > u64::from(cap)
        {
            self.bodies[i].retry_at = now + 2_000;
            return;
        }
        let model = self.models[t].or_else(|| {
            TIERS[t]
                .models
                .iter()
                .map(|name| pandamart_vehicles::model_key(name))
                .find(|&m| world.ped_model(m))
        });
        let Some(model) = model else {
            self.bodies[i].retry_at = now + 60_000;
            return;
        };
        self.models[t] = Some(model);
        self.requests = self.requests.wrapping_add(1);
        out.push(Intent::AskPed {
            request: self.requests,
            model,
            at,
            heading: heading.to_radians(),
        });
        self.bodies[i] = Body {
            here: Here::Making,
            request: self.requests,
            since: now,
            maker,
            tier: t,
            wait_at: self.bodies[i].wait_at,
            ..Body::default()
        };
    }

    #[allow(clippy::too_many_arguments)]
    fn behave(
        &mut self,
        i: usize,
        me: Entity,
        pos: Point,
        car: Option<Entity>,
        now: u64,
        world: &mut impl World,
        out: &mut Vec<Intent>,
    ) {
        let taken = self.bodies.map(|b| b.seat);
        let wait = self.wait;
        let b = &mut self.bodies[i];
        let p = b.ped;
        let at = world.coords(p);
        let d = dist(at, pos);
        if b.arm_at != 0 && now >= b.arm_at {
            let list = TIERS[b.tier].loadouts;
            if world.weapon(p) == 0 && b.armed_tries < list.len() + 1 {
                out.push(Intent::Loadout(p, list[b.armed_tries.min(list.len() - 1)]));
                b.armed_tries += 1;
                b.arm_at = now + 2_500;
            } else {
                b.arm_at = 0;
            }
        }
        if wait {
            b.regroup = Regroup::default();
            if !b.told_wait {
                out.push(Intent::LeaveGroup(p));
                out.push(Intent::ClearTasks(p));
                out.push(Intent::StandStill(p));
                out.push(Intent::Scenario(p, WAIT_POSE));
                (b.told_wait, b.member, b.joining) = (true, false, false);
                b.wait_at = Some(at);
            }
            if d > 300.0 {
                b.remove(0, b.wait_at.or(Some(at)), out);
            }
            return;
        }
        if b.told_wait || b.wait_at.is_some() {
            // The wait cleared his tasks: one who follows by task gets it again.
            (b.told_wait, b.wait_at, b.group_check_at, b.follow_task) = (false, None, 0, false);
            out.push(Intent::ClearTasks(p));
        }
        if d > 250.0 {
            b.remove(now + 500, None, out);
            return;
        }
        if now >= b.group_check_at {
            b.group_check_at = now + 1_000;
            let group = world.group_of(me);
            let member = group.is_some_and(|g| world.is_member(p, g));
            if b.joining {
                b.joining = false;
                b.joins_failed = if member { 0 } else { b.joins_failed + 1 };
            }
            b.member = member;
            self.group = group.or(self.group);
            match group {
                None => {
                    out.push(Intent::CreateGroup { leader: me });
                    b.joins_failed = b.joins_failed.saturating_add(1);
                }
                Some(g) => {
                    if !self.ranged.contains(&g) {
                        if self.ranged.len() == 8 {
                            self.ranged.pop_front();
                        }
                        self.ranged.push_back(g);
                        out.push(Intent::SetUpGroup(g));
                    }
                    if !member && b.joins_failed < 3 {
                        out.push(Intent::Join(p, g));
                        b.joining = true;
                    }
                }
            }
            if !b.member && !b.follow_task && car.is_none() && b.joins_failed >= 3 {
                out.push(follow(p, me, i, false));
                b.follow_task = true;
            }
        }
        let his = world.vehicle_of(p);
        let (member, enter_at, leave_at) = (b.member, b.enter_at, b.leave_at);
        if b.regroup.due(now, d, || {
            member
                && car.is_none()
                && his.is_none()
                && now >= enter_at
                && now >= leave_at
                && !world.getting_in(me)
                && !world.getting_in(p)
                && !world.in_combat(p, None)
        }) {
            out.push(follow(p, me, i, true));
        }
        let Some(v) = car else {
            (b.car_since, b.seat) = (None, None);
            if his.is_some() {
                if now >= b.leave_at {
                    out.push(Intent::LeaveVehicle(p));
                    b.leave_at = now + 4_000;
                }
            } else if d > 60.0 {
                if now >= *b.far_since.get_or_insert(now) + 4_000 {
                    b.far_since = None;
                    let (spot, _) = spot_near(me, pos, i, world);
                    out.push(Intent::MoveTo(p, spot));
                }
            } else {
                b.far_since = None;
            }
            return;
        };
        if his == Some(v) {
            (b.car_since, b.seat, b.far_since) = (None, None, None);
            return;
        }
        let since = *b.car_since.get_or_insert(now);
        // The group's own boarding first.
        if now < since + 3_000 || world.getting_in(p) {
            return;
        }
        let seats = world.passengers(v).min(15);
        let free = (0..seats)
            .find(|&k| !(0..CAP).any(|j| j != i && taken[j] == Some(k)) && world.seat_free(v, k));
        let Some(seat) = free else { return };
        if now >= since + 15_000 || dist(at, world.coords(v)) > 30.0 {
            out.push(Intent::IntoVehicle {
                ped: p,
                vehicle: v,
                seat,
            });
            b.seat = Some(seat);
        } else if now >= b.enter_at {
            out.push(Intent::EnterVehicle {
                ped: p,
                vehicle: v,
                seat,
            });
            (b.enter_at, b.seat) = (now + 6_000, Some(seat));
        }
    }

    /// Anyone in combat with the player within 50 m is given to every guard not already
    /// fighting, once a second. Guards get no task against anyone else.
    fn assist(
        &mut self,
        now: u64,
        me: Entity,
        pos: Point,
        world: &mut impl World,
        out: &mut Vec<Intent>,
    ) {
        let on_duty = |b: &Body| b.here == Here::Yes && !b.leaving;
        if now < self.assist_at || !self.bodies.iter().any(on_duty) {
            return;
        }
        self.assist_at = now + 1_000;
        let mut free = [None; CAP];
        for (slot, b) in free.iter_mut().zip(&self.bodies) {
            if on_duty(b) && !world.in_combat(b.ped, None) {
                let at = world.coords(b.ped);
                // A guard waiting far off is not called over.
                if dist(at, pos) <= 80.0 {
                    *slot = Some((b.ped, at, None::<(f32, Entity)>));
                }
            }
        }
        let mut index = 0;
        while let Some(h) = world.person(index) {
            index += 1;
            if h == [0; 2] || h == me || self.owns(h) {
                continue;
            }
            let at = world.coords(h);
            if dist(at, pos) > 50.0 || !world.in_combat(h, Some(me)) || world.dead(h) {
                continue;
            }
            for (_, from, best) in free.iter_mut().flatten() {
                let d = dist(at, *from);
                if best.is_none_or(|(b, _)| d < b) {
                    *best = Some((d, h));
                }
            }
        }
        for (ped, _, best) in free.into_iter().flatten() {
            if let Some((_, target)) = best {
                out.push(Intent::Combat { ped, target });
            }
        }
    }

    /// Unload: every guard body removed, the payroll kept. Call until `true`; answer any
    /// creation still out with [`Guards::made`] so its ped is deleted.
    pub fn release(&mut self, world: &mut impl World, out: &mut Vec<Intent>) -> bool {
        out.clear();
        for b in &mut self.bodies {
            if b.here == Here::Yes && world.exists(b.ped) {
                if world.dead(b.ped) {
                    out.push(Intent::LeaveGroup(b.ped));
                    out.push(Intent::NoLongerNeeded(b.ped));
                    *b = Body::default();
                } else {
                    out.push(Intent::LeaveGroup(b.ped));
                    b.remove(0, None, out);
                }
            } else {
                *b = Body::default();
            }
        }
        self.shown = None;
        self.lines.clear();
        out.push(Intent::Offer(None));
        self.bodies.iter().all(|b| b.here == Here::No)
    }
}

fn follow(ped: Entity, leader: Entity, slot: usize, regroup: bool) -> Intent {
    Intent::FollowOffset {
        ped,
        leader,
        offset: [slot as f32 - 1.0, -2.5, 0.0],
        speed: if regroup { 3.0 } else { 2.0 },
        timeout_ms: if regroup { REGROUP_MS } else { u32::MAX },
        persist: !regroup,
    }
}

/// Behind him (the slot to the side), else in front, left or right, clear of walls and with
/// ground within 2 m; the heading is his, in degrees.
fn spot_near(me: Entity, pos: Point, slot: usize, world: &mut impl World) -> (Point, f32) {
    let yaw = world.heading(me);
    let yaw = if yaw.is_finite() { yaw } else { 0.0 };
    let (sin, cos) = yaw.sin_cos();
    let (fw, rt) = ([-sin, cos], [cos, sin]);
    let h = yaw.to_degrees().rem_euclid(360.0);
    let side = slot as f32 - 1.0;
    let tries = [
        (-2.6, side * 1.3),
        (2.6, side * 1.3),
        (side * 0.8, -2.4),
        (side * 0.8, 2.4),
    ];
    for (ahead, right) in tries {
        let at = [
            pos[0] + fw[0] * ahead + rt[0] * right,
            pos[1] + fw[1] * ahead + rt[1] * right,
            pos[2],
        ];
        let chest = |p: Point, up: f32| [p[0], p[1], p[2] + up];
        if !world.ray_hit(chest(pos, 0.3), chest(at, 0.3))
            && world.ray_hit(chest(at, 1.0), chest(at, -2.0))
        {
            return (at, h);
        }
    }
    ([pos[0] - fw[0] * 0.8, pos[1] - fw[1] * 0.8, pos[2]], h)
}
