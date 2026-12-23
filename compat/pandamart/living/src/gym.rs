//! The pinned weight: the game pin answered with the mod's own piece (shoprooms.rs `Gym`,
//! which shopgymmotion.rs builds on), then the movable weight following the player's hands
//! (shopgymmotion.rs). The game's own exercise controls the player, timing and cancelling.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Entity, Intent, Point};
use pandamart_homes::dist;
use pandamart_vehicles::model_key;

/// The mod's pieces a pin may be answered with: 25 lb bell, 35 lb bell, treadmill, bench.
pub const PIECES: [&str; 4] = [
    "prop_am_weight_bell_01b",
    "prop_am_weight_bell_01d",
    "prop_am_gym_treadmill_01a",
    "prop_am_weight_bench_01a",
];
/// The bench's separate bar. It is never pinned.
pub const BAR: &str = "prop_am_barbell_benchpress_castiron_01a";
/// Height of the bar's shaft above the prop origin.
pub const SHAFT_HEIGHT: f32 = 0.135;

fn key(i: usize) -> u64 {
    model_key(PIECES[i])
}

pub fn is_piece(model: u64) -> bool {
    (0..4).any(|i| model == key(i))
}

/// Whether the piece has a weight that moves (not the treadmill).
pub fn is_lift(model: u64) -> bool {
    [0, 1, 3].iter().any(|&i| model == key(i))
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Piece {
    pub model: u64,
    pub at: Point,
    pub entity: Entity,
}

/// A made prop of the room, as the host lists it.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Made {
    pub piece: Piece,
    pub room: u32,
}

/// The prop whose pose follows the hands for a pinned `piece`: the bell itself, or the bar
/// resting over a bench in the same room.
pub fn weight(piece: Piece, props: &[Made]) -> Option<&Made> {
    let anchor = props
        .iter()
        .find(|p| p.piece.entity == piece.entity && p.piece.model == piece.model)?;
    if piece.model != key(3) {
        return is_lift(piece.model).then_some(anchor);
    }
    let bar = model_key(BAR);
    let a = anchor.piece.at;
    props.iter().find(|p| {
        p.room == anchor.room
            && p.piece.model == bar
            && (p.piece.at[2] - a[2] - 0.86).abs() < 0.15
            && (p.piece.at[0] - a[0]).hypot(p.piece.at[1] - a[1]) < 0.85
    })
}

/// Which line keeps him from leaving while a set is on.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum SetLive {
    /// "Get off the treadmill first (hold B)."
    Treadmill,
    /// "Get up first (hold B)."
    Bench,
    /// "Put the weight down first (hold B)."
    Weight,
}

struct Pin {
    id: u32,
    piece: Piece,
    offered: bool,
    expires: u64,
}

/// The pin handoff. The host forwards the three pin natives to `request`, `offer`, `take`.
pub struct Gym {
    player: Entity,
    made: Vec<Piece>,
    pending: Vec<Pin>,
    active: Option<Piece>,
    started: u64,
    saw_lift: bool,
}

impl Default for Gym {
    fn default() -> Self {
        Self {
            player: [0; 2],
            made: Vec::with_capacity(32),
            pending: Vec::with_capacity(32),
            active: None,
            started: 0,
            saw_lift: false,
        }
    }
}

impl Gym {
    pub fn active(&self) -> Option<Piece> {
        self.active
    }

    pub fn set_live(&self) -> Option<SetLive> {
        let used = self.active?;
        Some(if used.model == key(2) {
            SetLive::Treadmill
        } else if used.model == key(3) {
            SetLive::Bench
        } else {
            SetLive::Weight
        })
    }

    /// The game's prompt control kind: 3 is the lift, 1 the normal prompt after it.
    pub fn controls(&mut self, kind: u64) {
        let Some(piece) = self.active else { return };
        if self.saw_lift && kind == 1 {
            self.active = None;
        } else if kind == 3 && is_lift(piece.model) {
            self.saw_lift = true;
        }
    }

    /// The made pieces now (the host lists only live, non-preview gym props, and none while
    /// the player is dead or dying).
    pub fn refresh(&mut self, player: Entity, at: Point, made: &[Piece], now: u64) {
        if player != self.player {
            self.pending.clear();
            self.active = None;
        }
        self.player = player;
        self.pending
            .retain(|p| now < p.expires && made.contains(&p.piece));
        self.active = self.active.filter(|p| {
            made.contains(p)
                && (at[0] - p.at[0]).hypot(at[1] - p.at[1]) < 2.5
                && (at[2] - p.at[2]).abs() < 3.0
        });
        self.made.clear();
        self.made
            .extend(made.iter().copied().filter(|p| is_piece(p.model)));
    }

    /// PIN_CLOSEST_MAP_ENTITY of `model` near `at` answered `id`.
    pub fn request(&mut self, id: u32, model: u64, at: Point, now: u64) {
        // The game reuses small ids, also for unrelated props.
        self.pending.retain(|p| p.id != id && now < p.expires);
        if id == u32::MAX {
            return;
        }
        if let Some(&piece) = self
            .made
            .iter()
            .filter(|p| p.model == model && dist(p.at, at) < 3.0)
            .min_by(|a, b| dist(a.at, at).total_cmp(&dist(b.at, at)))
        {
            if self.pending.len() >= 32 {
                self.pending.remove(0);
            }
            self.pending.push(Pin {
                id,
                piece,
                offered: false,
                expires: now + 5000,
            });
        }
    }

    /// IS_MAP_ENTITY_PINNED(id) with the game's answer; true: the host answers pinned.
    pub fn offer(&mut self, id: u32, native: bool, now: u64) -> bool {
        self.pending
            .retain(|p| now < p.expires && !(p.id == id && native));
        let Some(p) = self.pending.iter_mut().find(|p| p.id == id) else {
            return false;
        };
        p.offered = true;
        true
    }

    /// _GET_PINNED_MAP_ENTITY(id) with the game's answer; `Some`: the handle to answer.
    pub fn take(&mut self, id: u32, native: Entity, now: u64) -> Option<Entity> {
        let i = self.pending.iter().position(|p| p.id == id)?;
        let p = self.pending.swap_remove(i);
        if native != [0; 2] || !p.offered || now >= p.expires {
            return None;
        }
        self.saw_lift = false;
        self.started = now;
        self.active = Some(p.piece);
        Some(p.piece.entity)
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pose {
    pub at: Point,
    pub radians: Point,
}

/// The weight's pose for the two hands, or `None` while they are not a grip.
pub fn pose(rest: Pose, handle_height: f32, hands: [Point; 2], held: bool) -> Option<Pose> {
    let [a, b] = hands;
    let span = dist(a, b);
    let bar = handle_height == 0.0;
    // Both hand bones point to the bar's centre during the bench exercise.
    let valid = if bar { 0.0..=0.08 } else { 0.025..=0.50 };
    if !valid.contains(&span) || (a[2] - b[2]).abs() > 0.28 {
        return None;
    }
    let mut grip: Point = std::array::from_fn(|i| (a[i] + b[i]) * 0.5);
    let [x, y, z] = rest.at;
    let reach = dist(grip, [x, y, z + handle_height]);
    let limit = match (bar, held) {
        (true, false) if (z - 0.46..=z + 0.42).contains(&grip[2]) => 0.80,
        (true, false) => return None,
        (true, true) => 1.1,
        (false, false) => 0.32,
        (false, true) => 2.2,
    };
    if !reach.is_finite() || reach > limit {
        return None;
    }
    if bar {
        grip[2] -= SHAFT_HEIGHT;
        return Some(Pose {
            at: grip,
            radians: rest.radians,
        });
    }
    // A symmetric handle looks the same after a half turn: yaw nearest to rest.
    let yaw = rest.radians[2];
    let turn = (b[1] - a[1]).atan2(b[0] - a[0]) - yaw;
    let yaw = yaw + (turn * 2.0).sin().atan2((turn * 2.0).cos()) * 0.5;
    let (s, c) = yaw.sin_cos();
    let forward = (grip[1] - y) * c - (grip[0] - x) * s;
    let pitch =
        (forward * 1.5).clamp(-1.2, 1.2) * ((grip[2] - z - handle_height) * 2.0).clamp(0.0, 1.0);
    let offset = handle_height * pitch.sin();
    grip[0] -= s * offset;
    grip[1] += c * offset;
    grip[2] = (grip[2] - handle_height * pitch.cos()).max(z);
    Some(Pose {
        at: grip,
        radians: [pitch, 0.0, yaw],
    })
}

/// The host's readings for the weight this frame.
#[derive(Clone, Copy, Debug)]
pub struct Sight {
    /// The weight prop still exists with its model.
    pub exists: bool,
    pub attached: bool,
    pub player_exists: bool,
    /// The weight's position, rotation in degrees and whether its collision is on.
    pub at: Point,
    pub degrees: Point,
    pub collision: bool,
    /// World places of the two hand bones; `None` when no valid pair of bones resolves.
    /// v7's rule (shopgymmotion.rs `HANDS`): the `ph_l_hand`/`ph_r_hand` pair (joaat) first,
    /// else `skel_l_hand`/`skel_r_hand`; a pair counts when both bone indices are above 0
    /// and differ; the pair chosen at the start of the lift is kept for the whole lift.
    pub hands: Option<[Point; 2]>,
}

struct Lift {
    piece: Piece,
    started: u64,
    player: Entity,
    weight: Piece,
    rest: Pose,
    collision: bool,
    /// Collision asked off; verified on the next frame.
    releasing: bool,
    last_grip: Option<u64>,
    bar_contact: Option<u64>,
}

/// The moving weight. At most one attempt per pin handoff.
#[derive(Default)]
pub struct Motion {
    lift: Option<Lift>,
    tried: Option<(Entity, u64, Entity)>,
}

impl Motion {
    /// A load. v7 resets the Gym alone (the host does the same) and its next frame, seeing
    /// the set gone, puts a held weight back if it still exists: pass the weight's reading.
    /// A deleted or attached weight is left alone, as at the end of a set. The handoff already
    /// attempted is not attempted again.
    pub fn reset(&mut self, sight: &Sight, out: &mut Vec<Intent>) {
        if let Some(lift) = self.lift.take() {
            lift.restore(sight, out);
        }
    }
}

impl Lift {
    fn restore(&self, sight: &Sight, out: &mut Vec<Intent>) {
        if self.last_grip.is_none() && !self.releasing {
            return;
        }
        // A deleted prop, or an attached one, belongs to the game now.
        if !sight.exists {
            return;
        }
        let entity = self.weight.entity;
        if !sight.attached && self.last_grip.is_some() {
            out.push(Intent::PutWeight {
                entity,
                at: self.rest.at,
                radians: self.rest.radians,
            });
        }
        if self.collision {
            out.push(Intent::Collision { entity, on: true });
        }
    }

    fn update(&mut self, now: u64, s: &Sight, out: &mut Vec<Intent>) -> bool {
        if !s.exists || s.attached || !s.player_exists {
            return false;
        }
        let height = if self.weight.model == model_key(BAR) {
            0.0
        } else if self.weight.model == key(0) {
            0.24
        } else {
            0.27
        };
        // Unreadable bones are a missing frame, not the end of the set.
        let target = s
            .hands
            .and_then(|hands| pose(self.rest, height, hands, self.last_grip.is_some()));
        let checking = height == 0.0 && now.saturating_sub(self.started) < 120_000;
        // Collision was asked off and no grip followed: give it back at once.
        if target.is_none() && self.releasing && self.last_grip.is_none() {
            self.restore(s, out);
            self.releasing = false;
        }
        if self.last_grip.is_none() && checking {
            // He brushes the bar lying down: only a sustained grip moves it.
            if target.is_none() {
                self.bar_contact = None;
                return true;
            }
            if now.saturating_sub(*self.bar_contact.get_or_insert(now)) < 180 {
                return true;
            }
        }
        let Some(target) = target else {
            if checking {
                if self.last_grip.is_some_and(|t| now.saturating_sub(t) >= 400) {
                    self.restore(s, out);
                    self.last_grip = None;
                    self.releasing = false;
                    self.bar_contact = None;
                }
                return true;
            }
            return match self.last_grip {
                Some(t) => now.saturating_sub(t) < 400,
                None => now.saturating_sub(self.started) < 12_000,
            };
        };
        let entity = self.weight.entity;
        if self.last_grip.is_none() {
            // Yield if the title already picked the weight up.
            if dist(s.at, self.rest.at) > 0.08 {
                return false;
            }
            if self.collision {
                if !self.releasing {
                    self.releasing = true;
                    out.push(Intent::Collision { entity, on: false });
                    return true;
                }
                if s.collision {
                    return false;
                }
            }
        }
        self.last_grip = Some(now);
        out.push(Intent::PutWeight {
            entity,
            at: target.at,
            radians: target.radians,
        });
        true
    }
}

impl Motion {
    /// The weight the host should read for this frame, if a set is on or must be undone.
    pub fn wants(&self, gym: &Gym, props: &[Made]) -> Option<Piece> {
        if let Some(l) = &self.lift {
            return Some(l.weight);
        }
        let piece = gym.active.filter(|p| is_lift(p.model))?;
        (self.tried != Some((piece.entity, gym.started, gym.player)))
            .then(|| weight(piece, props).map(|m| m.piece))
            .flatten()
    }

    /// One frame. `sight` is the reading of [`Motion::wants`].
    pub fn frame(
        &mut self,
        now: u64,
        gym: &Gym,
        props: &[Made],
        sight: &Sight,
        out: &mut Vec<Intent>,
    ) {
        let active = gym.active.filter(|p| is_lift(p.model));
        if let Some(l) = &self.lift
            && (Some(l.piece) != active || l.player != gym.player || l.started != gym.started)
        {
            l.restore(sight, out);
            self.lift = None;
            // The sight was the old weight's: begin the next one on the next frame.
            return;
        }
        let Some(piece) = active else { return };
        if self.lift.is_none() {
            let stamp = (piece.entity, gym.started, gym.player);
            if self.tried == Some(stamp) {
                return;
            }
            self.tried = Some(stamp);
            let Some(w) = weight(piece, props).map(|m| m.piece) else {
                return;
            };
            if !sight.exists
                || !sight.player_exists
                || sight.hands.is_none()
                || dist(sight.at, w.at) > 0.45
                || !sight.at.iter().chain(&sight.degrees).all(|v| v.is_finite())
            {
                return;
            }
            self.lift = Some(Lift {
                piece,
                started: gym.started,
                player: gym.player,
                weight: w,
                rest: Pose {
                    at: sight.at,
                    radians: sight.degrees.map(f32::to_radians),
                },
                collision: sight.collision,
                releasing: false,
                last_grip: None,
                bar_contact: None,
            });
        }
        if let Some(l) = &mut self.lift
            && !l.update(now, sight, out)
        {
            l.restore(sight, out);
            self.lift = None;
        }
    }
}
