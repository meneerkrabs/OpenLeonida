#![allow(dead_code)]

use pandamart_core::{Catalog, Config};
use pandamart_empire::Empire;
use pandamart_island::*;
use pandamart_wallet::{Funds, MuutatieAdapter, Prices, TestFunds, Wallet};
use std::cell::RefCell;
use std::collections::BTreeMap;
use std::rc::Rc;

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};
pub const DAY: i64 = 86_400;
pub const T0: i64 = 100 * DAY;
pub const AWAY: Point = [0.0, 0.0, 0.0];
/// The hall of the mansion, standing east of the aisle.
pub const HALL: Point = [
    couriers::SAFE[0] + 1.5,
    couriers::SAFE[1] - 3.0,
    couriers::SAFE[2] + 1.0,
];
pub const ALL: Deeds = Deeds(0b11_1111);
/// v7's mansion: the first 71 pieces made.
pub const MANSION_MADE: usize = 71;
/// How long the fake maker takes to make a ped or a prop.
pub const MADE_MS: u64 = 500;

pub fn at(ms: u64) -> Frame {
    Frame { owner: OWNER, ms }
}

pub fn origins() -> [Point; pandamart_empire::COUNT] {
    pandamart_empire::OPS.map(|o| [o.spot[0], o.spot[1], o.spot[2]])
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Asked {
    Ped(u64, [f32; 4]),
    Prop(u64, [f32; 4]),
    Deleted(Entity),
    Carried(Entity, Point),
    Walk(Entity, Point),
    Put(Entity, Point),
    Heading(Entity, f32),
    Face(Entity, Point, u64),
    Hide(u64),
    Unhide(u64),
}

#[derive(Clone, Debug)]
pub struct Pending {
    model: u64,
    at: [f32; 4],
    prop: bool,
    due: u64,
}

#[derive(Clone, Debug)]
pub struct Ped {
    pub model: u64,
    pub at: Point,
    pub heading: f32,
    pub dead: bool,
    pub player: bool,
    pub walking: Option<Point>,
}

/// The fake world: a maker that answers after `MADE_MS`, peds and props it keeps, and a log
/// of every intent applied to it. The aisle carries the porter's root through the core's
/// `Put`s, as on the title; nothing here moves by itself.
/// The peds and props the host made, shared with the readings the core gets.
#[derive(Default)]
pub struct Made {
    pub peds: RefCell<BTreeMap<Entity, Ped>>,
    pub props: RefCell<BTreeMap<Entity, Prop>>,
}

#[derive(Default)]
pub struct World {
    pub now: u64,
    pub table: Option<(i32, u32)>,
    pub waiting: usize,
    pub models_ok: bool,
    pub maker: Option<u32>,
    pub status: u8,
    /// How far a made ped's right hand is from its root.
    pub hand: Option<Point>,
    pub ground: Option<f32>,
    pub requests: BTreeMap<u64, Pending>,
    pub made: Rc<Made>,
    pub log: Vec<Asked>,
    pub hides: usize,
    next: u64,
    next_entity: u64,
}

impl World {
    pub fn ped_count(&self) -> usize {
        self.made
            .peds
            .borrow()
            .values()
            .filter(|p| !p.player)
            .count()
    }
    pub fn prop_count(&self) -> usize {
        self.made.props.borrow().len()
    }
    pub fn first_ped(&self) -> Entity {
        *self.made.peds.borrow().keys().next().unwrap()
    }
    pub fn peds_except(&self, skip: Entity) -> Vec<Entity> {
        self.made
            .peds
            .borrow()
            .keys()
            .copied()
            .filter(|&e| e != skip)
            .collect()
    }
    pub fn remove_ped(&self, e: Entity) {
        self.made.peds.borrow_mut().remove(&e);
    }
    pub fn kill_ped(&self, e: Entity) {
        self.made.peds.borrow_mut().get_mut(&e).unwrap().dead = true;
    }
    pub fn add_bystander(&self, e: Entity) {
        self.made.peds.borrow_mut().insert(
            e,
            Ped {
                model: 1,
                at: [0.0; 3],
                heading: 0.0,
                dead: false,
                player: false,
                walking: None,
            },
        );
    }
    pub fn entities(&self) -> Vec<Entity> {
        self.made.peds.borrow().keys().copied().collect()
    }
    pub fn has_ped(&self, e: Entity) -> bool {
        self.made.peds.borrow().contains_key(&e)
    }
    pub fn clear_peds(&self) {
        self.made.peds.borrow_mut().clear();
    }
    pub fn put_player(&self, e: Entity, at: Point) {
        self.made.peds.borrow_mut().insert(
            e,
            Ped {
                model: 0,
                at,
                heading: 0.0,
                dead: false,
                player: true,
                walking: None,
            },
        );
    }
}

impl World {
    pub fn new(table: (i32, u32)) -> Self {
        Self {
            now: 0,
            table: Some(table),
            waiting: 0,
            models_ok: true,
            maker: Some(3),
            status: 5,
            hand: Some([0.42, 0.0, 0.28]),
            ground: Some(3.2),
            ..Self::default()
        }
    }

    pub fn me(&self) -> Entity {
        [900, 1]
    }
    pub fn now_millis(&self) -> u64 {
        self.now
    }

    /// Applies the core's intents as the host's single owner would.
    pub fn apply(&mut self, out: &[Intent]) {
        for i in out {
            match *i {
                Intent::Put(e, p) => {
                    self.log.push(Asked::Put(e, p));
                    if let Some(ped) = self.made.peds.borrow_mut().get_mut(&e) {
                        ped.at = p;
                    }
                }
                Intent::Walk(e, to) => {
                    self.log.push(Asked::Walk(e, to));
                    if let Some(ped) = self.made.peds.borrow_mut().get_mut(&e) {
                        ped.walking = Some(to);
                    }
                }
                Intent::Heading(e, h) => {
                    self.log.push(Asked::Heading(e, h));
                    if let Some(ped) = self.made.peds.borrow_mut().get_mut(&e) {
                        ped.heading = h;
                    }
                }
                Intent::Face(e, to, ms) => self.log.push(Asked::Face(e, to, ms)),
                Intent::CarryBag { bag, at, .. } => {
                    self.log.push(Asked::Carried(bag, at));
                    if let Some(p) = self.made.props.borrow_mut().get_mut(&bag) {
                        p.at = at;
                    }
                }
                Intent::DeletePed(e) => {
                    self.log.push(Asked::Deleted(e));
                    self.made.peds.borrow_mut().remove(&e);
                }
                Intent::DeleteProp(e) => {
                    self.log.push(Asked::Deleted(e));
                    self.made.props.borrow_mut().remove(&e);
                }
                Intent::HideModel { .. } => {
                    self.hides += 1;
                    self.log.push(Asked::Hide(0));
                }
                Intent::UnhideModel { .. } => {
                    self.hides -= 1;
                    self.log.push(Asked::Unhide(0));
                }
                _ => {}
            }
        }
    }
}

/// The host's readings of the peds and props it made, sharing the maker's tables; the
/// closures hold their own handles, so the maker stays free to be borrowed mutably.
pub fn with_peds<R>(
    made: Rc<Made>,
    hand: Option<Point>,
    ground: Option<f32>,
    f: impl FnOnce(Peds<'_>) -> R,
) -> R {
    {
        let made = &made;
        let exists = Rc::clone(made);
        let model = Rc::clone(made);
        let player = Rc::clone(made);
        let dead = Rc::clone(made);
        let coords = Rc::clone(made);
        let heading = Rc::clone(made);
        let bone = Rc::clone(made);
        f(Peds {
            exists: &move |e| {
                exists.peds.borrow().contains_key(&e) || exists.props.borrow().contains_key(&e)
            },
            model_of: &move |e| {
                model
                    .peds
                    .borrow()
                    .get(&e)
                    .map(|p| p.model)
                    .or_else(|| model.props.borrow().get(&e).map(|p| p.model))
            },
            is_player: &move |e| player.peds.borrow().get(&e).is_some_and(|p| p.player),
            dead: &move |e| dead.peds.borrow().get(&e).is_some_and(|p| p.dead),
            coords: &move |e| {
                coords
                    .peds
                    .borrow()
                    .get(&e)
                    .map(|p| p.at)
                    .or_else(|| coords.props.borrow().get(&e).map(|p| p.at))
                    .unwrap_or([0.0; 3])
            },
            heading: &move |e| heading.peds.borrow().get(&e).map_or(0.0, |p| p.heading),
            ground: &move |_| ground,
            bone_index: &move |_, _| Some(7),
            bone_pos: &move |e, _| {
                let peds = bone.peds.borrow();
                let ped = peds.get(&e)?;
                hand.map(|h| [ped.at[0] + h[0], ped.at[1] + h[1], ped.at[2] + h[2]])
            },
        })
    }
}

impl PedMaker for World {
    fn maker(&self) -> Option<u32> {
        self.maker
    }
    fn table(&self) -> Option<(i32, u32)> {
        self.table
    }
    fn waiting(&self) -> usize {
        self.waiting
    }
    fn ped_model(&self, _model: u64) -> bool {
        self.models_ok
    }
    fn ask(&mut self, model: u64, at: [f32; 4]) -> Option<u64> {
        self.maker?;
        self.next += 1;
        let prop = model == couriers::bag_key();
        self.requests.insert(
            self.next,
            Pending {
                model,
                at,
                prop,
                due: self.now + MADE_MS,
            },
        );
        self.log.push(if prop {
            Asked::Prop(model, at)
        } else {
            Asked::Ped(model, at)
        });
        Some(self.next)
    }
    fn poll(&mut self, request: u64, _since: u64, now: u64) -> Option<(Entity, u8)> {
        let p = self.requests.get(&request)?;
        if now < p.due && now < p.due + 30_000 {
            return None;
        }
        let p = self.requests.remove(&request).unwrap();
        if self.status != 5 {
            return Some(([0; 2], self.status));
        }
        self.next_entity += 1;
        let e = [self.next_entity, 1];
        if p.prop {
            self.made.props.borrow_mut().insert(
                e,
                Prop {
                    model: p.model,
                    at: [p.at[0], p.at[1], p.at[2]],
                    heading: p.at[3],
                    nosnap: true,
                    tilt: 0.0,
                },
            );
        } else {
            self.made.peds.borrow_mut().insert(
                e,
                Ped {
                    model: p.model,
                    at: [p.at[0], p.at[1], p.at[2]],
                    heading: p.at[3].to_radians(),
                    dead: false,
                    player: false,
                    walking: None,
                },
            );
        }
        Some((e, 5))
    }
}

/// A bank that never answers at once: every credit is sent, and the host polls the answer.
#[derive(Default)]
pub struct SlowBank {
    pub receipt: Option<Receipt>,
    pub answers: Vec<pay::Outcome>,
}

impl Bank for SlowBank {
    fn credit(&mut self, amount: u32) -> Result<Payment, Line> {
        let receipt = Receipt {
            target: pay::Item {
                id: pay::CASH,
                guid: [0x8000_0000, 0, 6, 7],
                parent: [0x8000_0000, 0, 4, 5],
                slot: pay::BUCKME_SLOT,
                count: 500,
            },
            bank: pay::BUCKME,
            amount,
            live: None,
            held: false,
        };
        self.receipt = Some(receipt.clone());
        Ok(Payment::Sent(receipt))
    }
    fn poll(&mut self, _receipt: &Receipt) -> Option<pay::Outcome> {
        if self.answers.is_empty() {
            None
        } else {
            Some(self.answers.remove(0))
        }
    }
}

/// An inventory without a bag: the empire's own tick runs, nothing is carried.
struct NoBag;
impl pandamart_empire::BagAdapter for NoBag {
    fn carried(&mut self, _item: u32) -> u32 {
        0
    }
    fn has_bag(&mut self) -> bool {
        false
    }
    fn stray_bag(&mut self, _holding: Option<u32>) -> Option<pandamart_empire::Bag> {
        None
    }
    fn give_bag(&mut self) -> Option<pandamart_empire::Request> {
        None
    }
    fn move_bag(&mut self, _bag: pandamart_empire::Bag) -> Option<pandamart_empire::Request> {
        None
    }
    fn add(&mut self, _item: u32, _units: u32) -> Option<pandamart_empire::Request> {
        None
    }
    fn remove(&mut self, _item: u32, _most: u32) -> Option<pandamart_empire::Request> {
        None
    }
    fn poll(&mut self, _request: pandamart_empire::Request) -> pandamart_empire::Poll {
        pandamart_empire::Poll::Refused
    }
}

pub struct Rig<A: MuutatieAdapter = TestFunds> {
    pub island: Island,
    pub empire: Empire,
    pub wallet: Wallet<A>,
    pub world: World,
    pub catalog: &'static Catalog<'static>,
    pub cfg: Config<'static>,
    pub out: Vec<Intent>,
    pub ms: u64,
    pub epoch: i64,
    pub frame: u32,
    pub origin: [Point; pandamart_empire::COUNT],
    /// A business deposit outstanding on the sampler's thread.
    pub business_busy: bool,
    /// When each site was first wanted, to report it made `MADE_MS` later.
    since: BTreeMap<u32, u64>,
}

pub fn funded(cash: u32, buckme: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme }).unwrap()
}

pub fn rig<A: MuutatieAdapter>(wallet: Wallet<A>) -> Rig<A> {
    let catalog: &'static Catalog<'static> = Box::leak(Box::new(Catalog::bundled()));
    let mut cfg = Config::new(catalog);
    let _ = cfg.parse("heat_chance_percent=0", &mut |_| {});
    Rig {
        island: Island::new(OWNER),
        empire: Empire::new(OWNER),
        wallet,
        world: World::new((250, 400)),
        catalog,
        cfg,
        out: Vec::new(),
        ms: 0,
        epoch: T0,
        frame: 0,
        origin: origins(),
        business_busy: false,
        since: BTreeMap::new(),
    }
}

/// A rich player who owns a business, every operation with some stock.
pub fn tycoon() -> Rig {
    let mut r = rig(funded(100_000_000, 0));
    r.wallet
        .buy(&r.cfg, "salon_belle_price", Prices::Free, 1)
        .unwrap();
    r
}

impl<A: MuutatieAdapter> Rig<A> {
    /// The complete island: the land and the five additions bought through the phone.
    pub fn island(&mut self) {
        for key in deed::ROWS {
            let [first, _] = self.island.buy(
                at(self.ms),
                true,
                key,
                Prices::Free,
                true,
                &self.cfg,
                &mut self.wallet,
            );
            self.out.push(first);
        }
        assert!(self.island.complete(true));
    }

    /// Stock at every operation: the order's production runs on the shop thread.
    pub fn stock(&mut self, hours: i64) {
        use pandamart_empire::Purchase;
        for op in 0..pandamart_empire::COUNT {
            for what in [Purchase::Site, Purchase::Supplies] {
                let [first, _] = self.empire.buy(
                    at(self.ms),
                    true,
                    op,
                    what,
                    Prices::Free,
                    &self.cfg,
                    &mut self.wallet,
                );
                assert!(
                    matches!(first, pandamart_empire::Intent::Status(_)),
                    "{first:?}"
                );
            }
        }
        // The first read only sets the starting point; then the hours pass.
        for _ in 0..2 {
            self.ms += 1_000;
            let mut bag = NoBag;
            let mut empire_out = Vec::new();
            let sight = pandamart_empire::Sight {
                frame: at(self.ms),
                epoch: self.epoch,
                pos: AWAY,
                in_vehicle: false,
                in_world: true,
                ready: true,
                dead: false,
                arrested: false,
                pressed: false,
            };
            self.empire.tick(
                &sight,
                &self.cfg,
                &mut self.wallet,
                &mut bag,
                &mut empire_out,
            );
            self.epoch += hours * 3600;
        }
    }

    fn note_sites(&mut self) {
        let keys: Vec<u32> = self
            .island
            .sites
            .all()
            .iter()
            .filter(|s| !self.since.contains_key(&s.key))
            .map(|s| s.key)
            .collect();
        for k in keys {
            self.since.insert(k, self.ms);
        }
        let stale: Vec<u32> = self
            .since
            .keys()
            .copied()
            .filter(|k| self.island.sites.get(*k).is_none())
            .collect();
        for k in stale {
            self.since.remove(&k);
        }
    }

    /// One maker tick at the player's position, with the save as given.
    pub fn tick(&mut self, pos: Point) -> Vec<Intent> {
        self.tick_as(pos, OWNER.generation, true)
    }

    /// One maker tick for another save or a load screen.
    pub fn tick_as(&mut self, pos: Point, generation: u64, ready: bool) -> Vec<Intent> {
        self.tick_with(pos, generation, ready, None)
    }

    /// One maker tick where the game offers `loot` as a pickup.
    pub fn tick_lootable(&mut self, pos: Point, loot: u64) -> Vec<Intent> {
        self.tick_with(pos, OWNER.generation, true, Some(loot))
    }

    fn tick_with(
        &mut self,
        pos: Point,
        generation: u64,
        ready: bool,
        loot: Option<u64>,
    ) -> Vec<Intent> {
        self.world.now = self.ms;
        let keys: Vec<u32> = self.since.keys().copied().collect();
        let report: Vec<(u32, usize)> = keys
            .iter()
            .map(|&k| {
                (
                    k,
                    if self.ms >= self.since[&k] + MADE_MS {
                        self.island.sites.expected(k)
                    } else {
                        0
                    },
                )
            })
            .collect();
        let made = move |key: u32| report.iter().find(|x| x.0 == key).map_or(0, |x| x.1);
        let mut out = Vec::new();
        {
            let Rig {
                island,
                empire,
                cfg,
                world,
                origin,
                ..
            } = self;
            let (made_rc, hand, ground) = (Rc::clone(&world.made), world.hand, world.ground);
            with_peds(made_rc, hand, ground, |peds| {
                let s = Sight {
                    now: world.now_millis(),
                    me: world.me(),
                    pos,
                    ready,
                    generation,
                    gym_ready: true,
                    air_active: false,
                    table: world.table,
                    waiting: world.waiting,
                    lootable: &|m| loot == Some(m),
                    peds,
                    props: &[],
                    made: &made,
                    origins: origin,
                };
                island.tick(&s, empire, cfg, world, &mut out);
            });
        }
        self.world.apply(&out);
        self.note_sites();
        out
    }

    /// One script frame: the carried duffel follows the hand.
    pub fn frame(&mut self, dt: u64) -> Vec<Intent> {
        self.ms += dt;
        self.frame += 1;
        self.world.now = self.ms;
        let mut out = Vec::new();
        {
            let Rig { island, world, .. } = self;
            let (made_rc, hand, ground) = (Rc::clone(&world.made), world.hand, world.ground);
            with_peds(made_rc, hand, ground, |peds| {
                island.frame(self.frame, self.ms, OWNER.generation, &peds, &mut out)
            });
        }
        self.world.apply(&out);
        out
    }

    /// Runs `ms` of frames of 16 ms with a maker tick every `every` ms.
    pub fn run(&mut self, pos: Point, ms: u64, every: u64) {
        let end = self.ms + ms;
        let mut next = self.ms;
        while self.ms < end {
            if self.ms >= next {
                self.tick(pos);
                next = self.ms + every;
            }
            self.frame(16);
        }
    }

    /// The collection prompt on the sampler's thread.
    pub fn prompt(&mut self, pos: Point, down: bool, pressed: bool) -> bool {
        let me = self.world.me();
        self.world.put_player(me, pos);
        let mut out = Vec::new();
        let (made_rc, hand, ground) = (
            Rc::clone(&self.world.made),
            self.world.hand,
            self.world.ground,
        );
        let counting = with_peds(made_rc, hand, ground, |peds| {
            let s = CollectSight {
                now: self.ms,
                me,
                pos,
                generation: OWNER.generation,
                stable: true,
                business_busy: false,
                clock_standing: false,
                phone_open: false,
                in_vehicle: false,
                y_down: down,
                pressed,
                coords: peds.coords,
            };
            self.island.prompt(&s, &self.empire, &self.cfg, &mut out)
        });
        self.out = out;
        counting
    }

    /// A held Y that counts: after the last notice has gone (four seconds), arriving with
    /// Y down, a release, then the press.
    pub fn hold(&mut self, pos: Point) -> Line {
        self.ms += 4_100;
        self.prompt(pos, true, true);
        self.prompt(pos, false, false);
        self.prompt(pos, true, true);
        self.line().unwrap_or(Line::Release)
    }

    pub fn line(&self) -> Option<Line> {
        self.out.iter().rev().find_map(|i| match i {
            Intent::Offer(l) => Some(l.map(|x| x.1)),
            _ => None,
        })?
    }

    pub fn deposit(&mut self, pos: Point, bank: &mut impl Bank) -> bool {
        let me = self.world.me();
        self.world.put_player(me, pos);
        let mut out = Vec::new();
        let (made_rc, hand, ground) = (
            Rc::clone(&self.world.made),
            self.world.hand,
            self.world.ground,
        );
        let paid = with_peds(made_rc, hand, ground, |peds| {
            let s = CollectSight {
                now: self.ms,
                me,
                pos,
                generation: OWNER.generation,
                stable: true,
                business_busy: self.business_busy,
                clock_standing: false,
                phone_open: false,
                in_vehicle: false,
                y_down: false,
                pressed: false,
                coords: peds.coords,
            };
            self.island.deposit(&s, bank, &mut out)
        });
        self.out = out;
        paid
    }

    pub fn statuses(&mut self) -> Vec<Status> {
        self.out
            .drain(..)
            .filter_map(|i| match i {
                Intent::Status(s) => Some(s),
                _ => None,
            })
            .collect()
    }
}

impl Rig<TestFunds> {
    /// The hold's deposit through the rig's own wallet.
    pub fn deposit_wallet(&mut self, pos: Point) -> bool {
        let mut bank = std::mem::replace(&mut self.wallet, Wallet::new(77));
        let paid = self.deposit(pos, &mut bank);
        self.wallet = bank;
        paid
    }
}
