//! One short placement check at a time before a home pet is made (shoppetspace.rs). Pets
//! have contact off, so a world probe alone misses other pets: they are reserved by shape.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Point;
use crate::species::SPECIES;

/// The host's world queries. Read-only.
pub trait Probe {
    /// The player's interior is ready and `at` is inside it.
    fn inside(&self, at: Point) -> bool;
    /// The first hit of a LOS probe from `a` to `b`.
    fn ray(&self, a: Point, b: Point) -> Option<Point>;
    /// A shape test from `a` to `b` completed and hit nothing. Incomplete is not clear.
    fn clear(&self, a: Point, b: Point) -> bool;
    /// GET_MODEL_DIMENSIONS, `None` while the model is not streamed.
    fn dims(&self, model: u64) -> Option<(Point, Point)>;
}

/// A furnishing of the room.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Furnishing {
    pub at: Point,
    pub heading: f32,
    pub model: u64,
    /// Asked or being made, not yet placed.
    pub pending: bool,
}

/// A footprint: circles of `radius` along the animal's spine.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Body {
    pub radius: f32,
    pub half_length: f32,
    pub forward: f32,
    pub height: f32,
}

/// A home's staff, and the player.
pub const PERSON: Body = Body {
    radius: 0.35,
    half_length: 0.35,
    forward: 0.0,
    height: 1.9,
};

impl Body {
    pub fn for_pet(id: usize, bounds: Option<(Point, Point)>) -> Self {
        let (r, l, h): (f32, f32, f32) = match id {
            12..=15 => (0.42, 1.65, 0.65),
            16 => (0.33, 1.10, 0.40),
            44 => (0.42, 0.60, 1.40),
            45 => (0.35, 0.60, 1.40),
            _ => match SPECIES[id].slot {
                0 => (0.22, 0.25, 0.62),
                1 => (0.21, 0.36, 0.50),
                2 => (0.30, 0.60, 0.85),
                3 => (0.22, 0.48, 0.34),
                _ => (0.46, 1.10, 1.25),
            },
        };
        // The peacock stands with its train folded behind it.
        let peacock = id == 44;
        let (mut radius, mut front, mut rear, mut height) =
            (r, l, if peacock { 1.87 } else { l }, h);
        if let Some((lo, hi)) = bounds {
            if !peacock {
                radius = radius.max(lo[0].abs().max(hi[0].abs()) + 0.04);
            }
            front = front.max(hi[1] + 0.04).max(radius);
            rear = rear.max(-lo[1] + 0.04).max(radius);
            height = height.max(hi[2] - lo[2] + 0.05);
        }
        Self {
            radius,
            half_length: (front + rear) * 0.5,
            forward: (front - rear) * 0.5,
            height,
        }
    }

    fn centres(self, at: [f32; 4]) -> impl Iterator<Item = Point> {
        let (sin, cos) = at[3].to_radians().sin_cos();
        let span = (self.half_length - self.radius).max(0.0);
        let n = (span / self.radius).ceil().min(5.0) as i32;
        (-n..=n).map(move |i| {
            let d = self.forward + i as f32 * span / n.max(1) as f32;
            [at[0] - sin * d, at[1] + cos * d, at[2]]
        })
    }

    pub fn hits_prop(
        self,
        at: [f32; 4],
        prop: Point,
        heading: f32,
        (lo, hi): (Point, Point),
    ) -> bool {
        if prop[2] + hi[2] <= at[2] + 0.065 || prop[2] + lo[2] >= at[2] + self.height {
            return false; // underfoot rug, own perch or overhead fixture
        }
        let (s, c) = heading.to_radians().sin_cos();
        self.centres(at).any(|[x, y, _]| {
            let (dx, dy) = (x - prop[0], y - prop[1]);
            let (u, v) = (c * dx + s * dy, c * dy - s * dx);
            (u - u.clamp(lo[0], hi[0])).hypot(v - v.clamp(lo[1], hi[1])) < self.radius
        })
    }

    pub fn overlaps(self, at: [f32; 4], other: Body, there: [f32; 4]) -> bool {
        at[2] < there[2] + other.height
            && there[2] < at[2] + self.height
            && self.centres(at).any(|a| {
                other
                    .centres(there)
                    .any(|b| (a[0] - b[0]).hypot(a[1] - b[1]) < self.radius + other.radius + 0.06)
            })
    }
}

/// The `index`th candidate about a spot: itself, then rings of eight 0.65 m apart.
pub fn offset(mut at: [f32; 4], index: u8) -> [f32; 4] {
    if index > 0 {
        let ring = (index - 1) / 8;
        let radius = 0.65 * f32::from(1 + ring);
        let angle = (45.0 * f32::from((index - 1) % 8) + 22.5 * f32::from(ring % 2)).to_radians();
        at[0] += radius * angle.cos();
        at[1] += radius * angle.sin();
    }
    at
}

#[derive(Default, Clone, Copy)]
struct Attempt {
    key: Option<(u32, usize)>,
    index: u8,
    due: u64,
}

/// The candidate budget across all missing pets: never a grid of rays in one tick.
#[derive(Default)]
pub struct Search {
    slots: [Attempt; 5],
    next: u64,
}

impl Search {
    pub fn candidate(&mut self, home: u32, slot: usize, id: usize, now: u64) -> Option<u8> {
        if now < self.next {
            return None;
        }
        let state = self.slots.get_mut(slot)?;
        if state.key != Some((home, id)) {
            *state = Attempt {
                key: Some((home, id)),
                ..Attempt::default()
            };
        }
        if now < state.due {
            return None;
        }
        self.next = now + 40;
        let index = state.index;
        state.index += 1;
        // A perched bird always needs its own table.
        if slot == 0 || state.index == 25 {
            state.index = 0;
            state.due = now + 2500;
        } else {
            state.due = now + 110;
        }
        Some(index)
    }

    pub fn placed(&mut self, slot: usize) {
        if let Some(s) = self.slots.get_mut(slot) {
            *s = Attempt::default();
        }
    }
}

pub fn same_floor(z: f32, floor: f32) -> bool {
    (z - floor).abs() <= 0.16
}

/// Where species `id` may stand for candidate `index` of a spot, or `None`. `original` is the
/// spot (the stand's top for a perched bird), `me` the player, `others` the staff and pets
/// already there or on their way.
pub fn check(
    probe: &dyn Probe,
    id: usize,
    original: [f32; 4],
    index: u8,
    me: Point,
    others: &[(Body, [f32; 4])],
    furnishings: &[Furnishing],
) -> Option<[f32; 4]> {
    let mut at = offset(original, index);
    if !at.iter().all(|v| v.is_finite()) {
        return None;
    }
    let perch = SPECIES[id].slot == 0;
    if !probe.inside([at[0], at[1], at[2] + 0.45]) {
        return None;
    }
    let eye = |p: [f32; 4]| [p[0], p[1], p[2] + 0.55];
    if index != 0 && probe.ray(eye(original), eye(at)).is_some() {
        return None;
    }
    let shape = |id: usize| {
        Body::for_pet(
            id,
            probe.dims(pandamart_vehicles::model_key(SPECIES[id].model)),
        )
    };
    let body = shape(id);
    let foot = |x, y| {
        probe
            .ray([x, y, original[2] + 0.40], [x, y, original[2] - 0.35])
            .map(|hit| hit[2])
            .filter(|&z| same_floor(original[2], z))
    };
    // The stand's top is the bird's support. Other feet need a real floor.
    if !perch {
        at[2] = foot(at[0], at[1])? + 0.03;
    }
    if body.overlaps(at, PERSON, [me[0], me[1], me[2] - 1.0, 0.0]) {
        return None;
    }
    if others.iter().any(|&(b, there)| body.overlaps(at, b, there)) {
        return None;
    }
    for f in furnishings {
        if f.pending {
            if (at[0] - f.at[0]).hypot(at[1] - f.at[1])
                < 3.0 + body.half_length + body.forward.abs()
            {
                return None;
            }
            continue;
        }
        if let Some(bounds) = probe.dims(f.model) {
            if body.hits_prop(at, f.at, f.heading, bounds) {
                return None;
            }
        } else if (at[0] - f.at[0]).hypot(at[1] - f.at[1]) < body.radius + 0.4
            && (f.at[2] - at[2]).abs() < body.height
        {
            return None;
        }
    }
    let r = body.radius;
    for [x, y, z] in body.centres(at) {
        if !perch {
            foot(x, y)?;
        }
        if !probe.clear([x, y, z + 0.08], [x, y, z + body.height]) {
            return None;
        }
        for level in [0.14, body.height * 0.72] {
            let h = z + level;
            if !probe.clear([x - r, y, h], [x + r, y, h])
                || !probe.clear([x, y - r, h], [x, y + r, h])
            {
                return None;
            }
        }
    }
    if matches!(id, 16..=18) {
        at[2] += 0.12;
    }
    Some(at)
}
