#![allow(dead_code)]

use pandamart_core::{Catalog, Config};
use pandamart_guards::*;
use pandamart_wallet::{Funds, Prices, Wallet};
use std::collections::{HashMap, HashSet};

pub const ME: Entity = [7, 9];
pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: ME,
    inventory: 0xc000_0001,
};
pub const CAR: Entity = [50, 1];
pub const GROUP: Group = [90, 1];
pub const DAY: i64 = 86_400;

#[derive(Clone, Copy, Default)]
pub struct Ped {
    pub at: Point,
    pub dead: bool,
    pub car: Option<Entity>,
    pub seat: Option<u32>,
    pub member: bool,
    pub weapon: u32,
}

/// The fake world. It changes only when a test changes it or applies an intent.
#[derive(Default)]
pub struct Fake {
    pub peds: HashMap<Entity, Ped>,
    pub next: u64,
    pub group: Option<Group>,
    /// Occupied by someone who is not a guard.
    pub taken: HashSet<u32>,
    pub seats: u32,
    pub people: Vec<Entity>,
    /// Who fights whom; `None`: anyone.
    pub fights: HashSet<(Entity, Option<Entity>)>,
    pub no_join: bool,
}

impl Fake {
    pub fn ped(&mut self, e: Entity, at: Point) -> Entity {
        self.peds.insert(
            e,
            Ped {
                at,
                ..Ped::default()
            },
        );
        e
    }
    pub fn me(&mut self) -> &mut Ped {
        self.peds.get_mut(&ME).unwrap()
    }
}

impl World for Fake {
    fn exists(&mut self, e: Entity) -> bool {
        self.peds.contains_key(&e) || e == CAR
    }
    fn dead(&mut self, e: Entity) -> bool {
        self.peds.get(&e).is_some_and(|p| p.dead)
    }
    fn coords(&mut self, e: Entity) -> Point {
        if e == CAR {
            return self.peds[&ME].at;
        }
        self.peds.get(&e).map_or([0.0; 3], |p| p.at)
    }
    fn heading(&mut self, _: Entity) -> f32 {
        0.0
    }
    fn vehicle_of(&mut self, p: Entity) -> Option<Entity> {
        self.peds.get(&p).and_then(|p| p.car)
    }
    fn passengers(&mut self, _: Entity) -> u32 {
        self.seats
    }
    fn seat_free(&mut self, _: Entity, seat: u32) -> bool {
        !self.taken.contains(&seat) && !self.peds.values().any(|p| p.seat == Some(seat))
    }
    fn getting_in(&mut self, _: Entity) -> bool {
        false
    }
    fn in_combat(&mut self, p: Entity, target: Option<Entity>) -> bool {
        self.fights.contains(&(p, target))
    }
    fn group_of(&mut self, _: Entity) -> Option<Group> {
        self.group
    }
    fn is_member(&mut self, p: Entity, _: Group) -> bool {
        self.peds.get(&p).is_some_and(|p| p.member)
    }
    fn group_size(&mut self, _: Group) -> u32 {
        19
    }
    fn group_member(&mut self, _: Group, i: u32) -> Option<Entity> {
        let mut members = self.peds.iter().filter(|(_, p)| p.member).map(|(e, _)| *e);
        members.nth(i as usize)
    }
    fn ray_hit(&mut self, a: Point, b: Point) -> bool {
        a[2] > b[2] // Ground everywhere, no walls.
    }
    fn ped_model(&mut self, _: u64) -> bool {
        true
    }
    fn max_health(&mut self, _: Entity) -> i32 {
        200
    }
    fn weapon(&mut self, p: Entity) -> u32 {
        self.peds.get(&p).map_or(0, |p| p.weapon)
    }
    fn person(&mut self, i: usize) -> Option<Entity> {
        self.people.get(i).copied()
    }
}

pub struct Rig {
    pub guards: Guards,
    pub world: Fake,
    pub wallet: Wallet,
    pub cfg: Config<'static>,
    pub ms: u64,
    pub epoch: i64,
    pub places: Places,
    pub cutscene: bool,
    pub out: Vec<Intent>,
    /// Every intent of every step so far.
    pub log: Vec<Intent>,
    /// Creations asked and not yet answered.
    pub asked: Vec<(u32, Point)>,
}

pub fn rig(cash: u32) -> Rig {
    let mut world = Fake {
        next: 100,
        group: Some(GROUP),
        seats: 3,
        ..Fake::default()
    };
    world.ped(ME, [10.0, 10.0, 5.0]);
    Rig {
        guards: Guards::new(OWNER),
        world,
        wallet: Wallet::funded(77, Funds { cash, buckme: 0 }).unwrap(),
        cfg: Config::new(Box::leak(Box::new(Catalog::bundled()))),
        ms: 100_000,
        epoch: 100 * DAY + 3600,
        places: Places::default(),
        cutscene: false,
        out: Vec::with_capacity(128),
        log: Vec::new(),
        asked: Vec::new(),
    }
}

impl Rig {
    pub fn frame(&self) -> Frame {
        Frame {
            owner: OWNER,
            ms: self.ms,
        }
    }
    pub fn sight(&self) -> Sight {
        Sight {
            frame: self.frame(),
            ready: true,
            maker: Some(1),
            world_ms: 60_000,
            player_dead: false,
            faded_out: false,
            switching: false,
            cutscene: self.cutscene,
            objective: false,
            places: self.places,
            table: Some((10, 400)),
        }
    }
    pub fn hire(&mut self, tier: usize) -> Result<usize, Refusal> {
        let f = self.frame();
        self.guards.hire(
            f,
            true,
            tier,
            self.epoch,
            &self.cfg,
            &mut self.wallet,
            Prices::Normal,
        )
    }
    /// The effects a host would read back.
    pub fn apply(&mut self) {
        for &i in &self.out {
            self.log.push(i);
            let w = &mut self.world;
            match i {
                Intent::AskPed { request, at, .. } => self.asked.push((request, at)),
                Intent::DeletePed(p) => {
                    w.peds.remove(&p);
                }
                Intent::Join(p, _) if !w.no_join => w.peds.get_mut(&p).unwrap().member = true,
                Intent::LeaveGroup(p) => {
                    if let Some(p) = w.peds.get_mut(&p) {
                        p.member = false;
                    }
                }
                Intent::Loadout(p, hash) => w.peds.get_mut(&p).unwrap().weapon = hash,
                Intent::IntoVehicle { ped, vehicle, seat } => {
                    let p = w.peds.get_mut(&ped).unwrap();
                    (p.car, p.seat) = (Some(vehicle), Some(seat));
                }
                _ => {}
            }
        }
    }
    /// One maker step 250 ms on, its intents applied.
    pub fn step(&mut self) {
        self.ms += 250;
        let s = self.sight();
        self.guards.tick(&s, &mut self.world, &mut self.out);
        self.apply();
    }
    /// Answer every creation asked with a new ped.
    pub fn answer(&mut self) {
        for (request, at) in std::mem::take(&mut self.asked) {
            self.world.next += 1;
            let p = self.world.ped([self.world.next, 2], at);
            let f = self.frame();
            self.guards
                .made(f, request, Some(p), &mut self.world, &mut self.out);
            self.apply();
        }
    }
    pub fn run(&mut self, ms: u64) {
        for _ in 0..ms / 250 {
            self.step();
            self.answer();
        }
    }
    pub fn wages(&mut self) {
        self.ms += 100;
        let f = self.frame();
        self.guards.money_tick(
            f,
            true,
            self.epoch,
            &self.cfg,
            &mut self.wallet,
            &mut self.out,
        );
        self.apply();
    }
    pub fn peds(&self) -> Vec<Entity> {
        (0..CAP).filter_map(|i| self.guards.ped(i)).collect()
    }
}
