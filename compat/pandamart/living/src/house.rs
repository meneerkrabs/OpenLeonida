//! Making and releasing the current home's pets (the pet half of shopstaff.rs). One request a
//! tick; a slot is not asked again while its animal or request is still about.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::passive::{self, Reading};
use crate::pets::{Pets, SLOTS, species};
use crate::space::{self, Body, Furnishing, PERSON, Probe, Search};
use crate::spots::{SPOTS, Spot};
use crate::{Entity, Intent, Point};
use pandamart_vehicles::model_key;

/// The bird's side table.
pub const STAND: &str = "prop_am_table_side_02a";
/// A creation older than this is taken as failed.
pub const TASK_MS: u64 = 30_000;
pub const RETRY_MS: u64 = 2000;
/// The pet's interior is checked this long after it was set up.
pub const CHECK_MS: u64 = 3000;
/// A stand refused at once is asked again after this long, at most `STAND_TRIES` times.
pub const STAND_REFUSED_MS: u64 = 400;
pub const STAND_TRIES: u8 = 6;

/// The creation task's state for a request id.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Task {
    Pending,
    /// The task ended (status 5, 6 or 7) with this handle, [0, 0] for none.
    Ended(Entity),
}

/// The host's readings, on top of the world probes.
pub trait World: Probe {
    fn task(&self, id: u32) -> Task;
    fn pet(&self, entity: Entity) -> Reading;
    /// The placed stand of this home: its position and the model's top above it.
    fn stand(&self, home: u32) -> Option<(Point, f32)>;
    /// The stand's last creation was refused at once (no task started).
    fn stand_refused(&self, home: u32) -> bool {
        let _ = home;
        false
    }
}

#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub me: Entity,
    pub me_pos: Point,
    pub me_interior: u32,
    /// The home he is inside and owns (ready save), else `None`.
    pub home: Option<u32>,
    pub pets: &'a Pets,
    /// Every query the watch and the placement check need is available.
    pub care_ready: bool,
    /// v7's `spawn_allowed`: the script entity table is not at its reserve. No animal is
    /// asked while it is false; the ask waits for a tick when it is.
    pub spawn_allowed: bool,
    /// The room's furnishings (this home's).
    pub furnishings: &'a [Furnishing],
    /// Staff standing or on their way in this home, at their places.
    pub staff: &'a [[f32; 4]],
}

/// One animal of the house.
#[derive(Clone, Copy, Debug)]
pub struct Actor {
    spot: usize,
    id: usize,
    task: Option<(u32, u64)>,
    /// [0, 0] while asked, or when lost or never made.
    pub entity: Entity,
    at: [f32; 4],
    watched: bool,
    failed: bool,
    set_up: Option<u64>,
    checked: bool,
    retry_at: Option<u64>,
    redo: bool,
}

impl Actor {
    pub fn species(&self) -> usize {
        self.id
    }
    pub fn spot(&self) -> &'static Spot {
        &SPOTS[self.spot]
    }
}

pub struct House {
    actors: Vec<Actor>,
    remade: Vec<usize>,
    others: Vec<(Body, [f32; 4])>,
    search: Search,
    stand: Option<u32>,
    stand_tries: u8,
    stand_again_at: u64,
    next_id: u32,
}

impl Default for House {
    fn default() -> Self {
        Self {
            actors: Vec::with_capacity(16),
            remade: Vec::with_capacity(SPOTS.len()),
            others: Vec::with_capacity(32),
            search: Search::default(),
            stand: None,
            stand_tries: 0,
            stand_again_at: 0,
            next_id: 0,
        }
    }
}

fn model(id: usize) -> u64 {
    species(id).map_or(0, |s| model_key(s.model))
}

impl House {
    pub fn actors(&self) -> &[Actor] {
        &self.actors
    }

    /// A new world: the old handles are gone and are not touched. Request ids keep counting.
    /// Not for a load: v7 keeps its staff list over one, so the next tick keeps the animals
    /// still wanted, lets go of the rest and sees a creation in flight land.
    pub fn reset(&mut self) {
        *self = Self {
            next_id: self.next_id,
            ..Self::default()
        };
    }

    /// For the ambient clearance (homes' palmer): these are never ambient occupants.
    pub fn is_ours(&self, entity: Entity) -> bool {
        entity != [0; 2] && self.actors.iter().any(|a| a.entity == entity)
    }

    pub fn tick(&mut self, now: u64, world: &dyn World, sight: &Sight, out: &mut Vec<Intent>) {
        let current = sight
            .home
            .map_or([None; SLOTS], |home| sight.pets.current(home));
        let wanted = |spot: usize| {
            let s = &SPOTS[spot];
            (sight.home == Some(s.home))
                .then(|| current[s.slot])
                .flatten()
        };
        if current == [None; SLOTS] {
            self.search = Search::default();
        }
        self.tend_stand(now, sight.home, current[0].is_some(), world, out);
        self.release(world, &wanted, out);
        self.remade.retain(|&spot| wanted(spot).is_some());
        for i in 0..self.actors.len() {
            self.watch(i, now, world, sight, &wanted, out);
        }
        self.ask(now, world, sight, &wanted, out);
    }

    /// The perch is up while this home's bird is wanted. As v7's maker retries a prop refused
    /// at once, a stand refused at once is asked again after `STAND_REFUSED_MS`, up to
    /// `STAND_TRIES` asks in all; one that then failed stays failed until the want changes.
    fn tend_stand(
        &mut self,
        now: u64,
        home: Option<u32>,
        bird: bool,
        world: &dyn World,
        out: &mut Vec<Intent>,
    ) {
        let want = home.filter(|_| bird);
        if self.stand != want {
            if let Some(home) = self.stand.take() {
                out.push(Intent::DeleteStand { home });
            }
            self.stand_tries = 0;
            self.stand_again_at = 0;
            if let Some(home) = want
                && let Some(s) = SPOTS.iter().find(|s| s.home == home && s.slot == 0)
            {
                self.ask_stand(home, s, out);
                self.stand = Some(home);
                self.stand_again_at = now + STAND_REFUSED_MS;
            }
        }
        let Some(home) = self.stand else {
            return;
        };
        if world.stand(home).is_some() || !world.stand_refused(home) {
            return;
        }
        if self.stand_tries >= STAND_TRIES || now < self.stand_again_at {
            return;
        }
        if let Some(s) = SPOTS.iter().find(|s| s.home == home && s.slot == 0) {
            self.ask_stand(home, s, out);
            self.stand_again_at = now + STAND_REFUSED_MS;
        }
    }

    fn ask_stand(&mut self, home: u32, s: &Spot, out: &mut Vec<Intent>) {
        let [x, y, floor, heading] = s.at;
        out.push(Intent::AskStand {
            home,
            model: model_key(STAND),
            at: [x, y, floor + 0.10],
            heading,
        });
        self.stand_tries += 1;
        self.stand_again_at = 0;
    }

    /// Let go what is no longer wanted. A live animal stays listed until it is gone, so its
    /// replacement is not admitted beside it.
    fn release(
        &mut self,
        world: &dyn World,
        wanted: &dyn Fn(usize) -> Option<usize>,
        out: &mut Vec<Intent>,
    ) {
        let remade = &mut self.remade;
        self.actors.retain_mut(|a| {
            // A pending request completes first, so its animal is not orphaned.
            if a.task.is_some() || (!a.redo && wanted(a.spot) == Some(a.id)) {
                return true;
            }
            if a.entity != [0; 2] && world.pet(a.entity).live(model(a.id)) {
                out.push(Intent::MissionEntity(a.entity));
                out.push(Intent::DeletePet(a.entity));
                a.redo = true;
                return true;
            }
            if wanted(a.spot) != Some(a.id) {
                remade.retain(|&s| s != a.spot);
            }
            false
        });
    }

    fn watch(
        &mut self,
        i: usize,
        now: u64,
        world: &dyn World,
        sight: &Sight,
        wanted: &dyn Fn(usize) -> Option<usize>,
        out: &mut Vec<Intent>,
    ) {
        let mut a = self.actors[i];
        'one: {
            if let Some((id, since)) = a.task {
                let task = world.task(id);
                if task == Task::Pending && now <= since + TASK_MS {
                    break 'one;
                }
                a.task = None;
                match task {
                    Task::Ended(e) if e != [0; 2] && world.pet(e).exists => a.entity = e,
                    // Only a completed request is retried, once a visit: a timed-out
                    // task could still make a second animal.
                    Task::Ended([0, 0]) if !self.remade.contains(&a.spot) => {
                        self.remade.push(a.spot);
                        a.retry_at = Some(now + RETRY_MS);
                    }
                    _ => {}
                }
            }
            if a.entity == [0; 2] {
                a.redo = a.retry_at.is_some_and(|t| now >= t);
                break 'one;
            }
            let seen = world.pet(a.entity);
            if !seen.live(model(a.id)) {
                a.entity = [0; 2];
                a.failed = true;
                break 'one;
            }
            // Protect at once, also when he left before the request returned.
            let usable = !a.failed
                && a.entity != sight.me
                && sight.me != [0; 2]
                && (a.watched || sight.care_ready);
            if usable && !a.watched {
                passive::protect(a.entity, out);
                a.watched = true;
            } else if !usable || !seen.calm() {
                if usable {
                    out.push(Intent::ClearTasks(a.entity));
                }
                a.failed = true;
                out.push(Intent::DeletePet(a.entity));
                break 'one;
            }
            if wanted(a.spot) != Some(a.id) {
                break 'one;
            }
            if a.set_up.is_some_and(|t| now >= t + CHECK_MS) && !a.checked {
                a.checked = true;
                if sight.me_interior != 0
                    && seen.interior != sight.me_interior
                    && !self.remade.contains(&a.spot)
                {
                    self.remade.push(a.spot);
                    a.redo = true;
                }
            }
            if a.set_up.is_none() {
                a.set_up = Some(now);
                // Reserve where it actually stands from now on.
                a.at[..2].copy_from_slice(&seen.at[..2]);
                out.push(Intent::Heading(a.entity, a.at[3]));
            }
        }
        self.actors[i] = a;
    }

    /// Ask one missing animal a tick.
    fn ask(
        &mut self,
        now: u64,
        world: &dyn World,
        sight: &Sight,
        wanted: &dyn Fn(usize) -> Option<usize>,
        out: &mut Vec<Intent>,
    ) {
        // No query, or the entity table at its reserve: nothing is asked, and nothing is
        // recorded, so the ask comes again on a later tick (v7's `spawn_allowed`).
        if !sight.care_ready || !sight.spawn_allowed {
            return;
        }
        for (spot, s) in SPOTS.iter().enumerate() {
            let Some(id) = wanted(spot) else { continue };
            if self.actors.iter().any(|a| a.spot == spot) {
                continue;
            }
            let mut original = s.at;
            if s.slot == 0 {
                // Not before this home's actual stand is in place.
                let Some(([x, y, z], top)) = world.stand(s.home) else {
                    continue;
                };
                let height = z + top;
                if !((height - s.at[2]) > 0.25 && (height - s.at[2]) < 1.2) {
                    continue;
                }
                original = [x, y, height, s.at[3]];
            }
            let Some(index) = self.search.candidate(s.home, s.slot, id, now) else {
                continue;
            };
            self.others.clear();
            self.others
                .extend(sight.staff.iter().map(|&at| (PERSON, at)));
            for a in &self.actors {
                if SPOTS[a.spot].home == s.home && (a.entity != [0; 2] || a.task.is_some()) {
                    let dims = world.dims(model(a.id));
                    self.others.push((Body::for_pet(a.id, dims), a.at));
                }
            }
            let Some(at) = space::check(
                world,
                id,
                original,
                index,
                sight.me_pos,
                &self.others,
                sight.furnishings,
            ) else {
                continue;
            };
            self.next_id = self.next_id.wrapping_add(1);
            out.push(Intent::AskPet {
                id: self.next_id,
                model: model(id),
                at,
            });
            self.search.placed(s.slot);
            self.actors.push(Actor {
                spot,
                id,
                task: Some((self.next_id, now)),
                entity: [0; 2],
                at,
                watched: false,
                failed: false,
                set_up: None,
                checked: false,
                retry_at: None,
                redo: false,
            });
            return;
        }
    }
}
