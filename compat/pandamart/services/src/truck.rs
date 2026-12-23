//! shopdealertruck.rs: one roadside visit at a time. The shop opens at the parked driver's
//! window; there is no remote purchase. The v7 offline checkout drill is not ported.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::road::{Ctx, node};
use crate::world::{access_clear, belongs, clear};
use crate::{
    Channel, Entity, Intent, Make, NONE, Point as Pos, Prompt, Spawned, World, bearing,
    flat as distance, valid,
};

pub(crate) const TRUCK: &str = "stockade";
pub(crate) const CLERKS: [&str; 2] = ["s_m_x_aa_ammunationcity_00", "s_m_x_aa_barstaffformal_00"];
const FRONT: i32 = -1;
const COUNTER_MS: u64 = 1_500;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum VisitPhase {
    Loading,
    Truck,
    Driver,
    Seating,
    Driving,
    Stopping,
    Trading,
}
use VisitPhase as Phase;

pub(crate) struct Visit {
    client: Entity,
    curb: Pos,
    origin: Pos,
    /// Where the truck is, or where it was called to.
    pub(crate) spot: Option<Pos>,
    pub(crate) truck: Entity,
    pub(crate) driver: Entity,
    clerk: &'static str,
    models: bool,
    task: Option<u64>,
    pub(crate) cancelled: bool,
    pub(crate) phase: VisitPhase,
    since: u64,
    last: u64,
    attempts: u32,
    /// The last tick the counter was verified open.
    counter: Option<u64>,
    /// A charge or delivery needs a clear window on this exact tick.
    window_clear: bool,
}

fn current(counter: Option<u64>, now: u64) -> bool {
    counter.is_some_and(|at| now.saturating_sub(at) < COUNTER_MS)
}

fn keep_browsing(counter: Option<u64>, now: u64, distance: f32, eligible: bool) -> bool {
    current(counter, now) && (eligible || distance <= 4.5)
}

fn nearby(a: Pos, b: Pos, radius: f32) -> bool {
    valid(a) && valid(b) && (a[2] - b[2]).abs() < 3. && distance(a, b) <= radius
}

fn at_window(
    player: Pos,
    cab: Pos,
    speed: f32,
    on_foot: bool,
    clear: impl FnOnce() -> bool,
) -> bool {
    on_foot && nearby(player, cab, 4.5) && (0.0..0.7).contains(&speed) && clear()
}

/// A short continuation of the curb's own street, never a parallel road across a divider.
fn continuation(curb: Pos, guide: Pos, road: impl FnOnce(Pos) -> Option<Pos>) -> Option<Pos> {
    let d = distance(guide, curb);
    if !valid(guide) || !(8.0..=21.0).contains(&d) || (guide[2] - curb[2]).abs() > 2.5 {
        return None;
    }
    let ux = (guide[0] - curb[0]) / d;
    let uy = (guide[1] - curb[1]) / d;
    let aim = [curb[0] + ux * 36., curb[1] + uy * 36., guide[2]];
    let lane = road(aim)?;
    let across = (lane[0] - aim[0]) * uy - (lane[1] - aim[1]) * ux;
    (nearby(lane, aim, 7.) && across.abs() <= 3.5).then_some(lane)
}

fn spawn_lane(p: Pos, curb: Pos, player: Pos, yaw: f32) -> bool {
    let d = distance(p, player);
    let ahead = (p[1] - player[1]) * yaw.cos() - (p[0] - player[0]) * yaw.sin();
    valid(p)
        && (30.0..85.0).contains(&distance(p, curb))
        && (p[2] - curb[2]).abs() <= 5.
        && d >= 25.
        && (d >= 60. || ahead <= 0.35 * d)
}

/// One candidate spawn per tick, behind the camera first.
fn approach(w: &mut impl World, t: &Visit, player: Pos, yaw: f32) -> Option<[f32; 4]> {
    if !yaw.is_finite() {
        return None;
    }
    let yaw = if yaw.abs() > std::f32::consts::TAU + 0.01 {
        yaw.to_radians()
    } else {
        yaw
    };
    let sweep = [4., 3., 5., 2., 6., 1., 7., 0.][t.attempts as usize % 8];
    let pass = t.attempts / 8;
    let radius = match pass {
        0 => 15.,
        1 => 45.,
        _ => 68.,
    };
    let (sin, cos) = (yaw + sweep * std::f32::consts::FRAC_PI_4).sin_cos();
    let [x, y, z] = t.curb;
    let first = node(w, [x - sin * radius, y + cos * radius, z])?;
    let p = if pass == 0 {
        continuation(t.curb, first, |q| node(w, q))?
    } else {
        first
    };
    if !spawn_lane(p, t.curb, player, yaw) || w.vehicle_within(p, 6.) != Some(false) {
        return None;
    }
    // The vehicle census misses people and barriers. v7 faces the truck
    // toward the curb it is called to.
    let h = bearing(p, [x, y, z]);
    let (sin, cos) = h.sin_cos();
    for side in [0., 1., -1.] {
        let point = |d: f32| {
            [
                p[0] + side * cos - d * sin,
                p[1] + side * sin + d * cos,
                p[2] + 1.,
            ]
        };
        if !clear(w, point(-3.8), point(3.8), t.client) {
            return None;
        }
    }
    Some([p[0], p[1], p[2], h.to_degrees()])
}

fn drive(t: &Visit, target: Pos, retry: bool, out: &mut Vec<Intent>) {
    out.push(Intent::Drive {
        driver: t.driver,
        car: t.truck,
        to: target,
        speed: 9.,
        style: if retry { 0x0010_4083 } else { 786603 },
    });
}

fn release_models(t: &mut Visit, out: &mut Vec<Intent>) {
    if std::mem::take(&mut t.models) {
        out.push(Intent::Release(TRUCK));
        out.push(Intent::Release(t.clerk));
    }
}

/// Hand the pair back to traffic intact. Never push the player out, drive off with them or
/// delete a vehicle they can still see.
pub(crate) fn finish(w: &mut impl World, t: &mut Visit, me: Entity, out: &mut Vec<Intent>) {
    release_models(t, out);
    let driver = belongs(w, t.driver, t.clerk);
    if belongs(w, t.truck, TRUCK) {
        if matches!(t.phase, Phase::Stopping | Phase::Trading) {
            out.push(Intent::Unstick(t.truck));
        }
        if driver
            && me == t.client
            && w.occupant(t.truck, FRONT) == t.driver
            && w.body(t.driver).is_some_and(|b| !b.dead)
            && !w.seated(me, t.truck)
        {
            drive(t, t.origin, false, out);
        }
        out.push(Intent::NoLongerNeeded(t.truck));
    }
    if driver {
        out.push(Intent::BlockEvents(t.driver, false));
        out.push(Intent::NoLongerNeeded(t.driver));
    }
}

fn on_foot<W: World>(c: &Ctx<'_, W>) -> bool {
    !c.s.interior && !c.s.in_any_vehicle
}

pub(crate) fn begin<W: World>(c: &mut Ctx<'_, W>) -> Result<Visit, &'static str> {
    let (s, now) = (c.s, c.s.frame.ms);
    if !s.ready || s.paused || !s.can_spawn {
        return Err("The dealer is unavailable right now.");
    }
    if !on_foot(c) {
        return Err("Call the dealer from the roadside on foot.");
    }
    let player = s.pos;
    if !valid(player) {
        return Err("Move closer to a road and call again.");
    }
    let Some(curb) = node(c.w, player).filter(|p| nearby(*p, player, 30.)) else {
        return Err("Move closer to a road and call again.");
    };
    let clerk = CLERKS
        .into_iter()
        .find(|name| c.w.ped_model(name))
        .ok_or("No dealer available.")?;
    c.out.push(Intent::Request(TRUCK));
    c.out.push(Intent::Request(clerk));
    Ok(Visit {
        client: s.frame.owner.actor,
        curb,
        origin: curb,
        spot: Some(curb),
        truck: NONE,
        driver: NONE,
        clerk,
        models: true,
        task: None,
        cancelled: false,
        phase: Phase::Loading,
        since: now,
        last: now,
        attempts: 0,
        counter: None,
        window_clear: false,
    })
}

impl Visit {
    fn change(&mut self, phase: Phase, now: u64) {
        self.phase = phase;
        self.since = now;
        self.attempts = 0;
    }

    /// The same customer, driver, stopped truck and clear approach were seen moments ago.
    pub(crate) fn shopping(&self, now: u64) -> bool {
        current(self.counter, now)
    }

    pub(crate) fn can_checkout(&self, now: u64) -> bool {
        self.window_clear && self.shopping(now)
    }

    pub(crate) fn close_shop(&mut self) {
        self.counter = None;
    }

    fn withdraw(&mut self, out: &mut Vec<Intent>) {
        out.push(Intent::Prompt(Channel::Dealer, None));
        self.close_shop();
    }

    /// True once when the counter opens.
    fn trade<W: World>(&mut self, c: &mut Ctx<'_, W>, distance: f32, eligible: bool) -> bool {
        let now = c.s.frame.ms;
        self.window_clear = eligible;
        if keep_browsing(self.counter, now, distance, eligible) {
            if eligible {
                self.counter = Some(now);
            }
            return false;
        }
        self.counter = None;
        if c.s.menu_open {
            self.withdraw(c.out);
            return false;
        }
        c.out.push(Intent::Prompt(
            Channel::Dealer,
            Some(if eligible {
                Prompt::HoldToShop(distance)
            } else {
                Prompt::MeetDealer(distance)
            }),
        ));
        if c.s.pressed == Some(Channel::Dealer) && eligible {
            c.out.push(Intent::Prompt(Channel::Dealer, None));
            self.counter = Some(now);
            return true;
        }
        false
    }
}

// A cancellation still drains the current task. Never start the second or seat a driver after.
fn step<W: World>(c: &mut Ctx<'_, W>, t: &mut Visit) -> Result<bool, &'static str> {
    let (s, now) = (c.s, c.s.frame.ms);
    let elapsed = now.saturating_sub(t.since);
    if let Some(task) = t.task {
        let entity = match c.w.spawned(task) {
            Spawned::Pending => {
                return if elapsed > 31_000 {
                    Err("Dealer dispatch timed out.")
                } else {
                    Ok(false)
                };
            }
            Spawned::Failed => NONE,
            Spawned::Ready(e) => e,
        };
        t.task = None;
        if t.phase == Phase::Truck {
            t.truck = entity;
        } else {
            t.driver = entity;
        }
        if t.cancelled {
            return Err("Dealer dismissed.");
        }
        if t.phase == Phase::Truck {
            if !belongs(c.w, entity, TRUCK) {
                return Err("No truck available.");
            }
            c.out.push(Intent::Mission(entity));
            c.out.push(Intent::OnGround(entity));
            let pos = c.w.body(entity).map_or([f32::NAN; 3], |b| b.pos);
            if !valid(pos) {
                return Err("No truck available.");
            }
            *c.ticket += 1;
            c.out.push(Intent::Spawn {
                ticket: *c.ticket,
                make: Make::Ped,
                model: t.clerk,
                at: [pos[0], pos[1], pos[2], 0.],
            });
            t.task = Some(*c.ticket);
            t.change(Phase::Driver, now);
        } else {
            release_models(t, c.out);
            if !belongs(c.w, entity, t.clerk)
                || !belongs(c.w, t.truck, TRUCK)
                || !c.w.seat_free(t.truck, FRONT)
            {
                return Err("No dealer available.");
            }
            c.out.push(Intent::BlockEvents(entity, true));
            c.out.push(Intent::Seat {
                ped: entity,
                car: t.truck,
                seat: FRONT,
            });
            c.out.push(Intent::Engine(t.truck, true));
            t.change(Phase::Seating, now);
        }
        return Ok(false);
    }
    if t.cancelled {
        return Err("Dealer dismissed.");
    }
    let player = s.pos;
    if !valid(player) || distance(player, t.curb) > 80. {
        return Err("The dealer has left.");
    }
    if t.phase == Phase::Loading {
        if elapsed > 15_000 {
            return Err("No truck available.");
        }
        if !c.w.model_ready(TRUCK) || !c.w.model_ready(t.clerk) {
            return Ok(false);
        }
        if !on_foot(c) || !s.can_spawn {
            return Err("Call again from the roadside.");
        }
        let Some(at) = approach(c.w, t, player, s.camera_yaw) else {
            t.attempts += 1;
            return if t.attempts >= 24 {
                Err("No clear lane. Try another street.")
            } else {
                Ok(false)
            };
        };
        t.origin = [at[0], at[1], at[2]];
        *c.ticket += 1;
        c.out.push(Intent::Spawn {
            ticket: *c.ticket,
            make: Make::Vehicle,
            model: TRUCK,
            at,
        });
        t.task = Some(*c.ticket);
        t.change(Phase::Truck, now);
        return Ok(false);
    }
    let truck_body = c.w.body(t.truck).filter(|b| b.model == TRUCK);
    let driver_body = c.w.body(t.driver).filter(|b| b.model == t.clerk && !b.dead);
    let (Some(body), Some(driver)) = (truck_body, driver_body) else {
        return Err("The dealer is unavailable.");
    };
    if c.w.occupant(t.truck, FRONT) != t.driver {
        return if t.phase == Phase::Seating && elapsed < 3_000 {
            Ok(false)
        } else {
            Err("The dealer left the truck.")
        };
    }
    let (truck, speed) = (body.pos, body.speed);
    if !valid(truck) || !speed.is_finite() {
        return Err("The dealer is unavailable.");
    }
    t.spot = Some(truck);
    match t.phase {
        Phase::Seating => {
            drive(t, t.curb, false, c.out);
            t.change(Phase::Driving, now);
        }
        Phase::Driving => {
            if nearby(truck, t.curb, 9.)
                || (elapsed > 12_000 && speed < 1. && nearby(truck, t.curb, 16.))
            {
                c.out.push(Intent::Halt {
                    driver: t.driver,
                    car: t.truck,
                });
                t.change(Phase::Stopping, now);
            } else if elapsed > 85_000 {
                return Err("The dealer cannot reach you. Try another street.");
            } else if speed < 0.8 && elapsed > 20_000 * (u64::from(t.attempts) + 1) {
                drive(t, t.curb, true, c.out);
                t.attempts += 1;
            }
        }
        Phase::Stopping => {
            if speed < 0.6 && nearby(truck, t.curb, 19.) {
                c.out.push(Intent::Handbrake(t.truck, true));
                t.change(Phase::Trading, now);
                c.out
                    .push(Intent::Status("The dealer is here. Walk up to the cab."));
            } else if elapsed > 8_000 {
                return Err("The dealer could not stop here.");
            }
        }
        Phase::Trading => {
            let cab = driver.pos;
            if !valid(cab) || !nearby(truck, t.curb, 22.) || distance(player, cab) > 55. {
                return Err("The dealer has left.");
            }
            let foot = on_foot(c);
            let client = t.client;
            let eligible = at_window(player, cab, speed, foot, || {
                access_clear(
                    c.w,
                    [player[0], player[1], player[2] + 0.4],
                    [cab[0], cab[1], cab[2] + 0.3],
                    client,
                )
            });
            if t.shopping(now) {
                t.since = now;
            }
            if now.saturating_sub(t.since) >= 150_000 {
                return Err("The dealer has left.");
            }
            return Ok(t.trade(c, distance(player, cab), eligible));
        }
        Phase::Loading | Phase::Truck | Phase::Driver => {}
    }
    Ok(false)
}

/// After the rides. True once per new shop.
pub(crate) fn tick<W: World>(
    c: &mut Ctx<'_, W>,
    visit: &mut Option<Visit>,
    dismiss: bool,
    busy: bool,
) -> bool {
    let Some(t) = visit.as_mut() else {
        return false;
    };
    let (me, now) = (c.s.frame.owner.actor, c.s.frame.ms);
    t.window_clear = false;
    let delta = now.saturating_sub(t.last);
    t.last = now;
    t.cancelled |= dismiss;
    if !c.s.ready || c.s.paused {
        t.since += delta;
        t.withdraw(c.out);
        return false;
    }
    t.cancelled |= busy || t.client != me || c.s.dead;
    if t.cancelled {
        t.spot = None;
    }
    match step(c, t) {
        Ok(open) => open,
        Err(reason) => {
            t.withdraw(c.out);
            finish(c.w, t, me, c.out);
            *visit = None;
            if !busy {
                c.out.push(Intent::Status(reason));
            }
            false
        }
    }
}
