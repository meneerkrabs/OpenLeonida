//! The island's roving security (shopislandsecurity.rs): one local employee per outdoor
//! circuit, three circuits on bare sand west of the gym, east of the villa and south of the
//! stairs. They stay on the island and never occupy a slot in the player's travelling
//! security detail (slice 11). A blocked guard turns back along the same clear leg; a
//! shortcut between non-adjacent corners would take him off the surveyed route. A cancelled
//! request still owns its pin until the task completes, even if the player leaves or changes
//! saves.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::deed::SITE;
use crate::{Entity, Intent, PedMaker, Peds, Point, RESERVE_FOR_GAME, dist, model_key};

pub type Circuit = [Point; 4];
pub const COUNT: usize = PATHS.len();
/// The private contractor tier of shopguards.rs `TIERS` (index 2).
pub const CONTRACTOR: usize = 2;
pub const CONTRACTOR_MODELS: [&str; 3] = [
    "s_m_x_aa_privatesecurityhighend_00",
    "s_m_x_di_privatesecurity_00",
    "s_m_x_aa_privatesecurityhigh_00",
];
// West of the gym, east of the villa, then across the open sand south of
// the stairs. All the legs are over natural ground, including on a bare deed.
pub const PATHS: [[[f32; 2]; 4]; 3] = [
    [
        [-7660.0, -5621.0],
        [-7661.0, -5598.0],
        [-7672.0, -5601.0],
        [-7670.0, -5625.0],
    ],
    [
        [-7612.0, -5616.0],
        [-7595.0, -5621.0],
        [-7593.0, -5600.0],
        [-7610.0, -5595.0],
    ],
    // The taller canopy south of the stairs can still return collision
    // after the trees disappear. All four corners hit bare sand in the survey.
    [
        [-7644.0, -5625.0],
        [-7638.0, -5631.0],
        [-7624.0, -5633.0],
        [-7630.0, -5621.0],
    ],
];
/// The patrol is kept while he is this near the island's middle (120 m in, 155 m once active).
pub const NEAR: f32 = 120.0;
pub const KEEP: f32 = 155.0;
/// Ground under a corner must be in this band (metres above sea level).
pub const LOW: f32 = 0.55;
pub const HIGH: f32 = 3.75;
/// Walk pace 1 m/s; a leg is retried when no progress for this long.
pub const RETRY_MS: u64 = 5_000;
const CHECK_MS: u64 = 350;
const IDLE_MS: u64 = 1_000;

/// Whether one more guard may be asked for: the table leaves the game's reserve and room for
/// a queued porter with his bag; creation tasks that already started count as used.
pub fn room_for_guard(table: Option<(i32, u32)>, waiting: usize) -> bool {
    table.is_some_and(|(used, capacity)| {
        used >= 0
            && (capacity as usize).saturating_sub(used as usize + RESERVE_FOR_GAME as usize + 2)
                > waiting
    })
}

/// The circuit's corners at their surveyed ground; `None` while streaming leaves any corner
/// unfound or outside the band (the taller canopy's slot starts below the tree crowns).
pub fn circuit(slot: usize, ground: &dyn Fn(Point) -> Option<f32>) -> Option<Circuit> {
    let mut route = [[0.0; 3]; 4];
    for (point, [x, y]) in route.iter_mut().zip(PATHS[slot]) {
        // Wait for streaming instead of guessing the height at either end.
        let ceiling = if slot == 2 { 3.6 } else { 8.0 };
        let z = ground([x, y, ceiling])?;
        if !(LOW..=HIGH).contains(&z) {
            return None;
        }
        *point = [x, y, z];
    }
    Some(route)
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Guard {
    pub ped: Entity,
    pub model: u64,
    pub route: Circuit,
    pub target: usize,
    pub reverse: bool,
    best: f32,
    pub retry: u64,
    /// The thread that set the guard up (it alone may delete it).
    pub thread: u32,
    /// Where he was put, until he has walked 5 m from it.
    pub start: Option<Point>,
}

impl Guard {
    fn valid(&self, me: Entity, peds: &Peds<'_>) -> bool {
        let h = self.ped;
        h != [0; 2]
            && h != me
            && (peds.exists)(h)
            && (peds.model_of)(h) == Some(self.model)
            && !(peds.is_player)(h)
    }

    /// Where to walk next, if anywhere: the next corner once this one is reached (1.2 m)
    /// or the retry time passed without getting closer. Blocked: turn back along the same
    /// leg, then continue from the corner he came from.
    pub fn destination(&mut self, [x, y, _]: Point, now: u64) -> Option<Point> {
        let [tx, ty, _] = self.route[self.target];
        let d = (tx - x).hypot(ty - y);
        if d < 1.2 || now >= self.retry {
            if self.retry != 0 && d >= 1.2 {
                self.reverse = !self.reverse;
            }
            self.target = (self.target + if self.reverse { 3 } else { 1 }) % 4;
            self.best = f32::INFINITY;
            self.retry = now + RETRY_MS;
            return Some(self.route[self.target]);
        }
        if d + 0.5 < self.best {
            self.best = d;
            self.retry = now + RETRY_MS;
        }
        None
    }

    fn patrol(&mut self, thread: u32, now: u64, peds: &Peds<'_>, out: &mut Vec<Intent>) {
        let ped = self.ped;
        if self.thread != thread || self.retry == 0 {
            out.push(Intent::MissionEntity(ped));
            out.push(Intent::BlockEvents(ped));
            out.push(Intent::KeepTask(ped));
            out.push(Intent::Relation(ped, CONTRACTOR));
            self.thread = thread;
        }
        let at = (peds.coords)(ped);
        if let Some([x, y, _]) = self.start
            && (x - at[0]).hypot(y - at[1]) >= 5.0
        {
            self.start = None;
        }
        if let Some(to) = self.destination(at, now) {
            out.push(Intent::Walk(ped, to));
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Request {
    pub task: u64,
    pub since: u64,
    pub slot: usize,
    pub guard: Guard,
    pub cancelled: bool,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Team {
    pub members: [Option<Guard>; COUNT],
    pub pending: Option<Request>,
    generation: u64,
    next: u64,
    cursor: usize,
}

/// The host's readings for one maker tick.
#[derive(Clone, Copy)]
pub struct GuardSight<'a> {
    pub now: u64,
    pub me: Entity,
    pub pos: Point,
    /// The save is restored and roving security is bought.
    pub ready: bool,
    pub security: bool,
    pub generation: u64,
    pub peds: Peds<'a>,
}

impl Team {
    pub fn is_guard(&self, ped: Entity) -> bool {
        ped != [0; 2] && self.members.iter().flatten().any(|m| m.ped == ped)
    }

    fn ask(
        &mut self,
        s: &GuardSight<'_>,
        maker: &mut dyn PedMaker,
        table: Option<(i32, u32)>,
        waiting: usize,
    ) -> Option<Request> {
        maker.maker()?;
        // Rotate the first choice so a missing patch of terrain doesn't
        // hold up the other three posts.
        let slot = (0..PATHS.len())
            .map(|i| (self.cursor + i) % PATHS.len())
            .find(|&i| self.members[i].is_none())?;
        self.cursor = (slot + 1) % PATHS.len();
        let route = circuit(slot, s.peds.ground)?;
        let target = route.iter().position(|&p| dist(s.pos, p) > 6.0)?;
        let [x, y, z] = route[target];
        let [tx, ty, _] = route[(target + 1) % 4];
        let heading = (x - tx).atan2(ty - y).to_degrees().rem_euclid(360.0);
        let model = CONTRACTOR_MODELS
            .iter()
            .map(|name| model_key(name))
            .find(|&m| maker.ped_model(m))?;
        if !room_for_guard(table, waiting) {
            return None;
        }
        let thread = maker.maker()?;
        let task = maker.ask(model, [x, y, z, heading])?;
        Some(Request {
            task,
            since: s.now,
            slot,
            guard: Guard {
                ped: [0; 2],
                model,
                route,
                target,
                reverse: false,
                best: f32::INFINITY,
                retry: 0,
                thread,
                start: Some(route[target]),
            },
            cancelled: false,
        })
    }

    fn remove(ped: Entity, out: &mut Vec<Intent>) {
        out.push(Intent::MissionEntity(ped));
        out.push(Intent::DeletePed(ped));
    }

    /// Run on the room maker thread. `table` and `waiting` are the host's readings of the
    /// script table and the props still asked for (shoprooms.rs `script_pool`).
    pub fn tick(
        &mut self,
        s: &GuardSight<'_>,
        maker: &mut dyn PedMaker,
        table: Option<(i32, u32)>,
        waiting: usize,
        out: &mut Vec<Intent>,
    ) {
        // v7 does nothing without a room maker; a new maker thread sets the guards up again.
        let Some(thread) = maker.maker() else {
            return;
        };
        if s.now < self.next {
            return;
        }
        let generation = s.generation;
        let active = self.members.iter().any(Option::is_some) || self.pending.is_some();
        let near = if active { KEEP } else { NEAR };
        let wanted = dist(s.pos, SITE) < near && s.ready && s.security;
        let reset = !wanted || self.generation != generation;
        self.generation = generation;
        self.next = s.now + if active || wanted { CHECK_MS } else { IDLE_MS };
        if let Some(mut r) = self.pending.take() {
            r.cancelled |= reset;
            if let Some((ped, status)) = maker.poll(r.task, r.since, s.now) {
                r.guard.ped = ped;
                if matches!(status, 5..=7) && r.guard.valid(s.me, &s.peds) {
                    if r.cancelled || status != 5 {
                        Self::remove(r.guard.ped, out);
                    } else {
                        self.members[r.slot] = Some(r.guard);
                    }
                }
            } else {
                self.pending = Some(r);
            }
        }
        for member in self.members.iter_mut() {
            let Some(mut g) = member.take() else {
                continue;
            };
            if !g.valid(s.me, &s.peds) {
                continue;
            }
            if reset || (s.peds.dead)(g.ped) {
                Self::remove(g.ped, out);
                continue;
            }
            g.patrol(thread, s.now, &s.peds, out);
            *member = Some(g);
        }
        if wanted && self.pending.is_none() && self.members.iter().any(Option::is_none) {
            self.pending = self.ask(s, maker, table, waiting);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::couriers::SAFE;
    use crate::scenery::{DOCK, PAD};

    #[test]
    fn all_three_posts_fit_with_a_courier_and_duffel() {
        assert_eq!(PATHS.len(), 3);
        assert!(room_for_guard(Some((274, 400)), 0));
        assert!(room_for_guard(Some((276, 400)), 1));
        assert!(!room_for_guard(Some((276, 400)), 2));
        assert!(!room_for_guard(Some((278, 400)), 0));
        assert!(!room_for_guard(Some((-1, 400)), 0));
        assert!(!room_for_guard(Some((0, 0)), 0));
        assert!(!room_for_guard(None, 0));
        assert_eq!(CONTRACTOR_MODELS.len(), 3);
        assert_eq!(CONTRACTOR, 2);
    }

    #[test]
    fn circuits_leave_the_buildings_and_access_paths_clear() {
        for route in PATHS {
            for (i, [x, y]) in route.into_iter().enumerate() {
                let [tx, ty] = route[(i + 1) % 4];
                assert!((8.0..26.0).contains(&(tx - x).hypot(ty - y)));
                for step in 0..=100 {
                    let t = step as f32 / 100.0;
                    let x = x + t * (tx - x);
                    let y = y + t * (ty - y);
                    assert!((x + 7632.7).abs() > 18.0 || (y + 5602.2).abs() > 11.0); // villa
                    assert!((x + 7632.8).abs() > 3.0 || y < -5620.0); // porter
                    assert!((x + 7652.0).abs() > 7.0 || (y + 5608.5).abs() > 5.5); // gym
                    for [px, py, _] in [PAD, DOCK, crate::deed::LANDING] {
                        assert!((x - px).hypot(y - py) > 15.0);
                    }
                    assert!((x - SAFE[0]).hypot(y - SAFE[1]) > 15.0);
                }
            }
        }
    }

    #[test]
    fn blocked_guard_retraces_the_same_leg_then_continues() {
        let route = PATHS[0].map(|[x, y]| [x, y, 2.0]);
        let mut guard = Guard {
            ped: [0; 2],
            model: 0,
            route,
            target: 0,
            reverse: false,
            best: f32::INFINITY,
            retry: 0,
            thread: 0,
            start: None,
        };
        assert_eq!(guard.destination(route[0], 100), Some(route[1]));
        let blocked = [route[0][0], route[0][1] + 6.0, 3.0];
        assert_eq!(guard.destination(blocked, 3000), None);
        assert_eq!(guard.destination(blocked, 7999), None);
        assert_eq!(guard.destination(blocked, 8000), Some(route[0]));
        assert_eq!(guard.destination(route[0], 14_000), Some(route[3]));
    }

    #[test]
    fn circuits_need_every_corner_on_low_ground() {
        let flat = |_: Point| Some(3.2);
        for (slot, path) in PATHS.into_iter().enumerate() {
            let c = circuit(slot, &flat).unwrap();
            for (p, [x, y]) in c.iter().zip(path) {
                assert_eq!((p[0], p[1]), (x, y));
                assert_eq!(p[2], 3.2);
            }
        }
        assert!(circuit(0, &|_| None).is_none());
        assert!(
            circuit(1, &|p| if p[..2] == PATHS[1][2] {
                Some(0.5)
            } else {
                Some(3.0)
            })
            .is_none()
        );
        assert!(
            circuit(2, &|p| if p[..2] == PATHS[2][3] {
                Some(3.8)
            } else {
                Some(3.0)
            })
            .is_none()
        );
        assert!(
            circuit(2, &|p| if p[..2] == PATHS[2][3] {
                Some(p[2])
            } else {
                Some(3.0)
            })
            .is_some()
        );
    }
}
