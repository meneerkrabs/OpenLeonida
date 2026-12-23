//! shopbribes.rs `tick`, `start_grace`, `start_road`, `start_look`, `reset` and the row states.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::blocks::Blocks;
use crate::traffic::{finite, flat, removable};
use crate::*;
use pandamart_core::{Config, K};
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

/// A restore not read back this long is reported once.
const UNRESTORED_MS: u64 = 5_000;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Action {
    Clear,
    Look,
    Road,
}

/// One tick's readings. The host fills it; the core never asks the title.
#[derive(Clone, Copy, Debug)]
pub struct Sight {
    /// `ms` is monotonic real time, running through pauses.
    pub frame: Frame,
    /// The save is restored and the player exists.
    pub ready: bool,
    pub pos: Point,
    /// The vehicle he is in.
    pub vehicle: Option<Entity>,
    /// That vehicle's heading in radians.
    pub heading: Option<f32>,
    /// GET_GAMEPLAY_CAM_ROT's yaw, in the game's unit (v7 turns degrees into radians).
    pub camera: Option<f32>,
    pub stars: i32,
    /// GET_MAX_WANTED_LEVEL; `None` when unreadable.
    pub max_wanted: Option<i32>,
    /// The title shows its own mission objective (not one of the mod's).
    pub mission: bool,
    pub waypoint: Option<Point>,
    /// The airport warning's readings (shopairport.rs).
    pub air: Air,
    /// A row pressed since the last tick. Pass it once.
    pub asked: Option<Action>,
}

impl Sight {
    fn marker(&self) -> Option<Point> {
        self.waypoint
            .filter(|w| w.iter().all(|c| c.is_finite() && c.abs() < 1.0e6))
    }
    /// Flat distance to the marker; 0 without one or without a position.
    fn distance(&self) -> f32 {
        self.marker()
            .map(|w| flat(self.pos, w))
            .filter(|d| d.is_finite())
            .unwrap_or(0.0)
    }
}

/// The host's world for one tick: the vehicles near him, the fleet readings and the maker.
pub struct Host<'a> {
    pub traffic: &'a mut dyn TrafficAdapter,
    pub fleet: Fleet<'a>,
    pub maker: &'a mut dyn Maker,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Refusal {
    NotReady,
    Mission,
    NotWanted,
    Wanted,
    RoadActive,
    LookActive,
    NoMarker,
    TooClose,
    /// The wanted ceiling cannot be read, so it could not be put back.
    NoCeiling,
    Payment(Money),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Notice {
    /// The level is cleared; `paid` 0 in free mode.
    Cleared {
        paid: u32,
    },
    LookingAway {
        paid: u32,
        minutes: u64,
    },
    RoadClear {
        paid: u32,
        seconds: u64,
    },
    Refused {
        action: Action,
        why: Refusal,
    },
    /// "The police are watching again."
    Watching,
    /// "The road is open again."
    RoadOpen(Opened),
    /// The old ceiling has not been read back; the restore is still being asked.
    Unrestored {
        ceiling: i32,
    },
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Opened {
    Arrived,
    MarkerGone,
    Time,
    /// A load, a new session or an unload.
    Ended,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// The wanted level and his record gone.
    ClearWanted,
    /// Every tick while anything bought holds: ceiling 0, police ignore him, his actions
    /// bring no stars. `quiet_traffic`: both vehicle density multipliers 0 this frame.
    Hold {
        quiet_traffic: bool,
    },
    /// Put the old ceiling back and end the ignoring. Repeated until the ceiling reads back.
    Release {
        ceiling: i32,
    },
    /// Delete this driver, then this car. The host rechecks both before it does.
    RemoveTraffic {
        car: Entity,
        driver: Entity,
    },
    /// CLEAR_PLAYER_WANTED_LEVEL alone: the airport's warning declined (shopairport.rs).
    DeclineWarning,
    /// SET_ENTITY_AS_MISSION_ENTITY (1, 1).
    MissionEntity(Entity),
    /// FREEZE_ENTITY_POSITION.
    Freeze(Entity, bool),
    /// SET_ENTITY_COORDS (x, y, z, 0, 0, 0, 0, 0).
    Coords(Entity, Point),
    /// SET_ENTITY_ROTATION (0, 0, z in radians, 2, 1).
    Rotation(Entity, f32),
    /// SET_ENTITY_HEADING in radians.
    Heading(Entity, f32),
    /// v7 `ground`: FREEZE_ENTITY_POSITION (0), IS_VEHICLE_ON_GROUND_PROPERLY read, FREEZE (1).
    /// The host answers the reading through `Fleet::grounded`.
    Settle(Entity),
    /// CLEAR_PED_TASKS_IMMEDIATELY (0, 0).
    ClearTasks(Entity),
    /// TASK_START_SCENARIO_IN_PLACE_HASH (the officer's stance, 0, 1, 0, -1.0, 0).
    Scenario(Entity),
    /// SET_BLOCKING_OF_NON_TEMPORARY_EVENTS.
    BlockEvents(Entity, bool),
    /// SET_PED_KEEP_TASK.
    KeepTask(Entity, bool),
    /// SET_PED_RELATIONSHIP_GROUP_HASH (the player's allies).
    Relation(Entity),
    /// _GIVE_WEAPON_COLLECTION_TO_PED (the officer's loadout, at v7's stage).
    Loadout(Entity),
    /// The patrol car's look (v7 `makers`), in v7's order: SET_VEHICLE_ENGINE_ON (1, 1, 0),
    /// AUDIO::SET_SIREN_WITH_NO_DRIVER (1), SET_VEHICLE_HAS_MUTED_SIRENS (1),
    /// SET_VEHICLE_SIREN (1), _SET_VEHICLE_SPECIAL_LIGHTS (1), then
    /// _SET_EMERGENCY_VEHICLE_SIREN_STATE (`state`, 1, 0) for a made van only, then
    /// SET_VEHICLE_DOORS_LOCKED (2). A borrowed patrol car gets no siren state.
    Look {
        car: Entity,
        state: Option<u8>,
    },
    /// SET_VEHICLE_DOORS_LOCKED; 1 when a car is let go.
    Doors(Entity, u8),
    /// Handed back to traffic at the end: SET_VEHICLE_SIREN (0), _SET_VEHICLE_SPECIAL_LIGHTS
    /// (0), SET_VEHICLE_AS_NO_LONGER_NEEDED. The host rechecks that nobody sits in it.
    ReleaseCar(Entity),
    /// SET_PED_AS_NO_LONGER_NEEDED.
    ReleaseOfficer(Entity),
    /// DELETE_VEHICLE, after its `MissionEntity`. The host rechecks that it exists and is
    /// empty before it does.
    DeleteVehicle(Entity),
    /// DELETE_PED, after its `MissionEntity`. The host rechecks that it exists.
    DeletePed(Entity),
    Status(Notice),
}

/// A phone row now.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Row {
    pub price: Option<u32>,
    pub blocked: Option<Refusal>,
    /// Time left while this row's service runs.
    pub left_ms: Option<u64>,
}

#[derive(Clone, Copy, Debug, PartialEq)]
struct Road {
    until: u64,
    to: Point,
    sweep_at: u64,
    last_sweep: Option<Point>,
    /// The end was forced by a load or an unload.
    ended: bool,
}

#[derive(Debug)]
pub struct Bribes {
    owner: Owner,
    last_ms: u64,
    grace: Option<u64>,
    look: Option<u64>,
    road: Option<Road>,
    /// The ceiling before the first hold. One value for grace, look-away and road, put back
    /// when the last of them ends.
    ceiling: Option<i32>,
    /// A release asked and not yet read back: the ceiling and since when.
    restoring: Option<(i32, u64)>,
    warned: bool,
    /// The police vans and officers across the side roads (shopbribes.rs `Blocks`).
    blocks: Blocks,
    airport: Airport,
    /// shopcruise.rs: he owns the cruise ship and is on her moored decks.
    deck: bool,
    /// His wanted level when the deck hold began (`None` while it is off; v7 -1).
    deck_start: Option<i32>,
}

impl Bribes {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            last_ms: 0,
            grace: None,
            look: None,
            road: None,
            ceiling: None,
            restoring: None,
            warned: false,
            blocks: Blocks::default(),
            airport: Airport::default(),
            deck: false,
            deck_start: None,
        }
    }

    pub fn owner(&self) -> Owner {
        self.owner
    }
    /// Something bought is running: tick every frame.
    pub fn holding(&self) -> bool {
        self.grace.is_some() || self.look.is_some() || self.road.is_some()
    }
    /// The posts across the side roads (v7 `is_mod_actor` protects their officers).
    pub fn blocks(&self) -> &Blocks {
        &self.blocks
    }
    /// The airport warning's last reading (shopairport.rs `Pass`).
    pub fn airport(&self) -> &Airport {
        &self.airport
    }
    /// shopcruise.rs sets it each tick: he owns the moored cruise ship and is on her decks
    /// (below decks, v7 `Mode::Below`). A star that began aboard while he was not wanted is
    /// cleared; a level he brought aboard is left alone.
    pub fn deck_hold(&mut self, on: bool) {
        self.deck = on;
    }
    /// Nothing runs, nothing waits to be put back and no post waits to be taken away: safe to
    /// drop. Keep ticking after a load or an unload until this holds (v7 `patrols_drained`).
    pub fn drained(&self) -> bool {
        !self.holding() && self.restoring.is_none() && self.blocks.drained()
    }

    /// A load or a new session. Nothing bought is saved: it all ends on the next ready tick,
    /// which puts the old ceiling back and takes the fleet away.
    pub fn load(&mut self, owner: Owner) {
        self.owner = owner;
        self.last_ms = 0;
        self.grace = self.grace.map(|_| 0);
        self.look = self.look.map(|_| 0);
        if let Some(r) = self.road.as_mut() {
            r.until = 0;
            r.ended = true;
        }
        // The new session's clock may differ: an unread restore is timed from its first tick.
        if let Some((_, since)) = self.restoring.as_mut() {
            *since = u64::MAX;
        }
        self.warned = false;
        self.airport.reset();
        // shopcruise.rs says again whether he is aboard.
        (self.deck, self.deck_start) = (false, None);
    }

    /// The mod is leaving: end everything and ask for the old ceiling now. The fleet is taken
    /// away by the next tick's maker step, which needs the host's readings.
    pub fn unload(&mut self, out: &mut Vec<Intent>) {
        out.clear();
        (self.grace, self.look, self.road) = (None, None, None);
        self.blocks.stop();
        // Right after a load there is no time yet: the first tick starts the count.
        let now = if self.last_ms == 0 {
            u64::MAX
        } else {
            self.last_ms
        };
        if let Some(c) = self.ceiling.take() {
            self.restoring = Some((c, now));
            self.warned = false;
        }
        if let Some((ceiling, _)) = self.restoring {
            out.push(Intent::Release { ceiling });
        }
    }

    /// The level as the rules see it: a level that returns during a hold is cleared first.
    fn stars(&self, s: &Sight) -> i32 {
        if self.holding() { 0 } else { s.stars }
    }

    /// Why this row cannot be bought, in the order v7 checks a press.
    fn check(&self, action: Action, s: &Sight, cfg: &Config<'_>) -> Result<(), Refusal> {
        use Refusal::*;
        let stars = self.stars(s);
        if s.mission {
            return Err(Mission);
        }
        Err(match action {
            Action::Clear if stars <= 0 => NotWanted,
            Action::Road | Action::Look if self.road.is_some() => RoadActive,
            Action::Road if s.marker().is_none() => NoMarker,
            Action::Road if s.distance() < cfg.get(K::ROAD_MIN_METRES) as f32 || !finite(s.pos) => {
                TooClose
            }
            Action::Look if self.look.is_some() => LookActive,
            Action::Road | Action::Look if stars > 0 => Wanted,
            Action::Road if self.look.is_some() => LookActive,
            _ => return Ok(()),
        })
    }

    pub fn row(&self, action: Action, s: &Sight, cfg: &Config<'_>) -> Row {
        let until = match action {
            Action::Clear => None,
            Action::Look => self.look,
            Action::Road => self.road.map(|r| r.until),
        };
        let price = match action {
            Action::Clear => Some(clear_price(s.stars.max(1), cfg)),
            Action::Look => Some(cfg.get(K::LOOK_PRICE) as u32),
            Action::Road => s
                .marker()
                .filter(|_| s.distance() >= cfg.get(K::ROAD_MIN_METRES) as f32)
                .map(|_| road_price(s.distance(), cfg)),
        };
        let blocked = if s.frame.owner != self.owner || !s.ready {
            Some(Refusal::NotReady)
        } else {
            self.check(action, s, cfg).err()
        };
        Row {
            price,
            blocked,
            left_ms: until.map(|u| u.saturating_sub(s.frame.ms)),
        }
    }

    /// `out` is cleared first. A sight of another owner or an older time does nothing. The
    /// fleet is followed after the sweep, in v7's order (the hook surveys, the maker acts).
    pub fn tick<A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        host: Host<'_>,
        out: &mut Vec<Intent>,
    ) {
        out.clear();
        let now = s.frame.ms;
        if s.frame.owner != self.owner || now < self.last_ms {
            return;
        }
        if !s.ready {
            if let Some(action) = s.asked {
                let why = Refusal::NotReady;
                out.push(Intent::Status(Notice::Refused { action, why }));
            }
            return;
        }
        self.last_ms = now;
        if self.airport.update(s.pos, s.stars, s.mission, &s.air) {
            out.push(Intent::DeclineWarning);
        }
        self.confirm(s, out);
        self.expire(s, out);
        // On his own cruise ship's decks: a star that began aboard while he was not wanted
        // is cleared (the game's off-limits parts); a level he brought stays.
        let mut cleared = false;
        if self.deck && self.deck_start.is_none() {
            // v7 clears a returning level before this for the road and the grace, after it
            // for the look-away alone.
            let cleared_first = self.grace.is_some() || self.road.is_some();
            self.deck_start = Some(if cleared_first { 0 } else { s.stars });
        } else if self.deck && self.deck_start == Some(0) && s.stars > 0 {
            out.push(Intent::ClearWanted);
            cleared = true;
        } else if !self.deck && self.deck_start.is_some() {
            self.deck_start = None;
        }
        if self.holding() && s.stars > 0 && !cleared {
            out.push(Intent::ClearWanted);
        }
        // v7 zeroes what the deck hold cleared before it reads the press.
        let seen = Sight {
            stars: if cleared { 0 } else { s.stars },
            ..*s
        };
        if let Some(action) = s.asked {
            // Only a purchase needs the wallet; a restore never waits for it.
            let done = if wallet.profile() == self.owner.profile {
                self.buy(action, &seen, prices, cfg, wallet, out)
            } else {
                Err(Refusal::NotReady)
            };
            match done {
                Ok(true) => {
                    // The game's patrol cars near him are noted to be moved onto the spots.
                    self.blocks.start(s.pos, &host.fleet);
                }
                Ok(false) => {}
                Err(why) => out.push(Intent::Status(Notice::Refused { action, why })),
            }
        }
        if self.holding() {
            out.push(Intent::Hold {
                quiet_traffic: self.road.is_some(),
            });
        } else if let Some(ceiling) = self.ceiling.take() {
            self.restoring = Some((ceiling, now));
            self.warned = false;
            out.push(Intent::Release { ceiling });
        }
        let Host {
            traffic,
            fleet,
            maker,
        } = host;
        self.sweep(s, traffic, &fleet, out);
        self.blocks.step(s.pos, now, s.camera, &fleet, maker, out);
    }

    /// A release is done when the ceiling reads back. A ceiling that is neither the old one
    /// nor our 0 is the game's own newer value and is left alone.
    fn confirm(&mut self, s: &Sight, out: &mut Vec<Intent>) {
        let Some((ceiling, since)) = self.restoring.as_mut() else {
            return;
        };
        if *since == u64::MAX {
            *since = s.frame.ms;
        }
        let (ceiling, since) = (*ceiling, *since);
        match s.max_wanted {
            Some(m) if m == ceiling || (1..=6).contains(&m) => self.restoring = None,
            _ => {
                out.push(Intent::Release { ceiling });
                if !self.warned && s.frame.ms.saturating_sub(since) >= UNRESTORED_MS {
                    self.warned = true;
                    out.push(Intent::Status(Notice::Unrestored { ceiling }));
                }
            }
        }
    }

    fn expire(&mut self, s: &Sight, out: &mut Vec<Intent>) {
        let now = s.frame.ms;
        if let Some(r) = self.road {
            let why = if r.ended {
                Some(Opened::Ended)
            } else if finite(s.pos) && flat(s.pos, r.to) < ARRIVED {
                Some(Opened::Arrived)
            } else if s.marker().is_none() {
                Some(Opened::MarkerGone)
            } else {
                (now >= r.until).then_some(Opened::Time)
            };
            if let Some(why) = why {
                self.road = None;
                self.blocks.stop();
                out.push(Intent::Status(Notice::RoadOpen(why)));
            }
        }
        if self.grace.is_some_and(|until| now >= until) {
            self.grace = None;
        }
        if self.look.is_some_and(|until| now >= until) {
            self.look = None;
            out.push(Intent::Status(Notice::Watching));
        }
    }

    /// Checked, then charged once, then started. Nothing starts without the money. `Ok(true)`
    /// for a road started, whose fleet the caller begins.
    fn buy<A: MuutatieAdapter>(
        &mut self,
        action: Action,
        s: &Sight,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        out: &mut Vec<Intent>,
    ) -> Result<bool, Refusal> {
        self.check(action, s, cfg)?;
        let ceiling = self
            .ceiling
            .or(self.restoring.map(|r| r.0))
            .or(s.max_wanted.filter(|m| (0..=6).contains(m)))
            .ok_or(Refusal::NoCeiling)?;
        let price = match (prices, action) {
            (Prices::Free, _) => 0,
            (_, Action::Clear) => clear_price(s.stars, cfg),
            (_, Action::Look) => cfg.get(K::LOOK_PRICE) as u32,
            (_, Action::Road) => road_price(s.distance(), cfg),
        };
        if price > 0 {
            wallet.withdraw(price).map_err(Refusal::Payment)?;
        }
        (self.ceiling, self.restoring) = (Some(ceiling), None);
        let now = s.frame.ms;
        let road = match action {
            Action::Clear => {
                let ms = cfg.get(K::CLEAR_GRACE_SECONDS) as u64 * 1000;
                self.grace = Some(now.saturating_add(ms));
                out.push(Intent::ClearWanted);
                Notice::Cleared { paid: price }
            }
            Action::Look => {
                let minutes = cfg.get(K::LOOK_MINUTES) as u64;
                self.look = Some(now.saturating_add(minutes * 60_000));
                Notice::LookingAway {
                    paid: price,
                    minutes,
                }
            }
            Action::Road => {
                let seconds = road_seconds(s.distance(), cfg);
                self.road = s.marker().map(|to| Road {
                    until: now.saturating_add(seconds * 1000),
                    to,
                    sweep_at: now,
                    last_sweep: None,
                    ended: false,
                });
                Notice::RoadClear {
                    paid: price,
                    seconds,
                }
            }
        };
        out.push(Intent::Status(road));
        Ok(action == Action::Road)
    }

    /// Every `SWEEP_MS`: the driven road recorded, the side roads surveyed (v7 `sweep` and
    /// `side_roads`), and the driven bystanders in the lane ahead taken away.
    fn sweep(
        &mut self,
        s: &Sight,
        traffic: &mut dyn TrafficAdapter,
        fleet: &Fleet<'_>,
        out: &mut Vec<Intent>,
    ) {
        let Some(r) = self.road.as_mut() else {
            return;
        };
        if s.frame.ms < r.sweep_at || !finite(s.pos) {
            return;
        }
        r.sweep_at = s.frame.ms.saturating_add(SWEEP_MS);
        let previous = r.last_sweep.replace(s.pos);
        let heading = s.vehicle.and(s.heading);
        let plan = self
            .blocks
            .survey(s.pos, r.to, previous, heading, s.camera, fleet);
        for index in 0..SWEEP_MOST {
            let Some(v) = traffic.vehicle(index) else {
                break;
            };
            if flat(v.pos, s.pos) < SWEEP_RADIUS
                && plan.in_traffic(v.pos)
                && let Some(driver) = removable(&v, s.frame.owner.actor, s.vehicle)
            {
                out.push(Intent::RemoveTraffic { car: v.car, driver });
            }
        }
    }
}
