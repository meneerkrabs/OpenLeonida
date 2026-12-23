// Adapted from PandaMart v7 shophangar_pickup.rs.
use crate::*;

const LOAD_WAIT: u64 = 20_000;
const CREATE_WAIT: u64 = 31_000;
const HOLD: u64 = 60_000;
const OCCUPIED_AGAIN: u64 = 5_000;
const TRACKER_EVERY: u64 = 1_500;

/// Probes of the apron around [`PAD`]. A failed or missing probe is never "clear".
pub trait Apron {
    /// Streamed ground height under (x, y), probing down from `from_z`.
    fn ground(&mut self, x: f32, y: f32, from_z: f32) -> Option<f32>;
    /// Water height there, `None` when the title reports no water.
    fn water(&mut self, at: [f32; 3]) -> Option<f32>;
    /// Whether a ped or vehicle is within `radius`; `None` when the census is unavailable.
    fn occupied(&mut self, site: [f32; 3], radius: f32) -> Option<bool>;
    /// A completed line of sight probe that hit nothing.
    fn clear(&mut self, from: [f32; 3], to: [f32; 3]) -> bool;
}

/// Required radius and lowest-point height of a streamed model's box.
pub fn footprint(lo: [f32; 3], hi: [f32; 3]) -> Option<(f32, f32)> {
    let extent = (-lo[0]).max(hi[0]).max(-lo[1]).max(hi[1]);
    let sound = (0..3).all(|i| lo[i].is_finite() && hi[i].is_finite() && lo[i] < hi[i]);
    if !sound || !(1.0..=20.0).contains(&extent) || !(-6.0..0.0).contains(&lo[2]) {
        return None;
    }
    Some((extent.max(7.0) + 2.0, -lo[2] + 0.08))
}

/// The full radius of the wings or rotors is checked. Returns the creation place.
pub fn clear_pad(apron: &mut dyn Apron, lo: [f32; 3], hi: [f32; 3]) -> Result<[f32; 4], Notice> {
    let [x, y, expected] = PAD;
    let (radius, height) = footprint(lo, hi).ok_or(Notice::AircraftUnavailable)?;
    let blocked = Notice::PadBlocked;
    let z = apron.ground(x, y, expected + 6.0).ok_or(blocked)?;
    if (z - expected).abs() > 2.0
        || apron.occupied([x, y, z], radius) != Some(false)
        || apron.water([x, y, z + 4.0]).is_some_and(|w| w > z - 0.4)
    {
        return Err(blocked);
    }
    for i in 0..12 {
        let (s, c) = (i as f32 * std::f32::consts::TAU / 12.0).sin_cos();
        let (u, v) = (x + c * radius, y + s * radius);
        let floor = apron.ground(u, v, z + 5.0).ok_or(blocked)?;
        if (floor - z).abs() > 0.65
            || ![1.0, height + 1.5]
                .into_iter()
                .all(|h| apron.clear([x, y, z + h], [u, v, z + h]))
            || !apron.clear([u, v, z + 1.0], [u, v, z + 12.0])
        {
            return Err(blocked);
        }
    }
    if !apron.clear([x, y, z + 0.6], [x, y, z + 12.0]) {
        return Err(blocked);
    }
    // The creation adds half a metre. Keep the lowest part just above ground.
    Ok([x, y, z + height - 0.5, HEADING])
}

/// On foot, outdoors, on the field but outside the largest footprint.
pub fn nearby([x, y, z]: [f32; 3]) -> bool {
    let distance = (x - PAD[0]).hypot(y - PAD[1]);
    (25.0..=80.0).contains(&distance) && (z - PAD[2]).abs() < 5.0
}

/// An aircraft the host reads back: one of ours, or the current creation's result.
#[derive(Clone, Copy, Debug)]
pub struct Aircraft {
    pub handle: Entity,
    pub model: u64,
    pub at: [f32; 3],
    /// Driver and every passenger seat read free.
    pub empty: bool,
}

#[derive(Clone, Copy, Debug)]
pub struct Field {
    pub me: Entity,
    pub player: [f32; 3],
    /// Alive, on foot, outdoors, no cutscene, no character switch, the world clock running.
    pub able: bool,
    /// The host has every address and probe a pickup needs.
    pub deliverable: bool,
    /// The queued model exists on disk, and its streamed state.
    pub in_image: bool,
    pub loaded: bool,
    /// Measured model box.
    pub size: Option<([f32; 3], [f32; 3])>,
    pub spawn_allowed: bool,
}

#[derive(Clone, Copy)]
enum Phase {
    Queued,
    Loading { since: u64, player: Entity },
    Creating { since: u64, job: u64, ground: f32 },
    Placing { car: Entity, ground: f32 },
}

#[derive(Clone, Copy)]
struct Job {
    spec: u32,
    model: u64,
    phase: Phase,
}

#[derive(Clone, Copy)]
struct Delivery {
    spec: u32,
    model: u64,
    entity: Entity,
    release_at: Option<u64>,
    tracker_at: Option<u64>,
}

/// Transient pickup state of one load. A save change drops all of it.
pub struct Dispatch {
    owner: Owner,
    now: u64,
    jobs: u64,
    pending: Option<Job>,
    out: Vec<Delivery>,
    late: crate::late::Late,
}

impl Dispatch {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            now: 0,
            jobs: 0,
            pending: None,
            out: Vec::with_capacity(AIRCRAFT.len()),
            late: Default::default(),
        }
    }

    fn frame(&mut self, f: Frame) -> Result<(), Error> {
        if f.owner != self.owner || f.ms < self.now {
            return Err(Error::Stale);
        }
        self.now = f.ms;
        Ok(())
    }

    /// The model the next `Field` observation is about.
    pub fn model(&self) -> Option<u64> {
        self.pending.map(|j| j.model)
    }
    /// Handles the host reads back into `seen`.
    pub fn held(&self) -> impl Iterator<Item = Entity> + '_ {
        self.out.iter().map(|d| d.entity)
    }

    /// The phone queues a request; only the tick streams and creates.
    pub fn request(&mut self, f: Frame, hangar: &Hangar, spec: u32) -> Result<(), Error> {
        self.frame(f)?;
        let (_, model) = aircraft(spec).ok_or(Error::Unsupported)?;
        if !hangar.contains(spec) {
            return Err(Error::NotOwned);
        }
        if self.pending.is_some() {
            return Err(Error::Busy);
        }
        self.pending = Some(Job {
            spec,
            model,
            phase: Phase::Queued,
        });
        Ok(())
    }

    /// `seen`: the host's read of every held handle that still exists, and of the creation's
    /// result. `spawned`: the creation task. Allocates nothing.
    #[allow(clippy::too_many_arguments)]
    pub fn tick(
        &mut self,
        f: Frame,
        hangar: &Hangar,
        field: &Field,
        seen: &[Aircraft],
        spawned: Option<Spawned>,
        apron: &mut dyn Apron,
        out: &mut Vec<Intent>,
    ) -> Result<(), Error> {
        self.frame(f)?;
        if let Some(Spawned {
            job,
            car: Some(car),
        }) = spawned
            && self.late.take(job)
        {
            out.push(Intent::Delete(car));
        }
        self.maintain(hangar, seen, out);
        let Some(mut job) = self.pending else {
            return Ok(());
        };
        let result = self.advance(&mut job, hangar, field, seen, spawned, apron, out);
        if let Ok(false) = result {
            self.pending = Some(job);
            return Ok(());
        }
        self.pending = None;
        if !matches!(job.phase, Phase::Queued) {
            out.push(Intent::ReleaseModel(job.model));
        }
        out.push(Intent::Notice(match result {
            Ok(_) => Notice::AircraftOnPad,
            Err(why) => why,
        }));
        Ok(())
    }

    // Aircraft have no garage GUID. Only this load's own creation is touched, while held.
    fn maintain(&mut self, hangar: &Hangar, seen: &[Aircraft], out: &mut Vec<Intent>) {
        let now = self.now;
        for d in &mut self.out {
            let release = d.release_at.is_some_and(|at| now >= at);
            let track = d.release_at.is_some()
                && d.tracker_at.is_some_and(|at| now >= at)
                && hangar.contains(d.spec);
            if !release && !track {
                continue;
            }
            let Some(a) = seen
                .iter()
                .find(|a| a.handle == d.entity && a.model == d.model)
            else {
                d.release_at = None;
                continue;
            };
            if track {
                d.tracker_at = Some(now + TRACKER_EVERY);
                out.push(Intent::CheckTracker(d.entity));
            }
            if release && a.empty {
                d.release_at = None;
                out.push(Intent::Release(d.entity));
            } else if release {
                d.release_at = Some(now + OCCUPIED_AGAIN);
            }
        }
    }

    // Ok(false) keeps the request. Completion or refusal consumes it.
    #[allow(clippy::too_many_arguments)]
    fn advance(
        &mut self,
        job: &mut Job,
        hangar: &Hangar,
        field: &Field,
        seen: &[Aircraft],
        spawned: Option<Spawned>,
        apron: &mut dyn Apron,
        out: &mut Vec<Intent>,
    ) -> Result<bool, Notice> {
        let now = self.now;
        let at_field = field.able && nearby(field.player);
        let model = job.model;
        match job.phase {
            Phase::Queued => {
                if !field.deliverable || !hangar.contains(job.spec) || !field.in_image {
                    return Err(Notice::AircraftUnavailable);
                }
                if !at_field {
                    return Err(Notice::VisitAirfield);
                }
                // A destroyed or vanished aircraft can be requested again.
                self.out.retain(|d| {
                    d.spec != job.spec
                        || seen
                            .iter()
                            .any(|a| a.handle == d.entity && a.model == d.model)
                });
                if self.out.iter().any(|d| d.spec == job.spec) {
                    return Err(Notice::AircraftAlreadyOut);
                }
                out.extend([
                    Intent::Notice(Notice::CheckingPad),
                    Intent::RequestModel(model),
                ]);
                job.phase = Phase::Loading {
                    since: now,
                    player: field.me,
                };
            }
            Phase::Loading { since, player } => {
                if player != field.me || now - since > LOAD_WAIT {
                    return Err(Notice::AircraftUnavailable);
                }
                if !field.loaded {
                    return Ok(false);
                }
                if !at_field {
                    return Err(Notice::VisitAirfield);
                }
                if !field.spawn_allowed {
                    return Err(Notice::AircraftUnavailable);
                }
                let (lo, hi) = field.size.ok_or(Notice::AircraftUnavailable)?;
                let at = clear_pad(apron, lo, hi)?;
                self.jobs += 1;
                out.push(Intent::Spawn {
                    job: self.jobs,
                    model,
                    at,
                });
                job.phase = Phase::Creating {
                    since: now,
                    job: self.jobs,
                    ground: at[2] + 0.5,
                };
            }
            Phase::Creating {
                since,
                job: mine,
                ground,
            } => {
                let Some(done) = spawned.filter(|r| r.job == mine) else {
                    return if now - since > CREATE_WAIT {
                        self.late.drop_job(mine);
                        Err(Notice::AircraftUnavailable)
                    } else {
                        Ok(false)
                    };
                };
                let a = done
                    .car
                    .and_then(|car| seen.iter().find(|a| a.handle == car && a.model == model))
                    .ok_or(Notice::AircraftUnavailable)?;
                if !on_pad(a.at, ground, 3.0) || !a.empty {
                    self.hold(job, a.handle, false);
                    return Err(Notice::PadUnconfirmed);
                }
                out.push(Intent::PlaceAircraft(a.handle));
                job.phase = Phase::Placing {
                    car: a.handle,
                    ground,
                };
            }
            Phase::Placing { car, ground } => {
                let placed = seen
                    .iter()
                    .find(|a| a.handle == car && a.model == model)
                    .is_some_and(|a| on_pad(a.at, ground, 4.0));
                self.hold(job, car, placed);
                if !placed {
                    return Err(Notice::PadUnconfirmed);
                }
                out.push(Intent::MarkCollection {
                    aircraft: car,
                    model,
                });
                return Ok(true);
            }
        }
        Ok(false)
    }

    // Held for a minute either way; only a confirmed delivery gets tracker checks.
    fn hold(&mut self, job: &Job, entity: Entity, delivered: bool) {
        self.out.push(Delivery {
            spec: job.spec,
            model: job.model,
            entity,
            release_at: Some(self.now + HOLD),
            tracker_at: delivered.then_some(self.now),
        });
    }
}

fn on_pad(at: [f32; 3], ground: f32, within: f32) -> bool {
    at.iter().all(|v| v.is_finite())
        && (at[0] - PAD[0]).hypot(at[1] - PAD[1]) <= within
        && (at[2] - ground).abs() <= 7.0
}
