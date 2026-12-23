#![allow(dead_code)]
//! A fake host that applies every intent and reports the effects on the next step.

use pandamart_core::{Catalog, Config, dealer};
use pandamart_homes::way::{BELVILLE, EAST_GRACE, WAYS};
use pandamart_island::scenery::PAD;
use pandamart_services::*;
use pandamart_wallet::{Funds, MuutatieAdapter, Prices, TestFunds, Wallet};
use std::collections::BTreeMap;

pub const STEP: u64 = 50;
pub const ME: Entity = [7, 9];
pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: ME,
    inventory: 0xc000_0001,
};
pub const FLOOR: f32 = 2.0;
pub const PISTOL: u32 = 0xa0f6_d6a7;
pub const ROUNDS: u32 = 0x743d_4f54;
pub const ROUND_TYPE: u32 = 1;

pub fn door(home: u32) -> [f32; 4] {
    WAYS.iter().find(|w| w.key == home).unwrap().door()
}

#[derive(Clone, Copy)]
pub struct Thing {
    pub body: Body,
    /// (car, seat) while seated.
    pub seat: Option<(Entity, i32)>,
    target: Option<(Point, f32)>,
}

#[derive(Default)]
pub struct Scene {
    /// Height of the flat world.
    pub level: f32,
    pub things: BTreeMap<u64, Thing>,
    pub player: Point,
    pub player_seat: Option<(Entity, i32)>,
    spawns: BTreeMap<u64, Spawned>,
    next: u64,
    /// Every probe hits: no landing spot and no open access.
    pub blocked: bool,
    pub models_missing: bool,
    /// Spawns never answer.
    pub stuck_spawns: bool,
    pub vehicles_stuck: bool,
    /// The ped pool the rescue scans.
    pub people: Vec<Person>,
    /// (who, whom): IS_PED_IN_COMBAT.
    pub combat: Vec<(Entity, Entity)>,
    pub players: Vec<Entity>,
    pub staff: Vec<Entity>,
    pub down: Vec<Entity>,
    /// Who stands in the way of every sight line.
    pub in_the_way: Option<Entity>,
    /// Peds whose head bone cannot be read.
    pub headless: Vec<Entity>,
    /// Peds whose head bone reads 5 m away from them.
    pub stray_heads: Vec<Entity>,
    /// The helipad's slab is made and streamed.
    pub slab: bool,
    /// The only road; without it every place has a road and a footpath.
    pub only_road: Option<Point>,
}

impl Scene {
    fn thing(&self, e: Entity) -> Option<&Thing> {
        self.things.get(&e[0])
    }

    /// Someone of the street `x` metres east of the player.
    pub fn stranger(&mut self, id: u64, x: f32) -> Entity {
        let ped = [id, 1];
        let at = [self.player[0] + x, self.player[1], self.player[2]];
        self.people.push(Person { ped, model: 7, at });
        ped
    }
}

impl World for Scene {
    fn road_node(&mut self, at: Point) -> Option<(Point, f32)> {
        Some((self.only_road.unwrap_or([at[0], at[1], self.level]), 0.0))
    }
    fn safe_coord(&mut self, at: Point) -> Option<Point> {
        self.only_road.is_none().then_some(at)
    }
    fn probe(&mut self, a: Point, _: Point, _: Entity, mask: u64) -> Probe {
        // The dedicated traffic ray finds none unless the map is blocked.
        if self.blocked && mask != TRAFFIC {
            Probe::Hit(a)
        } else {
            Probe::Clear
        }
    }
    fn ground(&mut self, _: Point) -> Option<f32> {
        Some(self.level)
    }
    fn water(&mut self, _: Point) -> Option<f32> {
        None
    }
    fn vehicle_within(&mut self, _: Point, _: f32) -> Option<bool> {
        Some(false)
    }
    fn body(&mut self, e: Entity) -> Option<Body> {
        let t = self.thing(e)?;
        let mut body = t.body;
        if let Some((car, _)) = t.seat {
            body.pos = self.thing(car)?.body.pos;
        }
        Some(body)
    }
    fn occupant(&mut self, car: Entity, seat: i32) -> Entity {
        if self.player_seat == Some((car, seat)) {
            return ME;
        }
        self.things
            .iter()
            .find(|(_, t)| t.seat == Some((car, seat)))
            .map_or(NONE, |(&id, _)| [id, 0])
    }
    fn seat_free(&mut self, car: Entity, seat: i32) -> bool {
        self.occupant(car, seat) == NONE
    }
    fn seated(&mut self, ped: Entity, car: Entity) -> bool {
        if ped == ME {
            self.player_seat.is_some_and(|s| s.0 == car)
        } else {
            self.thing(ped)
                .is_some_and(|t| t.seat.is_some_and(|s| s.0 == car))
        }
    }
    fn model_ready(&mut self, _: &'static str) -> bool {
        !self.models_missing
    }
    fn ped_model(&mut self, _: &'static str) -> bool {
        true
    }
    fn spawned(&mut self, ticket: u64) -> Spawned {
        if self.stuck_spawns {
            return Spawned::Pending;
        }
        self.spawns
            .get(&ticket)
            .copied()
            .unwrap_or(Spawned::Pending)
    }
    fn dimensions(&mut self, _: &'static str) -> Option<(Point, Point)> {
        Some(([-2.0, -7.0, -1.5], [2.0, 7.0, 2.0]))
    }
    fn person(&mut self, index: usize) -> Option<Person> {
        self.people.get(index).copied()
    }
    fn in_combat(&mut self, ped: Entity, target: Entity) -> Option<bool> {
        Some(
            self.combat
                .iter()
                .any(|&(a, b)| a == ped && (target == NONE || b == target)),
        )
    }
    fn is_player(&mut self, ped: Entity) -> Option<bool> {
        Some(ped == ME || self.players.contains(&ped))
    }
    fn dead_or_dying(&mut self, ped: Entity) -> bool {
        self.down.contains(&ped)
    }
    fn mod_actor(&mut self, ped: Entity) -> bool {
        self.staff.contains(&ped)
    }
    fn head(&mut self, ped: Entity) -> Option<Point> {
        if self.headless.contains(&ped) {
            return None;
        }
        let at = self
            .people
            .iter()
            .find(|p| p.ped == ped)
            .map(|p| p.at)
            .or_else(|| self.body(ped).map(|b| b.pos))?;
        let off = if self.stray_heads.contains(&ped) {
            5.0
        } else {
            0.7
        };
        Some([at[0], at[1], at[2] + off])
    }
    fn ray(&mut self, a: Point, b: Point, _: Entity, options: u64) -> Ray {
        if options == SOUNDING {
            // The slab's top, wherever the short ray crosses it over the pad's panels.
            let z = PAD[2];
            let over = (a[0] - PAD[0]).abs() < 9.0 && (a[1] - PAD[1]).abs() < 9.0;
            return if self.slab && over && a[2] >= z && b[2] <= z {
                Ray::First([1, 2], [a[0], a[1], z])
            } else {
                Ray::Clear
            };
        }
        self.in_the_way.map_or(Ray::Clear, |e| Ray::First(e, a))
    }
}

/// The fake inventory: requests take effect when polled, unless told otherwise.
pub struct Bag {
    pub weapons: Vec<u32>,
    pub rounds: u32,
    pub cap: u32,
    pub closet: Vec<u32>,
    /// The closet cannot be told apart from the other character's.
    pub closet_unknown: bool,
    pub ready: bool,
    pub refuse: bool,
    pub pending: bool,
    pub asked: Vec<u32>,
    open: Option<(Request, u32, bool)>,
    pub parachute: u32,
}

impl Default for Bag {
    fn default() -> Self {
        Self {
            weapons: Vec::new(),
            rounds: 0,
            cap: 120,
            closet: Vec::new(),
            closet_unknown: false,
            ready: true,
            refuse: false,
            pending: false,
            asked: Vec::new(),
            open: None,
            parachute: 0,
        }
    }
}

impl Loadout for Bag {
    fn ready(&mut self) -> bool {
        self.ready
    }
    fn weapon_valid(&mut self, _: u32) -> bool {
        true
    }
    fn has_weapon(&mut self, weapon: u32) -> bool {
        self.weapons.contains(&weapon)
    }
    fn ammo_type(&mut self, weapon: u32) -> u32 {
        if weapon == PISTOL { ROUNDS } else { ROUND_TYPE }
    }
    fn max_ammo(&mut self, _: u32) -> Option<u32> {
        Some(self.cap)
    }
    fn ammo(&mut self, _: u32) -> Option<u32> {
        Some(self.rounds)
    }
    fn garment_owned(&mut self, _: u32, garment: u32) -> Option<bool> {
        (!self.closet_unknown).then(|| self.closet.contains(&garment))
    }
    fn garment_ready(&mut self, _: u32) -> bool {
        true
    }
    fn give_weapon(&mut self, weapon: u32) -> Option<Request> {
        self.asked.push(weapon);
        self.open = Some((self.asked.len() as u64, weapon, false));
        Some(self.asked.len() as u64)
    }
    fn add_garment(&mut self, _: u32, garment: u32) -> Option<Request> {
        self.asked.push(garment);
        self.open = Some((self.asked.len() as u64, garment, true));
        Some(self.asked.len() as u64)
    }
    fn set_ammo(&mut self, ammo: u32, total: u32) -> bool {
        self.asked.push(ammo);
        if !self.refuse {
            self.rounds = total;
        }
        !self.refuse
    }
    fn poll(&mut self, request: Request) -> Poll {
        if self.pending {
            return Poll::Pending;
        }
        let Some((id, item, garment)) = self.open.take() else {
            return Poll::Gone;
        };
        assert_eq!(id, request);
        if self.refuse {
            return Poll::Refused;
        }
        if garment {
            self.closet.push(item);
        } else {
            self.weapons.push(item);
        }
        Poll::Done
    }
    fn parachutes(&mut self) -> Option<u32> {
        Some(self.parachute)
    }
    fn give_parachute(&mut self) -> bool {
        self.parachute += 1;
        true
    }
}

pub struct Rig<A: MuutatieAdapter = TestFunds> {
    pub services: Services,
    pub wallet: Wallet<A>,
    pub scene: Scene,
    pub bag: Bag,
    pub cfg: Config<'static>,
    pub owner: Owner,
    pub main: Option<u32>,
    pub health: i32,
    pub in_vehicle: bool,
    pub paused: bool,
    pub menu_open: bool,
    pub dead: bool,
    pub can_spawn: bool,
    pub character: u32,
    pub waypoint: Option<Point>,
    pub deeds: Deeds,
    pub press: Option<Channel>,
    pub ms: u64,
    pub out: Vec<Intent>,
    pub said: Vec<&'static str>,
    pub seen: Vec<Intent>,
    pub record: bool,
}

pub fn funded<A: MuutatieAdapter>(wallet: Wallet<A>) -> Rig<A> {
    let catalog: &'static Catalog<'static> = Box::leak(Box::new(Catalog::bundled()));
    Rig {
        services: Services::new(OWNER),
        wallet,
        scene: Scene {
            next: 100,
            level: FLOOR,
            player: [0.0, 0.0, 3.0],
            ..Scene::default()
        },
        bag: Bag::default(),
        cfg: Config::new(catalog),
        owner: OWNER,
        main: Some(BELVILLE),
        health: 200,
        in_vehicle: false,
        paused: false,
        menu_open: false,
        dead: false,
        can_spawn: true,
        character: JASON,
        waypoint: Some([600.0, 0.0, 2.0]),
        deeds: Deeds::default(),
        press: None,
        ms: 1_000,
        out: Vec::new(),
        said: Vec::new(),
        seen: Vec::new(),
        record: true,
    }
}

pub fn rig() -> Rig {
    funded(
        Wallet::funded(
            77,
            Funds {
                cash: 2_000_000,
                buckme: 0,
            },
        )
        .unwrap(),
    )
}

pub fn owns(key: u32) -> bool {
    key == BELVILLE || key == EAST_GRACE
}

impl<A: MuutatieAdapter> Rig<A> {
    pub fn homes(&self) -> Homes<'static> {
        Homes {
            main: self.main,
            owns: &owns,
        }
    }

    pub fn insure(&mut self) {
        let homes = self.homes();
        self.services
            .policy
            .buy(true, homes, &self.cfg, Prices::Normal, &mut self.wallet)
            .unwrap();
    }

    pub fn sight(&self) -> Sight {
        Sight {
            frame: Frame {
                owner: self.owner,
                ms: self.ms,
            },
            pos: self.scene.player,
            interior: false,
            in_any_vehicle: self.in_vehicle || self.scene.player_seat.is_some(),
            dead: self.dead,
            health: self.health,
            max_health: 200,
            waypoint: self.waypoint,
            ready: true,
            paused: self.paused,
            can_spawn: self.can_spawn,
            pressed: self.press,
            menu_open: self.menu_open,
            camera_yaw: 0.0,
            character: self.character,
        }
    }

    pub fn step_with(&mut self, key: Option<Key>) {
        self.ms += STEP;
        let sight = self.sight();
        let homes = self.homes();
        self.out.clear();
        self.services.tick(
            &sight,
            Host {
                world: &mut self.scene,
                loadout: &mut self.bag,
                wallet: &mut self.wallet,
                homes,
                cfg: &self.cfg,
                prices: Prices::Normal,
                key,
                deeds: self.deeds,
            },
            &mut self.out,
        );
        self.press = None;
        for i in 0..self.out.len() {
            self.apply(self.out[i]);
        }
        self.drive();
    }

    pub fn step(&mut self) {
        self.step_with(None);
    }

    pub fn run(&mut self, ms: u64) {
        for _ in 0..ms / STEP {
            self.step();
        }
    }

    /// Steps until `done`, for at most `ms`.
    pub fn until(&mut self, ms: u64, mut done: impl FnMut(&Self) -> bool) {
        for _ in 0..ms / STEP {
            self.step();
            if done(self) {
                return;
            }
        }
        panic!("state not reached; said {:?}", self.said);
    }

    pub fn heard(&self, text: &str) -> bool {
        self.said.contains(&text)
    }

    pub fn count(&self, f: impl Fn(&Intent) -> bool) -> usize {
        self.seen.iter().filter(|i| f(i)).count()
    }

    pub fn thing(&self, model: &str) -> Option<(Entity, Thing)> {
        self.scene
            .things
            .iter()
            .find(|(_, t)| t.body.model == model)
            .map(|(&id, t)| ([id, 0], *t))
    }

    fn apply(&mut self, intent: Intent) {
        if self.record {
            self.seen.push(intent);
            if let Intent::Status(s) = intent {
                self.said.push(s);
            }
        }
        let s = &mut self.scene;
        match intent {
            Intent::Spawn {
                ticket, model, at, ..
            } => {
                s.next += 1;
                s.things.insert(
                    s.next,
                    Thing {
                        body: Body {
                            model,
                            pos: [at[0], at[1], at[2]],
                            speed: 0.0,
                            heading: at[3].to_radians(),
                            dead: false,
                            in_water: false,
                            in_air: false,
                            forward: [0.0, 1.0, 0.0],
                            at_lights: false,
                            seats: 4,
                        },
                        seat: None,
                        target: None,
                    },
                );
                s.spawns.insert(ticket, Spawned::Ready([s.next, 0]));
            }
            Intent::Seat { ped, car, seat } => {
                if ped == ME {
                    s.player_seat = Some((car, seat));
                } else if let Some(t) = s.things.get_mut(&ped[0]) {
                    t.seat = Some((car, seat));
                }
            }
            Intent::Drive { car, to, speed, .. } => {
                if let Some(t) = s.things.get_mut(&car[0]) {
                    t.target = Some((to, speed));
                }
            }
            Intent::Halt { car, .. } => {
                if let Some(t) = s.things.get_mut(&car[0]) {
                    t.target = None;
                    t.body.speed = 0.0;
                }
            }
            Intent::Place {
                entity,
                pos,
                heading,
                ..
            } => {
                if let Some(t) = s.things.get_mut(&entity[0]) {
                    t.body.pos = pos;
                    t.body.heading = heading;
                }
                if s.player_seat.is_some_and(|p| p.0 == entity) {
                    s.player = pos;
                }
            }
            Intent::LeaveVehicle(ped) if ped == ME => {
                if let Some((car, _)) = s.player_seat.take() {
                    let p = s.things[&car[0]].body.pos;
                    s.player = [p[0] + 1.5, p[1], p[2] + 1.0];
                }
            }
            Intent::Delete(e) | Intent::RemoveMedic(e) => {
                s.things.remove(&e[0]);
            }
            Intent::SetHealth(e, hp) if e == ME => self.health = hp,
            Intent::Cover { medic, target } => s.combat.push((medic, target)),
            _ => {}
        }
    }

    fn drive(&mut self) {
        let dt = STEP as f32 / 1000.0;
        let s = &mut self.scene;
        for (&id, t) in &mut s.things {
            let Some((to, speed)) = t.target else {
                continue;
            };
            if s.vehicles_stuck {
                t.body.speed = 0.0;
                continue;
            }
            let (dx, dy) = (to[0] - t.body.pos[0], to[1] - t.body.pos[1]);
            let d = dx.hypot(dy);
            let step = (speed * dt).min(d);
            t.body.speed = if d > 0.1 { speed } else { 0.0 };
            if d > 0.001 {
                t.body.pos[0] += dx / d * step;
                t.body.pos[1] += dy / d * step;
                t.body.heading = (-dx).atan2(dy);
            }
            if s.player_seat.is_some_and(|p| p.0 == [id, 0]) {
                s.player = [t.body.pos[0], t.body.pos[1], t.body.pos[2] + 0.5];
            }
        }
    }

    /// Puts the player at the parked dealer's cab.
    pub fn open_counter(&mut self) {
        self.services.ask_dealer().unwrap();
        self.until(60_000, |r| {
            r.services.visit_phase() == Some(VisitPhase::Trading)
        });
        let (_, truck) = self.thing("stockade").unwrap();
        let p = truck.body.pos;
        self.scene.player = [p[0] + 2.0, p[1], p[2] + 0.5];
        self.step();
        self.press = Some(Channel::Dealer);
        self.step();
        assert!(self.services.counter_open(), "{:?}", self.said);
    }

    pub fn key(&mut self, key: Key) {
        for _ in 0..7 {
            self.step();
        }
        self.step_with(Some(key));
    }

    /// From the categories page to the review of `id`, then confirm.
    pub fn buy(&mut self, id: u32) {
        let p = dealer().find(|p| p.id == id).unwrap();
        let mine = dealer().filter(|q| available(q, self.character));
        let mut groups: Vec<&str> = Vec::new();
        for q in mine {
            if !groups.contains(&q.category) {
                groups.push(q.category);
            }
        }
        let group = groups.iter().position(|g| *g == p.category).unwrap();
        let item = dealer()
            .filter(|q| available(q, self.character) && q.category == p.category)
            .position(|q| q.id == id)
            .unwrap();
        for _ in 0..group {
            self.key(Key::Right);
        }
        self.key(Key::Confirm);
        for _ in 0..item {
            self.key(Key::Right);
        }
        self.key(Key::Confirm);
        self.key(Key::Confirm);
    }

    pub fn notices(&self) -> Vec<DealerNotice> {
        self.seen
            .iter()
            .filter_map(|i| match i {
                Intent::Dealer(n) => Some(*n),
                _ => None,
            })
            .collect()
    }
}
