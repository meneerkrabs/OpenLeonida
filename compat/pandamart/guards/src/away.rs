//! shopguards.rs `off_place`, `aboard_yacht`, `away_now` and the 6 s streaming settle.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Entity, Point, dist};

/// Where the guards wait while the player is somewhere they do not follow.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Place {
    Home,
    Yacht,
    CruiseShip,
    BusinessRoom,
}

/// Why they keep off duty.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Mission {
    Cutscene,
    Companion,
    Objective,
}

/// His yacht's hull as the host read it.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Hull {
    pub at: Point,
    /// Radians.
    pub heading: f32,
    /// The model's box, if it could be read.
    pub dims: Option<(Point, Point)>,
}

/// Whether he stands on his yacht: inside its box (1 m of margin) and a metre or more
/// above its origin.
pub fn aboard_yacht(h: Hull, pos: Point) -> bool {
    let flat = dist([h.at[0], h.at[1], 0.0], [pos[0], pos[1], 0.0]);
    if pos[2] < h.at[2] + 1.0 || flat > 60.0 {
        return false;
    }
    let Some((lo, hi)) = h.dims else {
        return flat < 20.0;
    };
    let (s, c) = h.heading.sin_cos();
    let (dx, dy) = (pos[0] - h.at[0], pos[1] - h.at[1]);
    let (lx, ly) = (dx * c + dy * s, -dx * s + dy * c);
    lx > lo[0] - 1.0
        && lx < hi[0] + 1.0
        && ly > lo[1] - 1.0
        && ly < hi[1] + 1.0
        && pos[2] < h.at[2] + hi[2] + 3.0
}

/// The host's readings of the places guards stay out of.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Places {
    /// Inside or entering a mod home; `Some(true)` when it is a business.
    pub home: Option<bool>,
    pub yacht: Option<Hull>,
    /// Aboard or below on the cruise ship.
    pub cruise_ship: bool,
    /// Within a business room's radius and in an interior.
    pub business_room: bool,
}

impl Places {
    /// v7's order: the door, the yacht, the ship, the room.
    pub fn off(&self, pos: Point) -> Option<Place> {
        if let Some(business) = self.home {
            Some(if business {
                Place::BusinessRoom
            } else {
                Place::Home
            })
        } else if self.yacht.is_some_and(|h| aboard_yacht(h, pos)) {
            Some(Place::Yacht)
        } else if self.cruise_ship {
            Some(Place::CruiseShip)
        } else {
            self.business_room.then_some(Place::BusinessRoom)
        }
    }
}

/// The mission latch: a mission's signs show only now and then.
#[derive(Clone, Copy, Debug)]
pub struct Watch {
    until: u64,
    why: Mission,
}

impl Default for Watch {
    fn default() -> Self {
        Self {
            until: 0,
            why: Mission::Cutscene,
        }
    }
}

impl Watch {
    /// Cutscene 15 s, a companion in his group 30 s, the title's own objective 90 s.
    pub fn read(
        &mut self,
        now: u64,
        cutscene: bool,
        companion: Option<Entity>,
        objective: bool,
    ) -> Option<Mission> {
        if cutscene {
            (self.until, self.why) = (now + 15_000, Mission::Cutscene);
        }
        if companion.is_some() {
            (self.until, self.why) = (now + 30_000, Mission::Companion);
        }
        if objective {
            (self.until, self.why) = (now + 90_000, Mission::Objective);
        }
        (now < self.until).then_some(self.why)
    }
}

/// A jump of more than 50 m between two steps: 6 s to stream in before anyone is made.
#[derive(Clone, Copy, Debug, Default)]
pub struct Settle {
    last: Point,
    until: u64,
}

impl Settle {
    pub fn read(&mut self, now: u64, pos: Point) -> bool {
        if dist(self.last, pos) > 50.0 {
            self.until = now + 6_000;
        }
        self.last = pos;
        now >= self.until
    }
}
