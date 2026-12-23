#![allow(dead_code)]

use pandamart_bribes::*;
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Funds, MuutatieAdapter, Prices, TestFunds, Wallet};
use std::cell::RefCell;

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};

pub const RICH: u32 = 1_000_000;
/// A marker 1 km north of the start.
pub const MARKER: Point = [0.0, 1000.0, 0.0];

#[derive(Default)]
pub struct Road(pub Vec<Vehicle>);
impl TrafficAdapter for Road {
    fn vehicle(&mut self, index: usize) -> Option<Vehicle> {
        self.0.get(index).copied()
    }
}

pub fn car(n: u64, pos: Point) -> Vehicle {
    let driver = Occupant {
        ped: [100 + n, 1],
        player: false,
        mission: false,
    };
    Vehicle {
        car: [n, 1],
        pos,
        mission: false,
        seats: [Some(driver), None, None, None],
    }
}

pub fn config(text: &str) -> Config<'static> {
    let catalog: &'static Catalog<'static> = Box::leak(Box::new(Catalog::bundled()));
    let mut cfg = Config::new(catalog);
    cfg.parse(text, &mut |_| {});
    cfg
}

pub fn funded(cash: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme: 0 }).unwrap()
}

/// One entity of the fake world.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Ent {
    pub e: Entity,
    pub at: Option<Point>,
    pub dead: bool,
    pub mission: bool,
    /// `Settle` was applied.
    pub settled: bool,
    /// Handed back to traffic: still in the world, no longer ours.
    pub released: bool,
}

/// The fake host's world for the roadblocks: what it reads through `Fleet`, and what it did
/// with the intents. The rig reserves its vectors once, so a tick allocates nothing.
#[derive(Default)]
pub struct World {
    pub ents: Vec<Ent>,
    /// The entities taken away (DELETE_*) or gone (streamed out).
    pub gone: Vec<Entity>,
    /// Cross streets every 50 m within this half width of the road; 0: none.
    pub width: f32,
    /// The road node reader answers at all.
    pub nodes: bool,
    pub patrols: Vec<Patrol>,
    /// `vehicle_within` answers this.
    pub within: Option<bool>,
    /// A car's occupants: (the car, an occupant and their seat).
    pub crew: Vec<(Entity, Occupant)>,
    /// A car is read on the ground after `Settle`.
    pub on_ground: bool,
    /// Every intent applied, while `record` is set on the rig.
    pub effects: Vec<Intent>,
}

impl World {
    pub fn place(&mut self, e: Entity, at: Option<Point>) {
        self.ents.push(Ent {
            e,
            at,
            dead: false,
            mission: false,
            settled: false,
            released: false,
        });
    }
    fn ent(&self, e: Entity) -> Option<&Ent> {
        self.ents.iter().find(|x| x.e == e)
    }
    fn ent_mut(&mut self, e: Entity) -> Option<&mut Ent> {
        self.ents.iter_mut().find(|x| x.e == e)
    }
    pub fn at(&self, e: Entity) -> Option<Point> {
        self.ent(e).and_then(|x| x.at)
    }
    /// A seat of the car is taken.
    pub fn occupy(&mut self, e: Entity) {
        self.crew.push((
            e,
            Occupant {
                ped: [e[0] + 10_000, 1],
                player: false,
                mission: false,
            },
        ));
    }
    pub fn kill(&mut self, e: Entity) {
        if let Some(x) = self.ent_mut(e) {
            x.dead = true;
        }
    }
    /// Streamed out behind the core's back.
    pub fn vanish(&mut self, e: Entity) {
        self.gone.push(e);
    }
    /// Move an entity (a knock, a drift).
    pub fn move_to(&mut self, e: Entity, at: Point) {
        if let Some(x) = self.ent_mut(e) {
            x.at = Some(at);
        }
    }
    pub fn is_gone(&self, e: Entity) -> bool {
        e == NOBODY || self.gone.contains(&e)
    }
    /// The entities made or borrowed that are still ours (not released, not gone).
    pub fn ours(&self) -> Vec<Entity> {
        self.ents
            .iter()
            .filter(|x| !x.released && !self.gone.contains(&x.e))
            .map(|x| x.e)
            .collect()
    }
    pub fn released(&self) -> Vec<Entity> {
        self.ents
            .iter()
            .filter(|x| x.released)
            .map(|x| x.e)
            .collect()
    }
    /// The node reader: a northbound road with cross streets every 50 m within `width`.
    pub fn node(&self, [x, y, z]: Point) -> Option<Point> {
        if !self.nodes || x.abs() > self.width {
            return None;
        }
        let cross = (y / 50.).round() * 50.;
        Some(if x.abs() < (cross - y).abs() {
            [0., y, z]
        } else {
            [x, cross, z]
        })
    }
    /// The readings the core gets this tick, built next to the world it borrows.
    pub fn with_fleet<R>(&self, f: impl FnOnce(Fleet<'_>) -> R) -> R {
        let exists = |e: Entity| !self.is_gone(e) && e[0] != 0;
        let coords = |e: Entity| self.at(e);
        let seats = |e: Entity| {
            let mut seats = [None; 4];
            for (car, o) in &self.crew {
                if *car == e
                    && let Some(free) = seats.iter_mut().position(|s| s.is_none())
                {
                    seats[free] = Some(*o);
                }
            }
            seats
        };
        let dead = |e: Entity| self.ent(e).is_some_and(|x| x.dead);
        let mission = |e: Entity| self.ent(e).is_some_and(|x| x.mission);
        let grounded = |e: Entity| {
            self.ent(e)
                .and_then(|x| x.settled.then_some(self.on_ground))
        };
        let within = |_: Point, _: f32| self.within;
        let node = |p: Point| self.node(p);
        let patrols = |i: usize| self.patrols.get(i).copied();
        f(Fleet {
            exists: &exists,
            coords: &coords,
            seats: &seats,
            dead: &dead,
            mission: &mission,
            grounded: &grounded,
            vehicle_within: &within,
            node: &node,
            patrols: &patrols,
        })
    }
}

/// When the fake maker answers a request.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Answer {
    /// On the next poll.
    #[default]
    AtOnce,
    /// Nothing made (status 7).
    Fails,
    /// Not until the test finishes it by hand.
    Never,
}

/// The fake host's maker: requests are answered as `Answer` says, with an entity id of
/// its own counter. Finished entities wait in `made` for the rig to place them.
#[derive(Default)]
pub struct FakeMaker {
    pub thread: Option<u32>,
    pub table: Option<(i32, u32)>,
    pub answer: Answer,
    pub cars: usize,
    pub officers: usize,
    /// The last ask: (a car, the model, the place).
    pub last: Option<(bool, u64, [f32; 4])>,
    inflight: [(u64, bool, [f32; 4]); 4],
    len: usize,
    next: u64,
    /// Requests answered by hand, waiting for the core's next poll: (request, entity).
    ready: [(u64, Entity); 4],
    made: [(Entity, Point); 16],
    made_len: usize,
}

impl FakeMaker {
    pub fn new() -> Self {
        Self {
            thread: Some(1),
            ..Self::default()
        }
    }
    pub fn inflight(&self) -> usize {
        self.len
    }
    pub fn request(&self, n: usize) -> Option<u64> {
        self.inflight.get(n).filter(|p| p.0 != 0).map(|p| p.0)
    }
    pub fn take_made(&mut self) -> impl Iterator<Item = (Entity, Point)> + '_ {
        let n = self.made_len.min(self.made.len());
        self.made_len = 0;
        self.made[..n].iter().copied()
    }
    fn take(&mut self, i: usize) -> [f32; 4] {
        let (_, _, at) = self.inflight[i];
        self.inflight.copy_within(i + 1..self.len, i);
        self.len -= 1;
        self.inflight[self.len] = (0, false, [0.; 4]);
        at
    }
    fn fresh(&mut self, at: [f32; 4]) -> Entity {
        self.next += 1;
        let e = [self.next, 1];
        self.made[self.made_len % self.made.len()] = (e, [at[0], at[1], at[2]]);
        self.made_len += 1;
        e
    }
    /// Answer a request by hand: the entity the core will get on its next poll. The rig
    /// places it in the world after that tick; place it first to give it coordinates.
    pub fn finish(&mut self, request: u64) -> Option<Entity> {
        let i = self.inflight[..self.len]
            .iter()
            .position(|p| p.0 == request)?;
        let e = self.fresh(self.inflight[i].2);
        let slot = (0..self.ready.len()).find(|&k| self.ready[k].0 == 0)?;
        self.ready[slot] = (request, e);
        Some(e)
    }
    fn answer_now(&mut self, request: u64) -> Option<(Entity, u8)> {
        let i = self.inflight[..self.len]
            .iter()
            .position(|p| p.0 == request)?;
        self.take(i);
        let slot = (0..self.ready.len()).position(|k| self.ready[k].0 == request)?;
        let e = self.ready[slot].1;
        self.ready[slot] = (0, NOBODY);
        Some((e, 5))
    }
    fn ask(&mut self, car: bool, model: u64, at: [f32; 4]) -> Option<u64> {
        if self.len == self.inflight.len() {
            return None;
        }
        self.next += 1;
        let id = self.next;
        self.inflight[self.len] = (id, car, at);
        self.len += 1;
        self.last = Some((car, model, at));
        if car {
            self.cars += 1;
        } else {
            self.officers += 1;
        }
        Some(id)
    }
}

impl Maker for FakeMaker {
    fn maker(&self) -> Option<u32> {
        self.thread
    }
    fn table(&self) -> Option<(i32, u32)> {
        self.table
    }
    fn ask_car(&mut self, model: u64, at: [f32; 4]) -> Option<u64> {
        self.ask(true, model, at)
    }
    fn ask_officer(&mut self, model: u64, at: [f32; 4]) -> Option<u64> {
        self.ask(false, model, at)
    }
    fn poll(&mut self, request: u64, since: u64, now: u64) -> Option<(Entity, u8)> {
        if self.inflight[..self.len].iter().any(|p| p.0 == request)
            && self.ready[..].iter().any(|r| r.0 == request)
        {
            return self.answer_now(request);
        }
        let i = self.inflight[..self.len]
            .iter()
            .position(|p| p.0 == request)?;
        match self.answer {
            Answer::Never if now <= since + MAKE_MS => None,
            Answer::AtOnce => {
                let at = self.inflight[i].2;
                self.take(i);
                Some((self.fresh(at), 5))
            }
            Answer::Fails => {
                self.take(i);
                Some((NOBODY, 7))
            }
            Answer::Never => {
                self.take(i);
                Some((NOBODY, 5))
            }
        }
    }
}

/// A host that applies the ceiling intents unless `deaf`, and the fleet intents to its world.
pub struct Rig<A: MuutatieAdapter = TestFunds> {
    pub bribes: Bribes,
    pub wallet: Wallet<A>,
    pub cfg: Config<'static>,
    pub road: Road,
    pub out: Vec<Intent>,
    pub sight: Sight,
    pub prices: Prices,
    pub deaf: bool,
    pub world: RefCell<World>,
    pub maker: FakeMaker,
    /// Record every intent applied in `World::effects`.
    pub record: bool,
}

pub fn rig<A: MuutatieAdapter>(wallet: Wallet<A>) -> Rig<A> {
    Rig {
        bribes: Bribes::new(OWNER),
        wallet,
        cfg: config(""),
        road: Road::default(),
        out: Vec::new(),
        sight: Sight {
            frame: Frame {
                owner: OWNER,
                ms: 1_000,
            },
            ready: true,
            pos: [0.0; 3],
            vehicle: None,
            heading: None,
            camera: Some(0.0),
            stars: 0,
            max_wanted: Some(5),
            mission: false,
            waypoint: Some(MARKER),
            air: Air::default(),
            asked: None,
        },
        prices: Prices::Normal,
        deaf: false,
        world: RefCell::new(World {
            on_ground: true,
            within: Some(false),
            ..World::default()
        }),
        maker: FakeMaker::new(),
        record: false,
    }
}

pub fn rich() -> Rig {
    rig(funded(RICH))
}

impl<A: MuutatieAdapter> Rig<A> {
    /// One tick: the core decides, then the host applies the intents to its sight and world.
    pub fn tick(&mut self) -> &[Intent] {
        {
            let world = self.world.borrow();
            world.with_fleet(|fleet| {
                let host = Host {
                    traffic: &mut self.road,
                    fleet,
                    maker: &mut self.maker,
                };
                self.bribes.tick(
                    &self.sight,
                    self.prices,
                    &self.cfg,
                    &mut self.wallet,
                    host,
                    &mut self.out,
                );
            });
        }
        self.sight.asked = None;
        let mut world = self.world.borrow_mut();
        for intent in &self.out {
            match *intent {
                Intent::Hold { .. } if !self.deaf => self.sight.max_wanted = Some(0),
                Intent::Release { ceiling } if !self.deaf => self.sight.max_wanted = Some(ceiling),
                Intent::ClearWanted => self.sight.stars = 0,
                Intent::DeleteVehicle(e) | Intent::DeletePed(e) => {
                    world.gone.push(e);
                    world.crew.retain(|c| c.1.ped != e);
                }
                Intent::ReleaseCar(e) | Intent::ReleaseOfficer(e) => {
                    if let Some(x) = world.ents.iter_mut().find(|x| x.e == e) {
                        x.released = true;
                    }
                }
                Intent::Coords(e, p) => world.move_to(e, p),
                Intent::Settle(e) => {
                    if let Some(x) = world.ents.iter_mut().find(|x| x.e == e) {
                        x.settled = true;
                    }
                }
                _ => {}
            }
            if self.record {
                world.effects.push(*intent);
            }
        }
        for (e, at) in self.maker.take_made() {
            world.place(e, Some(at));
        }
        &self.out
    }
    pub fn after(&mut self, ms: u64) -> &[Intent] {
        self.sight.frame.ms += ms;
        self.tick()
    }
    /// Ticks until every post has its car and officer and nothing is in flight, at most
    /// `most` ticks; the ticks it took.
    pub fn until_staffed(&mut self, most: usize) -> usize {
        let mut n = 0;
        while n < most {
            let posts = self.bribes.blocks().posts();
            let (cars, officers) = self.bribes.blocks().counts();
            if n > 0
                && !posts.is_empty()
                && cars == officers
                && cars == posts.len()
                && self.maker.inflight() == 0
            {
                return n;
            }
            self.after(16);
            n += 1;
        }
        n
    }
    /// Everything the host did since the last call.
    pub fn effects(&mut self) -> Vec<Intent> {
        self.world.borrow_mut().effects.split_off(0)
    }
    pub fn ask(&mut self, action: Action) -> &[Intent] {
        self.sight.asked = Some(action);
        self.after(1)
    }
    pub fn refused(&mut self, action: Action) -> Refusal {
        let cash = self.wallet.funds().cash;
        let why = self.ask(action).iter().find_map(|i| match *i {
            Intent::Status(Notice::Refused { why, .. }) => Some(why),
            _ => None,
        });
        assert_eq!(self.wallet.funds().cash, cash, "a refusal costs nothing");
        why.expect("refused")
    }
    pub fn spent(&self) -> u32 {
        RICH - self.wallet.funds().cash
    }
}

/// Count the intents of one kind in a list.
pub fn count(out: &[Intent], f: impl Fn(&Intent) -> bool) -> usize {
    out.iter().filter(|i| f(i)).count()
}
