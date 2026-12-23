//! shoprides.rs `begin`, `approach`, `step`, `finish` and `road_tick`: the chauffeur's car and
//! the armored medical truck. One trip at a time; handles are rechecked every tick.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::air_pure::handoff_clear;
use crate::curb::*;
use crate::rescue::{Rescue, transit_aid};
use crate::world::{access_clear, belongs};
use crate::{
    Channel, Destination, Entity, Intent, Make, NONE, Point as Pos, Prompt, Sight, Spawned, World,
    bearing, flat as dist, valid,
};
use core::cell::RefCell;

pub(crate) const MODEL: &str = "schafter3";
pub(crate) const DRIVER: &str = "s_m_x_aa_barstaffformal_00";
pub(crate) const ARMORED: &str = "stockade";
pub(crate) const SECURITY: &str = "s_m_x_aa_privatesecurityhigh_00";
const FRONT_SEAT: i32 = -1;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Phase {
    Loading,
    Vehicle,
    Driver,
    Seating,
    Approach,
    Waiting,
    Boarding,
    Driving,
    Stopping,
    Exit,
}

/// Everything a tick may read or ask.
pub(crate) struct Ctx<'a, W: World> {
    pub(crate) s: &'a Sight,
    pub(crate) w: &'a mut W,
    pub(crate) rescue: &'a mut Rescue,
    pub(crate) home: Option<Destination>,
    /// The island's deeds: the helipad is a landing candidate only while `owned(HELIPAD)`.
    pub(crate) deeds: pandamart_island::Deeds,
    pub(crate) ticket: &'a mut u64,
    pub(crate) out: &'a mut Vec<Intent>,
}

pub(crate) struct Trip {
    pub(crate) client: Entity,
    pub(crate) car: Entity,
    pub(crate) driver: Entity,
    pub(crate) phase: Phase,
    since: u64,
    last: u64,
    pickup: Pos,
    location: Option<Pos>,
    goal: Pos,
    home_door: Option<Pos>,
    road_goal: bool,
    pub(crate) rescue: bool,
    spawn_curb: Option<Pos>,
    missed_lane: Option<Pos>,
    offset_pickup: Option<Pos>,
    site_since: Option<u64>,
    check_access_at: u64,
    models: bool,
    task: Option<u64>,
    pub(crate) cancelled: bool,
    last_move: u64,
    progress: Pos,
    retries: u8,
    approach: ApproachWatch,
    recovery: Recovery,
}

impl Trip {
    fn models(&self) -> [&'static str; 2] {
        if self.rescue {
            [ARMORED, SECURITY]
        } else {
            [MODEL, DRIVER]
        }
    }

    fn change(&mut self, phase: Phase, now: u64, rescue: &mut Rescue) {
        self.phase = phase;
        if phase == Phase::Approach {
            self.approach = ApproachWatch::default();
            self.recovery = Recovery::default();
        } else if phase == Phase::Boarding {
            if self.rescue {
                rescue.seating(now);
            }
            self.recovery = Recovery::default();
        }
        self.since = now;
        self.last_move = now;
        self.retries = 0;
    }

    /// Where to meet, while the player is still expected there.
    pub(crate) fn marker(&self) -> Option<Pos> {
        (!self.cancelled
            && matches!(
                self.phase,
                Phase::Loading
                    | Phase::Vehicle
                    | Phase::Driver
                    | Phase::Seating
                    | Phase::Approach
                    | Phase::Waiting
            ))
        .then_some(self.location.unwrap_or(self.pickup))
    }
}

pub(crate) fn node(w: &mut impl World, p: Pos) -> Option<Pos> {
    w.road_node(p)
        .filter(|(v, h)| valid(*v) && h.is_finite())
        .map(|(v, _)| v)
}

fn release_models(t: &mut Trip, out: &mut Vec<Intent>) {
    if std::mem::take(&mut t.models) {
        out.extend(t.models().map(Intent::Release));
    }
}

/// Vehicles with passengers are always handed back to traffic intact.
pub(crate) fn finish(w: &mut impl World, t: &mut Trip, out: &mut Vec<Intent>) {
    release_models(t, out);
    let [model, driver] = t.models();
    if belongs(w, t.driver, driver) {
        if t.rescue {
            out.push(Intent::Protect(t.driver, false));
        }
        out.push(Intent::BlockEvents(t.driver, false));
        out.push(Intent::NoLongerNeeded(t.driver));
    }
    if belongs(w, t.car, model) {
        if t.rescue {
            out.push(Intent::Reinforce(t.car, false));
        }
        out.push(Intent::NoLongerNeeded(t.car));
    }
}

fn drive(t: &Trip, target: Pos, speed: f32, out: &mut Vec<Intent>) {
    let style = driving_style(
        t.rescue,
        t.phase == Phase::Driving || (t.rescue && t.phase == Phase::Approach && t.approach.retried),
    );
    out.push(Intent::Drive {
        driver: t.driver,
        car: t.car,
        to: target,
        speed,
        style,
    });
}

fn stop(t: &Trip, out: &mut Vec<Intent>) {
    out.push(Intent::Halt {
        driver: t.driver,
        car: t.car,
    });
}

pub(crate) fn begin<W: World>(
    c: &mut Ctx<'_, W>,
    to: Pos,
    rescue: bool,
) -> Result<Trip, &'static str> {
    let (s, me, now) = (c.s, c.s.frame.owner.actor, c.s.frame.ms);
    if !s.ready || !s.can_spawn {
        return Err("No driver is available.");
    }
    if !dispatch_here(rescue, s.interior, s.in_any_vehicle) {
        return Err("Go outside on foot to call a driver.");
    }
    let from = s.pos;
    let nearest = node(c.w, from);
    let pickup = if rescue {
        let w = RefCell::new(&mut *c.w);
        patient_curb(
            from,
            nearest,
            None,
            |q| node(*w.borrow_mut(), q),
            |a, b| access_clear(*w.borrow_mut(), a, b, me),
        )
    } else {
        nearest.filter(|p| pickup_ok(from, *p))
    };
    let Some(pickup) = pickup else {
        return Err("Move closer to a road.");
    };
    if !valid(to) || dist(pickup, to) > 25_000.0 {
        return Err("No safe road to the destination.");
    }
    if !rescue && dist(pickup, to) < 50.0 {
        return Err("Set a waypoint at least 50 m away.");
    }
    let t = Trip {
        client: me,
        car: NONE,
        driver: NONE,
        phase: Phase::Loading,
        since: now,
        last: now,
        pickup,
        location: None,
        goal: to,
        home_door: rescue.then_some(to),
        road_goal: false,
        rescue,
        spawn_curb: None,
        missed_lane: None,
        offset_pickup: None,
        site_since: None,
        check_access_at: 0,
        models: true,
        task: None,
        cancelled: false,
        last_move: now,
        progress: pickup,
        retries: 0,
        approach: ApproachWatch::default(),
        recovery: Recovery::default(),
    };
    c.out.extend(t.models().map(Intent::Request));
    Ok(t)
}

/// A clear lane on the same street. A missing vehicle census rejects a spawn.
fn approach(
    w: &mut impl World,
    pickup: Pos,
    patient: Option<Pos>,
    missed: Option<Pos>,
) -> Option<[f32; 4]> {
    if let (Some(person), Some(old)) = (patient, missed)
        && let Some((road, h)) = w.road_node(pickup)
        && let Some(at) = relief_site(person, pickup, old, (road, h))
        && w.vehicle_within(road, 6.0) == Some(false)
    {
        return Some(at);
    }
    let mut best = None;
    let mut cost = f32::INFINITY;
    for radius in [16.0, 28.0, 42.0] {
        for i in 0..8 {
            let a = i as f32 * std::f32::consts::FRAC_PI_4;
            let q = [
                pickup[0] + radius * a.cos(),
                pickup[1] + radius * a.sin(),
                pickup[2],
            ];
            let Some(p) = node(w, q) else { continue };
            if (p[2] - pickup[2]).abs() > 5.0 {
                continue;
            }
            // v7 spawns the car facing the pickup it is about to drive to.
            let at = [p[0], p[1], p[2], bearing(p, pickup).to_degrees()];
            if let Some(person) = patient {
                let Some(score) = lane_cost(person, pickup, p, missed) else {
                    continue;
                };
                if score < cost && w.vehicle_within(p, 5.0) == Some(false) {
                    cost = score;
                    best = Some(at);
                }
            } else if (12.0..55.0).contains(&dist(p, pickup))
                && w.vehicle_within(p, 5.0) == Some(false)
            {
                return Some(at);
            }
        }
        if best.is_some() {
            break;
        }
    }
    best
}

fn finish_rescue<W: World>(c: &mut Ctx<'_, W>, t: &Trip, player: Pos, car: Pos, speed: f32) {
    let Some(booked) = t.home_door else { return };
    if t.cancelled || !t.rescue || c.s.interior {
        return;
    }
    // The current main home: a switch during the ride means no handoff.
    let Some(Destination {
        key,
        door: door @ [x, y, z, heading],
        ..
    }) = c.home
    else {
        return;
    };
    if !heading.is_finite() || !home_handoff(player, car, speed, [x, y, z], booked) {
        return;
    }
    if handoff_clear(c.w, [x, y, z], t.client) {
        c.out.push(Intent::HomeHandoff { home: key, door });
    }
}

fn line<W: World>(c: &mut Ctx<'_, W>, p: Prompt) {
    c.out.push(Intent::Prompt(Channel::Chauffeur, Some(p)));
}

/// One tick of a live trip; `Some` ends it with that reason.
fn step<W: World>(c: &mut Ctx<'_, W>, t: &mut Trip) -> Option<&'static str> {
    let now = c.s.frame.ms;
    let s = c.s;
    let [model, driver_model] = t.models();
    let elapsed = now.saturating_sub(t.since);
    if let Some(task) = t.task {
        let e = match c.w.spawned(task) {
            Spawned::Pending => return (elapsed > 31_000).then_some("Pickup timed out."),
            Spawned::Failed => NONE,
            Spawned::Ready(e) => e,
        };
        t.task = None;
        if e == NONE {
            return Some("The driver is unavailable.");
        }
        if t.phase == Phase::Vehicle {
            t.car = e;
        } else {
            t.driver = e;
        }
        if t.cancelled {
            return Some("Pickup cancelled.");
        }
        if t.phase == Phase::Vehicle {
            if !belongs(c.w, e, model) {
                return Some("The requested car is unavailable.");
            }
            c.out.push(Intent::Mission(e));
            if t.rescue {
                c.out.push(Intent::Reinforce(e, true));
            }
            c.out.push(Intent::OnGround(e));
            let pos = c.w.body(e)?.pos;
            t.location = valid(pos).then_some(pos);
            *c.ticket += 1;
            c.out.push(Intent::Spawn {
                ticket: *c.ticket,
                make: Make::Ped,
                model: driver_model,
                at: [pos[0], pos[1], pos[2], 0.0],
            });
            t.task = Some(*c.ticket);
            t.change(Phase::Driver, now, c.rescue);
        } else {
            release_models(t, c.out);
            if !belongs(c.w, e, driver_model)
                || !belongs(c.w, t.car, model)
                || !c.w.seat_free(t.car, FRONT_SEAT)
            {
                return Some("The car is unavailable.");
            }
            if t.rescue {
                c.out.push(Intent::Ally(e));
                c.out.push(Intent::Protect(e, true));
            }
            c.out.push(Intent::BlockEvents(e, true));
            c.out.push(Intent::Seat {
                ped: e,
                car: t.car,
                seat: FRONT_SEAT,
            });
            c.out.push(Intent::Engine(t.car, true));
            t.change(Phase::Seating, now, c.rescue);
        }
        return None;
    }
    if t.phase == Phase::Loading {
        if t.cancelled {
            return Some("Pickup cancelled.");
        }
        if elapsed > 15000 {
            return Some("No car is available.");
        }
        if !c.w.model_ready(model) || !c.w.model_ready(driver_model) {
            return None;
        }
        let patient = t.rescue.then_some(s.pos);
        let Some(at) = approach(c.w, t.pickup, patient, t.missed_lane) else {
            return Some("No clear lane. Try another street.");
        };
        if t.rescue {
            t.spawn_curb = Some([at[0], at[1], at[2]]);
        }
        *c.ticket += 1;
        c.out.push(Intent::Spawn {
            ticket: *c.ticket,
            make: Make::Vehicle,
            model,
            at,
        });
        t.task = Some(*c.ticket);
        t.change(Phase::Vehicle, now, c.rescue);
        return None;
    }
    let car_body = c.w.body(t.car).filter(|b| b.model == model);
    let driver_body =
        c.w.body(t.driver)
            .filter(|b| b.model == driver_model && !b.dead);
    let (Some(body), Some(_)) = (car_body, driver_body) else {
        return Some("The driver is unavailable.");
    };
    let at_wheel = c.w.occupant(t.car, FRONT_SEAT);
    let seated = c.w.seated(t.client, t.car);
    let transporting =
        t.rescue && !t.cancelled && matches!(t.phase, Phase::Driving | Phase::Stopping);
    if transporting
        && (at_wheel == t.driver || at_wheel == NONE)
        && t.recovery.wait_for_seat(now, !seated || at_wheel == NONE)
    {
        return None;
    }
    if at_wheel != t.driver {
        return if t.phase == Phase::Seating && elapsed < 3000 {
            None
        } else {
            Some("The driver left the car.")
        };
    }
    if transporting && seated {
        transit_aid(s, c.out);
    }
    if t.cancelled && !matches!(t.phase, Phase::Stopping | Phase::Exit) {
        stop(t, c.out);
        if !seated {
            return Some("Pickup cancelled.");
        }
        t.change(Phase::Stopping, now, c.rescue);
        return None;
    }
    let pos = body.pos;
    t.location = valid(pos).then_some(pos);
    let player = s.pos;
    let speed = body.speed;
    let heading = body.heading;
    let (booked, client) = (t.pickup, t.client);
    macro_rules! accessible {
        ($curb:expr) => {{
            let w = RefCell::new(&mut *c.w);
            stop_access(
                player,
                pos,
                booked,
                $curb,
                |q| node(*w.borrow_mut(), q),
                |a, b| access_clear(*w.borrow_mut(), a, b, client),
            )
        }};
    }
    if t.rescue && seated && matches!(t.phase, Phase::Approach | Phase::Waiting) {
        t.change(Phase::Boarding, now, c.rescue);
    }
    if t.rescue
        && t.site_since.is_none()
        && t.phase == Phase::Waiting
        && (0.0..1.0).contains(&speed)
    {
        if t.offset_pickup.is_some_and(|curb| !accessible!(curb)) {
            // Braking can roll the truck beyond the opening. Resume the booked route.
            t.offset_pickup = None;
            t.check_access_at = now + 1000;
            drive(t, t.pickup, 7.0, c.out);
            t.change(Phase::Approach, now, c.rescue);
            return None;
        }
        if to_site(pos, t.offset_pickup.unwrap_or(t.pickup)) {
            c.rescue.road_site(pos, heading);
            t.site_since = Some(now);
        }
    }
    match t.phase {
        Phase::Seating => {
            if t.rescue
                && t.missed_lane.is_some()
                && dist(pos, t.pickup) <= 4.
                && to_site(pos, t.pickup)
                && speed < 1.
            {
                stop(t, c.out);
                t.change(Phase::Waiting, now, c.rescue);
                return None;
            }
            drive(t, t.pickup, if t.rescue { 11.0 } else { 8.0 }, c.out);
            t.progress = pos;
            t.change(Phase::Approach, now, c.rescue);
        }
        Phase::Approach | Phase::Driving => {
            let driving = t.phase == Phase::Driving;
            if driving && !seated {
                stop(t, c.out);
                return Some("You left the car.");
            }
            if driving
                && t.rescue
                && !t.cancelled
                && !at_recovery_address(pos, t.home_door)
                && t.recovery.road.recover(c.w, t.car, pos, speed, now, c.out)
            {
                t.recovery = Recovery::default();
                t.progress = pos;
                t.last_move = now;
                drive(t, t.goal, 12.0, c.out);
                return None;
            }
            if driving
                && !t.road_goal
                && dist(pos, t.goal) < 180.0
                && (!t.rescue || now >= t.check_access_at)
            {
                let direct = node(c.w, t.goal);
                let road = if t.rescue {
                    t.check_access_at = now + 750;
                    rescue_curb(t.goal, direct, |q| node(c.w, q))
                } else {
                    direct.filter(|p| dist(*p, t.goal) < 70.0)
                };
                if let Some(end) = road {
                    let reroute = dist(end, t.goal) > 3.0 || (end[2] - t.goal[2]).abs() > 3.0;
                    t.goal = end;
                    t.road_goal = true;
                    if reroute {
                        if t.rescue {
                            t.recovery = Recovery::default();
                            t.progress = pos;
                            t.last_move = now;
                        }
                        drive(t, end, 12.0, c.out);
                    }
                } else if t.rescue
                    && dist(pos, t.goal) < 20.0
                    && at_recovery_address(pos, t.home_door)
                {
                    stop(t, c.out);
                    t.change(Phase::Stopping, now, c.rescue);
                    return None;
                }
            }
            let goal = if driving { t.goal } else { t.pickup };
            let left = dist(pos, goal);
            let reached = left < (if driving { 12.0 } else { 7.0 })
                && (pos[2] - goal[2]).abs() < 5.0
                && (!driving || !t.rescue || at_recovery_address(pos, t.home_door));
            if t.rescue && !driving && !reached && left <= 15. && now >= t.check_access_at {
                let aligned = offset_brake(pos, goal, heading);
                let inbound = inbound_offset(t.progress, pos, goal);
                let brake = aligned || inbound;
                if brake {
                    t.check_access_at = now + 120;
                }
                if brake && accessible!(goal) {
                    t.offset_pickup = Some(goal);
                }
            } else if t.rescue
                && !driving
                && now >= t.check_access_at
                && !t.approach.redirected
                && let Some(curb) = t.spawn_curb
                && leaving_curb(t.progress, pos, goal, curb, elapsed, speed)
            {
                t.check_access_at = now + 120;
                if accessible!(curb) {
                    t.offset_pickup = Some(curb);
                }
            }
            if t.rescue && !driving && !reached && t.offset_pickup.is_none() {
                let stalled = t.approach.stalled(now, left);
                if stalled >= 2000 && now >= t.check_access_at && left <= 30. && speed <= 3.0 {
                    t.check_access_at = now + 350;
                    let found = {
                        let w = RefCell::new(&mut *c.w);
                        stalled_curb(
                            player,
                            pos,
                            goal,
                            speed,
                            |q| node(*w.borrow_mut(), q),
                            |p| {
                                stop_access(
                                    player,
                                    pos,
                                    booked,
                                    p,
                                    |q| node(*w.borrow_mut(), q),
                                    |a, b| access_clear(*w.borrow_mut(), a, b, client),
                                )
                            },
                        )
                    };
                    t.offset_pickup = found;
                }
                if t.offset_pickup.is_none()
                    && t.missed_lane.is_none()
                    && t.site_since.is_none()
                    && missed_pickup(&t.approach, left, stalled, elapsed)
                    && let Some(old) = t.spawn_curb
                    && dist(pos, player) > 50.
                    && approach(c.w, goal, Some(player), Some(old)).is_some()
                    && let Ok(mut replacement) = begin(c, t.goal, true)
                {
                    // No passenger or outstanding task in Approach. Release the old unit
                    // intact, leaving the same rescue active.
                    replacement.missed_lane = Some(old);
                    finish(c.w, t, c.out);
                    *t = replacement;
                    return None;
                }
                if t.offset_pickup.is_none() && t.approach.retry(now, stalled) {
                    if !t.approach.redirected
                        && !leaving_scene(&t.approach, left)
                        && dist(player, pos) > 12.
                        && !open_access(player, pos, |a, b| access_clear(c.w, a, b, client))
                    {
                        t.approach.redirected = true;
                        let better = {
                            let w = RefCell::new(&mut *c.w);
                            patient_curb(
                                player,
                                None,
                                Some(goal),
                                |q| node(*w.borrow_mut(), q),
                                |a, b| access_clear(*w.borrow_mut(), a, b, client),
                            )
                        };
                        if let Some(better) = better {
                            t.pickup = better;
                            t.approach.closest = None;
                            t.last_move = now;
                            t.progress = pos;
                            drive(t, better, 10., c.out);
                            return None;
                        }
                    }
                    drive(t, goal, 7.0, c.out);
                    t.last_move = now;
                }
            }
            if reached || (!driving && t.offset_pickup.is_some()) {
                t.spawn_curb = None;
                stop(t, c.out);
                let next = if driving {
                    Phase::Stopping
                } else {
                    Phase::Waiting
                };
                t.change(next, now, c.rescue);
            } else {
                line(
                    c,
                    Prompt::Road {
                        rescue: t.rescue,
                        driving,
                        left,
                    },
                );
                if dist(pos, t.progress) > 3.0 {
                    t.last_move = now;
                    t.progress = pos;
                    t.retries = 0;
                }
                let still = now.saturating_sub(t.last_move);
                if driving && t.rescue {
                    // A seated patient must never be put out in traffic.
                    let still = t.recovery.stalled(pos, goal, now, still);
                    let target = {
                        let w = &mut *c.w;
                        t.recovery
                            .redirect(pos, goal, now, still, || heading, |q| node(w, q))
                    };
                    if let Some(target) = target {
                        let diverting = t.recovery.via.is_some();
                        drive(t, target, if diverting { 8.0 } else { 18.0 }, c.out);
                        t.progress = pos;
                        t.last_move = now;
                    }
                    let target = t.recovery.target(goal);
                    t.recovery.momentum.step(
                        c.w, t.car, pos, speed, left, true, target, now, still, c.out,
                    );
                    return None;
                }
                if t.rescue && !t.cancelled && dist(player, pos) > 12. {
                    let clearance = left.min(dist(player, pos));
                    let stalled = t.approach.stalled(now, left);
                    t.recovery.momentum.step(
                        c.w, t.car, pos, speed, clearance, false, goal, now, stalled, c.out,
                    );
                }
                if still > 12_000 && (still > 40_000 || !body.at_lights) {
                    if t.retries >= 2 {
                        stop(t, c.out);
                        if !driving {
                            return Some("The driver cannot reach you. Try another street.");
                        }
                        t.cancelled = true;
                        t.change(Phase::Stopping, now, c.rescue);
                        c.out
                            .push(Intent::Status("The driver cannot reach your waypoint."));
                    } else {
                        drive(t, goal, if driving { 16.0 } else { 7.0 }, c.out);
                        t.last_move = now;
                        t.retries += 1;
                    }
                }
                if !driving && (elapsed > 90_000 || dist(player, t.pickup) > 100.0) {
                    return Some("Pickup expired.");
                }
            }
        }
        Phase::Waiting => {
            let d = dist(player, pos);
            if seated {
                t.change(Phase::Boarding, now, c.rescue);
            } else if elapsed > 100_000 || d > 100.0 {
                return Some("Pickup expired.");
            } else {
                let board = if t.rescue && s.in_any_vehicle {
                    line(c, Prompt::ExitVehicleToBoard(d));
                    false
                } else if t.rescue {
                    let outside = !s.interior;
                    let mut near = outside && can_evac(t.site_since, now, player, pos, speed);
                    if near && let Some(curb) = t.offset_pickup {
                        near = now >= t.check_access_at && accessible!(curb);
                        if now >= t.check_access_at {
                            t.check_access_at = now + 300;
                        }
                    }
                    // Carry across an open courtyard only when a stopped unit has a clear
                    // route.
                    if outside
                        && !near
                        && now >= t.check_access_at
                        && t.site_since
                            .is_some_and(|at| now.saturating_sub(at) >= 2300)
                        && d > 12.
                        && d <= 50.
                        && (0.0..1.0).contains(&speed)
                        && (player[2] - pos[2]).abs() < 3.
                    {
                        t.check_access_at = now + 300;
                        near = t.offset_pickup.is_none_or(|curb| accessible!(curb))
                            && open_access(player, pos, |a, b| access_clear(c.w, a, b, client));
                    }
                    line(
                        c,
                        if near {
                            Prompt::Evacuating
                        } else {
                            Prompt::MeetTruck(d)
                        },
                    );
                    near && !t
                        .site_since
                        .is_some_and(|at| c.rescue.staging_road_team(at, now))
                } else if d <= 10.0 && (player[2] - pos[2]).abs() < 3.0 && speed < 1.0 {
                    line(c, Prompt::HoldToRide(d));
                    s.pressed == Some(Channel::Chauffeur) && !s.menu_open
                } else {
                    line(c, Prompt::ChauffeurWaiting(d));
                    false
                };
                if board && !s.in_any_vehicle {
                    let w = &mut *c.w;
                    let car = t.car;
                    let free = |seat: u64| w.seat_free(car, seat as i32);
                    let seat = if t.rescue {
                        t.approach.passenger_seat(free)
                    } else {
                        [1, 2, 0]
                            .into_iter()
                            .find(|&seat| w.seat_free(car, seat as i32))
                    };
                    let Some(seat) = seat else {
                        return Some("No passenger seat is free.");
                    };
                    c.out.push(Intent::Seat {
                        ped: t.client,
                        car: t.car,
                        seat: seat as i32,
                    });
                    t.change(Phase::Boarding, now, c.rescue);
                }
            }
        }
        Phase::Boarding => {
            if seated {
                if t.rescue {
                    c.rescue.onboard();
                }
                if let Some(end) = node(c.w, t.goal).filter(|p| {
                    if t.rescue {
                        dist(*p, t.goal) < 12.0 && (p[2] - t.goal[2]).abs() < 4.0
                    } else {
                        dist(*p, t.goal) < 70.0 && dist(*p, pos) >= 12.0
                    }
                }) {
                    t.goal = end;
                    t.road_goal = true;
                }
                if t.rescue && dist(pos, t.goal) < 12.0 && at_recovery_address(pos, t.home_door) {
                    stop(t, c.out);
                    t.change(Phase::Stopping, now, c.rescue);
                    return None;
                }
                drive(t, t.goal, 18.0, c.out);
                t.progress = pos;
                t.change(Phase::Driving, now, c.rescue);
            } else if elapsed > 3000 {
                t.change(Phase::Waiting, now, c.rescue);
            }
        }
        Phase::Stopping => {
            if !seated {
                return Some("Ride ended.");
            }
            // A collision can push a braking truck off the curb. Only an explicit
            // cancellation may end far from home.
            if t.rescue
                && !t.cancelled
                && (!at_recovery_address(pos, t.home_door)
                    || dist(pos, t.goal) > 24.
                    || (elapsed > 10_000 && speed >= 0.8))
            {
                t.recovery = Recovery::default();
                t.progress = pos;
                t.change(Phase::Driving, now, c.rescue);
                drive(t, t.goal, 12., c.out);
                return None;
            }
            if speed < 0.8 {
                c.out.push(Intent::LeaveVehicle(t.client));
                t.check_access_at = now + 150;
                t.change(Phase::Exit, now, c.rescue);
            } else if elapsed > 10000 {
                return Some("Ride ended. Get out when the car stops.");
            }
        }
        Phase::Exit => {
            if t.rescue && !t.cancelled {
                if seated || s.in_any_vehicle {
                    t.check_access_at = now + 150;
                    return (elapsed > 6000).then_some("PandaMed   Exit the truck when safe.");
                }
                if now < t.check_access_at {
                    return None;
                }
                finish_rescue(c, t, player, pos, speed);
                transit_aid(s, c.out);
            }
            if !seated || elapsed > 6000 {
                return Some(if t.cancelled {
                    "Ride ended."
                } else {
                    "You have arrived."
                });
            }
        }
        Phase::Loading | Phase::Vehicle | Phase::Driver => {}
    }
    None
}

/// v7 `road_tick` after any dispatch: timers, cancellation, one step, cleanup.
pub(crate) fn tick<W: World>(c: &mut Ctx<'_, W>, trip: &mut Option<Trip>, cancel: bool) {
    let Some(t) = trip.as_mut() else { return };
    let (me, now) = (c.s.frame.owner.actor, c.s.frame.ms);
    let delta = now.saturating_sub(t.last);
    t.last = now;
    if cancel {
        if t.rescue {
            c.rescue.cancel();
        }
        t.cancelled = true;
    }
    if !c.s.ready || c.s.paused {
        t.since += delta;
        t.last_move += delta;
        if t.rescue {
            t.approach.pause(delta);
            t.recovery.pause(delta);
            if let Some(at) = &mut t.site_since {
                *at += delta;
            }
        }
        return;
    }
    let left = t.client != me || c.s.dead;
    if t.rescue
        && !matches!(t.phase, Phase::Driving | Phase::Stopping | Phase::Exit)
        && !c.rescue.awaiting_road()
    {
        t.cancelled = true;
    }
    t.cancelled |= left;
    let result = if left && t.task.is_none() {
        Some("Ride ended.")
    } else {
        step(c, t)
    };
    if let Some(reason) = result {
        finish(c.w, t, c.out);
        *trip = None;
        c.out.push(Intent::Prompt(Channel::Chauffeur, None));
        c.out.push(Intent::Status(reason));
    }
}
