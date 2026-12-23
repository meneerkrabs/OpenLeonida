//! shopbribes.rs `tick`, `start_grace`, `start_road`, `start_look`, `reset` and the row states.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::traffic::{drive_end, finite, flat, in_traffic, removable};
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
    pub stars: i32,
    /// GET_MAX_WANTED_LEVEL; `None` when unreadable.
    pub max_wanted: Option<i32>,
    /// The title shows its own mission objective (not one of the mod's).
    pub mission: bool,
    pub waypoint: Option<Point>,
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

#[derive(Clone, Copy, Debug)]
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
        }
    }

    pub fn owner(&self) -> Owner {
        self.owner
    }
    /// Something bought is running: tick every frame.
    pub fn holding(&self) -> bool {
        self.grace.is_some() || self.look.is_some() || self.road.is_some()
    }
    /// Nothing runs and nothing waits to be put back: safe to drop.
    pub fn drained(&self) -> bool {
        !self.holding() && self.restoring.is_none()
    }

    /// A load or a new session. Nothing bought is saved: it all ends on the next ready tick,
    /// which puts the old ceiling back.
    pub fn load(&mut self, owner: Owner) {
        self.owner = owner;
        self.last_ms = 0;
        self.grace = self.grace.map(|_| 0);
        self.look = self.look.map(|_| 0);
        if let Some(r) = self.road.as_mut() {
            r.until = 0;
            r.ended = true;
        }
        if let Some((_, since)) = self.restoring.as_mut() {
            *since = 0;
        }
    }

    /// The mod is leaving: end everything and ask for the old ceiling now.
    pub fn unload(&mut self, out: &mut Vec<Intent>) {
        out.clear();
        (self.grace, self.look, self.road) = (None, None, None);
        let now = self.last_ms;
        if let Some(c) = self.ceiling.take() {
            self.restoring = Some((c, now));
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

    /// `out` is cleared first. A sight of another owner or an older time does nothing.
    pub fn tick<A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        traffic: &mut impl TrafficAdapter,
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
        self.confirm(s, out);
        self.expire(s, out);
        if self.holding() && s.stars > 0 {
            out.push(Intent::ClearWanted);
        }
        if let Some(action) = s.asked {
            // Only a purchase needs the wallet; a restore never waits for it.
            let done = if wallet.profile() == self.owner.profile {
                self.buy(action, s, prices, cfg, wallet, out)
            } else {
                Err(Refusal::NotReady)
            };
            if let Err(why) = done {
                out.push(Intent::Status(Notice::Refused { action, why }));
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
        self.sweep(s, traffic, out);
    }

    /// A release is done when the ceiling reads back. A ceiling that is neither the old one
    /// nor our 0 is the game's own newer value and is left alone.
    fn confirm(&mut self, s: &Sight, out: &mut Vec<Intent>) {
        let Some((ceiling, since)) = self.restoring else {
            return;
        };
        match s.max_wanted {
            Some(m) if m == ceiling || m != 0 => self.restoring = None,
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

    /// Checked, then charged once, then started. Nothing starts without the money.
    fn buy<A: MuutatieAdapter>(
        &mut self,
        action: Action,
        s: &Sight,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        out: &mut Vec<Intent>,
    ) -> Result<(), Refusal> {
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
        let notice = match action {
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
        out.push(Intent::Status(notice));
        Ok(())
    }

    fn sweep(&mut self, s: &Sight, traffic: &mut impl TrafficAdapter, out: &mut Vec<Intent>) {
        let Some(r) = self.road.as_mut() else { return };
        if s.frame.ms < r.sweep_at || !finite(s.pos) {
            return;
        }
        r.sweep_at = s.frame.ms.saturating_add(SWEEP_MS);
        let previous = r.last_sweep.replace(s.pos);
        let heading = s.vehicle.and(s.heading);
        let end = drive_end(s.pos, r.to, previous, heading);
        for index in 0..SWEEP_MOST {
            let Some(v) = traffic.vehicle(index) else {
                break;
            };
            if flat(v.pos, s.pos) < SWEEP_RADIUS
                && in_traffic(s.pos, end, v.pos)
                && let Some(driver) = removable(&v, s.frame.owner.actor, s.vehicle)
            {
                out.push(Intent::RemoveTraffic { car: v.car, driver });
            }
        }
    }
}
