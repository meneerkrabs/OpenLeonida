//! shopbribes.rs `Post`, `Blocks`, `View`, `Plan`, `side_roads`, `makers` and `patrol_cars_near`:
//! police vans and an officer across the side roads while a road is kept clear, out of the
//! camera's sight, handed back to traffic or taken away when the road ends. Every effect is an
//! `Intent`, every reading comes through `Fleet`, every creation through `Maker`.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::traffic::{Occupant, drive_end, finite, flat};
use crate::{Entity, Intent, NOBODY, Point};
use core::f32::consts::TAU;
use pandamart_vehicles::model_key;

/// The most posts at once (v7 `MAX_BLOCKS`).
pub const MAX_BLOCKS: usize = 20;
pub const LANE: f32 = 14.0;
pub const VAN_CLEARANCE: f32 = LANE + 2.0;
/// Within this the camera protects a place, even unseen (v7 `VIEW_DISTANCE`).
pub const VIEW_DISTANCE: f32 = 375.0;
pub const JUNCTION_SIDE: f32 = 52.0;
pub const HAZARD_DISTANCE: f32 = 90.0;
/// Every mod entity takes one entry of the script entity table (shoprooms.rs `RESERVE_FOR_GAME`).
pub const RESERVE_FOR_GAME: i32 = 120;
/// A creation task is given up after this long (v7 `makers`).
pub const MAKE_MS: u64 = 20_000;
/// The last of the driven road kept, in metres (v7 `record_road`).
const RECENT_METRES: f32 = 320.0;
/// 320 m at the 2 m record step, the far segment and one more before the trim.
const RECENT_CAP: usize = 176;

/// What is placed (v7 `RIOT`: "riot", a police model with its own police look).
pub const RIOT: &str = "riot";
pub const RIOT_KEY: u64 = 0x0bb9_fdef_c4bd_e3db;
/// The officer by the van (v7 `OFFICER`, vise 64e08a1 leads).
pub const OFFICER: &str = "s_m_x_pg_policeambient_00";
pub const OFFICER_KEY: u64 = 0x9a48_388b_0ad1_e29f;
/// joaat "lo_police_officer", given at this stage (v7 `OFFICER_LOADOUT`, `LOADOUT_STAGE`).
pub const OFFICER_LOADOUT: u32 = 0xadbc_0c67;
pub const LOADOUT_STAGE: u32 = 0x0665_32dd;
/// joaat "stand_police_guard" (v7 `OFFICER_STANCE`).
pub const OFFICER_STANCE: u32 = 0x7973_21eb;
/// v7 `REL_PLAYER_ALLY`: the officers' relationship group.
pub const REL_PLAYER_ALLY: u32 = 0xa448_ef1c;

/// A place to hold: the car at `0` facing `1` degrees, the officer at `2` (x, y, z, degrees).
pub type Spot = (Point, f32, [f32; 4]);
const EMPTY_SPOT: Spot = ([0.0; 3], 0.0, [0.0; 4]);

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Post {
    pub spot: Spot,
    /// A reserve on a feeder street, which yields to a surveyed junction.
    pub secondary: bool,
    pub car: Entity,
    pub officer: Entity,
    pub retry: u64,
    /// The host read the car on the ground after its last `Settle`.
    pub grounded: bool,
    /// Sweeps in a row that saw neither actor.
    pub missed: u8,
    /// Sampled before the plan can release or redirect either member. The assigned post is
    /// still the identity for pending requests.
    live: Option<(Point, Point)>,
}

impl Post {
    const EMPTY: Post = Post {
        spot: EMPTY_SPOT,
        secondary: false,
        car: NOBODY,
        officer: NOBODY,
        retry: 0,
        grounded: false,
        missed: 0,
        live: None,
    };

    pub fn new(spot: Spot, secondary: bool) -> Self {
        Self {
            spot,
            secondary,
            ..Self::EMPTY
        }
    }

    pub fn complete(&self) -> bool {
        self.car != NOBODY && self.officer != NOBODY
    }

    /// v7 `observed`: where the actors stand, or the spot for one not made.
    pub fn observed(&self) -> Spot {
        let Some((car, [x, y, z])) = self.live else {
            return self.spot;
        };
        (car, self.spot.1, [x, y, z, self.spot.2[3]])
    }

    pub fn displaced(&self, car: Point, officer: Point) -> bool {
        let (at, _, [x, y, z, _]) = self.spot;
        flat(car, at) > 3.0
            || (car[2] - at[2]).abs() > 3.0
            || flat(officer, [x, y, z]) > 4.0
            || (officer[2] - z).abs() > 3.0
    }
}

/// The host's readings of the world for one tick (shopbribes.rs `makers`, `sweep`). Flags the
/// host cannot read are reported set.
#[derive(Clone, Copy)]
pub struct Fleet<'a> {
    /// DOES_ENTITY_EXIST.
    pub exists: &'a dyn Fn(Entity) -> bool,
    /// GET_ENTITY_COORDS; `None` when there is nothing to read.
    pub coords: &'a dyn Fn(Entity) -> Option<Point>,
    /// GET_PED_IN_VEHICLE_SEAT: the driver, then the three passenger seats.
    pub seats: &'a dyn Fn(Entity) -> [Option<Occupant>; 4],
    /// IS_PED_DEAD_OR_DYING.
    pub dead: &'a dyn Fn(Entity) -> bool,
    /// IS_ENTITY_A_MISSION_ENTITY (a borrowed patrol car).
    pub mission: &'a dyn Fn(Entity) -> bool,
    /// IS_VEHICLE_ON_GROUND_PROPERLY (the table's `SET_VEHICLE_ON_GROUND_PROPERLY`), as read
    /// by the host between the two freezes of the last `Intent::Settle` of this entity.
    pub grounded: &'a dyn Fn(Entity) -> Option<bool>,
    /// shoprooms.rs `vehicle_within`: a vehicle within `r` m of a place, from the pool walk;
    /// `None` when the pool cannot be read.
    pub vehicle_within: &'a dyn Fn(Point, f32) -> Option<bool>,
    /// GET_CLOSEST_VEHICLE_NODE_WITH_HEADING (x, y, z) of the road node nearest a place.
    pub node: &'a dyn Fn(Point) -> Option<Point>,
    /// The vehicles within 800 m of him (the pool walk), the `index`th of them; `None` ends
    /// the list. The law road cars among them are borrowed, nearest first.
    pub patrols: &'a dyn Fn(usize) -> Option<Patrol>,
}

impl Default for Fleet<'_> {
    fn default() -> Self {
        Self {
            exists: &|_| false,
            coords: &|_| None,
            seats: &|_| [None; 4],
            dead: &|_| false,
            mission: &|_| false,
            grounded: &|_| None,
            vehicle_within: &|_, _| None,
            node: &|_| None,
            patrols: &|_| None,
        }
    }
}

/// A vehicle of the game's own near him (v7 `patrol_cars_near`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Patrol {
    pub car: Entity,
    pub pos: Point,
    pub model: u64,
    /// _IS_LAW_ENFORCEMENT_VEHICLE.
    pub law: bool,
    pub mission: bool,
    /// GET_VEHICLE_CLASS_FROM_NAME.
    pub class: u32,
}

/// The host's maker (shoprooms.rs `Rooms::maker`, `script_pool`, `spawn_allowed` and the
/// async creation tasks). A real provider would create through one script-tick owner; none
/// is installed.
pub trait Maker {
    /// The maker's thread, when a program may create. Without one nothing is made or retired.
    fn maker(&self) -> Option<u32>;
    /// The script entity table (in use, capacity), when it could be read.
    fn table(&self) -> Option<(i32, u32)>;
    /// VI_CREATE_VEHICLE_ASYNC of the model at (x, y, z, heading in degrees); its request id.
    fn ask_car(&mut self, model: u64, at: [f32; 4]) -> Option<u64>;
    /// VI_CREATE_PED_FROM_MODEL_ASYNC; its request id.
    fn ask_officer(&mut self, model: u64, at: [f32; 4]) -> Option<u64>;
    /// `None` until the task ends in status 5 (made), 6 or 7, or `MAKE_MS` pass; then (entity,
    /// status), `[0; 2]` when nothing stands.
    fn poll(&mut self, request: u64, since: u64, now: u64) -> Option<(Entity, u8)>;
}

/// A creation asked for (v7 `Pending`): its request, since when, and the spot it is for.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pending {
    pub request: u64,
    pub since: u64,
    pub spot: Spot,
}

// Gameplay camera yaw is independent of the car, especially when looking sideways or back.
// Protect a wider arc than the camera plus a near zone all around the player. Keep a margin
// for the half-second survey period.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct View {
    pub eye: Point,
    /// Radians; `None` when unreadable, which protects everything within `VIEW_DISTANCE`.
    pub camera: Option<f32>,
    /// The vehicle's heading in radians; `None` on foot.
    pub vehicle: Option<f32>,
    /// He moved 2 to 80 m since the last sweep.
    pub moving: bool,
}

impl View {
    pub fn protected(self, at: Point) -> bool {
        if !finite(at) || !finite(self.eye) {
            return true;
        }
        let d = flat(self.eye, at);
        if d < 100. {
            return true;
        }
        if d > VIEW_DISTANCE {
            return false;
        }
        let Some(yaw) = self.camera else {
            return true;
        };
        let (s, c) = yaw.sin_cos();
        (at[1] - self.eye[1]) * c - (at[0] - self.eye[0]) * s >= 0.12 * d
    }

    fn in_lane(self, at: Point, margin: f32) -> bool {
        let Some(yaw) = self.vehicle else {
            return false;
        };
        let (s, c) = yaw.sin_cos();
        let (dx, dy) = (at[0] - self.eye[0], at[1] - self.eye[1]);
        dy * c - dx * s > 0. && (dx * c + dy * s).abs() < margin
    }

    fn facing_away(self, marker: Point) -> bool {
        self.vehicle.is_some_and(|yaw| {
            let (s, c) = yaw.sin_cos();
            (marker[1] - self.eye[1]) * c - (marker[0] - self.eye[0]) * s < 0.
        })
    }

    // Mid-turn the nose can face the marker before the driver has even crossed the return
    // lane. Keep the departure buffer until we make progress past the closest point on the
    // recent road.
    fn returning(self, marker: Point, recent: &[Point]) -> bool {
        self.facing_away(marker)
            || (self.vehicle.is_some() && {
                let left = flat(self.eye, marker);
                recent
                    .iter()
                    .any(|&at| flat(at, marker) + VAN_CLEARANCE < left)
            })
    }

    // A freeway can curve by several lanes before a patrol even streams into view. Allow
    // room for merges and turns along *both* the driven path and the nose of the vehicle
    // (which can differ during a turn).
    fn approach(self, at: Point, yaw: f32) -> bool {
        let (s, c) = yaw.sin_cos();
        let (dx, dy) = (at[0] - self.eye[0], at[1] - self.eye[1]);
        let forward = dy * c - dx * s;
        forward > 0. && (dx * c + dy * s).abs() < 45f32.max(forward * 0.36)
    }

    // Also used for late async results and an officer who lost his car. For an orphan,
    // repeat the one live location in both fields: substituting the original post can mask
    // a visible, displaced officer.
    pub fn keep_in_sight(self, car: Option<Point>, officer: Option<Point>) -> bool {
        let Some(at) = car.or(officer) else {
            return false;
        };
        let foot = officer.unwrap_or(at);
        self.protected(at) || self.protected(foot)
    }

    fn can_borrow(self, survey: Self, source: Point) -> bool {
        !self.protected(source) && !survey.protected(source)
    }

    fn can_place(self, spot: Spot) -> bool {
        let (at, _, [x, y, z, _]) = spot;
        !self.protected(at)
            && !self.protected([x, y, z])
            && self
                .vehicle
                .is_none_or(|h| !self.approach(at, h) && !self.approach([x, y, z], h))
    }

    // The merge cone is already 135 m wide at the visibility boundary. A surveyed junction
    // is at most 52 m off the road. Stage its pair beyond that boundary only on a
    // perpendicular, outward-facing arm.
    fn far_arm(self, (at, _, [x, y, _, _]): Spot, yaw: f32, staffed: bool) -> bool {
        let (s, c) = yaw.sin_cos();
        let (dx, dy) = (at[0] - self.eye[0], at[1] - self.eye[1]);
        let side = dx * c + dy * s;
        let outward = ((at[0] - x) * c + (at[1] - y) * s) * side.signum();
        let forward = dy * c - dx * s;
        // A verified cross street can cross the forward cutoff one sweep before reaching
        // the radial camera hold. Allow small steering changes here only for an intact
        // pair already on that street.
        let clear = if staffed {
            forward > 0.
                && flat(self.eye, at) > VIEW_DISTANCE
                && (32.0..=JUNCTION_SIDE + 20.).contains(&side.abs())
        } else {
            forward > VIEW_DISTANCE && (32.0..=JUNCTION_SIDE).contains(&side.abs())
        };
        clear && (2.6..=3.01).contains(&outward)
    }

    fn can_staff(self, spot: Spot, secondary: bool) -> bool {
        let (at, _, [x, y, z, _]) = spot;
        self.can_place(spot)
            || (!secondary
                && !self.protected(at)
                && !self.protected([x, y, z])
                && self.vehicle.is_some_and(|h| self.far_arm(spot, h, false)))
    }

    // Finish a car already waiting on its officer. Then serve surveyed junctions before
    // unstarted reserves, even when added later.
    fn next_post(self, posts: &Posts, now: u64) -> Option<usize> {
        let mut best: Option<(usize, (bool, bool))> = None;
        for (index, p) in posts.iter().enumerate() {
            if p.officer != NOBODY
                || now < p.retry
                || p.missed != 0
                || !self.can_staff(p.spot, p.secondary)
            {
                continue;
            }
            let key = (p.car == NOBODY, p.secondary);
            if best.is_none_or(|(_, b)| key < b) {
                best = Some((index, key));
            }
        }
        best.map(|(index, _)| index)
    }
}

/// The last of the driven road (v7 `record_road`), a fixed buffer so a sweep allocates
/// nothing. No imaginary road across a teleport or a floor change.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct RecentRoad {
    points: [Point; RECENT_CAP],
    len: usize,
}

impl Default for RecentRoad {
    fn default() -> Self {
        Self {
            points: [[0.0; 3]; RECENT_CAP],
            len: 0,
        }
    }
}

impl RecentRoad {
    pub fn as_slice(&self) -> &[Point] {
        &self.points[..self.len]
    }

    pub fn record(&mut self, pos: Point) {
        if !finite(pos) {
            self.len = 0;
            return;
        }
        if let Some(&last) = self.points[..self.len].last() {
            let step = flat(last, pos);
            if step > 80. || (step < 2. && (last[2] - pos[2]).abs() > 5.) {
                self.len = 0;
            } else if step < 2. {
                return;
            }
        }
        if self.len == RECENT_CAP {
            self.points.copy_within(1..RECENT_CAP, 0);
            self.len -= 1;
        }
        self.points[self.len] = pos;
        self.len += 1;
        let mut length = 0.;
        for i in (1..self.len).rev() {
            length += flat(self.points[i - 1], self.points[i]);
            if length >= RECENT_METRES {
                let keep = i - 1;
                self.points.copy_within(keep..self.len, 0);
                self.len -= keep;
                break;
            }
        }
    }
}

/// The posts and the surveyed spots, each at most `MAX_BLOCKS`.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Posts {
    list: [Post; MAX_BLOCKS],
    len: usize,
}

impl Default for Posts {
    fn default() -> Self {
        Self {
            list: [Post::EMPTY; MAX_BLOCKS],
            len: 0,
        }
    }
}

impl Posts {
    pub fn len(&self) -> usize {
        self.len
    }
    pub fn is_empty(&self) -> bool {
        self.len == 0
    }
    pub fn as_slice(&self) -> &[Post] {
        &self.list[..self.len]
    }
    pub fn iter(&self) -> core::slice::Iter<'_, Post> {
        self.as_slice().iter()
    }
    fn iter_mut(&mut self) -> core::slice::IterMut<'_, Post> {
        let len = self.len;
        self.list[..len].iter_mut()
    }
    fn push(&mut self, p: Post) {
        if self.len < MAX_BLOCKS {
            self.list[self.len] = p;
            self.len += 1;
        }
    }
    fn pop(&mut self) -> Option<Post> {
        if self.len == 0 {
            return None;
        }
        self.len -= 1;
        let p = self.list[self.len];
        self.list[self.len] = Post::EMPTY;
        Some(p)
    }
    fn remove(&mut self, i: usize) -> Post {
        let p = self.list[i];
        self.list.copy_within(i + 1..self.len, i);
        self.len -= 1;
        self.list[self.len] = Post::EMPTY;
        p
    }
    pub fn truncate(&mut self, n: usize) {
        while self.len > n {
            self.len -= 1;
            self.list[self.len] = Post::EMPTY;
        }
    }
    pub fn clear(&mut self) {
        self.truncate(0);
    }
    fn position(&self, f: impl Fn(&Post) -> bool) -> Option<usize> {
        self.iter().position(f)
    }
    fn rposition(&self, f: impl Fn(&Post) -> bool) -> Option<usize> {
        self.iter().rposition(f)
    }
    fn retain_mut(&mut self, mut f: impl FnMut(&mut Post) -> bool) {
        let mut i = 0;
        while i < self.len {
            if f(&mut self.list[i]) {
                i += 1;
            } else {
                self.remove(i);
            }
        }
    }
    /// (cars, officers) made.
    pub fn counts(&self) -> (usize, usize) {
        (
            self.iter().filter(|p| p.car != NOBODY).count(),
            self.iter().filter(|p| p.officer != NOBODY).count(),
        )
    }
    pub fn last(&self) -> Option<&Post> {
        self.as_slice().last()
    }
}

impl core::ops::Index<usize> for Posts {
    type Output = Post;
    fn index(&self, i: usize) -> &Post {
        &self.list[i]
    }
}

impl core::ops::IndexMut<usize> for Posts {
    fn index_mut(&mut self, i: usize) -> &mut Post {
        &mut self.list[i]
    }
}

impl IntoIterator for Posts {
    type Item = Post;
    type IntoIter = PostsIter;
    fn into_iter(self) -> PostsIter {
        PostsIter {
            posts: self,
            next: 0,
        }
    }
}

pub struct PostsIter {
    posts: Posts,
    next: usize,
}

impl Iterator for PostsIter {
    type Item = Post;
    fn next(&mut self) -> Option<Post> {
        if self.next >= self.posts.len {
            return None;
        }
        let p = self.posts.list[self.next];
        self.next += 1;
        Some(p)
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
struct Spots {
    list: [Spot; MAX_BLOCKS],
    len: usize,
}

impl Spots {
    fn len(&self) -> usize {
        self.len
    }
    #[cfg(test)]
    fn is_empty(&self) -> bool {
        self.len == 0
    }
    fn iter(&self) -> core::slice::Iter<'_, Spot> {
        self.list[..self.len].iter()
    }
    #[cfg(test)]
    fn clear(&mut self) {
        self.len = 0;
    }
    fn push(&mut self, s: Spot) {
        if self.len < MAX_BLOCKS {
            self.list[self.len] = s;
            self.len += 1;
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Plan {
    pub view: Option<View>,
    pub pending_car: Option<Spot>,
    pub pending_officer: Option<Spot>,
    pub reserve_phase: u8,
    /// The driven stretch: where he is and its far end (v7 `drive_path`).
    pub path: [Point; 2],
    /// The road driven so far (v7 `recent_road`): no new reserve on the way back.
    pub recent: RecentRoad,
    pub facing_away: bool,
    spots: Spots,
    /// The surveyed junctions come first, then the reserves.
    primary: usize,
}

impl Default for Plan {
    fn default() -> Self {
        Self {
            view: None,
            pending_car: None,
            pending_officer: None,
            reserve_phase: 0,
            path: [[0.0; 3]; 2],
            recent: RecentRoad::default(),
            facing_away: false,
            spots: Spots::default(),
            primary: 0,
        }
    }
}

fn between(a: Point, b: Point, t: f32) -> Point {
    core::array::from_fn(|i| a[i] + t * (b[i] - a[i]))
}

/// The gameplay camera's yaw as v7 reads it (GET_GAMEPLAY_CAM_ROT): degrees become radians.
pub fn camera_yaw(camera: Option<f32>) -> Option<f32> {
    camera.filter(|v| v.is_finite()).map(|v| {
        if v.abs() > TAU + 0.01 {
            v.to_radians()
        } else {
            v
        }
    })
}

/// shoprooms.rs `spawn_allowed`: one more entity may be asked for while the table leaves the
/// game's reserve. True when the table cannot be read.
pub fn spawn_allowed(table: Option<(i32, u32)>) -> bool {
    !table
        .is_some_and(|(used, capacity)| capacity > 0 && used >= capacity as i32 - RESERVE_FOR_GAME)
}

fn occupied(fleet: &Fleet<'_>, car: Entity) -> bool {
    (fleet.seats)(car).iter().flatten().any(|o| o.ped != NOBODY)
}

/// A player or mission occupant protects the whole vehicle, even as a passenger.
fn protected(seats: &[Option<Occupant>; 4]) -> bool {
    seats
        .iter()
        .flatten()
        .any(|o| o.ped != NOBODY && (o.player || o.mission))
}

impl Plan {
    // Distance from the entire polyline matters. A valid cross street on the first segment
    // can be precisely where the driver turns next.
    fn clearance(&self, at: Point) -> (f32, f32, f32) {
        let mut along = 0.;
        let mut nearest = (f32::INFINITY, 0., 0.);
        for pair in self.path.windows(2) {
            let (a, b) = (pair[0], pair[1]);
            let length = flat(a, b);
            if length < 0.01 {
                continue;
            }
            let dot = (at[0] - a[0]) * (b[0] - a[0]) + (at[1] - a[1]) * (b[1] - a[1]);
            let t = (dot / (length * length)).clamp(0., 1.);
            let on_road = between(a, b, t);
            let d = flat(at, on_road);
            if d < nearest.0 {
                nearest = (d, along + length * t, (at[2] - on_road[2]).abs());
            }
            along += length;
        }
        nearest
    }

    pub fn safe(&self, (car, _, officer): Spot, secondary: bool) -> bool {
        let max = if secondary { 440. } else { JUNCTION_SIDE };
        let (offset, ahead, height) = self.clearance(car);
        // Wide reserves should not linger behind the driver or on an overpass.
        let [a, b] = self.path;
        (VAN_CLEARANCE..=max).contains(&offset)
            && height <= 8.
            && (!secondary
                || ahead > 0.
                || flat(car, a) <= 60.
                || self.view.is_some_and(|v| {
                    let d = flat(a, b);
                    d > 0.
                        && (car[0] - a[0]) * (b[0] - a[0]) + (car[1] - a[1]) * (b[1] - a[1])
                            > -295. * d
                        && flat(v.eye, car) <= max
                }))
            && self.clearance([officer[0], officer[1], officer[2]]).0 >= LANE
    }

    fn approaching(&self, (at, _, [x, y, z, _]): Spot) -> bool {
        let Some(view) = self.view else {
            return false;
        };
        let [a, b] = self.path;
        let yaw = (a[0] - b[0]).atan2(b[1] - a[1]);
        [at, [x, y, z]]
            .into_iter()
            .any(|p| view.approach(p, yaw) || view.vehicle.is_some_and(|h| view.approach(p, h)))
    }

    fn far_junction(&self, spot: Spot, staffed: bool) -> bool {
        let Some(view) = self.view else {
            return false;
        };
        let [a, b] = self.path;
        view.far_arm(spot, (a[0] - b[0]).atan2(b[1] - a[1]), staffed)
            && view.vehicle.is_none_or(|h| view.far_arm(spot, h, staffed))
    }

    fn approach_clear(&self, spot: Spot, secondary: bool) -> bool {
        !self.approaching(spot) || (!secondary && self.far_junction(spot, false))
    }

    // Check new reserves only. Staffed posts still use the visibility hold.
    fn on_return_lane(&self, (car, _, [x, y, z, _]): Spot, secondary: bool) -> bool {
        let [a, b] = self.path;
        if !secondary {
            return false;
        }
        let forward = (car[0] - a[0]) * (b[0] - a[0]) + (car[1] - a[1]) * (b[1] - a[1]) >= 0.;
        // A short exclusion just shifts new reserves down the same street. Stage them
        // outside the camera range until the U-turn is complete.
        let turn = VIEW_DISTANCE;
        let foot = [x, y, z];
        if self.facing_away
            && [car, foot]
                .into_iter()
                .any(|p| (p[2] - a[2]).abs() <= 5. && flat(p, a) < turn)
        {
            return true;
        }
        self.recent.as_slice().windows(2).any(|pair| {
            let (from, to) = (pair[0], pair[1]);
            let (dx, dy) = (to[0] - from[0], to[1] - from[1]);
            // Halfway through a hairpin the old lane can already be ahead of us. Keep
            // checking segments travelled the opposite way.
            if forward && !self.facing_away && dx * (b[0] - a[0]) + dy * (b[1] - a[1]) > 0. {
                return false;
            }
            let near = |at: Point, width: f32| {
                let dot = (at[0] - from[0]) * dx + (at[1] - from[1]) * dy;
                let road = between(from, to, (dot / (dx * dx + dy * dy)).clamp(0., 1.));
                (at[2] - road[2]).abs() <= 5. && flat(at, road) < width
            };
            near(
                car,
                if self.facing_away {
                    turn
                } else {
                    VAN_CLEARANCE
                },
            ) || near(foot, if self.facing_away { turn } else { LANE })
        })
    }

    pub fn candidate(&self, spot: Spot, secondary: bool) -> bool {
        self.safe(spot, secondary)
            && self.approach_clear(spot, secondary)
            && !self.on_return_lane(spot, secondary)
            && self
                .view
                .is_none_or(|v| v.can_staff(spot, secondary) && self.clearance(spot.0).0 >= 26.)
    }

    // A side road can become the through lane while a parked unit is displaced. Use the same
    // clearance checks as a new assignment.
    fn return_view(&self, post: &Post) -> Option<View> {
        let view = self.view?;
        let (car, _, [x, y, z, _]) = post.observed();
        (post.missed >= 3
            && !view.protected(car)
            && !view.protected([x, y, z])
            && self.candidate(post.spot, post.secondary))
        .then_some(view)
    }

    fn hazard(&self, view: View, at: Point) -> bool {
        view.moving
            && view.in_lane(at, 6.)
            && flat(view.eye, at) < HAZARD_DISTANCE
            && (view.eye[2] - at[2]).abs() < 5.
            && self.clearance(at).0 < 9.
    }

    // Keep a staffed side road as it passes the player. Once behind, off-route, or directly
    // in a new turn, return the slot to the front.
    fn refresh(
        &self,
        posts: &mut Posts,
        mut release: impl FnMut(&Post),
        mut move_pair: impl FnMut(&mut Post),
    ) -> (usize, usize, usize) {
        let old = posts.len();
        let mut spare = Posts::default();
        let (pending_car, pending_officer) = (self.pending_car, self.pending_officer);
        posts.retain_mut(|p| {
            // A car can be delivered several sweeps before its officer. Don't staff a
            // newly crossed return lane. Wait for a request already in flight and give an
            // unseen car the same retirement delay.
            let waiting =
                p.car == NOBODY || (p.officer == NOBODY && pending_officer != Some(p.spot));
            let safe = self.safe(p.spot, p.secondary)
                && self.approach_clear(p.spot, p.secondary)
                && !(waiting && self.on_return_lane(p.spot, p.secondary));
            if let Some(view) = self.view {
                let (car, _, [ox, oy, oz, _]) = p.observed();
                let officer = [ox, oy, oz];
                let hazard = self.hazard(view, car);
                // A car may already be visible before the maker receives its handle. Keep
                // the exact slot until that request is polled.
                if !hazard && p.car == NOBODY && pending_car == Some(p.spot) {
                    p.missed = 0;
                    return true;
                }
                // Protect a staffed corner during a camera pan, a sharp turn or a temporary
                // loss of road data. Only a genuine obstruction in the immediate driving
                // lane can override this hold.
                if !hazard && p.car != NOBODY {
                    let [x, y, z, _] = p.spot.2;
                    // A full fleet can also move a safe reserve for a new junction. Give
                    // that path the same three unseen samples for both actors. A pending
                    // officer still needs its slot. An officer can wander into view while
                    // his original corner is already behind the player. Protect both.
                    if view.protected(p.spot.0)
                        || view.protected([x, y, z])
                        || view.protected(car)
                        || view.protected(officer)
                        || (safe && !p.complete())
                    {
                        p.missed = 0;
                        return true;
                    }
                    p.missed = p.missed.saturating_add(1);
                    if safe || p.missed < 3 {
                        return true;
                    }
                    // Keep the unseen count so a turn into this lane can still release the
                    // post immediately, before it appears.
                    if !p.secondary
                        && p.complete()
                        && !p.displaced(car, officer)
                        && self.far_junction(p.spot, true)
                        && self.safe(p.spot, true)
                        && self.safe(p.observed(), true)
                    {
                        return true;
                    }
                } else if !hazard && safe && view.can_staff(p.spot, p.secondary) {
                    p.missed = 0;
                    return true;
                }
            } else if safe {
                return true;
            }
            if p.complete() {
                spare.push(*p);
            } else {
                release(p);
            }
            false
        });
        let (mut added, mut moved) = (0, 0);
        for (i, &spot) in self.spots.iter().enumerate() {
            let secondary = i >= self.primary;
            if let Some(post) = posts.iter_mut().find(|p| flat(p.spot.0, spot.0) < 20.) {
                // A nearby reserve did not necessarily pass the junction survey.
                if !secondary && post.spot == spot {
                    post.secondary = false;
                }
                continue;
            }
            // Avoid popping a pair onto the corner just as the driver arrives.
            if flat(spot.0, self.path[0]) < 40. || !self.candidate(spot, secondary) {
                continue;
            }
            if posts.len() >= MAX_BLOCKS {
                if secondary {
                    break;
                }
                // A new junction takes priority over a distant second row. Leave nearby
                // pairs and outstanding async requests alone.
                if let Some(j) = posts.rposition(|p| {
                    p.secondary
                        && p.complete()
                        && flat(p.spot.0, self.path[0]) >= 60.
                        && self.view.is_none_or(|_| p.missed >= 3)
                }) {
                    spare.push(posts.remove(j));
                } else if let Some(j) = posts.rposition(|p| {
                    p.secondary
                        && p.car == NOBODY
                        && p.officer == NOBODY
                        && pending_car != Some(p.spot)
                        && pending_officer != Some(p.spot)
                }) {
                    // The initial plan can fill all twenty slots before any actor exists.
                    // Cancel only an untouched reservation.
                    posts.remove(j);
                } else {
                    continue;
                }
            }
            added += 1;
            if let Some(mut pair) = spare.pop() {
                pair.spot = spot;
                pair.secondary = secondary;
                pair.missed = 0;
                pair.live = None;
                move_pair(&mut pair);
                posts.push(pair);
                moved += 1;
            } else {
                posts.push(Post::new(spot, secondary));
            }
        }
        // Sparse roads need not tear down the whole fleet. Keep offscreen units available
        // until a verified opening replaces them.
        for mut post in spare {
            if self
                .view
                .is_some_and(|v| !v.protected(post.spot.0) && !self.hazard(v, post.observed().0))
                && !self.approaching(post.spot)
                && posts.len() < MAX_BLOCKS
            {
                post.secondary = true;
                posts.push(post);
            } else {
                release(&post);
            }
        }
        (added, old + added - posts.len(), moved)
    }

    /// In the lane of the driven stretch: up to 70 m ahead, or just behind (v7 `in_traffic`).
    pub fn in_traffic(&self, p: Point) -> bool {
        let (side, ahead, vertical) = self.clearance(p);
        if side > LANE || ahead > 70. || vertical > 5. {
            return false;
        }
        if ahead > 0. {
            return true;
        }
        let (a, b) = (self.path[0], self.path[1]);
        (p[0] - a[0]) * (b[0] - a[0]) + (p[1] - a[1]) * (b[1] - a[1]) >= -5. * flat(a, b)
    }

    // Interchanges and bends can leave few crossings on the projected centreline. Stage
    // reserve pairs on actual feeder streets nearby. Two distinct nodes must continue across
    // the direction of travel. These posts always yield to primary intersections on the next
    // sweep.
    fn reserves(&mut self, mut closest: impl FnMut(Point) -> Option<Point>) {
        let [a, b] = self.path;
        let length = flat(a, b);
        if length < 40. {
            return;
        }
        let (ux, uy) = ((b[0] - a[0]) / length, (b[1] - a[1]) / length);
        // Fill forward openings first. If the driver can see the entire approach, stage
        // spares on out-of-view side streets beside it. Sparse approaches can run alongside
        // water. Exhaust off-axis feeder streets first rather than narrowing the merge
        // buffer. The first four sweeps found 16 of 20 posts on the stopped Furia drive.
        // Fill the 8 m gaps on subsequent stationary sweeps. Sample the same number of rows
        // without extending the outer edge or changing the safety checks. Moving resets to
        // the original grid.
        let phase = self.reserve_phase;
        let along = 16 * i32::from(phase & 1) + 8 * i32::from((phase >> 2) & 1);
        let across = match (phase & 2 != 0, phase & 8 != 0) {
            (false, false) => 0.,
            (true, false) => 16.,
            (false, true) => 8.,
            (true, true) => -8.,
        };
        let view = self.view;
        let facing_away = self.facing_away;
        for distance in [
            36., 68., 100., 132., 164., 196., 228., 260., 292., 324., 356., 388., 420.,
        ] {
            let distance = distance + across;
            let forward = (45 + along..length as i32).step_by(32);
            let beside = (along..if view.is_some() { 288 } else { 0 })
                .step_by(32)
                .map(|n| -n);
            for ahead in forward.chain(beside) {
                let center = between(a, b, ahead as f32 / length);
                for side in [-1., 1.] {
                    if self.spots.len() >= MAX_BLOCKS {
                        return;
                    }
                    let (sx, sy) = (uy * side, -ux * side);
                    let probe = [
                        center[0] + sx * distance,
                        center[1] + sy * distance,
                        center[2],
                    ];
                    // A road snap can move a point at most 21 m. Skip probes which could
                    // never leave the protected turn area.
                    if facing_away && flat(a, probe) < VIEW_DISTANCE - 21. {
                        continue;
                    }
                    if view
                        .is_some_and(|v| v.protected(probe) || v.approach(probe, (-ux).atan2(uy)))
                    {
                        continue;
                    }
                    let Some(at) = closest(probe) else {
                        continue;
                    };
                    if flat(at, probe) > 21.
                        || flat(a, at) < 40.
                        || self.clearance(at).0 < 23.
                        || (at[2] - probe[2]).abs() > 5.
                        || self.spots.iter().any(|s| flat(s.0, at) < 22.)
                    {
                        continue;
                    }
                    for stride in [16., -16.] {
                        let q = [at[0] + sx * stride, at[1] + sy * stride, at[2]];
                        let Some(next) = closest(q) else {
                            continue;
                        };
                        let d = flat(at, next);
                        if !(7.0..=26.).contains(&d)
                            || (at[2] - next[2]).abs() > 2.5
                            || flat(next, q) > 13.
                        {
                            continue;
                        }
                        let scale = stride.signum() / d;
                        let (dx, dy) = ((next[0] - at[0]) * scale, (next[1] - at[1]) * scale);
                        if dx * sx + dy * sy < 0.85 {
                            continue;
                        }
                        let h = (-dx).atan2(dy).to_degrees().rem_euclid(360.);
                        let spot = (
                            at,
                            (h + 90.).rem_euclid(360.),
                            [at[0] - dx * 3., at[1] - dy * 3., at[2], h],
                        );
                        if self.candidate(spot, true) {
                            self.spots.push(spot);
                        }
                        break;
                    }
                }
            }
        }
    }

    /// The junction survey (v7 `survey`): crossings on both sides of the driven line, then
    /// one more pair further out on each arm, then reserves on feeder streets.
    pub fn survey(&mut self, mut closest: impl FnMut(Point) -> Option<Point>) {
        let mut passed = 0.;
        let mut sample = 25.;
        // At most three extra lookups per fleet slot per sweep, even if an entire
        // interchange fails the continuity checks.
        let mut checks = MAX_BLOCKS * 3;
        fn connected(
            closest: &mut dyn FnMut(Point) -> Option<Point>,
            checks: &mut usize,
            q: Point,
        ) -> bool {
            if *checks == 0 {
                return false;
            }
            *checks -= 1;
            closest(q).is_some_and(|r| flat(q, r) <= 7. && (r[2] - q[2]).abs() <= 2.5)
        }
        for pair in self.path.windows(2) {
            let (a, b) = (pair[0], pair[1]);
            let length = flat(a, b);
            if length < 0.01 {
                continue;
            }
            let (ux, uy) = ((b[0] - a[0]) / length, (b[1] - a[1]) / length);
            while sample <= passed + length {
                let point = between(a, b, (sample - passed) / length);
                sample += 10.;
                let Some(node) = closest(point) else {
                    continue;
                };
                if flat(point, node) > 10. || (point[2] - node[2]).abs() > 8. {
                    continue;
                }
                for side in [-1., 1.] {
                    // Run 853 showed near-zero node headings even for crossing roads.
                    // Verify an outward continuation.
                    let probe =
                        |d: f32| [node[0] + uy * d * side, node[1] - ux * d * side, node[2]];
                    let out =
                        |p: Point| (p[0] - node[0]) * uy * side - (p[1] - node[1]) * ux * side;
                    let level = |p: Point| {
                        ((p[0] - node[0]) * ux + (p[1] - node[1]) * uy).abs() <= 10.
                            && (p[2] - node[2]).abs() <= 3.
                    };
                    for d in [18., 26., 34., 42.] {
                        let Some(p) = closest(probe(d)) else {
                            continue;
                        };
                        if flat(p, probe(d)) > 8. || out(p) < LANE || !level(p) {
                            continue;
                        }
                        let Some(next) = closest(probe(d + 8.)) else {
                            continue;
                        };
                        if out(next) < out(p) + 5. || !level(next) {
                            continue;
                        }
                        let length = flat(next, p);
                        let (x, y) = ((next[0] - p[0]) / length, (next[1] - p[1]) / length);
                        if (x * ux + y * uy).abs() > 0.5 {
                            continue;
                        }
                        let h = (-x).atan2(y).to_degrees().rem_euclid(360.);
                        let spot = (
                            p,
                            (h + 90.).rem_euclid(360.),
                            [p[0] - x * 3., p[1] - y * 3., p[2], h],
                        );
                        if !self.candidate(spot, false) {
                            continue;
                        }
                        if flat(p, self.path[0]) < 40. {
                            break;
                        }
                        if !self.spots.iter().any(|s| flat(s.0, p) < 20.) {
                            // A road curving away from the projected line can resemble an
                            // intersection. Require road nodes on both sides of the through
                            // lane and on the link from that lane to the post before using
                            // the cone.
                            if self.approaching(spot) {
                                let along = |d: f32| [node[0] + ux * d, node[1] + uy * d, node[2]];
                                if ![along(-24.), along(24.), between(node, p, 0.5)]
                                    .into_iter()
                                    .all(|q| connected(&mut closest, &mut checks, q))
                                {
                                    continue;
                                }
                            }
                            self.spots.push(spot);
                            self.primary = self.spots.len();
                            if self.spots.len() == MAX_BLOCKS {
                                return;
                            }
                        }
                        break;
                    }
                }
            }
            passed += length;
        }
        // First cover every approach. Only then move further out on the same arm, verifying
        // a continuous road and a distinct new node.
        for distance in [24., 48.] {
            for i in 0..self.primary {
                let (base, facing, [ox, oy, _, h]) = self.spots.list[i];
                let (dx, dy) = ((base[0] - ox) / 3., (base[1] - oy) / 3.);
                let mut node = |d: f32| {
                    let q = [base[0] + dx * d, base[1] + dy * d, base[2]];
                    closest(q).filter(|&n| {
                        flat(n, q) <= 6.
                            && (n[2] - q[2]).abs() <= 3.
                            && self.clearance(n).0 >= VAN_CLEARANCE
                    })
                };
                let Some(at) = node(distance) else {
                    continue;
                };
                if !(1..(distance as i32 / 12)).all(|j| node((j * 12) as f32).is_some()) {
                    continue;
                }
                let Some(out) = node(distance + 8.) else {
                    continue;
                };
                if (out[0] - at[0]) * dx + (out[1] - at[1]) * dy < 5. {
                    continue;
                }
                let post = (at, facing, [at[0] - dx * 3., at[1] - dy * 3., at[2], h]);
                if self.candidate(post, true) && self.spots.iter().all(|s| flat(s.0, at) >= 20.) {
                    self.spots.push(post);
                    if self.spots.len() == MAX_BLOCKS {
                        return;
                    }
                }
            }
        }
        self.reserves(closest);
    }
}

/// The borrowed patrol cars, nearest first (v7 `borrowed`).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Patrols {
    cars: [Entity; MAX_BLOCKS],
    dists: [f32; MAX_BLOCKS],
    len: usize,
}

impl Patrols {
    pub fn as_slice(&self) -> &[Entity] {
        &self.cars[..self.len]
    }
    pub fn clear(&mut self) {
        self.len = 0;
    }
    /// The nearest, taken off the list.
    fn remove_first(&mut self) -> Option<Entity> {
        if self.len == 0 {
            return None;
        }
        let v = self.cars[0];
        self.cars.copy_within(1..self.len, 0);
        self.dists.copy_within(1..self.len, 0);
        self.len -= 1;
        Some(v)
    }
}

/// The most vehicles one walk over the pool reports.
pub const PATROL_MOST: usize = 1024;

/// The game's own patrol cars within 800 m (v7 `patrol_cars_near`): law enforcement, no
/// helicopter, boat, plane or bike by class, no riot van, nearest first, at most `MAX_BLOCKS`.
/// As a stable sort by distance, then the first twenty.
pub fn patrols_near(pos: Point, fleet: &Fleet<'_>) -> Patrols {
    let mut found = Patrols::default();
    for index in 0..PATROL_MOST {
        let Some(p) = (fleet.patrols)(index) else {
            break;
        };
        if p.car == NOBODY
            || !finite(p.pos)
            || !p.law
            || p.mission
            || [8, 13, 14, 15, 16].contains(&p.class)
            || p.model == RIOT_KEY
        {
            continue;
        }
        let d = flat(p.pos, pos);
        let i = found.dists[..found.len]
            .iter()
            .take_while(|&&e| e <= d)
            .count();
        if i >= MAX_BLOCKS {
            continue;
        }
        let full = found.len == MAX_BLOCKS;
        let end = found.len.min(MAX_BLOCKS - 1);
        found.cars.copy_within(i..end, i + 1);
        found.dists.copy_within(i..end, i + 1);
        found.cars[i] = p.car;
        found.dists[i] = d;
        if !full {
            found.len += 1;
        }
    }
    found
}

/// One maker step (v7 `makers`): retire the fleet when the road has ended, else follow the
/// last survey, then settle a finished creation, then ask for the next officer or car.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Blocks {
    posts: Posts,
    /// The survey of the last sweep, waiting for this step (v7 `BLOCKS.plan`).
    plan: Option<Plan>,
    /// The view of the survey last followed (v7 `BLOCKS.view`): what the next post is chosen
    /// against.
    view: Option<View>,
    /// The car asked for, waited for even once the road has ended.
    pending_car: Option<Pending>,
    pending_officer: Option<Pending>,
    /// The game's own patrol cars near him when the road was bought, moved onto the nearest
    /// spots (their police look is real); riot vans for the rest.
    borrowed: Patrols,
    /// A road is kept clear.
    active: bool,
    recent: RecentRoad,
    reserve_phase: u8,
}

impl Blocks {
    /// Nothing is held, asked for or waiting to be taken away: safe to drop (v7
    /// `patrols_drained`).
    pub fn drained(&self) -> bool {
        !self.active
            && self.posts.is_empty()
            && self.plan.is_none()
            && self.borrowed.as_slice().is_empty()
            && self.pending_car.is_none()
            && self.pending_officer.is_none()
    }

    /// v7 `is_mod_actor`: an officer of a post, whom the host's other removers leave alone.
    pub fn is_officer(&self, ped: Entity) -> bool {
        ped != NOBODY && self.posts.iter().any(|p| p.officer == ped)
    }

    /// Whether he sits in a car of a post (so it is never deleted under him).
    pub fn is_car(&self, car: Entity) -> bool {
        car != NOBODY && self.posts.iter().any(|p| p.car == car)
    }

    pub fn posts(&self) -> &[Post] {
        self.posts.as_slice()
    }

    /// (cars, officers) made (v7 `counts`).
    pub fn counts(&self) -> (usize, usize) {
        self.posts.counts()
    }

    pub fn pending(&self) -> (Option<Pending>, Option<Pending>) {
        (self.pending_car, self.pending_officer)
    }

    /// The road kept clear begins (v7 `start_road`): the game's patrol cars near him are
    /// noted to be moved onto the nearest spots.
    pub fn start(&mut self, pos: Point, fleet: &Fleet<'_>) {
        self.plan = None;
        self.view = None;
        self.borrowed = patrols_near(pos, fleet);
        self.active = true;
        self.recent = RecentRoad::default();
        self.reserve_phase = 0;
    }

    /// The road ended (arrived, marker gone, time, a load or an unload): the fleet is taken
    /// away on the next step, as v7 sets `active` false and lets `makers` retire.
    pub fn stop(&mut self) {
        self.active = false;
    }

    /// Every sweep while a road runs (v7 `record_road`, `reserve_phase` and `side_roads`):
    /// the driven road is recorded, the side roads surveyed. The plan also tells which
    /// traffic is in the lane ahead.
    pub fn survey(
        &mut self,
        pos: Point,
        to: Point,
        previous: Option<Point>,
        heading: Option<f32>,
        camera: Option<f32>,
        fleet: &Fleet<'_>,
    ) -> Plan {
        self.reserve_phase = if previous.is_some_and(|last| flat(last, pos) < 2.) {
            (self.reserve_phase + 1) % 16
        } else {
            0
        };
        self.recent.record(pos);
        let view = View {
            eye: pos,
            camera: camera_yaw(camera),
            vehicle: heading.filter(|h| h.is_finite()),
            moving: previous.is_some_and(|last| (2.0..=80.0).contains(&flat(last, pos))),
        };
        let mut plan = Plan {
            view: Some(view),
            path: [pos, drive_end(pos, to, previous, heading)],
            reserve_phase: self.reserve_phase,
            recent: self.recent,
            facing_away: view.returning(to, self.recent.as_slice()),
            ..Plan::default()
        };
        plan.survey(|at| (fleet.node)(at));
        self.plan = Some(plan);
        plan
    }

    fn let_go(car: Entity, out: &mut Vec<Intent>) {
        out.push(Intent::Freeze(car, false));
        out.push(Intent::Doors(car, 1));
    }

    /// v7 `delete`: read back first. A car somebody sits in is let go, never deleted.
    fn delete(car: Entity, fleet: &Fleet<'_>, out: &mut Vec<Intent>) {
        if car == NOBODY || !(fleet.exists)(car) {
            return;
        }
        if occupied(fleet, car) {
            Self::let_go(car, out);
            return;
        }
        out.push(Intent::MissionEntity(car));
        out.push(Intent::DeleteVehicle(car));
    }

    /// v7 `dismiss`: read back first.
    fn dismiss(officer: Entity, fleet: &Fleet<'_>, out: &mut Vec<Intent>) {
        if officer == NOBODY || !(fleet.exists)(officer) {
            return;
        }
        out.push(Intent::MissionEntity(officer));
        out.push(Intent::DeletePed(officer));
    }

    /// v7 `retire`: a pair out of sight is taken away; one in sight is handed back to the
    /// game, which streams it out naturally. Also for a late result and an officer whose car
    /// is gone (`car` `NOBODY`).
    fn retire(view: View, car: Entity, officer: Entity, fleet: &Fleet<'_>, out: &mut Vec<Intent>) {
        // v7 reads a place for every entity that exists. One the host cannot place counts as
        // in sight (`View::protected`), so it is handed back, not deleted or left frozen.
        let location =
            |h: Entity| ((fleet.exists)(h)).then(|| (fleet.coords)(h).unwrap_or([f32::NAN; 3]));
        let at = if car == NOBODY { None } else { location(car) };
        let foot = if officer == NOBODY {
            None
        } else {
            location(officer)
        };
        if !view.keep_in_sight(at, foot) {
            Self::delete(car, fleet, out);
            Self::dismiss(officer, fleet, out);
            return;
        }
        // Clear the road immediately, but let the game stream a visible pair out naturally
        // when the marker is removed or the fare ends.
        if at.is_some() {
            Self::let_go(car, out);
            if !occupied(fleet, car) {
                out.push(Intent::ReleaseCar(car));
            }
        }
        if foot.is_some() {
            out.push(Intent::KeepTask(officer, false));
            out.push(Intent::BlockEvents(officer, false));
            out.push(Intent::ReleaseOfficer(officer));
        }
    }

    /// v7 `move_car`: SET_ENTITY_COORDS a little above the spot, the rotation (radians; it
    /// also works for vehicles that ignore the heading), then the ground read between two
    /// freezes.
    fn move_car(car: Entity, (at, h, _): Spot, out: &mut Vec<Intent>) {
        out.push(Intent::Coords(car, [at[0], at[1], at[2] + 0.6]));
        out.push(Intent::Rotation(car, h.to_radians()));
        out.push(Intent::Settle(car));
    }

    /// v7 `stand`: face the heading (radians) and take the officer's stance.
    fn stand(officer: Entity, h: f32, out: &mut Vec<Intent>) {
        out.push(Intent::Heading(officer, h.to_radians()));
        out.push(Intent::Scenario(officer));
    }

    /// v7 `deploy`: both members of a pair onto their spot; the host's ground reading is
    /// looked at when the driver comes near.
    fn deploy(post: &mut Post, now: u64, out: &mut Vec<Intent>) {
        post.grounded = false;
        Self::move_car(post.car, post.spot, out);
        let [x, y, z, h] = post.spot.2;
        out.push(Intent::ClearTasks(post.officer));
        out.push(Intent::Coords(post.officer, [x, y, z + 0.3]));
        Self::stand(post.officer, h, out);
        post.retry = now + 2_000;
    }

    /// v7 `makers`, one step per tick, on the host's maker thread.
    pub fn step(
        &mut self,
        pos: Point,
        now: u64,
        camera: Option<f32>,
        fleet: &Fleet<'_>,
        maker: &mut dyn Maker,
        out: &mut Vec<Intent>,
    ) {
        // Without a room maker nothing is made or retired: the maker thread alone owns them.
        if maker.maker().is_none() {
            return;
        }
        let cleanup = View {
            eye: pos,
            camera: camera_yaw(camera),
            vehicle: None,
            moving: false,
        };
        // Only the maker retires entities. In-flight results are matched by placement
        // below, so they cannot end up with a different partner.
        if !self.active {
            if !self.posts.is_empty() {
                let posts = core::mem::take(&mut self.posts);
                for post in posts {
                    Self::retire(cleanup, post.car, post.officer, fleet, out);
                }
            }
            self.plan = None;
            self.view = None;
            self.borrowed.clear();
        } else if let Some(mut plan) = self.plan.take() {
            plan.pending_car = self.pending_car.map(|p| p.spot);
            plan.pending_officer = self.pending_officer.map(|p| p.spot);
            if let Some(view) = plan.view.as_mut() {
                view.eye = pos;
                view.camera = camera_yaw(camera);
            }
            self.view = plan.view;
            // Only intact, empty vehicles and living officers can rotate.
            for post in self.posts.iter_mut() {
                if !(fleet.exists)(post.car) {
                    post.car = NOBODY;
                } else if occupied(fleet, post.car) {
                    Self::let_go(post.car, out);
                    post.car = NOBODY;
                }
                if !(fleet.exists)(post.officer) {
                    post.officer = NOBODY;
                } else if post.car == NOBODY || (fleet.dead)(post.officer) {
                    // An occupied or streamed-out car no longer anchors the post. Its
                    // officer may still be standing in plain view.
                    Self::retire(
                        plan.view.unwrap_or(cleanup),
                        NOBODY,
                        post.officer,
                        fleet,
                        out,
                    );
                    post.officer = NOBODY;
                }
                post.live = (post.car != NOBODY).then(|| {
                    let [x, y, z, _] = post.spot.2;
                    let officer = if post.complete() {
                        (fleet.coords)(post.officer).unwrap_or([f32::NAN; 3])
                    } else {
                        [x, y, z]
                    };
                    ((fleet.coords)(post.car).unwrap_or([f32::NAN; 3]), officer)
                });
            }
            let mut released = Posts::default();
            let _changes = plan.refresh(
                &mut self.posts,
                |post| released.push(*post),
                |post| {
                    if (fleet.vehicle_within)(post.spot.0, 5.0) != Some(false) {
                        Self::delete(post.car, fleet, out);
                        Self::dismiss(post.officer, fleet, out);
                        post.car = NOBODY;
                        post.officer = NOBODY;
                        post.retry = now + 2_000;
                        return;
                    }
                    Self::deploy(post, now, out);
                },
            );
            for post in released {
                Self::delete(post.car, fleet, out);
                Self::dismiss(post.officer, fleet, out);
            }
            for post in self.posts.iter_mut() {
                if !post.complete() || now < post.retry {
                    continue;
                }
                let Some((car, officer)) = post.live else {
                    continue;
                };
                if post.displaced(car, officer) {
                    if plan.return_view(post).is_some() {
                        // If the car moved clear of its spot, check for traffic that has
                        // since filled the opening.
                        if flat(car, post.spot.0) > 5.0
                            && (fleet.vehicle_within)(post.spot.0, 5.0) != Some(false)
                        {
                            post.retry = now + 2_000;
                            continue;
                        }
                        Self::deploy(post, now, out);
                        post.missed = 0;
                        post.live = None;
                    }
                } else if !post.grounded && flat(post.spot.0, plan.path[0]) < 120.0 {
                    // Collision may only stream in as the driver approaches.
                    post.grounded = (fleet.grounded)(post.car) == Some(true);
                    if !post.grounded {
                        out.push(Intent::Settle(post.car));
                    }
                    post.retry = now + 2_000;
                }
            }
        }
        // A car being made is waited for even when the road has ended, and then deleted (one
        // dropped half-made would be left in the street).
        if let Some(p) = self.pending_car {
            let Some((e, _status)) = maker.poll(p.request, p.since, now) else {
                return;
            };
            self.pending_car = None;
            let post = self.posts.position(|q| q.spot == p.spot && q.car == NOBODY);
            let made = e != NOBODY && (fleet.exists)(e);
            if !made {
                // v7 warns: a police car not made.
            } else if let Some(index) = post {
                let state = (index % 5 + 1) as u8;
                out.push(Intent::Settle(e));
                // (Each car a state 1-5 in turn: which lights the bar.)
                out.push(Intent::Look {
                    car: e,
                    state: Some(state),
                });
                self.posts[index].grounded = false;
                self.posts[index].car = e;
                self.posts[index].retry = 0;
            } else {
                Self::retire(cleanup, e, NOBODY, fleet, out);
            }
            return;
        }
        if let Some(p) = self.pending_officer {
            let Some((e, _status)) = maker.poll(p.request, p.since, now) else {
                return;
            };
            self.pending_officer = None;
            let post = self.posts.position(|q| {
                q.spot == p.spot && q.car != NOBODY && (fleet.exists)(q.car) && q.officer == NOBODY
            });
            let made = e != NOBODY && (fleet.exists)(e);
            if !made {
                // v7 warns: an officer not made.
            } else if let Some(index) = post {
                out.push(Intent::BlockEvents(e, true));
                out.push(Intent::KeepTask(e, true));
                out.push(Intent::Relation(e));
                out.push(Intent::Loadout(e));
                Self::stand(e, p.spot.2[3], out);
                self.posts[index].officer = e;
                self.posts[index].retry = 0;
            } else {
                Self::retire(cleanup, NOBODY, e, fleet, out);
            }
            return;
        }
        // Complete the nearest pair before starting another. Back off a failed slot without
        // starving any of the others.
        if !self.active || !spawn_allowed(maker.table()) {
            return;
        }
        let Some(survey) = self.view else {
            return;
        };
        let Some(index) = survey.next_post(&self.posts, now) else {
            return;
        };
        let spot = self.posts[index].spot;
        // Check both actor positions again before starting either request. Only sample for
        // a pending assignment, never for an idle fleet. The camera can turn between road
        // surveys and while a car is being made: read its yaw at the instant of the request.
        let view = View {
            eye: pos,
            camera: camera_yaw(camera),
            ..survey
        };
        if !view.can_staff(spot, self.posts[index].secondary) {
            return;
        }
        if self.posts[index].car != NOBODY {
            let [x, y, z, h] = spot.2;
            if let Some(request) = maker.ask_officer(model_key(OFFICER), [x, y, z + 0.3, h]) {
                self.pending_officer = Some(Pending {
                    request,
                    since: now,
                    spot,
                });
            }
            self.posts[index].retry = now + 5_000;
            return;
        }
        if (fleet.vehicle_within)(spot.0, 5.0) != Some(false) {
            self.posts[index].retry = now + 2_000;
            return;
        }
        // Leave room for this vehicle *and* its officer.
        if maker
            .table()
            .is_some_and(|(used, cap)| cap > 0 && used + 2 > cap as i32 - RESERVE_FOR_GAME)
        {
            return;
        }
        // A borrowed patrol car first: its crew taken out, moved onto the spot.
        if let Some(v) = self.borrowed.remove_first() {
            if !(fleet.exists)(v) || (fleet.mission)(v) {
                // A borrowed patrol car is gone.
                return;
            }
            // The assignment is out of view, but the original patrol might have driven into
            // the picture since the first survey.
            let source = (fleet.coords)(v).unwrap_or([f32::NAN; 3]);
            if !view.can_borrow(survey, source) {
                return;
            }
            let seats = (fleet.seats)(v);
            if protected(&seats) {
                return;
            }
            out.push(Intent::MissionEntity(v));
            for o in seats.into_iter().flatten() {
                if o.ped != NOBODY {
                    out.push(Intent::MissionEntity(o.ped));
                    out.push(Intent::DeletePed(o.ped));
                }
            }
            self.posts[index].grounded = false;
            Self::move_car(v, spot, out);
            out.push(Intent::Look {
                car: v,
                state: None,
            });
            self.posts[index].car = v;
            return;
        }
        let (at, h, _) = spot;
        if let Some(request) = maker.ask_car(model_key(RIOT), [at[0], at[1], at[2] + 1.0, h]) {
            self.pending_car = Some(Pending {
                request,
                since: now,
                spot,
            });
        }
        self.posts[index].retry = now + 5_000;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::traffic::drive_end;

    const AHEAD: f32 = 760.0;

    /// A recorded road set as v7's tests set it, without the recording rules.
    fn road(points: &[Point]) -> RecentRoad {
        let mut r = RecentRoad::default();
        r.points[..points.len()].copy_from_slice(points);
        r.len = points.len();
        r
    }

    fn boulevard(y: f32) -> Plan {
        surveyed(y, AHEAD, 100.)
    }

    fn surveyed(y: f32, length: f32, width: f32) -> Plan {
        let mut p = Plan {
            path: [[0., y, 0.], [0., y + length, 0.]],
            ..Plan::default()
        };
        // Northbound road, through junctions every 50 m on both sides.
        p.survey(|[x, y, z]| {
            if x.abs() > width {
                return None;
            }
            let cross = (y / 50.).round() * 50.;
            Some(if x.abs() < (cross - y).abs() {
                [0., y, z]
            } else {
                [x, cross, z]
            })
        });
        p
    }

    fn staffed(posts: &mut Posts) {
        for (i, post) in posts.iter_mut().enumerate() {
            post.car = [1, i as u64];
            post.officer = [2, i as u64];
        }
    }

    #[test]
    fn the_models_and_constants_are_v7s() {
        assert_eq!(model_key(RIOT), RIOT_KEY);
        assert_eq!(model_key(OFFICER), OFFICER_KEY);
        assert_eq!(
            (MAX_BLOCKS, LANE as usize, VAN_CLEARANCE as usize),
            (20, 14, 16)
        );
        assert_eq!(
            (VIEW_DISTANCE, JUNCTION_SIDE, HAZARD_DISTANCE),
            (375., 52., 90.)
        );
    }

    #[test]
    fn the_camera_yaw_is_normalised_and_the_table_guarded() {
        assert_eq!(camera_yaw(Some(0.5)), Some(0.5));
        assert_eq!(camera_yaw(Some(180.0)), Some(180.0f32.to_radians()));
        assert_eq!(camera_yaw(Some(f32::NAN)), None);
        assert_eq!(camera_yaw(None), None);
        assert!(spawn_allowed(None));
        assert!(spawn_allowed(Some((0, 0))));
        assert!(spawn_allowed(Some((279, 400))));
        assert!(!spawn_allowed(Some((280, 400))));
        assert!(!spawn_allowed(Some((400, 400))));
    }

    #[test]
    fn second_rows_require_continuous_arms_and_yield_to_new_junctions() {
        let short = surveyed(0., 310., 100.);
        assert_eq!((short.primary, short.spots.len()), (12, 20));
        let blocked = surveyed(0., 310., 27.);
        assert_eq!((blocked.primary, blocked.spots.len()), (12, 12));
        let mut posts = Posts::default();
        short.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        staffed(&mut posts);
        assert!(posts.iter().all(|p| !short.in_traffic(p.spot.0)));
        assert_eq!(
            short.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
            (0, 0, 0)
        );
        let more = boulevard(0.);
        let mut reused = Vec::new();
        let changes = more.refresh(&mut posts, |_| unreachable!(), |post| reused.push(post.car));
        assert_eq!(changes, (8, 8, 8));
        assert_eq!(reused.len(), 8);
        assert_eq!(posts.len(), MAX_BLOCKS);
        assert!(
            posts
                .iter()
                .all(|p| p.complete() && !p.secondary && p.spot.0[0].abs() < 20.)
        );
        assert_eq!(
            more.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
            (0, 0, 0)
        );
    }

    #[test]
    fn twenty_staffed_posts_roll_forward_without_replacing_the_visible_pairs() {
        let first = boulevard(0.);
        assert!(first.spots.len() >= 20);
        let mut posts = Posts::default();
        assert_eq!(
            first.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
            (MAX_BLOCKS, 0, 0)
        );
        staffed(&mut posts);
        assert!(posts.iter().all(|p| first.safe(p.spot, p.secondary)));
        assert_eq!(
            first.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
            (0, 0, 0)
        );
        let mut moved = Vec::new();
        let (new, old, recycled) = boulevard(180.).refresh(
            &mut posts,
            |_| unreachable!(),
            |post| {
                assert!(post.spot.0[1] > 500.);
                moved.push(post.car);
            },
        );
        assert_eq!(new, old);
        assert!(old > 0 && old < MAX_BLOCKS);
        assert_eq!(posts.len(), MAX_BLOCKS);
        assert_eq!(recycled, old);
        assert_eq!(moved.len(), recycled);
        assert!(
            posts
                .iter()
                .all(|p| p.car[1] == p.officer[1] && p.complete())
        );
        for i in 0..MAX_BLOCKS {
            assert_eq!(posts.iter().filter(|p| p.car == [1, i as u64]).count(), 1);
        }
        assert_eq!(
            Plan::default().refresh(&mut posts, |_| {}, |_| unreachable!()),
            (0, MAX_BLOCKS, 0)
        );
    }

    #[test]
    fn turn_retires_side_road_that_becomes_the_players_lane() {
        // He turned east at the first junction: the stretch now runs from (0, 50) east.
        let next = Plan {
            path: [[0., 50., 0.], [100., 50., 0.]],
            ..Plan::default()
        };
        let mut posts = Posts::default();
        boulevard(0.).refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert!(posts.iter().any(|p| next.in_traffic(p.spot.0)));
        let (_, retired, _) = next.refresh(&mut posts, |_| {}, |_| unreachable!());
        assert!(retired > 0);
        assert!(
            posts
                .iter()
                .all(|p| next.safe(p.spot, p.secondary) && !next.in_traffic(p.spot.0))
        );
        assert!(posts.iter().any(|p| p.spot.0[0] < 0. && p.spot.0[1] == 50.));
    }

    #[test]
    fn displaced_officers_and_cars_are_distinct_from_normal_grounding() {
        let post = Post {
            spot: ([30., 90., 2.], 180., [27., 90., 2., 270.]),
            car: [1; 2],
            officer: [2; 2],
            retry: 0,
            grounded: true,
            secondary: false,
            missed: 0,
            live: None,
        };
        assert!(!post.displaced([30., 90., 3.], [27., 90., 3.]));
        assert!(post.displaced([37., 90., 3.], [27., 90., 3.]));
        assert!(post.displaced([30., 90., 3.], [27., 82., 3.]));
        assert!(post.displaced([30., 90., -5.], [27., 90., 3.]));
        let observed = Post {
            live: Some(([31., 91., 2.], [28., 90., 2.])),
            ..post
        };
        assert_eq!(
            observed.observed(),
            ([31., 91., 2.], 180., [28., 90., 2., 270.])
        );
    }

    #[test]
    fn incomplete_pairs_cannot_be_recycled_or_respawn_in_front_of_driver() {
        let mut posts = Posts::default();
        boulevard(0.).refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        posts[0].car = [4, 5];
        let mut retired = Vec::new();
        let (_, old, moved) = boulevard(180.).refresh(
            &mut posts,
            |post| retired.push(post.car),
            |_| unreachable!(),
        );
        assert_eq!(moved, 0);
        assert_eq!(retired.len(), old);
        assert!(retired.contains(&[4, 5]));
        let mut plan = boulevard(0.);
        plan.spots.clear();
        plan.spots.push(([18., 15., 0.], 180., [15., 15., 0., 90.]));
        posts.clear();
        assert_eq!(
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
            (0, 0, 0)
        );
        assert!(!plan.in_traffic([0., 38., 12.]));
    }

    #[test]
    fn visible_side_street_survives_turns_and_needs_three_unseen_samples() {
        let mut p = boulevard(0.);
        let mut posts = Posts::default();
        p.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        posts.truncate(1);
        posts[0].car = [1; 2];
        posts[0].officer = [2; 2];
        let old = posts[0].spot;
        let v = View {
            eye: [0., -120., 0.],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        p.path = [v.eye, [600., -120., 0.]];
        p.view = Some(v);
        p.spots.clear();
        p.spots.push(([105., -69., 0.], 0., [105., -72., 0., 0.]));
        p.primary = 1;
        for _ in 0..4 {
            p.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
            assert_eq!(posts[0].spot, old);
        }
        posts.truncate(1);
        p.spots.clear();
        p.view = Some(View {
            camera: Some(core::f32::consts::PI),
            ..v
        });
        for _ in 0..2 {
            p.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
            assert_eq!(posts[0].spot, old);
        }
        p.spots.clear();
        p.spots.push(([105., -69., 0.], 0., [105., -72., 0., 0.]));
        let changes = p.refresh(&mut posts, |_| unreachable!(), |_| {});
        assert_eq!(changes, (1, 1, 1));
        assert_eq!(posts[0].spot, p.spots.list[0]);
    }

    #[test]
    fn borrowing_a_patrol_checks_its_source_before_and_after_a_pan() {
        let survey = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let pan = View {
            eye: [0., 6., 0.],
            camera: Some(core::f32::consts::FRAC_PI_2),
            ..survey
        };
        let destination = ([140., -140., 0.], 0., [140., -137., 0., 0.]);
        assert!(survey.can_place(destination) && pan.can_place(destination));
        assert!(!pan.can_borrow(survey, [0., 154., 0.]));
        assert!(!pan.can_borrow(survey, [-150., 0., 0.]));
        assert!(!pan.can_borrow(survey, [32., -11., 0.]));
        assert!(pan.can_borrow(survey, [200., -140., 0.]));
        assert!(!pan.can_borrow(survey, [f32::NAN; 3]));
        assert!(
            !View {
                eye: [f32::NAN; 3],
                ..pan
            }
            .can_borrow(survey, destination.0)
        );
    }

    #[test]
    fn ending_a_fare_keeps_visible_pairs_and_late_solo_results() {
        let view = View {
            eye: [0.; 3],
            camera: Some(0.),
            vehicle: None,
            moving: false,
        };
        let facing = Some([0., 185., 0.]);
        let behind = Some([0., -190., 0.]);
        assert!(view.keep_in_sight(behind, facing));
        assert!(view.keep_in_sight(facing, behind));
        assert!(view.keep_in_sight(None, facing));
        assert!(view.keep_in_sight(Some([0., -40., 0.]), None));
        assert!(!view.keep_in_sight(behind, behind));
        assert!(!view.keep_in_sight(None, None));
    }

    #[test]
    fn orphan_cleanup_follows_the_live_camera_and_the_officers_position() {
        let forward = View {
            eye: [0.; 3],
            vehicle: None,
            camera: Some(0.),
            moving: false,
        };
        let reversed = View {
            camera: Some(core::f32::consts::PI),
            ..forward
        };
        let at = Some([2., -135., 0.]);
        assert!(!forward.keep_in_sight(None, at));
        assert!(reversed.keep_in_sight(None, at));
        assert!(
            View {
                camera: None,
                ..forward
            }
            .keep_in_sight(None, at)
        );
        assert!(forward.keep_in_sight(None, Some([2., -95., 0.])));
    }

    #[test]
    fn camera_pan_during_creation_preserves_only_the_requested_car() {
        let view = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let spot = ([-150., 0., 0.], 0., [-147., 0., 0., 0.]);
        assert!(view.can_place(spot));
        let pan = View {
            camera: Some(core::f32::consts::FRAC_PI_2),
            ..view
        };
        assert!(!pan.can_place(spot));
        let mut plan = Plan {
            view: Some(pan),
            path: [view.eye, [0., 500., 0.]],
            pending_car: Some(spot),
            ..Plan::default()
        };
        let pending = Post::new(spot, false);
        let other = ([-195., 0., 0.], 0., [-192., 0., 0., 0.]);
        let mut posts = Posts::default();
        posts.push(pending);
        posts.push(Post::new(other, pending.secondary));
        let mut released = Vec::new();
        plan.refresh(&mut posts, |p| released.push(p.spot), |_| unreachable!());
        assert_eq!(released, [other]);
        assert_eq!(posts.len(), 1);
        assert_eq!(posts[0].spot, spot);
        plan.pending_car = None;
        posts[0].car = [1; 2];
        plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert_eq!(posts[0].missed, 0);
        plan.view = Some(view);
        for i in 1..=2 {
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
            assert_eq!(posts[0].missed, i);
        }
        plan.refresh(&mut posts, |p| released.push(p.spot), |_| unreachable!());
        assert_eq!(released, [other, spot]);
        assert!(posts.is_empty());
        // A turn onto the actual side road must still clear the lane.
        let lane = ([0., 45., 0.], 0., [3., 45., 0., 0.]);
        plan.pending_car = Some(lane);
        posts.push(Post::new(lane, pending.secondary));
        plan.refresh(&mut posts, |p| released.push(p.spot), |_| unreachable!());
        assert_eq!(released.last(), Some(&lane));
        assert!(posts.is_empty());
    }

    #[test]
    fn a_displaced_pair_cannot_disappear_while_either_actor_is_still_in_view() {
        let view = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let plan = Plan {
            view: Some(view),
            path: [view.eye, [0., 500., 0.]],
            ..Plan::default()
        };
        let spot = ([-150., 0., 0.], 0., [-147., 0., 0., 0.]);
        assert!(view.can_place(spot));
        let mut posts = Posts::default();
        posts.push(Post {
            spot,
            secondary: true,
            car: [1; 2],
            officer: [2; 2],
            retry: 0,
            grounded: true,
            missed: 2,
            live: None,
        });
        for live in [
            (spot.0, [-147., 25., 0.]),
            ([-90., 0., 0.], [-147., 0., 0.]),
            (spot.0, [f32::NAN; 3]),
        ] {
            posts[0].live = Some(live);
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
            assert_eq!(posts[0].missed, 0);
            posts[0].live = None;
            for i in 1..=2 {
                plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
                assert_eq!(posts[0].missed, i);
            }
        }
        // A patrol knocked directly into the travel lane is the exception.
        posts[0].live = Some(([0., 50., 0.], [-147., 0., 0.]));
        let mut released = false;
        plan.refresh(&mut posts, |_| released = true, |_| unreachable!());
        assert!(released && posts.is_empty());
    }

    #[test]
    fn displaced_post_return_requires_a_clear_approach_and_two_unseen_actors() {
        let v = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let mut p = Plan {
            path: [v.eye, [0., 500., 0.]],
            view: Some(v),
            ..Plan::default()
        };
        let mut post = Post {
            spot: ([-150., 0., 0.], 0., [-147., 0., 0., 0.]),
            secondary: true,
            car: [1; 2],
            officer: [2; 2],
            retry: 0,
            grounded: true,
            missed: 3,
            live: Some(([-158., 0., 0.], [-151., 0., 0.])),
        };
        assert!(p.return_view(&post).is_some());
        post.missed = 2;
        assert!(p.return_view(&post).is_none());
        post.missed = 3;
        post.live = Some(([-158., 0., 0.], [-147., 30., 0.]));
        assert!(p.return_view(&post).is_none());
        post.live = Some(([-158., 0., 0.], [-151., 0., 0.]));
        // The nose and camera still point north as the route turns west.
        p.path = [v.eye, [-500., 0., 0.]];
        assert!(v.can_place(post.spot));
        assert!(p.return_view(&post).is_none());
    }

    #[test]
    fn primary_junction_waits_for_both_members_of_a_safe_reserve_to_leave_view() {
        let v = View {
            eye: [150., 120., 0.],
            vehicle: None,
            camera: Some(0.),
            moving: false,
        };
        let junction = ([35., 50., 0.], 0., [32., 50., 0., 0.]);
        let mut plan = Plan {
            path: [[0.; 3], [0., 500., 0.]],
            view: Some(v),
            ..Plan::default()
        };
        plan.spots.push(junction);
        plan.primary = 1;
        let mut posts = Posts::default();
        for _ in 0..MAX_BLOCKS {
            posts.push(Post {
                spot: ([30., 250., 0.], 0., [27., 250., 0., 0.]),
                car: [1; 2],
                officer: [2; 2],
                retry: 0,
                grounded: true,
                secondary: false,
                missed: 0,
                live: None,
            });
        }
        let reserve = ([-60., 144., 0.], 0., [-60., 147., 0., 0.]);
        posts[0].spot = reserve;
        posts[0].secondary = true;
        assert!(plan.safe(reserve, true) && plan.candidate(junction, false));
        assert!(!v.protected(reserve.0) && v.protected([-60., 147., 0.]));
        let away = View {
            camera: Some(-core::f32::consts::FRAC_PI_2),
            ..v
        };
        // A quick look back at the officer must restart the count.
        for view in [v, away, away, v, away, away] {
            plan.view = Some(view);
            assert_eq!(
                plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
                (0, 0, 0)
            );
            assert_eq!(posts[0].spot, reserve);
        }
        assert_eq!(
            plan.refresh(&mut posts, |_| unreachable!(), |_| {}),
            (1, 1, 1)
        );
        assert_eq!(posts.last().unwrap().spot, junction);
    }

    #[test]
    fn reserve_waiting_for_an_officer_rechecks_the_return_lane() {
        let eye = [0., 0., 0.];
        let spot = ([4., -180., 0.], 0., [7., -180., 0., 0.]);
        let view = View {
            eye,
            camera: Some(0.),
            vehicle: Some(0.),
            moving: true,
        };
        let recent = [[0., -209., 0.], [0., -163., 0.]];
        let mut plan = Plan {
            view: Some(view),
            path: [eye, [0., 500., 0.]],
            recent: road(&recent),
            ..Plan::default()
        };
        assert!(view.can_place(spot) && plan.safe(spot, true) && plan.on_return_lane(spot, true));
        let mut posts = Posts::default();
        posts.push(Post {
            spot,
            secondary: true,
            car: [1; 2],
            officer: [0; 2],
            retry: 0,
            grounded: true,
            missed: 0,
            live: None,
        });
        plan.pending_officer = Some(spot);
        plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert_eq!(posts[0].missed, 0);
        plan.pending_officer = None;
        plan.view = Some(View {
            camera: Some(core::f32::consts::PI),
            ..view
        });
        plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert_eq!(posts[0].missed, 0);
        plan.view = Some(view);
        for count in 1..=2 {
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
            assert_eq!(posts[0].missed, count); // no new officer request
        }
        let mut retired = Vec::new();
        plan.refresh(&mut posts, |p| retired.push(p.spot), |_| unreachable!());
        assert_eq!(retired, [spot]);
        assert!(posts.is_empty());
    }

    #[test]
    fn chauffeur_departure_keeps_the_nearby_return_street_open() {
        // 205227-463. The chauffeur faced southwest at the curb, then doubled back north
        // through all five of these reserve positions.
        let eye = [-1062.23, -2028.09, 2.28];
        let marker = [-345., 2228., 0.];
        let view = View {
            eye,
            camera: Some(-2.01079),
            vehicle: Some(2.64),
            moving: false,
        };
        let mut plan = Plan {
            view: Some(view),
            path: [eye, drive_end(eye, marker, None, view.vehicle)],
            recent: road(&[eye]),
            ..Plan::default()
        };
        let lane = [
            (
                [-1183.33, -1917.76, 2.85],
                202.,
                [-1180.54, -1916.65, 2.85, 0.],
            ),
            (
                [-1194.01, -1980.93, 2.31],
                175.,
                [-1191.02, -1981.19, 2.31, 0.],
            ),
            (
                [-1190.72, -1958.38, 2.72],
                198.,
                [-1187.87, -1957.43, 2.72, 0.],
            ),
            (
                [-1205.89, -2059.21, 2.27],
                131.,
                [-1203.93, -2061.47, 2.27, 0.],
            ),
            (
                [-1200.87, -2025.52, 2.21],
                126.,
                [-1199.09, -2027.94, 2.21, 0.],
            ),
        ];
        // 061919. The next sweep placed officers just beyond 180 m on the very same road,
        // then had to remove them in view.
        let farther = [
            (
                [-1185.22, -1881.87, 2.91],
                0.,
                [-1182.60, -1880.41, 2.91, 0.],
            ),
            (
                [-1137.18, -1847.81, 2.55],
                0.,
                [-1134.26, -1848.48, 2.55, 0.],
            ),
            (
                [-1126.95, -1815.30, 2.64],
                0.,
                [-1124.34, -1816.78, 2.64, 0.],
            ),
        ];
        assert!(lane.iter().all(|&p| plan.candidate(p, true)));
        plan.facing_away = view.facing_away(marker);
        assert!(
            plan.facing_away
                && !View {
                    vehicle: None,
                    ..view
                }
                .facing_away(marker)
        );
        assert!(lane.iter().all(|&p| !plan.candidate(p, true)));
        for p in lane.into_iter().chain(farther) {
            plan.spots.push(p);
        }
        let distant = ([-1442., -2028., 2.], 0., [-1445., -2028., 2., 0.]);
        plan.spots.push(distant);
        let mut posts = Posts::default();
        plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert_eq!(posts.iter().map(|p| p.spot).collect::<Vec<_>>(), [distant]);
        // Pulling farther away cannot immediately reopen the original curb.
        plan.path = [
            [-1122.39, -2093.36, 3.03],
            drive_end([-1122.39, -2093.36, 3.03], marker, None, view.vehicle),
        ];
        plan.recent = road(&[eye, plan.path[0]]);
        assert!(flat(plan.path[0], lane[0].0) > 2. * HAZARD_DISTANCE);
        assert!(plan.on_return_lane(lane[0], true));
        assert!(!plan.on_return_lane(lane[0], false));
    }

    #[test]
    fn turning_north_does_not_reopen_the_street_mid_corner() {
        let marker = [-345., 2228., 0.];
        let eye = [-1204.14, -2147.46, 3.74];
        let road = [[-1062.18, -2027.96, 2.28], [-1192.9, -2148.69, 3.69], eye];
        let view = View {
            eye,
            vehicle: Some(1.1),
            camera: Some(1.64457),
            moving: true,
        };
        assert!(!view.facing_away(marker));
        let plan = Plan {
            path: [eye, drive_end(eye, marker, Some(road[1]), view.vehicle)],
            view: Some(view),
            recent: self::road(&road),
            facing_away: view.returning(marker, &road),
            ..Plan::default()
        };
        let spot = ([-1205.5, -2012.9, 2.23], 0., [-1206.37, -2015.77, 2.23, 0.]);
        assert!(plan.on_return_lane(spot, true));
        assert!(!plan.on_return_lane(spot, false));
        let back = View {
            eye: [-1192.84, -1971.12, 3.13],
            vehicle: Some(0.),
            ..view
        };
        assert!(!back.returning(marker, &road));
    }

    #[test]
    fn a_hairpin_can_put_the_recent_lane_ahead_of_the_vehicle() {
        let eye = [-1210.62, -2139.81, 3.75];
        let marker = [-345., 2228., 0.];
        let view = View {
            eye,
            vehicle: Some(0.46),
            camera: Some(0.94379),
            moving: true,
        };
        let spot = (
            [-1100.80, -2073.33, 1.85],
            48.,
            [-1102.81, -2075.55, 1.85, 0.],
        );
        let mut plan = Plan {
            view: Some(view),
            path: [eye, drive_end(eye, marker, None, view.vehicle)],
            facing_away: view.facing_away(marker),
            ..Plan::default()
        };
        assert!(!plan.facing_away && plan.clearance(spot.0).1 > 0.);
        assert!(plan.candidate(spot, true));
        plan.recent = road(&[[-1093.11, -2062.71, 2.16], [-1101.74, -2073.14, 2.50]]);
        assert!(!plan.candidate(spot, true));
        for point in &mut plan.recent.points {
            point[2] += 7.;
        }
        assert!(
            plan.candidate(spot, true),
            "a different level is still clear"
        );
    }

    #[test]
    fn reroute_keeps_the_recent_furia_lane_open_for_a_u_turn() {
        // Run 114612-029: the player had passed this reserve only 14 s earlier. Its car was
        // 7.2 m from the driven lane, 242 m behind.
        let eye = [891.64, -1202.04, 7.72];
        let view = View {
            eye,
            camera: Some(0.27856),
            vehicle: Some(0.27856),
            moving: true,
        };
        let spot = ([950.91, -1436.25, 3.83], 17., [948.04, -1437.12, 3.83, 0.]);
        let mut plan = Plan {
            path: [
                eye,
                drive_end(eye, [653.5, -640.5, 14.3], None, view.vehicle),
            ],
            view: Some(view),
            ..Plan::default()
        };
        assert!(plan.candidate(spot, true));
        for pos in [
            [947.01, -1449.57, 4.02],
            [941.26, -1428.03, 4.11],
            [926.91, -1374.21, 4.40],
            [921.78, -1350.99, 4.08],
            [910.63, -1304.02, 3.92],
            [901.63, -1251.02, 5.05],
            eye,
        ] {
            plan.recent.record(pos);
        }
        assert!(!plan.candidate(spot, true));
        let empty = Post::new(spot, true);
        let mut posts = Posts::default();
        posts.push(empty);
        plan.refresh(&mut posts, |p| assert!(!p.complete()), |_| unreachable!());
        assert!(
            posts.is_empty(),
            "an unstaffed slot must not be filled on the return lane"
        );
        plan.pending_car = Some(spot);
        posts.push(empty);
        plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert_eq!(posts.len(), 1);
        plan.pending_car = None;
        plan.view = Some(View {
            camera: Some(core::f32::consts::PI),
            ..view
        });
        posts[0] = Post {
            car: [1; 2],
            officer: [2; 2],
            missed: 2,
            ..empty
        };
        plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert_eq!((posts[0].spot, posts[0].missed), (spot, 0));
    }

    #[test]
    fn rear_reserves_check_both_actors_and_interpolated_road_height() {
        let view = View {
            eye: [0.; 3],
            camera: Some(0.),
            vehicle: Some(0.),
            moving: true,
        };
        let mut plan = Plan {
            path: [view.eye, [0., 500., 0.]],
            view: Some(view),
            ..Plan::default()
        };
        plan.recent = road(&[[0., -190., 2.], [0., -130., 10.]]);
        let spot = |x: f32, z: f32| ([x, -160., z], 0., [x - 3., -160., z, 0.]);
        assert!(!plan.candidate(spot(8., 6.), true)); // on the ramp
        assert!(!plan.candidate(spot(16.5, 6.), true)); // only the officer intrudes
        assert!(plan.candidate(spot(18., 6.), true)); // clear beside it
        assert!(plan.candidate(spot(8., 0.), true)); // under the ramp
        plan.recent = road(&[[0., -190., 0.], [0., -130., 0.]]);
        assert!(plan.candidate(spot(8., 6.), true)); // above the road
        let ahead = ([160., 20., 0.], 0., [157., 20., 0., 0.]);
        plan.recent = road(&[[160., 0., 0.], [160., 40., 0.]]);
        plan.view = Some(View {
            camera: Some(core::f32::consts::PI),
            ..view
        });
        assert!(
            plan.candidate(ahead, true),
            "forward deployment must not change"
        );
    }

    #[test]
    fn recent_road_is_bounded_and_never_bridges_a_teleport() {
        let mut road = RecentRoad::default();
        for i in 0..=200 {
            road.record([0., i as f32 * 2., 3.]);
        }
        assert_eq!(road.as_slice()[0], [0., 80., 3.]);
        assert!(road.len <= RECENT_CAP);
        for _ in 0..200 {
            road.record([0., 400.5, 3.]);
        }
        assert_eq!(road.len, 161);
        road.record([0., 600., 3.]);
        assert_eq!(road.as_slice(), [[0., 600., 3.]]);
        road.record([0., 600., 13.]);
        assert_eq!(road.as_slice(), [[0., 600., 13.]]);
        road.record([f32::NAN; 3]);
        assert!(road.as_slice().is_empty());
    }

    #[test]
    fn merge_recorded_in_225640_stays_open_even_with_camera_turned_away() {
        for (eye, angle, at) in [
            ([965., -1520., 6.], 25.8_f32, [944., -1411., 5.]),
            ([965., -1520., 6.], 25.8, [929., -1375., 5.]),
            ([864., -1090., 18.], 15., [684., -662., 14.]),
            ([878., -1142., 13.], 14., [661., -657., 14.]),
            ([954., -1466., 4.], 17., [731., -758., 10.]),
        ] {
            let view = View {
                eye,
                vehicle: Some(angle.to_radians()),
                camera: Some(core::f32::consts::PI),
                moving: true,
            };
            let spot = (at, 0., [at[0] + 3., at[1], at[2], 0.]);
            assert!(!view.can_place(spot));
            let plan = Plan {
                view: Some(view),
                path: [eye, drive_end(eye, [-183., 2346., 0.], None, view.vehicle)],
                ..Plan::default()
            };
            let mut posts = Posts::default();
            posts.push(Post {
                spot,
                secondary: true,
                car: [1; 2],
                officer: [2; 2],
                retry: 0,
                grounded: true,
                missed: 2,
                live: None,
            });
            plan.refresh(&mut posts, |_| {}, |_| unreachable!());
            assert!(
                posts.is_empty(),
                "an offscreen ramp obstruction was recycled in place"
            );
        }
    }

    #[test]
    fn survey_excludes_camera_and_car_lane_before_filling_twenty() {
        let v = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let mut p = Plan {
            path: [v.eye, drive_end(v.eye, [0., 1000., 0.], None, v.vehicle)],
            view: Some(v),
            ..Plan::default()
        };
        p.survey(|[x, y, z]| {
            let cross = (y / 50.).round() * 50.;
            Some(if x.abs() < (cross - y).abs() {
                [0., y, z]
            } else {
                [x, cross, z]
            })
        });
        assert_eq!(p.spots.len(), MAX_BLOCKS);
        // A full fleet of rear reserves alone left the driver with no officers to pass in
        // 183606. Cover both sides of the road ahead.
        for side in [-1., 1.] {
            assert!(
                p.spots.list[..p.primary]
                    .iter()
                    .any(|s| s.0[0] * side >= 32. && s.0[1] > VIEW_DISTANCE)
            );
        }
        for (i, &spot) in p.spots.iter().enumerate() {
            let [x, y, z, _] = spot.2;
            assert!(v.can_staff(spot, i >= p.primary) && !p.in_traffic(spot.0));
            assert!(!v.protected(spot.0) && !v.protected([x, y, z]));
            if i >= p.primary {
                assert!(v.can_place(spot));
            }
        }
        assert!(v.protected([50., 200., 0.]));
        assert!(v.protected([0., -80., 0.]));
        assert!(!v.can_place(([12., 500., 0.], 0., [9., 500., 0., 0.])));
        let side = View {
            camera: Some(core::f32::consts::FRAC_PI_2),
            ..v
        };
        assert!(side.protected([-245., 0., 0.]));
        assert!(!side.protected([245., 0., 0.]));
        assert!(View { camera: None, ..v }.protected([0., -300., 0.]));
    }

    #[test]
    fn distant_posts_require_a_through_road_and_a_connected_level_side_street() {
        let v = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let survey = |ends: bool, gap: bool, raised: bool| {
            let mut p = Plan {
                path: [v.eye, [0., 600., 0.]],
                view: Some(v),
                ..Plan::default()
            };
            p.survey(|[x, y, z]| {
                if x.abs() < 5. {
                    return (!ends || y <= 450.).then_some([0., y, z]);
                }
                if gap && x.abs() < 25. {
                    return None;
                }
                Some([x, 450., if raised && x.abs() < 25. { z + 6. } else { z }])
            });
            p
        };
        assert_eq!(survey(true, false, false).primary, 0);
        assert_eq!(survey(false, true, false).primary, 0);
        assert_eq!(survey(false, false, true).primary, 0);
        let mut plan = survey(false, false, false);
        assert_eq!(plan.primary, 2);
        let spot = plan.spots.list[0];
        assert!(
            !plan.candidate(spot, true),
            "reserve cannot bypass the merge cone"
        );
        let mut posts = Posts::default();
        plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert!(posts.iter().any(|p| p.spot == spot && !p.secondary));
        // Turning the nose onto the placement disqualifies it even if the last recorded
        // movement was straight through the junction.
        let nose = (-spot.0[0]).atan2(spot.0[1]);
        plan.view = Some(View {
            vehicle: Some(nose),
            ..v
        });
        assert!(!plan.candidate(spot, false));
        assert!(!plan.view.unwrap().can_staff(spot, false));
        let near = View {
            eye: [0., 150., 0.],
            ..v
        };
        assert!(!near.can_staff(spot, false));
        plan.view = Some(near);
        plan.spots.clear();
        posts.retain_mut(|p| p.spot == spot);
        posts[0].car = [1; 2];
        posts[0].officer = [2; 2];
        for _ in 0..4 {
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
            assert_eq!(posts[0].missed, 0);
        }
    }

    #[test]
    fn staffed_junction_survives_the_radial_boundary_but_not_a_turn_into_its_lane() {
        let spot = ([39., 500., 0.], 0., [36., 500., 0., 0.]);
        let mut posts = Posts::default();
        posts.push(Post {
            spot,
            secondary: false,
            car: [1; 2],
            officer: [2; 2],
            retry: 0,
            grounded: true,
            missed: 22,
            live: None,
        });
        let survey = |x: f32, y: f32| {
            let v = View {
                eye: [x, y, 0.],
                camera: Some(0.),
                vehicle: Some(0.),
                moving: true,
            };
            Plan {
                path: [v.eye, [x, y + 760., 0.]],
                view: Some(v),
                ..Plan::default()
            }
        };
        assert!(survey(0., 0.).candidate(spot, false));
        for (x, y) in [(-21., 50.), (-21., 60.), (-21., 70.), (0., 126.)] {
            let plan = survey(x, y);
            assert!(!plan.candidate(spot, false));
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
            assert_eq!(posts[0].spot, spot);
            assert!(posts[0].missed >= 3);
        }
        let mut turning = posts;
        survey(36., 80.).refresh(&mut turning, |_| {}, |_| unreachable!());
        assert!(turning.is_empty());
        survey(0., 130.).refresh(&mut posts, |_| unreachable!(), |_| unreachable!());
        assert_eq!(posts[0].missed, 0);
    }

    #[test]
    fn full_queue_yields_only_unstarted_reserves_and_staffs_the_new_junction_first() {
        let v = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let corner = ([34., 450., 0.], 0., [31., 450., 0., 270.]);
        let mut plan = Plan {
            view: Some(v),
            path: [v.eye, [0., 600., 0.]],
            ..Plan::default()
        };
        plan.spots.push(corner);
        plan.primary = 1;
        let mut posts = Posts::default();
        for i in 0..MAX_BLOCKS {
            let x = 120. + 24. * (i % 10) as f32;
            let y = -120. - 24. * (i / 10) as f32;
            posts.push(Post {
                spot: ([x, y, 0.], 0., [x - 3., y, 0., 270.]),
                secondary: true,
                car: [0; 2],
                officer: [0; 2],
                retry: 0,
                grounded: false,
                missed: 0,
                live: None,
            });
        }
        let pending = posts.last().unwrap().spot;
        plan.pending_car = Some(pending);
        assert_eq!(
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
            (1, 1, 0)
        );
        assert_eq!(posts.len(), MAX_BLOCKS);
        assert!(posts.iter().any(|p| p.spot == pending));
        let next = v.next_post(&posts, 10).unwrap();
        assert_eq!(posts[next].spot, corner);
        posts[0].car = [1; 2];
        assert_eq!(v.next_post(&posts, 10), Some(0));
        posts[0].retry = 20;
        assert_eq!(v.next_post(&posts, 10), Some(next));
    }

    #[test]
    fn a_broken_interchange_cannot_consume_unbounded_junction_probes() {
        let v = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let mut plan = Plan {
            view: Some(v),
            path: [v.eye, [0., AHEAD, 0.]],
            ..Plan::default()
        };
        let checks = core::cell::Cell::new(0);
        plan.survey(|[x, y, z]| {
            // The road has nodes at every survey point but none before or after those
            // points. Every apparent crossing fails validation.
            if x == 0. && (y.rem_euclid(10.) - 5.).abs() > 1. {
                checks.set(checks.get() + 1);
                return None;
            }
            Some([x, y, z])
        });
        assert_eq!(plan.primary, 0);
        assert_eq!(checks.get(), MAX_BLOCKS * 3);
    }

    #[test]
    fn staffed_corner_tolerates_outward_drift_but_never_moves_into_the_lane() {
        let v = View {
            eye: [-26., 0., 0.],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: true,
        };
        let mut plan = Plan {
            view: Some(v),
            path: [v.eye, [-26., 600., 0.]],
            ..Plan::default()
        };
        let spot = ([34., 450., 0.], 0., [31., 450., 0., 270.]);
        let mut posts = Posts::default();
        posts.push(Post {
            spot,
            car: [1; 2],
            officer: [2; 2],
            grounded: true,
            retry: 0,
            secondary: false,
            missed: 3,
            live: Some((spot.0, [31., 450., 0.])),
        });
        assert!(
            !plan.candidate(spot, false),
            "new placements still require the narrow strip"
        );
        assert_eq!(
            plan.refresh(&mut posts, |_| unreachable!(), |_| unreachable!()),
            (0, 0, 0)
        );
        let nose = (v.eye[0] - spot.0[0]).atan2(spot.0[1] - v.eye[1]);
        plan.view = Some(View {
            vehicle: Some(nose),
            ..v
        });
        assert_eq!(
            plan.refresh(&mut posts, |_| {}, |_| unreachable!()),
            (0, 1, 0)
        );
        assert!(posts.is_empty());
    }

    #[test]
    fn sparse_waterfront_prefers_verified_distant_crossings_to_the_merge() {
        let v = View {
            eye: [0.; 3],
            vehicle: Some(0.),
            camera: Some(0.),
            moving: false,
        };
        let mut plan = Plan {
            view: Some(v),
            path: [[0.; 3], [0., AHEAD, 0.]],
            ..Plan::default()
        };
        plan.survey(|[x, y, z]| (x < -295.).then_some([x, (y / 64.).round() * 64., z]));
        assert_eq!(plan.spots.len(), MAX_BLOCKS);
        assert!(
            plan.spots
                .iter()
                .all(|&s| !plan.approaching(s) && v.can_place(s))
        );
    }

    #[test]
    fn a_stationary_survey_finds_feeders_between_the_original_rows() {
        let v = View {
            eye: [0.; 3],
            camera: Some(0.),
            vehicle: Some(0.),
            moving: false,
        };
        let mut plan = Plan {
            path: [v.eye, [0., AHEAD, 0.]],
            view: Some(v),
            ..Plan::default()
        };
        // Behind the stopped car, midway between the 128 and 160 m rows.
        let road = |[x, y, z]: Point| ((y + 144.).abs() < 3.).then_some([x, -144., z]);
        plan.reserves(road);
        assert!(plan.spots.is_empty());
        plan.reserve_phase = 1;
        plan.reserves(road);
        assert!(!plan.spots.is_empty());
        assert!(
            plan.spots
                .iter()
                .all(|&p| plan.candidate(p, true) && !plan.in_traffic(p.0))
        );
        plan.view = Some(View {
            camera: Some(core::f32::consts::PI),
            ..v
        });
        assert!(!plan.candidate(plan.spots.list[0], true));
    }

    #[test]
    fn quarter_step_feeders_need_no_extra_probes_or_change_to_visibility() {
        let v = View {
            eye: [0.; 3],
            camera: Some(0.),
            vehicle: Some(0.),
            moving: false,
        };
        let mut plan = Plan {
            path: [v.eye, [0., AHEAD, 0.]],
            view: Some(v),
            ..Plan::default()
        };
        // A narrow road between the original and half-step rows. The second node on the
        // same cross street must still be available.
        let feeder = |[x, y, z]: Point| ((y + 136.).abs() < 3.).then_some([x, -136., z]);
        for phase in 0..4 {
            plan.reserve_phase = phase;
            plan.reserves(feeder);
            assert!(plan.spots.is_empty());
        }
        plan.reserve_phase = 4;
        plan.reserves(feeder);
        assert!(!plan.spots.is_empty());
        assert!(
            plan.spots
                .iter()
                .all(|&spot| plan.candidate(spot, true) && !v.protected(spot.0))
        );
        plan.spots.clear();
        plan.view = Some(View {
            camera: Some(core::f32::consts::PI),
            ..v
        });
        plan.reserves(feeder);
        assert!(plan.spots.iter().all(|s| flat(s.0, v.eye) > 375.));
    }

    #[test]
    fn feeder_streets_supply_reserves_without_blocking_the_drivers_road() {
        let mut plan = Plan {
            path: [[0.; 3], [0., AHEAD, 0.]],
            ..Plan::default()
        };
        // A gap around the main avenue means no crossing can be assumed.
        plan.survey(|[x, y, z]| (x.abs() >= 48.).then_some([x, (y / 64.).round() * 64., z]));
        assert_eq!(plan.primary, 0);
        assert_eq!(plan.spots.len(), MAX_BLOCKS);
        assert!(
            plan.spots
                .iter()
                .all(|&p| plan.safe(p, true) && !plan.in_traffic(p.0))
        );
        plan.spots.clear();
        plan.reserves(|[_, y, z]| Some([68., y, z]));
        assert!(
            plan.spots.is_empty(),
            "a parallel road alone cannot serve as a crossing"
        );
        plan.reserves(|[x, y, z]| Some([x, y, z + 18.]));
        assert!(plan.spots.is_empty());
    }

    #[test]
    fn active_marker_uses_vehicle_heading_at_rest_then_tracks_the_driver() {
        // Reproduce the player's 4 km marker without accessing route slots.
        let p = [966., -1519., 6.];
        let end = [-183., 2346., 0.];
        let stopped = drive_end(p, end, None, Some(0.));
        assert_eq!(stopped, [966., -759., 6.]);
        let foot = drive_end(p, end, None, None);
        assert!(foot[0] < p[0] && foot[1] > p[1]);
        assert!((flat(foot, p) - AHEAD).abs() < 0.01);
        assert_eq!(drive_end(p, end, None, Some(f32::NAN)), foot);
        let turned = drive_end(p, end, Some([956., -1519., 6.]), Some(0.));
        assert!((turned[0] - p[0] - AHEAD).abs() < 0.01);
    }

    #[test]
    fn survey_uses_actual_travel_and_skips_overpasses() {
        let pos = [0.; 3];
        let to = [0., 400., 0.];
        let mut plan = Plan {
            path: [pos, drive_end(pos, to, Some([-10., 0., 0.]), Some(0.))],
            ..Plan::default()
        };
        assert!(plan.in_traffic([55., 0., 0.]));
        assert!(!plan.in_traffic([0., 55., 0.]));
        plan.survey(|[x, y, _]| Some([x, y, if y.abs() > 10. { 8. } else { 0. }]));
        assert!(plan.spots.is_empty());
    }

    #[test]
    fn patrols_are_law_road_cars_nearest_first_and_at_most_twenty() {
        let far = Patrol {
            car: [9, 1],
            pos: [500., 0., 0.],
            model: 1,
            law: true,
            mission: false,
            class: 18,
        };
        let mut reported = vec![
            far,
            Patrol {
                car: [1, 1],
                pos: [30., 0., 0.],
                ..far
            },
            Patrol {
                car: [2, 1],
                pos: [20., 0., 0.],
                law: false,
                ..far
            },
            Patrol {
                car: [3, 1],
                pos: [20., 0., 0.],
                mission: true,
                ..far
            },
            Patrol {
                car: [4, 1],
                pos: [20., 0., 0.],
                class: 14,
                ..far
            },
            Patrol {
                car: [5, 1],
                pos: [20., 0., 0.],
                model: RIOT_KEY,
                ..far
            },
            Patrol {
                car: [6, 1],
                pos: [f32::NAN; 3],
                ..far
            },
            Patrol {
                car: NOBODY,
                pos: [20., 0., 0.],
                ..far
            },
            Patrol {
                car: [7, 1],
                pos: [40., 0., 0.],
                ..far
            },
        ];
        for i in 0..30 {
            reported.push(Patrol {
                car: [100 + i, 1],
                pos: [100. + i as f32, 0., 0.],
                ..far
            });
        }
        let fleet = Fleet {
            patrols: &|i| reported.get(i).copied(),
            ..Fleet::default()
        };
        let found = patrols_near([0.; 3], &fleet);
        assert_eq!(found.as_slice().len(), MAX_BLOCKS);
        assert_eq!(found.as_slice()[..3], [[1, 1], [7, 1], [100, 1]]);
        // An equal distance keeps the first reported (a stable sort).
        let tie = [
            Patrol {
                car: [8, 1],
                pos: [50., 0., 0.],
                ..far
            },
            Patrol {
                car: [9, 1],
                pos: [0., 50., 0.],
                ..far
            },
        ];
        let fleet = Fleet {
            patrols: &|i| tie.get(i).copied(),
            ..Fleet::default()
        };
        assert_eq!(patrols_near([0.; 3], &fleet).as_slice(), [[8, 1], [9, 1]]);
        let mut nearest = patrols_near([0.; 3], &fleet);
        assert_eq!(nearest.remove_first(), Some([8, 1]));
        assert_eq!(nearest.remove_first(), Some([9, 1]));
        assert_eq!(nearest.remove_first(), None);
    }
}
