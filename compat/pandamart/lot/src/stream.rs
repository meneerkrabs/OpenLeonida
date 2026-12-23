// Adapted from PandaMart v7 shoplot.rs: the maker's tick, make_step and make_tick.
use crate::*;

/// Made at once at most.
pub const AT_ONCE: usize = 20;
/// A made car ranked past this by distance is removed (no churn at the edge of the 20).
pub const KEEP_RANK: usize = 24;
pub const COME: f32 = 150.0;
pub const GO: f32 = 200.0;
pub const NEAR_CAR: f32 = 6.0;
const MODEL_WAIT: u64 = 15_000;
const SPAWN_WAIT: u64 = 30_000;
const PAUSE: u64 = 500;
const FINISHES: u32 = 40;

/// The result of the creation asked for under `job`.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Spawned {
    pub job: u64,
    /// `None` when the task failed.
    pub car: Option<Entity>,
}

/// One maker tick's observation.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub ready: bool,
    pub player: [f32; 3],
    /// The vehicle he sits in (v7 IS_PED_IN_VEHICLE).
    pub seated: Option<Entity>,
    /// He is still in, or getting out of, the car being parked.
    pub leaving: bool,
    /// Where the car being parked is; `None` once it no longer exists.
    pub parking_at: Option<[f32; 3]>,
    pub spawn_allowed: bool,
    /// The model asked for by the current make is loaded.
    pub loaded: bool,
    pub spawned: Option<Spawned>,
    /// A fresh read of the car being made (see [`Lot::making`]).
    pub read: Option<&'a Look>,
}

#[derive(Clone, Copy)]
enum Phase {
    Model,
    Creating,
    Items(Rounds),
    Finish(u32),
}

#[derive(Clone, Copy)]
pub(crate) struct Make {
    bay: usize,
    model: u64,
    job: u64,
    phase: Phase,
    /// Phase start, or the next time to act.
    at: u64,
}

fn finish(car: Entity, want: &Look, on: &Look, out: &mut Vec<Intent>) {
    if want.plate != on.plate && want.plate != [0; 8] {
        out.push(Intent::Plate(car, want.plate));
    }
    out.extend([
        Intent::Mud(car, want.mud.clamp(0.0, 1.0)),
        Intent::InteriorDirt(car, want.idirt.clamp(0.0, 1.0)),
        Intent::Dirt(car, want.dirt.clamp(0.0, 1.0)),
    ]);
    if want.fuel > 0.0 {
        out.push(Intent::Fuel(car, want.fuel.clamp(0.0, 1.0)));
    }
    for (k, &group) in LIGHT_GROUPS.iter().enumerate() {
        let lit = want.lights >> k & 1 != 0;
        if lit != (on.lights >> k & 1 != 0) {
            out.push(Intent::Light {
                car,
                group,
                on: lit,
            });
        }
    }
    out.push(Intent::Seed(car, want.vf8));
}

impl Lot {
    /// The bay and, once created, the handle of the car being made.
    pub fn making(&self) -> Option<(usize, Option<Entity>)> {
        let bay = self.make?.bay;
        Some((bay, self.cars.iter().find(|c| c.bay == bay)?.made))
    }

    /// Drops the make and lets its model go.
    fn abandon(&mut self, out: &mut Vec<Intent>) {
        if let Some(m) = self.make.take() {
            if matches!(m.phase, Phase::Creating) {
                self.late.drop_job(m.job);
            }
            out.push(Intent::ReleaseModel(m.model));
        }
    }

    /// The maker's tick: park, take out, loosen, stream. Allocates nothing.
    pub fn tick(&mut self, f: Frame, s: &Sight<'_>, out: &mut Vec<Intent>) -> Result<(), Error> {
        self.frame(f)?;
        // A car that arrives after its job was given up is nobody's: remove it.
        if let Some(Spawned {
            job,
            car: Some(car),
        }) = s.spawned
            && self.late.take(job)
        {
            out.push(Intent::Delete(car));
        }
        // Taken at once: the host may report a result only once, also during a park.
        self.created(s.spawned, out);
        if !s.ready || self.bays == 0 {
            return Ok(());
        }
        if self.park.is_some() {
            self.park_step(s.leaving, s.parking_at, out);
            return Ok(());
        }
        // He got into a parked car: it is a street car again. No inventory step.
        if let Some(i) = s
            .seated
            .and_then(|v| self.cars.iter().position(|c| c.made == Some(v)))
        {
            let car = self.cars.remove(i);
            if self.marked == Some(car.bay) {
                self.marked = None;
            }
            if self.make.is_some_and(|m| m.bay == car.bay) {
                self.abandon(out);
            }
            let h = car.made.unwrap_or_default();
            out.extend([
                Intent::Freeze(h, false),
                Intent::Invincible(h, false),
                Intent::Release(h),
                Intent::Persist,
                Intent::Notice(Notice::TakenOut),
            ]);
        }
        for c in &mut self.cars {
            let Some(h) = c.made else { continue };
            let near = flat(xyz(bay(c.bay)), s.player) < NEAR_CAR;
            if near != c.loose {
                c.loose = near;
                out.push(Intent::Freeze(h, !near));
            }
        }
        let away = flat(s.player, middle());
        if away < COME {
            out.push(Intent::SuppressParked);
        }
        self.stream(s, away, out);
        Ok(())
    }

    fn created(&mut self, spawned: Option<Spawned>, out: &mut Vec<Intent>) {
        let (Some(mut m), Some(done)) = (self.make, spawned) else {
            return;
        };
        if done.job != m.job || !matches!(m.phase, Phase::Creating) {
            return;
        }
        let Some(car) = done.car.filter(|&h| h != [0; 2]) else {
            // The task ended without a car: nothing can arrive late.
            self.make = None;
            out.push(Intent::ReleaseModel(m.model));
            return;
        };
        let Some(c) = self.cars.iter_mut().find(|c| c.bay == m.bay) else {
            return;
        };
        c.made = Some(car);
        out.extend([
            Intent::Settle {
                car,
                at: bay(m.bay),
            },
            Intent::Invincible(car, true),
        ]);
        (m.phase, m.at) = (Phase::Items(Rounds::default()), self.now + PAUSE);
        self.make = Some(m);
    }

    fn stream(&mut self, s: &Sight<'_>, away: f32, out: &mut Vec<Intent>) {
        let far = away > GO;
        let mut order = [(0.0f32, 0usize); MOST_BAYS];
        let order = &mut order[..self.cars.len()];
        for (i, slot) in order.iter_mut().enumerate() {
            *slot = (flat(xyz(bay(self.cars[i].bay)), s.player), i);
        }
        order.sort_unstable_by(|a, b| a.0.total_cmp(&b.0).then(a.1.cmp(&b.1)));
        for (rank, &(_, i)) in order.iter().enumerate() {
            let c = &mut self.cars[i];
            if (far || rank >= KEEP_RANK)
                && let Some(h) = c.made.take()
            {
                c.loose = false;
                out.push(Intent::Delete(h));
                let gone = c.bay;
                if self.make.is_some_and(|m| m.bay == gone) {
                    self.abandon(out);
                }
            }
        }
        if self.make.is_some() {
            return self.make_step(s, out);
        }
        if far || away > COME || self.made().count() >= AT_ONCE || !s.spawn_allowed {
            return;
        }
        let Some(&(_, i)) = order
            .iter()
            .take(AT_ONCE)
            .find(|(_, i)| self.cars[*i].made.is_none())
        else {
            return;
        };
        let c = &self.cars[i];
        self.jobs += 1;
        self.make = Some(Make {
            bay: c.bay,
            model: c.look.model,
            job: self.jobs,
            phase: Phase::Model,
            at: self.now,
        });
        out.push(Intent::RequestModel(c.look.model));
    }

    fn make_step(&mut self, s: &Sight<'_>, out: &mut Vec<Intent>) {
        let Some(mut m) = self.make else { return };
        let now = self.now;
        let Some(i) = self.cars.iter().position(|c| c.bay == m.bay) else {
            return self.abandon(out);
        };
        let c = &mut self.cars[i];
        // An unreadable car must not hold the maker for ever.
        if matches!(m.phase, Phase::Items(_) | Phase::Finish(_)) && now > m.at + SPAWN_WAIT {
            return self.abandon(out);
        }
        match (m.phase, c.made) {
            (Phase::Model, _) => {
                if !s.loaded && now < m.at + MODEL_WAIT {
                    return;
                }
                out.extend([
                    Intent::ClearBay {
                        bay: m.bay,
                        keep: None,
                    },
                    Intent::Spawn {
                        job: m.job,
                        model: m.model,
                        at: bay(m.bay),
                    },
                ]);
                (m.phase, m.at) = (Phase::Creating, now);
            }
            (Phase::Creating, _) => {
                // A result was taken by `created`; what is left is a timeout.
                if now > m.at + SPAWN_WAIT {
                    return self.abandon(out);
                }
            }
            (Phase::Items(mut rounds), Some(car)) => {
                let Some(on) = s.read.filter(|on| now >= m.at && on.model == m.model) else {
                    return;
                };
                if rounds.step(car, &c.look.items, &on.items, out) {
                    (m.phase, m.at) = (Phase::Items(rounds), now + PAUSE);
                } else {
                    m.phase = Phase::Finish(0);
                }
            }
            (Phase::Finish(tries), Some(car)) => {
                let Some(on) = s.read.filter(|on| now >= m.at && on.model == m.model) else {
                    return;
                };
                // Read after the last write: stop when equal or after 40 tries.
                if tries > 0 && (c.look.differences(on).is_empty() || tries >= FINISHES) {
                    return self.abandon(out);
                }
                finish(car, &c.look, on, out);
                (m.phase, m.at) = (Phase::Finish(tries + 1), now + PAUSE);
            }
            _ => return self.abandon(out),
        }
        self.make = Some(m);
    }
}
