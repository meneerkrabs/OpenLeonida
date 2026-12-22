// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use super::{Error, HOME, Item, Passenger, Point, Ship, chart};
use std::time::Duration;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Destination {
    South,
    OpenSea,
    East,
    Dalton,
    Keys,
    Harbour,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Goal {
    Fixed(Destination),
    Waypoint,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Status {
    Unowned,
    Waiting,
    UnderWay(Goal),
    HarbourPilot { inward: bool },
    Arrived(Goal),
}

/// Supplied by the host, independent of the static v7 marker chart.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Water {
    Land,
    Unknown,
    Depth(f32),
}

const SPEED: f64 = 12.;
const BANK: Point = [2390., -1650.];
const BASIN: Point = [150., -100.];
const JUMP: Duration = Duration::from_millis(900);
// v7: jump after 900 ms, revoke fade after another 700, settle for 2500.
const PILOT: Duration = Duration::from_millis(900 + 700 + 2500);
const NEAR: f32 = 40.;

impl Destination {
    fn route(self) -> &'static [Point] {
        match self {
            Self::South => &[HOME],
            Self::OpenSea => &[[2100., -2950.], [2600., -3300.]],
            Self::East => &[[2200., -2300.], [2400., -1800.]],
            Self::Dalton => &[HOME, [-250., -3050.], [-400., -3050.]],
            Self::Keys => &[
                HOME,
                [900., -3600.],
                [-200., -4600.],
                [-1400., -5500.],
                [-2050., -5900.],
            ],
            Self::Harbour => &[HOME, [2200., -2300.], [2400., -1800.], BANK, BASIN],
        }
    }

    // v7 plan(): prefer the requested route even when two routes share a leg.
    // Otherwise retrace the nearest route before joining the requested one.
    fn plan(self, at: Point) -> Vec<Point> {
        use Destination::*;
        let nearest = [South, OpenSea, East, Dalton, Keys, Harbour]
            .into_iter()
            .flat_map(|d| {
                d.route()
                    .iter()
                    .enumerate()
                    .map(move |(i, &p)| (d, i, distance(at, p)))
            })
            .filter(|&(_, _, m)| m < 500.)
            .min_by(|a, b| (a.0 != self).cmp(&(b.0 != self)).then(a.2.total_cmp(&b.2)));
        let mut path = match nearest {
            Some((d, i, _)) if d == self => self.route()[i..].to_vec(),
            Some((d, i, _)) => d.route()[..=i]
                .iter()
                .rev()
                .chain(self.route())
                .copied()
                .collect(),
            None => self.route().to_vec(),
        };
        path.dedup_by(|a, b| distance(*a, *b) < NEAR);
        path
    }
}

fn distance(a: Point, b: Point) -> f32 {
    (b[0] - a[0]).hypot(b[1] - a[1])
}
fn heading(a: Point, b: Point) -> f32 {
    (a[0] - b[0])
        .atan2(b[1] - a[1])
        .to_degrees()
        .rem_euclid(360.)
}

struct Leg {
    start: Point,
    end: Point,
    heading: f32,
    duration: Duration,
    pilot: bool,
}

fn clear(sample: Water) -> Result<(), Error> {
    match sample {
        Water::Land => Err(Error::NoWater),
        Water::Depth(m) if m.is_finite() => {
            if m >= 3. {
                Ok(())
            } else {
                Err(Error::ShallowWater)
            }
        }
        _ => Err(Error::UnknownDepth),
    }
}

impl Leg {
    // v7 sounds at 30 and 60 m. Cover the entire advance for long ticks,
    // including the actual landing, but never sound across a pilot jump.
    fn check(
        &self,
        from: Duration,
        to: Duration,
        water: &impl Fn(Point) -> Water,
    ) -> Result<(), Error> {
        if !self.pilot {
            let stride = Duration::from_secs_f64(30. / SPEED);
            let limit = self.duration.min(to.max(from + 2 * stride));
            let mut probe = from + stride;
            while probe < limit {
                clear(water(self.at(probe)))?;
                probe += stride;
            }
            if limit != to {
                clear(water(self.at(limit)))?;
            }
        }
        clear(water(self.at(to)))
    }

    fn at(&self, elapsed: Duration) -> Point {
        if elapsed == self.duration {
            return self.end;
        }
        if self.pilot {
            return if elapsed < JUMP { self.start } else { self.end };
        }
        let t = elapsed.as_secs_f64() / self.duration.as_secs_f64();
        std::array::from_fn(|i| {
            let start = f64::from(self.start[i]);
            (start + (f64::from(self.end[i]) - start) * t) as f32
        })
    }
}

pub(super) struct Course {
    goal: Goal,
    // Last is next. Pop completed legs without allocating or shifting.
    legs: Vec<Leg>,
    elapsed: Duration,
    eta: Duration,
}

pub(super) enum Navigation {
    Waiting,
    Sailing(Course),
    Arrived(Goal),
}
use Navigation::*;

impl Ship {
    pub fn status(&self) -> Status {
        match &self.navigation {
            Waiting if !self.has(Item::Ship) => Status::Unowned,
            Waiting => Status::Waiting,
            Arrived(goal) => Status::Arrived(*goal),
            Sailing(c) => {
                let leg = c.legs.last().unwrap();
                if leg.pilot {
                    Status::HarbourPilot {
                        inward: leg.end == BASIN,
                    }
                } else {
                    Status::UnderWay(c.goal)
                }
            }
        }
    }
    pub fn eta(&self) -> Duration {
        if let Sailing(c) = &self.navigation {
            c.eta
        } else {
            Duration::ZERO
        }
    }
    pub fn stop(&self) -> Option<Point> {
        if let Sailing(c) = &self.navigation {
            Some(c.legs.first()?.end)
        } else {
            None
        }
    }
    fn captain(&self) -> Result<(), Error> {
        if !self.has(Item::Ship) {
            return Err(Error::NotOwned);
        }
        if !matches!(self.passenger, Passenger::Deck | Passenger::Below) {
            return Err(Error::WrongMode);
        }
        if matches!(self.status(), Status::HarbourPilot { .. }) {
            return Err(Error::PilotBusy);
        }
        Ok(())
    }

    pub fn sail(
        &mut self,
        place: Destination,
        water: impl Fn(Point) -> Water,
    ) -> Result<(), Error> {
        self.captain()?;
        let goal = Goal::Fixed(place);
        if self.status() == Status::UnderWay(goal) {
            // v7 repeat selection skips travel. Never jump to an unsafe landing.
            let end = self.stop().unwrap();
            clear(water(end))?;
            self.pose.xy = end;
            self.navigation = Arrived(goal);
            return Ok(());
        }
        self.start(goal, place.plan(self.pose.xy), water)
    }

    pub fn waypoint(
        &mut self,
        mark: Option<Point>,
        water: impl Fn(Point) -> Water,
    ) -> Result<(), Error> {
        self.captain()?;
        let mark = mark.ok_or(Error::Waypoint("Set a waypoint on the map first."))?;
        let path = chart::plan(self.pose.xy, mark).map_err(Error::Waypoint)?;
        self.start(Goal::Waypoint, path, water)
    }

    fn start(
        &mut self,
        goal: Goal,
        path: Vec<Point>,
        water: impl Fn(Point) -> Water,
    ) -> Result<(), Error> {
        // Commit only after every leg passes. A rejected replacement must not
        // erase a valid voyage or change the current heading.
        clear(water(self.pose.xy))?;
        let mut legs = Vec::with_capacity(path.len());
        let mut start = self.pose.xy;
        let mut eta = Duration::ZERO;
        let custom = goal == Goal::Waypoint;
        for (i, &end) in path.iter().enumerate() {
            let meters = distance(start, end);
            // Never omit a short chart leg if doing so cuts a dry corner.
            let near = if custom { 18. } else { NEAR };
            if meters < near
                && (!custom
                    || path
                        .get(i + 1)
                        .is_none_or(|&next| chart::straight(start, next)))
            {
                clear(water(end))?;
                continue;
            }
            let pilot = !custom
                && i > 0
                && ((path[i - 1] == BANK && end == BASIN) || (path[i - 1] == BASIN && end == BANK));
            let (heading, duration) = if pilot {
                let yaw = if end == BASIN {
                    90.
                } else {
                    path.get(i + 1).map_or(0., |&next| heading(end, next))
                };
                (yaw, PILOT)
            } else {
                (
                    heading(start, end),
                    Duration::from_secs_f64(f64::from(meters) / SPEED),
                )
            };
            let leg = Leg {
                start,
                end,
                heading,
                duration,
                pilot,
            };
            leg.check(Duration::ZERO, duration, &water)?;
            legs.push(leg);
            eta += duration;
            start = end;
        }
        self.navigation = if legs.is_empty() {
            Arrived(goal)
        } else {
            legs.reverse();
            Sailing(Course {
                goal,
                legs,
                elapsed: Duration::ZERO,
                eta,
            })
        };
        Ok(())
    }

    /// Advance on the caller's clock. A long step can cross several legs.
    pub fn tick(&mut self, mut dt: Duration, water: impl Fn(Point) -> Water) -> Result<(), Error> {
        let Sailing(c) = &mut self.navigation else {
            return Ok(());
        };
        while !dt.is_zero() {
            let leg = c.legs.last().unwrap();
            let step = dt.min(leg.duration - c.elapsed);
            let elapsed = c.elapsed + step;
            if let Err(reason) = leg.check(c.elapsed, elapsed, &water) {
                self.navigation = Waiting;
                return Err(reason);
            }
            self.pose.xy = leg.at(elapsed);
            if !leg.pilot || elapsed >= JUMP {
                self.pose.heading = leg.heading;
            }
            c.elapsed = elapsed;
            c.eta -= step;
            dt -= step;
            if elapsed == leg.duration {
                c.legs.pop();
                c.elapsed = Duration::ZERO;
                if c.legs.is_empty() {
                    self.navigation = Arrived(c.goal);
                    break;
                }
            }
        }
        Ok(())
    }
}
