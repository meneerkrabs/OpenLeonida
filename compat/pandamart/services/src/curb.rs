//! shoprides.rs: curb choice, approach watching, rescue detours and boarding checks. Pure
//! decisions, kept as v7 wrote them; the v7 tests sit below.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::convoy;
use crate::{Point as Pos, flat as dist, valid};

/// v7's driver seat index, which the passenger rotation must never pick.
#[cfg(test)]
pub(crate) const FRONT: u64 = u32::MAX as u64;

pub(crate) fn at_recovery_address(pos: Pos, door: Option<Pos>) -> bool {
    door.is_some_and(|p| {
        valid(p) && valid(pos) && dist(pos, p) <= 62. && (pos[2] - p[2]).abs() < 4.
    })
}

pub(crate) fn driving_style(rescue: bool, retry: bool) -> u64 {
    let style = if retry { 0x0010_4083 } else { 786603 };
    // The ambulance can cross a red and push through a vehicle blockade.
    // Keep pedestrian stops and navigation, including on a lane-change retry.
    if rescue {
        style & !(0x80 | 0x01 | 0x04 | 0x08)
    } else {
        style
    }
}

pub(crate) fn pickup_ok(person: Pos, road: Pos) -> bool {
    valid(person) && valid(road) && dist(person, road) < 25.0 && (person[2] - road[2]).abs() < 5.0
}

// A courtyard or rear car park can be beyond the regular chauffeur's
// range. Probe nearby roads too, keeping both the patient and unit at
// street level. Always prefer a local curb to a more distant arrival.
pub(crate) fn rescue_curb(
    from: Pos,
    nearest: Option<Pos>,
    mut find: impl FnMut(Pos) -> Option<Pos>,
) -> Option<Pos> {
    let suitable = |p: &Pos| valid(*p) && (from[2] - p[2]).abs() < 4.0 && dist(from, *p) <= 48.;
    if !valid(from) {
        return None;
    }
    let mut best = nearest.filter(suitable);
    if best.is_some_and(|p| dist(p, from) <= 10.) {
        return best;
    }
    for radius in [12., 28., 44.] {
        for n in 0..8 {
            let (sin, cos) = (n as f32 * std::f32::consts::FRAC_PI_4).sin_cos();
            let query = [from[0] + cos * radius, from[1] + sin * radius, from[2]];
            if let Some(candidate) = find(query).filter(suitable)
                && best.is_none_or(|old| dist(from, candidate) < dist(from, old))
            {
                best = Some(candidate);
            }
        }
        if best.is_some_and(|p| dist(p, from) <= radius) {
            break;
        }
    }
    best
}

// The closest road can be behind the apartments. Prefer an actual opening
// to the courtyard. If none can be verified, keep the ordinary meeting point
// so the player can still walk out. Boarding always checks the stopped truck.
pub(crate) fn patient_curb(
    from: Pos,
    nearest: Option<Pos>,
    avoid: Option<Pos>,
    mut find: impl FnMut(Pos) -> Option<Pos>,
    mut clear: impl FnMut(Pos, Pos) -> bool,
) -> Option<Pos> {
    let mut checked = Vec::new();
    let mut reachable = |p: Pos| {
        if !valid(p)
            || dist(p, from) > 48.
            || (p[2] - from[2]).abs() >= 3.
            || avoid.is_some_and(|last| dist(last, p) < 12.)
        {
            return false;
        }
        if dist(p, from) <= 12. {
            return true;
        }
        if let Some((_, ok)) = checked.iter().find(|(q, _)| dist(*q, p) < 0.5) {
            return *ok;
        }
        let ok = open_access(from, p, &mut clear);
        checked.push((p, ok));
        ok
    };
    let fallback = if avoid.is_none() {
        rescue_curb(from, nearest, &mut find)
    } else {
        None
    };
    if let Some(point) = fallback
        && reachable(point)
    {
        return fallback;
    }
    let direct = nearest.filter(|p| reachable(*p));
    rescue_curb(from, direct, |q| find(q).filter(|p| reachable(*p))).or(fallback)
}

/// A stretcher may need to go around a post, dumpster or the end of a
/// fence. Check both legs of each detour, never cross a closed wall.
pub(crate) fn open_access(player: Pos, van: Pos, mut clear: impl FnMut(Pos, Pos) -> bool) -> bool {
    let d = dist(player, van);
    if !valid(player) || !valid(van) || d <= 12. || d > 50. || (player[2] - van[2]).abs() >= 3. {
        return false;
    }
    let dx = (van[0] - player[0]) / d;
    let dy = (van[1] - player[1]) / d;
    let a = [player[0], player[1], player[2] + 0.4];
    let b = [van[0] - dx * 4., van[1] - dy * 4., van[2] + 0.4];
    clear(a, b) || around_obstacle(a, b, clear)
}

// Use the caller's actual endpoint on both sides of the obstruction.
// At an offset stop this is the truck itself, not the near edge of the lane.
pub(crate) fn around_obstacle(a: Pos, b: Pos, mut clear: impl FnMut(Pos, Pos) -> bool) -> bool {
    let d = dist(a, b);
    if d < 0.01 {
        return false;
    }
    let dx = (b[0] - a[0]) / d;
    let dy = (b[1] - a[1]) / d;
    for (along, side) in [(0.75, 4.), (0.75, -4.), (0.35, 5.), (0.35, -5.)] {
        let bend = [
            a[0] + (b[0] - a[0]) * along - dy * side,
            a[1] + (b[1] - a[1]) * along + dx * side,
            a[2] + (b[2] - a[2]) * along,
        ];
        if clear(a, bend) && clear(bend, b) {
            return true;
        }
    }
    false
}

// The closest road node can be on the far side of a wide avenue. Only
// complete the short handoff at the same owned front door after a normal
// exit. A passenger leaving early or cancelling keeps full control.
pub(crate) fn home_handoff(player: Pos, car: Pos, speed: f32, door: Pos, booked: Pos) -> bool {
    valid(player)
        && valid(car)
        && valid(door)
        && door == booked
        && (0.0..1.0).contains(&speed)
        && dist(player, car) <= 8.0
        && (player[2] - car[2]).abs() < 3.0
        && (4.0..=62.0).contains(&dist(player, door))
        && (player[2] - door[2]).abs() < 4.0
}

pub(crate) fn to_site(car: Pos, pickup: Pos) -> bool {
    valid(car) && dist(car, pickup) <= 15.0 && (car[2] - pickup[2]).abs() < 5.0
}

// A wide street can keep the Stockade outside the 7 m circle for its
// entire pass. Brake just before drawing level, leaving room for HALT's
// 5 m roll without overshooting the team's deployment radius.
pub(crate) fn offset_brake(car: Pos, pickup: Pos, heading: f32) -> bool {
    let (sin, cos) = heading.sin_cos();
    let ahead = (pickup[1] - car[1]) * cos - (pickup[0] - car[0]) * sin;
    (-1.0..=6.0).contains(&ahead)
        && to_site(car, pickup)
        && to_site([car[0] - 5. * sin, car[1] + 5. * cos, car[2]], pickup)
}

// The truck can arc onto the far lane before its heading settles. Take
// an earlier clear opening only if the measured path misses the normal
// 7 m stop and the full braking roll stays within the deployment radius.
pub(crate) fn inbound_offset(previous: Pos, car: Pos, pickup: Pos) -> bool {
    let moved = dist(previous, car);
    if !valid(previous)
        || !valid(pickup)
        || !to_site(car, pickup)
        || !(0.5..=5.).contains(&moved)
        || dist(previous, pickup) <= dist(car, pickup)
    {
        return false;
    }
    let dx = (car[0] - previous[0]) / moved;
    let dy = (car[1] - previous[1]) / moved;
    let miss = ((pickup[1] - car[1]) * dx - (pickup[0] - car[0]) * dy).abs();
    miss >= 7. && to_site([car[0] + 5. * dx, car[1] + 5. * dy, car[2]], pickup)
}

pub(crate) fn offset_range(player: Pos, car: Pos, pickup: Pos) -> bool {
    valid(player)
        && valid(pickup)
        && to_site(car, pickup)
        && (car[2] - pickup[2]).abs() < 3.
        && (player[2] - car[2]).abs() < 3.
        && dist(player, car) <= 50.
}

// An alternate lane must be reachable on foot. Trace all the way to the
// unit with the static map/object mask, including the last few metres.
pub(crate) fn offset_access(
    player: Pos,
    car: Pos,
    pickup: Pos,
    clear: impl FnOnce(Pos, Pos) -> bool,
) -> bool {
    offset_range(player, car, pickup)
        && clear(
            [player[0], player[1], player[2] + 0.4],
            [car[0], car[1], car[2] + 0.4],
        )
}

// A divided street can send the unit away from the patient immediately.
// Only consider the already clear road node used to spawn this truck. Use
// measured motion, not the road's often-zero heading. Leave at least the
// full 5 m HALT roll inside the 15 m deployment circle in any direction.
pub(crate) fn leaving_curb(
    previous: Pos,
    car: Pos,
    pickup: Pos,
    spawn: Pos,
    elapsed: u64,
    speed: f32,
) -> bool {
    (600..=5000).contains(&elapsed)
        && (0.5..=6.).contains(&speed)
        && valid(previous)
        && valid(car)
        && valid(pickup)
        && valid(spawn)
        && dist(car, spawn) <= 5.
        && dist(car, pickup) > 15.
        && dist(car, pickup) >= dist(previous, pickup).max(dist(spawn, pickup)) + 1.
}

// Requery the actual road at braking, after the roll, and before carrying
// the patient. Neither a remote courtyard nor another level may use this
// shortcut. Keep the original curb booked if any of these checks fail.
pub(crate) fn stop_access(
    player: Pos,
    car: Pos,
    pickup: Pos,
    curb: Pos,
    find: impl FnOnce(Pos) -> Option<Pos>,
    mut clear: impl FnMut(Pos, Pos) -> bool,
) -> bool {
    if curb != pickup {
        if !valid(pickup)
            || !valid(curb)
            || !valid(player)
            || !valid(car)
            || dist(player, pickup) > 15.
            || dist(pickup, curb) > 20.
            || dist(player, curb) > 22.
            || dist(player, car) > 25.
            || (curb[2] - pickup[2]).abs() >= 3.
            || (player[2] - curb[2]).abs() >= 3.
            || (player[2] - pickup[2]).abs() >= 3.
        {
            return false;
        }
        let Some(road) = find(curb) else { return false };
        if !valid(road)
            || dist(road, curb) > 2.
            || (road[2] - curb[2]).abs() > 1.
            || !to_site(car, road)
            || (car[2] - road[2]).abs() >= 3.
            || (player[2] - road[2]).abs() >= 3.
            || !clear(
                [player[0], player[1], player[2] + 0.4],
                [road[0], road[1], road[2] + 1.],
            )
        {
            return false;
        }
    }
    // A bollard or a planter can hide a passing lane for the entire
    // braking window. A longer carry already permits one verified bend.
    // Keep the short pickup and alternative spawn curb strictly direct.
    offset_access(player, car, curb, |a, b| {
        clear(a, b)
            || (curb == pickup && dist(player, car) > 12. && around_obstacle(a, b, &mut clear))
    })
}

pub(crate) fn can_evac(
    site_since: Option<u64>,
    now: u64,
    player: Pos,
    car: Pos,
    speed: f32,
) -> bool {
    site_since.is_some_and(|at| now.saturating_sub(at) >= 1500)
        && valid(player)
        && valid(car)
        && dist(player, car) <= 12.0
        && (player[2] - car[2]).abs() < 3.0
        && (0.0..1.0).contains(&speed)
}

// Count real progress toward the curb, not distance travelled back and
// forth in traffic. Keep the chauffeur's normal movement timeout separate.
#[derive(Default)]
pub(crate) struct ApproachWatch {
    pub(crate) closest: Option<(f32, u64)>,
    pub(crate) retry_at: u64,
    pub(crate) retried: bool,
    pub(crate) redirected: bool,
    pub(crate) seat: usize,
}

impl ApproachWatch {
    pub(crate) fn stalled(&mut self, now: u64, left: f32) -> u64 {
        let (best, at) = self.closest.get_or_insert((left, now));
        if left + 1.0 <= *best {
            *best = left;
            *at = now;
        }
        now.saturating_sub(*at)
    }

    pub(crate) fn retry(&mut self, now: u64, stalled: u64) -> bool {
        if stalled < 4000 || now < self.retry_at {
            return false;
        }
        self.retry_at = now + 4000;
        self.retried = true;
        true
    }

    pub(crate) fn pause(&mut self, delta: u64) {
        if let Some((_, at)) = &mut self.closest {
            *at += delta;
        }
        if self.retry_at != 0 {
            self.retry_at += delta;
        }
    }

    pub(crate) fn passenger_seat(&mut self, mut free: impl FnMut(u64) -> bool) -> Option<u64> {
        // A nominally free rear seat can still refuse a particular passenger.
        // Try the other seats on the next confirmed failed boarding attempt.
        let seats = [1, 2, 0];
        for _ in seats {
            let seat = seats[self.seat];
            self.seat = (self.seat + 1) % seats.len();
            if free(seat) {
                return Some(seat);
            }
        }
        None
    }
}

// A truck can stop behind traffic short of the original 15 m arrival
// circle. Find an actual nearby lane between it and the booked curb.
// The existing stop_access checks apply now, after braking and at pickup.
pub(crate) fn stalled_curb(
    patient: Pos,
    truck: Pos,
    booked: Pos,
    speed: f32,
    mut road: impl FnMut(Pos) -> Option<Pos>,
    mut accessible: impl FnMut(Pos) -> bool,
) -> Option<Pos> {
    let left = dist(truck, booked);
    if !valid(patient)
        || !valid(truck)
        || !valid(booked)
        || !(0.0..=3.0).contains(&speed)
        || !(7.0..=30.0).contains(&left)
        || dist(patient, truck) > 50.
        || (patient[2] - truck[2]).abs() >= 3.
        || (booked[2] - truck[2]).abs() >= 3.
    {
        return None;
    }
    // A clear courtyard carry to the booked lane has the same 50 m
    // limit as offset braking. A different lane still needs a short walk.
    if left <= 15. && accessible(booked) {
        return Some(booked);
    }
    if dist(patient, truck) > 25. || dist(patient, booked) > 15. {
        return None;
    }
    for step in [4., 8., 0.] {
        let q = [
            truck[0] + (booked[0] - truck[0]) * step / left,
            truck[1] + (booked[1] - truck[1]) * step / left,
            truck[2],
        ];
        if let Some(p) = road(q)
            && valid(p)
            && dist(p, truck) <= 10.
            && accessible(p)
        {
            return Some(p);
        }
    }
    None
}

// A medical handoff can occur seconds after the initial injury. The
// patient may have climbed into a vehicle while the aircraft was overhead.
// Keep the rescue unit en route. Only board after they are on foot.
pub(crate) fn dispatch_here(rescue: bool, inside: bool, in_vehicle: bool) -> bool {
    rescue || !(inside || in_vehicle)
}

// Prefer a clear road node on the patient's side of a divided street.
// A short approach is still outside the normal seven metre arrival circle.
pub(crate) fn lane_cost(patient: Pos, pickup: Pos, lane: Pos, missed: Option<Pos>) -> Option<f32> {
    let walk = dist(patient, lane);
    let drive = dist(lane, pickup);
    if !valid(patient)
        || !valid(lane)
        || !valid(pickup)
        || walk < 10.
        || !(8.0..55.0).contains(&drive)
        || missed.is_some_and(|old| dist(old, lane) < 8.)
    {
        return None;
    }
    // Keep an approach for outlying courtyards where no spawn is
    // close enough for an immediate carry. Boarding rechecks actual access.
    let penalty = if (patient[2] - lane[2]).abs() >= 3. {
        50.
    } else {
        0.
    };
    Some(walk + drive * 0.4 + penalty)
}

pub(crate) fn missed_pickup(watch: &ApproachWatch, left: f32, stalled: u64, elapsed: u64) -> bool {
    // A truck well past the scene on a one-way street may take minutes
    // to come back. Send one replacement within the original deadline.
    stalled >= 4000
        && elapsed < 28_000
        && left > 55.
        && (leaving_scene(watch, left) || (watch.redirected && left > 80.))
}

// A driver leaving a one-way street can cross the retry threshold
// before crossing the replacement threshold. Do not reset the measured
// closest approach just because this street no longer has a sightline.
pub(crate) fn leaving_scene(watch: &ApproachWatch, left: f32) -> bool {
    watch
        .closest
        .is_some_and(|(d, _)| d < 30. && left > d + 20.)
}

pub(crate) fn relief_site(
    patient: Pos,
    pickup: Pos,
    missed: Pos,
    node: (Pos, f32),
) -> Option<[f32; 4]> {
    let (p, heading) = node;
    (valid(p)
        && valid(patient)
        && heading.is_finite()
        && dist(p, pickup) <= 3.
        && (p[2] - pickup[2]).abs() < 2.
        && (12.0..=48.0).contains(&dist(p, patient))
        && (p[2] - patient[2]).abs() < 3.
        && dist(p, missed) >= 8.)
        .then_some([p[0], p[1], p[2], heading])
}

// A blocked medical ride stays in Driving. Never replace the booked
// curb with a temporary route, or let a diversion trigger passenger exit.
#[derive(Default)]
pub(crate) struct Recovery {
    pub(crate) momentum: convoy::Momentum,
    pub(crate) road: convoy::RoadWatch,
    pub(crate) via: Option<(Pos, u64)>,
    pub(crate) attempt: usize,
    pub(crate) failed: Option<Pos>,
    // Local origin, best distance to the active leg, last real progress.
    pub(crate) progress: Option<(Pos, f32, u64)>,
    pub(crate) missing_seat: Option<u64>,
}

impl Recovery {
    pub(crate) fn target(&self, home: Pos) -> Pos {
        self.via.map_or(home, |(via, _)| via)
    }

    // A shove and reverse can cross the ordinary 3 m movement threshold
    // repeatedly without escaping a box. Track best progress inside it.
    // A truck that leaves the box can legitimately be driving away from
    // home to reach the next street, especially on a divided highway.
    pub(crate) fn stalled(&mut self, pos: Pos, home: Pos, now: u64, still: u64) -> u64 {
        let left = dist(pos, self.target(home));
        let (origin, best, since) = self.progress.get_or_insert((pos, left, now));
        // Backing up to 11 m to escape a wall must not wipe out the
        // detour history or restart the timer every time we rock back.
        if self.momentum.pin.is_some_and(|p| dist(p, pos) > 17.) {
            self.momentum.pin = None;
        }
        if self.momentum.pin.is_none() && dist(*origin, pos) >= 8. {
            *origin = pos;
            *best = left;
            *since = now;
            self.failed = None;
            if self.via.is_none() {
                self.attempt = 0;
            }
        } else if left <= *best - 3. {
            *best = left;
            *since = now;
        }
        still.max(now.saturating_sub(*since))
    }

    // Only for a previously confirmed medical ride. While the seat reads
    // empty, suspend assistance and recheck. Never put a player back in.
    pub(crate) fn wait_for_seat(&mut self, now: u64, missing: bool) -> bool {
        if !missing {
            self.missing_seat = None;
            return false;
        }
        now.saturating_sub(*self.missing_seat.get_or_insert(now)) < 400
    }

    pub(crate) fn pause(&mut self, delta: u64) {
        if let Some((_, at)) = &mut self.via {
            *at += delta;
        }
        if let Some((_, _, at)) = &mut self.progress {
            *at += delta;
        }
        if let Some(at) = &mut self.missing_seat {
            *at += delta;
        }
        self.road.pause(delta);
    }

    pub(crate) fn redirect(
        &mut self,
        pos: Pos,
        goal: Pos,
        now: u64,
        still: u64,
        heading: impl FnOnce() -> f32,
        mut road: impl FnMut(Pos) -> Option<Pos>,
    ) -> Option<Pos> {
        if let Some((via, start)) = self.via {
            let reached = dist(pos, via) <= 8.;
            if reached || now.saturating_sub(start) >= 9_000 {
                self.failed = (!reached).then_some(via);
                self.via = None;
                self.progress = None;
                return Some(goal);
            }
        }
        // After a physical reverse the driver already tried the direct
        // line. Give it a different street before it repeats that turn.
        let backed = self.momentum.pin.is_some();
        if still < (if backed { 2_400 } else { 4_000 }) {
            return None;
        }
        let attempt = if backed {
            self.attempt.max(1)
        } else {
            self.attempt
        };
        self.attempt = (attempt + 1) % 4;
        self.progress = None;
        if let Some((via, _)) = self.via.take() {
            self.failed = Some(via);
        }
        if attempt == 0 {
            return Some(goal);
        }
        let (sin, cos) = heading().sin_cos();
        if !sin.is_finite() || !cos.is_finite() {
            return Some(goal);
        }
        let offsets = [(22., -8.), (-22., -8.), (0., -27.)];
        // All three directions can snap to the same failed curb.
        // Try the other side of the junction only after a failed diversion.
        let extra: &[(f32, f32)] = if self.failed.is_some() {
            &[(26., 16.), (-26., 16.), (0., 34.)]
        } else {
            &[]
        };
        let normal = (0..offsets.len()).map(|i| offsets[(attempt - 1 + i) % offsets.len()]);
        for (side, ahead) in normal.chain(extra.iter().copied()) {
            let q = [
                pos[0] + side * cos - ahead * sin,
                pos[1] + side * sin + ahead * cos,
                pos[2],
            ];
            let Some(p) = road(q) else { continue };
            if valid(p)
                && (p[2] - pos[2]).abs() < 3.0
                && (14.0..=42.0).contains(&dist(pos, p))
                && dist(q, p) < 14.
                && self.failed.is_none_or(|last| dist(last, p) > 8.)
            {
                self.via = Some((p, now));
                return Some(p);
            }
        }
        Some(goal)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn little_cuba_runaway_keeps_the_alternate_unit_available() {
        let mut watch = ApproachWatch::default();
        watch.stalled(0, 13.7);
        assert!(leaving_scene(&watch, 40.));
        assert!(!missed_pickup(&watch, 40., 4000, 4000));
        assert!(missed_pickup(&watch, 71., 8100, 8100));
        watch.redirected = true;
        watch.closest = Some((70., 4000));
        assert!(missed_pickup(&watch, 106.7, 4067, 8067));
        assert!(!missed_pickup(&watch, 106.7, 100, 4100));
        assert!(!missed_pickup(&watch, 106.7, 29000, 33000));
    }

    #[test]
    fn relief_requires_a_local_road_clear_of_patient_and_failed_lane() {
        let patient = [-1132., 209.40, 3.01];
        let curb = [-1104.97, 217.56, 2.01];
        let failed = [-1109.58, 230.47, 1.98];
        assert!(relief_site(patient, curb, failed, (curb, 0.)).is_some());
        assert!(relief_site(patient, curb, failed, (curb, f32::NAN)).is_none());
        for p in [patient, failed, [curb[0], curb[1], 10.], [0., 5., 2.]] {
            assert!(relief_site(patient, curb, failed, (p, 90.)).is_none());
        }
        assert!(relief_site(patient, patient, failed, (patient, 90.)).is_none());
        assert!(relief_site(patient, failed, failed, (failed, 90.)).is_none());
    }

    #[test]
    fn divided_road_prefers_the_patient_side_and_retries_only_a_real_miss() {
        // Observed in the Vice Seven drill, 195551-828.
        let patient = [-1068.10, -1015.60, 2.89];
        let curb = [-1080.03, -1015.24, 1.72];
        let far = [-1084., -996.25, 1.82];
        let near = [-1074.65, -1029., 1.85];
        let cost = |p| lane_cost(patient, curb, p, None).unwrap();
        assert!(cost(near) < cost(far));
        assert_eq!(lane_cost(patient, curb, far, Some(far)), None);
        assert!(cost([-1074., -1029., 7.]) > cost(far));
        assert_eq!(lane_cost(patient, curb, patient, None), None);
        let mut watch = ApproachWatch::default();
        watch.stalled(0, 19.4);
        watch.stalled(5000, 9.6);
        assert!(!missed_pickup(&watch, 44.4, 4677, 9677));
        assert!(missed_pickup(&watch, 57.9, 9062, 14062));
        assert!(!missed_pickup(&watch, 57.9, 900, 5900));
        assert!(!missed_pickup(&watch, 57.9, 30_000, 35_000));
    }

    #[test]
    fn rocking_in_traffic_cannot_keep_resetting_the_armored_stall_timer() {
        let home = [100., 0., 2.];
        let mut route = Recovery::default();
        // Every sample moves far enough to reset the chauffeur's timer.
        for (i, x) in [0., 4., 0., 4., 0., 4.].into_iter().enumerate() {
            let now = i as u64 * 1000;
            let stalled = route.stalled([x, 0., 2.], home, now, 0);
            assert_eq!(stalled, now.saturating_sub(1000));
        }
        // Driving away to reach another street must still count as progress.
        assert_eq!(route.stalled([-9., 0., 2.], home, 6000, 0), 0);
        assert_eq!(route.stalled([-18., 0., 2.], home, 7000, 0), 0);
        let mut turn = Recovery {
            via: Some(([-24., 0., 2.], 0)),
            ..Recovery::default()
        };
        assert_eq!(turn.stalled([0., 0., 2.], home, 0, 0), 0);
        assert_eq!(turn.stalled([-4., 0., 2.], home, 3500, 0), 0);
    }

    #[test]
    fn first_physical_reverse_calls_for_a_side_street_before_the_next_impact() {
        let pin = [-1155.22, -255.68, 12.82];
        let home = [-1050.49, -1049.05, 2.06];
        let mut route = Recovery::default();
        route.momentum.pin = Some(pin);
        assert_eq!(
            route.redirect(pin, home, 2399, 2399, || panic!(), |_| panic!()),
            None
        );
        let side = route.redirect(pin, home, 2400, 2400, || 0., Some).unwrap();
        assert_ne!(side, home);
        assert_eq!(route.target(home), side);
        assert_eq!(
            route.redirect(side, home, 4300, 0, || panic!(), |_| panic!()),
            Some(home)
        );
    }

    #[test]
    fn full_reverse_cycles_keep_the_failed_lane_until_clear() {
        let home = [0., 100., 2.];
        let pin = [0., 0., 2.];
        let mut route = Recovery {
            attempt: 1,
            ..Recovery::default()
        };
        route.momentum.pin = Some(pin);
        for (i, y) in [0., -11., 0., -11., 0.].into_iter().enumerate() {
            let now = i as u64 * 1000;
            assert_eq!(route.stalled([0., y, 2.], home, now, 0), now);
        }
        assert_eq!(
            route.redirect(pin, home, 4000, 4000, || 0., Some),
            Some([22., -8., 2.])
        );
        assert_eq!(route.stalled([20., -8., 2.], home, 6800, 0), 0);
        assert_eq!(route.momentum.pin, None);
    }

    #[test]
    fn armored_diversion_skips_the_same_failed_road_and_resumes_after_a_pause() {
        let van = [0., 0., 2.];
        let home = [0., 100., 2.];
        let mut route = Recovery {
            attempt: 1,
            ..Recovery::default()
        };
        let failed = route.redirect(van, home, 4000, 4000, || 0., Some).unwrap();
        assert_eq!(route.target(home), failed);
        let next = route.redirect(
            van,
            home,
            8000,
            4000,
            || 0.,
            |q| {
                if q[1] < 0. {
                    Some([failed[0] + 0.2, failed[1], failed[2]])
                } else {
                    Some(q)
                }
            },
        );
        assert_eq!(next, Some([26., 16., 2.]));
        assert_eq!(Some(route.target(home)), next);
        route.stalled(van, home, 8100, 0);
        route.pause(10_000);
        assert_eq!(route.stalled(van, home, 18_200, 0), 100);
        assert_eq!(
            route.redirect(van, home, 26_999, 0, || panic!(), |_| panic!()),
            None
        );
        assert_eq!(
            route.redirect(van, home, 27_000, 0, || panic!(), |_| panic!()),
            Some(home)
        );
        assert_eq!(route.target(home), home);
    }

    #[test]
    fn brief_seat_reading_gaps_are_tolerated_but_a_real_exit_ends_the_wait() {
        let mut route = Recovery::default();
        assert!(route.wait_for_seat(100, true));
        assert!(route.wait_for_seat(499, true));
        assert!(!route.wait_for_seat(500, false));
        assert!(route.wait_for_seat(900, true));
        route.pause(1000);
        assert!(route.wait_for_seat(2299, true));
        assert!(!route.wait_for_seat(2300, true));
    }

    #[test]
    fn pinned_armored_trip_alternates_routes_and_keeps_the_home_destination() {
        let van = [10., 12., 3.];
        let home = [-466.60, 1231.90, 4.30];
        let mut route = Recovery::default();
        assert_eq!(
            route.redirect(van, home, 3999, 3999, || panic!(), |_| panic!()),
            None
        );
        for i in 1..=16 {
            let target = route
                .redirect(van, home, i * 4000, 4000, || 0., Some)
                .unwrap();
            assert_eq!(
                target,
                match i % 4 {
                    1 => home,
                    2 => [32., 4., 3.],
                    3 => [-12., 4., 3.],
                    _ => [10., -15., 3.],
                }
            );
            assert!(!at_recovery_address(van, Some(home)));
        }
        // Reaching the diversion resumes the ride, never a home exit.
        assert_eq!(
            route.redirect([10., -13., 3.], home, 66_000, 0, || panic!(), |_| panic!()),
            Some(home)
        );
        assert!(route.via.is_none());
    }

    #[test]
    fn rescue_rejects_wrong_levels_and_expires_detours_even_when_moving() {
        let van = [10., 12., 3.];
        let home = [500., 800., 4.];
        let mut route = Recovery {
            attempt: 1,
            ..Recovery::default()
        };
        let mut probes = 0;
        let target = route.redirect(
            van,
            home,
            4000,
            4000,
            || 0.,
            |q| {
                probes += 1;
                Some([q[0], q[1], q[2] + 7.])
            },
        );
        assert_eq!((probes, target), (3, Some(home)));
        assert!(route.via.is_none());
        assert_ne!(
            route.redirect(van, home, 8000, 4000, || 0., Some),
            Some(home)
        );
        assert_eq!(
            route.redirect(van, home, 17_000, 0, || panic!(), |_| panic!()),
            Some(home)
        );
        assert!(at_recovery_address([548., 800., 3.], Some(home)));
        assert!(!at_recovery_address([500., 800., 12.], Some(home)));
        assert!(!at_recovery_address([500., 800., 3.], None));
    }

    #[test]
    fn medical_handoff_requires_an_actual_stop_beside_the_booked_home() {
        let player = [-1074.98, -1074.47, 2.89];
        let truck = [-1072., -1075., 1.9];
        let door = [-1050.49, -1049.05, 2.06];
        assert!(home_handoff(player, truck, 0., door, door));
        assert!(!home_handoff(player, truck, 2., door, door));
        assert!(!home_handoff(player, truck, 0., door, player));
        assert!(!home_handoff(player, door, 0., door, door));
        for bad in [[-1050., -1049., 12.], [0.; 3], [f32::NAN; 3], player] {
            assert!(!home_handoff(player, truck, 0., bad, bad));
        }
    }

    #[test]
    fn fallback_survives_patient_taking_cover_in_a_vehicle() {
        assert!(dispatch_here(true, false, true));
        assert!(dispatch_here(true, true, false));
        assert!(!dispatch_here(false, false, true));
        assert!(!dispatch_here(false, true, false));
        assert!(dispatch_here(false, false, false));
    }

    #[test]
    fn pickup_excludes_overpasses_and_bad_positions() {
        assert!(pickup_ok([0., 0., 0.], [10., 2., 2.]));
        assert!(!pickup_ok([0., 0., 0.], [0., 0., 20.]));
        assert!(!pickup_ok([0., 0., 0.], [f32::NAN, 0., 0.]));
        assert!(!pickup_ok([0., 0., 0.], [50., 0., 0.]));
    }

    #[test]
    fn medical_priority_pushes_traffic_only_and_preserves_ordinary_ride_style() {
        assert_eq!(driving_style(false, false), 786603);
        assert_eq!(driving_style(false, true), 0x0010_4083);
        for retry in [true, false] {
            assert_eq!(driving_style(true, retry) & 0x8f, 2);
            assert_eq!(
                driving_style(true, retry),
                driving_style(false, retry) & !0x8d
            );
        }
    }

    #[test]
    fn emergency_curb_search_skips_overpasses_and_looks_past_the_car_park() {
        let from = [0., 0., 3.];
        let overpass = [1., 1., 13.];
        let road = [33., 0., 2.];
        assert_eq!(
            rescue_curb(from, Some(overpass), |q| (q[0] > 24.).then_some(road)),
            Some(road)
        );
        assert_eq!(
            rescue_curb(from, Some(road), |_| Some([7., 0., 2.])),
            Some([7., 0., 2.])
        );
        assert_eq!(
            rescue_curb(from, Some(overpass), |_| Some([55., 0., 2.])),
            None
        );
        assert!(!pickup_ok(from, road));
    }

    #[test]
    fn courtyard_pickup_prefers_an_open_road_to_a_nearer_wall() {
        let player = [-1132.64, 209.08, 2.91];
        let wall = [-1133.72, 180.53, 1.82];
        let road = [-1109.58, 230.47, 1.98];
        let query = |q: Pos| Some(if q[1] > 220. { road } else { wall });
        let clear = |_: Pos, b: Pos| b[1] > 200.;
        assert_eq!(patient_curb(player, None, None, query, clear), Some(road));
        assert_eq!(
            patient_curb(player, Some(wall), None, query, |_, _| false),
            Some(wall)
        );
        assert_eq!(
            patient_curb(player, None, Some(wall), query, clear),
            Some(road)
        );
        assert_eq!(
            patient_curb(player, None, Some(wall), query, |_, _| false),
            None
        );
        let truck = [-1105.78, 236.74, 2.62];
        assert_eq!(
            stalled_curb(player, truck, road, 0., |_| None, |p| p == road),
            Some(road)
        );
        assert_eq!(
            stalled_curb(player, truck, road, 0., |_| None, |_| false),
            None
        );
    }

    #[test]
    fn assisted_carry_rejects_closed_walls_and_requires_both_legs() {
        let from = [0., 0., 2.];
        let to = [28., 0., 2.];
        assert!(open_access(from, to, |a, b| a[1] > 0. || b[1] > 0.));
        assert!(!open_access(from, to, |_, b| b[1] != 0.));
        assert!(!open_access(from, to, |a, _| a[1] != 0.));
        assert!(!open_access(from, [28., 0., 7.], |_, _| true));
        assert!(!open_access(from, [65., 0., 2.], |_, _| true));
    }

    #[test]
    fn armored_offset_lane_brakes_before_passing_the_curb() {
        // 093852-779, interpolating between the two logged approach samples.
        let player = [-1068.10, -1015.60, 2.89];
        let curb = [-1080.03, -1015.24, 1.72];
        let lane = [-1086.98, -1008.24, 2.40];
        let stopped = [-1088.25, -1013.08, 2.40];
        assert!(dist(stopped, curb) > 7.);
        assert!(!offset_brake([-1084.82, -1000.01, 2.40], curb, 2.885));
        assert!(offset_brake(lane, curb, 2.885));
        assert!(!offset_brake(lane, curb, 2.885 - std::f32::consts::PI));
        assert!(offset_access(player, stopped, curb, |_, _| true));
        assert!(open_access(player, stopped, |_, _| true));
        assert!(!offset_access(player, stopped, curb, |_, _| false));
        assert!(!offset_access(
            player,
            [-1088., -1013., 6.],
            curb,
            |_, _| true
        ));
        assert!(!offset_access(
            player,
            [-1096., -1013., 2.],
            curb,
            |_, _| true
        ));
    }

    #[test]
    fn inbound_truck_can_brake_at_a_clear_gap_before_turning_level() {
        // 124831-703. The curb is measured. Approximate the inbound lane
        // from the spawn and the w36 driver census (-1088.10, -1010.01).
        let curb = [-1080.03, -1015.24, 1.72];
        let previous = [-1085., -1003., 2.4];
        let car = [-1086., -1005., 2.4];
        assert!(!offset_brake(car, curb, 0.));
        assert!(inbound_offset(previous, car, curb));
        assert!(!inbound_offset(car, previous, curb));
        assert!(!inbound_offset(car, car, curb));
        assert!(!inbound_offset(previous, car, [-1091., -1015., 2.]));
        assert!(!inbound_offset(previous, car, [-1080., -1021., 2.]));
        // Even an inbound truck must have room for the whole 5 m roll.
        assert!(!inbound_offset(
            [14.8, -1., 2.],
            [14.8, 0., 2.],
            [0., 0., 2.]
        ));
    }

    #[test]
    fn offset_stretcher_checks_both_legs_all_the_way_to_the_unit() {
        let patient = [0., 0., 2.];
        let curb = [12., 0., 2.];
        let car = [22., 0., 2.4];
        let route = |car, clear: fn(Pos, Pos) -> bool| {
            stop_access(patient, car, curb, curb, |_| unreachable!(), clear)
        };
        assert!(route(car, |a, b| a[1] > 0. || b[1] > 0.));
        assert!(!route(car, |a, _| a[1] > 0.));
        assert!(!route(car, |_, b| b[1] > 0.));
        // A wall in the last two metres blocks every approach.
        assert!(!route(car, |_, b| b[0] < 20.));
        assert!(!route([12., 0., 2.], |a, b| a[1] > 0. || b[1] > 0.));
        assert!(!route([22., 0., 5.], |_, _| true));
        assert!(!route([27.1, 0., 2.], |_, _| true));
    }

    #[test]
    fn armored_receding_lane_uses_measured_motion_only_near_dispatch() {
        // 121817-872: the first HUD reading was 16 m. The initial node
        // here is an estimate; the 2.98 s and 4.98 s samples are measured.
        let booked = [-1080.03, -1015.24, 1.72];
        let start = [-1074.65, -1000.22, 1.72];
        let first = [-1074.20, -998.75, 2.43];
        let later = [-1072.14, -994.91, 2.44];
        let player = [-1068.10, -1015.61, 2.89];
        assert!(!to_site(first, booked));
        assert!(leaving_curb(start, first, booked, start, 2028, 2.2));
        assert!(stop_access(player, first, booked, start, Some, |_, _| true));
        assert!(stop_access(player, later, booked, start, Some, |_, _| true));
        assert!(!leaving_curb(first, first, booked, start, 2028, 2.2));
        assert!(!leaving_curb(later, first, booked, start, 2028, 2.2));
        assert!(!leaving_curb(start, first, booked, start, 5100, 2.2));
        assert!(!leaving_curb(start, first, booked, start, 2028, 10.));
        assert!(!leaving_curb(start, later, booked, start, 4023, 2.2));
        // 093852-779 was inbound and must continue to its normal offset stop.
        let inbound = [-1084.82, -1000.01, 2.40];
        let north = [-1084., -996.5, 1.72];
        assert!(!leaving_curb(north, inbound, booked, north, 2034, 4.8));
    }

    #[test]
    fn approach_curb_requires_the_same_road_and_two_open_sightlines() {
        let player = [0., 0., 3.];
        let booked = [12., 0., 2.];
        let curb = [12., 16., 2.];
        let car = [12., 17., 2.6];
        assert!(!stop_access(
            player,
            car,
            booked,
            curb,
            |_| None,
            |_, _| true
        ));
        for wrong in [[12., 16., 9.], [8., 16., 2.], [f32::NAN, 16., 2.]] {
            assert!(!stop_access(
                player,
                car,
                booked,
                curb,
                |_| Some(wrong),
                |_, _| true
            ));
        }
        for blocked in [16., 17.] {
            assert!(!stop_access(player, car, booked, curb, Some, |_, b| b[1] != blocked));
        }
        assert!(!stop_access(
            player,
            [12., 17., 7.],
            booked,
            curb,
            Some,
            |_, _| true
        ));
        assert!(!stop_access(
            player,
            [12., 0.9, 2.6],
            booked,
            curb,
            Some,
            |_, _| true
        ));
        assert!(!stop_access(
            player,
            car,
            [28., 0., 2.],
            curb,
            Some,
            |_, _| true
        ));
        assert!(stop_access(
            player,
            car,
            curb,
            curb,
            |_| unreachable!(),
            |_, _| true
        ));
    }

    #[test]
    fn armored_pickup_is_local_and_waits_for_the_crew() {
        let site = [1., 5., 2.];
        let player = [12., 5., 2.];
        assert!(to_site(site, [16., 5., 2.]));
        assert!(!to_site(site, [16.1, 5., 2.]));
        assert!(!to_site(site, [1., 5., 8.]));
        assert!(!to_site([f32::NAN, 0., 0.], site));
        assert!(!can_evac(None, 5000, player, site, 0.0));
        assert!(!can_evac(Some(2000), 3499, player, site, 0.0));
        assert!(can_evac(Some(2000), 3500, player, site, 0.3));
        assert!(!can_evac(Some(2000), 3500, player, site, 1.0));
        assert!(!can_evac(Some(2000), 3500, [1., 5., 8.], site, 0.0));
        assert!(!can_evac(Some(2000), 3500, [14., 5., 2.], site, 0.0));
    }

    #[test]
    fn a_stalled_approach_is_measured_against_the_best_curb_distance() {
        // ShipFree 183606-153, 23:46:28–52 UTC. The approach oscillated
        // outside the 15 m stop until the old response timer expired.
        let mut watch = ApproachWatch::default();
        for (ms, left) in [(0, 28.), (3200, 22.), (5566, 20.), (7318, 19.)] {
            assert_eq!(watch.stalled(ms, left), 0);
        }
        assert_eq!(watch.stalled(11_028, 20.), 3710);
        assert!(!watch.retry(11_028, 3710));
        assert_eq!(watch.stalled(11_710, 21.), 4392);
        assert!(watch.retry(11_710, 4392));
        assert!(!watch.retry(12_000, 4682));
        watch.pause(10_000);
        assert_eq!(watch.stalled(22_000, 19.5), 4682);
        assert!(!watch.retry(22_000, 4682));
        assert_eq!(watch.stalled(23_000, 17.8), 0);
        assert!(!watch.retry(23_000, 0));
    }

    #[test]
    fn a_blocked_unit_can_stop_at_a_rechecked_local_road_only() {
        // Use the actual patient and curb. The lane is a reconstruction
        // at the measured 19 m, not a captured vehicle position.
        let patient = [-194.42, 1859.04, 2.78];
        let booked = [-191.16, 1856.62, 1.80];
        let truck = [-172.16, 1856.62, 2.43];
        let lane = [-176.16, 1856.62, 1.80];
        let can = |p| stop_access(patient, truck, booked, p, Some, |_, _| true);
        assert!(!to_site(truck, booked));
        assert_eq!(
            stalled_curb(patient, truck, booked, 0.7, |_| Some(lane), can),
            Some(lane)
        );
        assert_eq!(
            stalled_curb(patient, truck, booked, 6., |_| panic!(), can),
            None
        );
        assert_eq!(
            stalled_curb(patient, truck, booked, 0., |_| None, can),
            None
        );
        assert_eq!(
            stalled_curb(patient, truck, booked, 0., |_| Some(lane), |_| false),
            None
        );
        let bridge = [lane[0], lane[1], 9.];
        assert_eq!(
            stalled_curb(patient, truck, booked, 0., |_| Some(bridge), can),
            None
        );
        assert_eq!(
            stalled_curb(patient, bridge, booked, 0., |_| panic!(), can),
            None
        );
        assert!(!stop_access(
            patient,
            truck,
            booked,
            lane,
            |_| Some(bridge),
            |_, _| true
        ));
        assert!(!stop_access(patient, truck, booked, lane, Some, |_, b| b
            [0]
            < truck[0]));
        assert!(!stop_access(
            patient,
            [-166., 1856., 2.],
            booked,
            lane,
            Some,
            |_, _| true
        ));
    }

    #[test]
    fn a_refused_medical_seat_retries_other_passenger_seats_only() {
        let mut watch = ApproachWatch::default();
        for expected in [1, 2, 0, 1] {
            assert_eq!(watch.passenger_seat(|_| true), Some(expected));
        }
        assert_eq!(watch.passenger_seat(|s| s == 1), Some(1));
        assert_eq!(watch.passenger_seat(|s| s == FRONT), None);
    }
}
