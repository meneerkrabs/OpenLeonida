// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../../LICENSE-PandaMart-MIT.txt.
//! Resumable marker planning on the immutable v7 survey.
use super::frontier::{CELLS, Frontier};
use super::{
    BLOCKED, COAST_LIMIT, HEIGHT, INLAND, INSHORE, OPEN, OUTSIDE, STEP, UNREACHABLE, WIDTH, cell,
    center, marked, reachable_step,
};
use crate::{
    Error, Point, Water,
    navigation::{Leg, clear},
};
use std::time::Duration;

pub(crate) const STOPS: usize = 256;
const JOB_LIMIT: usize = 262_144;
const RADIUS: usize = (COAST_LIMIT / STEP) as usize;
const DIAMETER: usize = RADIUS * 2 + 1;

// v7 straight(): one half-cell sample per unit. Both endpoints have
// already been resolved to open cells; never round the exact last point.
#[derive(Clone, Copy)]
struct Line {
    from: Point,
    to: Point,
    last: usize,
    k: usize,
    n: usize,
}

impl Line {
    fn new(from: Point, to: Point) -> Self {
        let span = (to[0] - from[0]).abs().max((to[1] - from[1]).abs());
        Self {
            from,
            to,
            last: cell(from).unwrap(),
            k: 0,
            n: (span / (STEP * 0.5)).ceil().max(1.) as usize,
        }
    }

    fn sample(&mut self) -> Option<bool> {
        self.k += 1;
        let t = self.k as f32 / self.n as f32;
        let p = if self.k == self.n {
            self.to
        } else {
            std::array::from_fn(|i| self.from[i] + (self.to[i] - self.from[i]) * t)
        };
        let Some(next) = cell(p) else {
            return Some(false);
        };
        if !reachable_step(self.last, next) {
            return Some(false);
        }
        self.last = next;
        (self.k == self.n).then_some(true)
    }
}

#[derive(Clone, Copy)]
enum Phase {
    Coast {
        index: usize,
        best: f32,
        closest: Option<usize>,
    },
    Direct(Line),
    Search,
    Trace(usize),
    Smooth {
        line: Line,
        target: usize,
        limit: usize,
    },
    CheckStart,
    Sound {
        index: usize,
        leg: Leg,
        elapsed: Duration,
    },
    Ready,
    Failed(Error),
}

/// Reusable workspace for one marker order. No heap storage or global state.
pub struct Planner {
    frontier: Frontier,
    reverse: [u16; CELLS],
    path_len: usize,
    stops: [Point; STOPS],
    count: usize,
    from: Point,
    arrival: Point,
    start: usize,
    goal: usize,
    phase: Phase,
    pub(crate) work: usize,
    pub(crate) eta: Duration,
    pub(crate) moving: usize,
}

const _: () = assert!(size_of::<Planner>() < 32 * 1024);

impl Default for Planner {
    fn default() -> Self {
        Self {
            frontier: Frontier::default(),
            reverse: [0; CELLS],
            path_len: 0,
            stops: [[0.; 2]; STOPS],
            count: 0,
            from: [0.; 2],
            arrival: [0.; 2],
            start: 0,
            goal: 0,
            phase: Phase::Failed(Error::Unavailable),
            work: 0,
            eta: Duration::ZERO,
            moving: 0,
        }
    }
}

impl Planner {
    pub const MAX_QUOTA: usize = 64;

    #[cfg(test)]
    pub(super) fn raw_path(&self) -> impl Iterator<Item = Point> + '_ {
        self.reverse[..self.path_len]
            .iter()
            .rev()
            .map(|&id| center(id as usize))
    }

    pub(crate) fn tiles(&self) -> usize {
        self.frontier.tiles()
    }

    pub(crate) fn begin(&mut self, from: Point, mark: Point) -> Result<(), Error> {
        self.frontier.reset();
        self.path_len = 0;
        self.count = 0;
        self.work = 0;
        self.eta = Duration::ZERO;
        self.moving = 0;
        self.from = from;
        self.arrival = mark;
        if !mark.iter().all(|v| v.is_finite()) {
            return Err(Error::Waypoint("Set a valid waypoint on the map first."));
        }
        self.start =
            cell(from).ok_or(Error::Waypoint("The ship is outside the captain's chart."))?;
        if !marked(&OPEN, self.start) {
            return Err(Error::Waypoint(INSHORE));
        }
        self.goal = cell(mark).ok_or(Error::Waypoint(OUTSIDE))?;
        self.phase = if marked(&OPEN, self.goal) {
            Phase::Direct(Line::new(from, mark))
        } else if marked(&INLAND, self.goal) {
            return Err(Error::Waypoint(
                "That water is cut off from the sea. Choose a coastal waypoint.",
            ));
        } else {
            Phase::Coast {
                index: 0,
                best: COAST_LIMIT * COAST_LIMIT,
                closest: None,
            }
        };
        Ok(())
    }

    pub(crate) fn advance(
        &mut self,
        quota: usize,
        water: &impl Fn(Point) -> Water,
    ) -> Result<bool, Error> {
        let budget = quota.min(Self::MAX_QUOTA).min(JOB_LIMIT - self.work);
        for _ in 0..budget {
            if matches!(self.phase, Phase::Ready | Phase::Failed(_)) {
                break;
            }
            self.work += 1;
            self.phase = self.unit(water).unwrap_or_else(Phase::Failed);
        }
        match self.phase {
            Phase::Ready => Ok(true),
            Phase::Failed(error) => Err(error),
            _ if self.work == JOB_LIMIT => Err(Error::PlannerWorkLimit),
            _ => Ok(false),
        }
    }

    pub(crate) fn ready(&self) -> bool {
        matches!(self.phase, Phase::Ready)
    }

    pub(crate) fn route(&self) -> &[Point] {
        assert!(self.ready());
        &self.stops[..self.count]
    }

    // Only the 13 x 13 square around the rounded mark can contain a
    // centre within 300 m. Visit in v7 row-major order, including ties.
    fn coast(
        &mut self,
        index: usize,
        mut best: f32,
        mut closest: Option<usize>,
    ) -> Result<Phase, Error> {
        let x = (self.goal % WIDTH + index % DIAMETER).wrapping_sub(RADIUS);
        let y = (self.goal / WIDTH + index / DIAMETER).wrapping_sub(RADIUS);
        if x < WIDTH && y < HEIGHT {
            let id = y * WIDTH + x;
            if marked(&OPEN, id) {
                let p = center(id);
                let d2 = (p[0] - self.arrival[0]).powi(2) + (p[1] - self.arrival[1]).powi(2);
                if d2 <= best {
                    best = d2;
                    closest = Some(id);
                }
            }
        }
        if index + 1 < DIAMETER * DIAMETER {
            return Ok(Phase::Coast {
                index: index + 1,
                best,
                closest,
            });
        }
        self.goal = closest.ok_or(Error::Waypoint(UNREACHABLE))?;
        self.arrival = center(self.goal);
        Ok(Phase::Direct(Line::new(self.from, self.arrival)))
    }

    // Reverse path: index 0 is the exact arrival, then goal centre,
    // parents ... start centre. Try the farthest visible point first.
    fn smooth(&self, from: Point, target: usize, limit: usize) -> Result<Phase, Error> {
        if target >= limit {
            return Err(Error::Waypoint(BLOCKED));
        }
        let to = if target == 0 {
            self.arrival
        } else {
            center(self.reverse[target - 1] as usize)
        };
        Ok(Phase::Smooth {
            line: Line::new(from, to),
            target,
            limit,
        })
    }

    fn sound(&self, index: usize) -> Phase {
        let from = if index == 0 {
            self.from
        } else {
            self.stops[index - 1]
        };
        let leg = Leg::sailing(from, self.stops[index]);
        Phase::Sound {
            index,
            leg,
            elapsed: Duration::ZERO,
        }
    }

    fn unit(&mut self, water: &impl Fn(Point) -> Water) -> Result<Phase, Error> {
        match self.phase {
            Phase::Coast {
                index,
                best,
                closest,
            } => self.coast(index, best, closest),
            Phase::Direct(mut line) => match line.sample() {
                None => Ok(Phase::Direct(line)),
                Some(true) => {
                    self.stops[0] = self.arrival;
                    self.count = 1;
                    Ok(Phase::CheckStart)
                }
                Some(false) => {
                    self.frontier.start(self.start, self.goal)?;
                    Ok(Phase::Search)
                }
            },
            Phase::Search => {
                if self.frontier.expand()? {
                    Ok(Phase::Trace(self.goal))
                } else {
                    Ok(Phase::Search)
                }
            }
            Phase::Trace(id) => {
                *self
                    .reverse
                    .get_mut(self.path_len)
                    .ok_or(Error::PlannerCapacity)? = id as u16;
                self.path_len += 1;
                if id == self.start {
                    self.smooth(self.from, 0, self.path_len + 1)
                } else {
                    Ok(Phase::Trace(self.frontier.parent(id)))
                }
            }
            Phase::Smooth {
                mut line,
                target,
                limit,
            } => match line.sample() {
                None => Ok(Phase::Smooth {
                    line,
                    target,
                    limit,
                }),
                Some(false) => self.smooth(line.from, target + 1, limit),
                Some(true) => {
                    *self
                        .stops
                        .get_mut(self.count)
                        .ok_or(Error::PlannerCapacity)? = line.to;
                    self.count += 1;
                    if target == 0 {
                        Ok(Phase::CheckStart)
                    } else {
                        self.smooth(line.to, 0, target)
                    }
                }
            },
            Phase::CheckStart => {
                clear(water(self.from))?;
                Ok(self.sound(0))
            }
            Phase::Sound {
                index,
                leg,
                elapsed,
            } => {
                let elapsed = leg.duration.min(elapsed + Leg::stride());
                clear(water(leg.at(elapsed)))?;
                if elapsed < leg.duration {
                    return Ok(Phase::Sound {
                        index,
                        leg,
                        elapsed,
                    });
                }
                // Greedy smoothing already tried and rejected every farther
                // point from this start. Only the last stop may be skipped.
                let last = index + 1 == self.count;
                if !last || !leg.near_marker() {
                    self.eta += leg.duration;
                    self.moving += 1;
                }
                if last {
                    Ok(Phase::Ready)
                } else {
                    Ok(self.sound(index + 1))
                }
            }
            Phase::Ready | Phase::Failed(_) => unreachable!(),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::HOME;

    #[test]
    fn job_limit_aborts_instead_of_yielding_forever() {
        let mut planner = Planner::default();
        planner.begin(HOME, [2400., -1800.]).unwrap();
        planner.work = JOB_LIMIT - 1;
        assert_eq!(
            planner.advance(1, &|_| panic!()),
            Err(Error::PlannerWorkLimit)
        );
        assert_eq!(planner.work, JOB_LIMIT);
    }
}
