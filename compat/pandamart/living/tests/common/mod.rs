#![allow(dead_code)]

use pandamart_living::house::{self, House, Task, World};
use pandamart_living::passive::{PLAYER_ALLY, Reading};
use pandamart_living::pets::{self, Pets};
use pandamart_living::space::{Furnishing, Probe};
use pandamart_living::species::SPECIES;
use pandamart_living::{Entity, Intent, Point};
use pandamart_vehicles::model_key;

pub const ME: Entity = [7, 9];
pub const INTERIOR: u32 = 0x53f01;

pub fn lines(text: &str) -> Vec<String> {
    text.lines().map(str::to_owned).collect()
}

pub fn way(key: u32) -> usize {
    pandamart_homes::way::way_of(key).unwrap()
}

/// A home with a flat floor at every spot and nothing in the way; the fake title makes the
/// animals asked for and applies their protections from the intents.
pub struct Fake {
    pub peds: Vec<(Entity, Reading)>,
    pub tasks: Vec<(u32, Task)>,
    pub stand: Option<u32>,
    /// The next side table's creation is refused at once (no task starts).
    pub stand_fault: bool,
    stand_refused: Option<u32>,
    pub floor: Option<f32>,
    pub walls: bool,
    pub next: u64,
    /// Tasks end at once with a new animal.
    pub auto: bool,
}

impl Default for Fake {
    fn default() -> Self {
        Self {
            peds: Vec::with_capacity(64),
            tasks: Vec::with_capacity(64),
            stand: None,
            stand_fault: false,
            stand_refused: None,
            floor: None,
            walls: false,
            next: 100,
            auto: true,
        }
    }
}

impl Probe for Fake {
    fn inside(&self, _: Point) -> bool {
        true
    }
    fn ray(&self, a: Point, b: Point) -> Option<Point> {
        // Only the downward floor probe hits.
        (a[0] == b[0] && a[1] == b[1]).then(|| [a[0], a[1], self.floor.unwrap_or(a[2] - 0.40)])
    }
    fn clear(&self, _: Point, _: Point) -> bool {
        !self.walls
    }
    fn dims(&self, _: u64) -> Option<(Point, Point)> {
        None
    }
}

impl World for Fake {
    fn task(&self, id: u32) -> Task {
        self.tasks
            .iter()
            .find(|t| t.0 == id)
            .map_or(Task::Pending, |t| t.1)
    }
    fn pet(&self, e: Entity) -> Reading {
        self.peds
            .iter()
            .find(|p| p.0 == e)
            .map_or_else(Reading::default, |p| p.1)
    }
    fn stand_refused(&self, home: u32) -> bool {
        self.stand_refused == Some(home)
    }

    fn stand(&self, home: u32) -> Option<(Point, f32)> {
        (self.stand == Some(home)).then(|| {
            let s = pandamart_living::spots::SPOTS
                .iter()
                .find(|s| s.home == home && s.slot == 0)
                .unwrap();
            ([s.at[0], s.at[1], s.at[2]], 0.62)
        })
    }
}

impl Fake {
    /// Apply the intents as a title that obeys would.
    pub fn apply(&mut self, out: &[Intent]) {
        for &i in out {
            match i {
                Intent::AskStand { home, .. } => {
                    self.stand_refused = self.stand_fault.then_some(home);
                    if !self.stand_fault {
                        self.stand = Some(home);
                    }
                }
                Intent::DeleteStand { .. } => self.stand = None,
                Intent::AskPet { id, model, at } if self.auto => {
                    let e = [1, self.next];
                    self.next += 1;
                    self.peds.push((
                        e,
                        Reading {
                            exists: true,
                            model,
                            interior: INTERIOR,
                            at: [at[0], at[1], at[2]],
                            ..Reading::default()
                        },
                    ));
                    self.tasks.push((id, Task::Ended(e)));
                }
                Intent::DeletePet(e) => self.peds.retain(|p| p.0 != e),
                Intent::SetRelation(e, g) => self.with(e, |r| r.group = g),
                Intent::BlockEvents(e) => self.with(e, |r| r.events_blocked = true),
                Intent::Collision { entity, on } => {
                    self.with(entity, |r| r.collision_disabled = !on)
                }
                _ => {}
            }
        }
    }
    pub fn with(&mut self, e: Entity, f: impl Fn(&mut Reading)) {
        if let Some(p) = self.peds.iter_mut().find(|p| p.0 == e) {
            f(&mut p.1);
        }
    }
}

pub fn pet_model(id: usize) -> u64 {
    model_key(SPECIES[id].model)
}

/// A household under test.
pub struct Home {
    pub house: House,
    pub world: Fake,
    pub pets: Pets,
    pub now: u64,
    pub home: Option<u32>,
    pub care: bool,
    pub spawn: bool,
    pub furnishings: Vec<Furnishing>,
}

impl Home {
    /// `animals` are species ids bought at `home`.
    pub fn new(home: u32, animals: &[usize]) -> Self {
        let mask = animals.iter().fold(0u64, |m, &id| m | 1 << id);
        let mut pets = Pets::default();
        pets.restore(
            &lines(&format!("pets {home:08x} {mask:x} {mask:x}")),
            &Default::default(),
        );
        Self {
            house: House::default(),
            world: Fake::default(),
            pets,
            now: 0,
            home: Some(home),
            care: true,
            spawn: true,
            furnishings: Vec::new(),
        }
    }

    pub fn step(&mut self) -> Vec<Intent> {
        let mut out = Vec::new();
        self.tick(&mut out);
        self.world.apply(&out);
        out
    }

    pub fn tick(&mut self, out: &mut Vec<Intent>) {
        self.now += 100;
        let sight = house::Sight {
            me: ME,
            me_pos: [0.0; 3],
            me_interior: INTERIOR,
            home: self.home,
            pets: &self.pets,
            care_ready: self.care,
            spawn_allowed: self.spawn,
            furnishings: &self.furnishings,
            staff: &[],
        };
        self.house.tick(self.now, &self.world, &sight, out);
    }

    pub fn run(&mut self, ticks: usize) -> Vec<Intent> {
        (0..ticks).flat_map(|_| self.step()).collect()
    }

    pub fn standing(&self) -> Vec<usize> {
        let mut ids: Vec<usize> = (0..pets::COUNT)
            .flat_map(|id| {
                let m = pet_model(id);
                self.world
                    .peds
                    .iter()
                    .filter(move |p| p.1.model == m)
                    .map(move |_| id)
            })
            .collect();
        ids.sort_unstable();
        ids
    }
}

pub fn calm(r: &Reading) -> bool {
    r.group == PLAYER_ALLY && r.events_blocked && r.collision_disabled
}
