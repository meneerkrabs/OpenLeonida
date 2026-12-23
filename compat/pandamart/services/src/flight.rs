//! shopair.rs flights: search a pad, fly in, board, fly to the waypoint or the main home.
//! Our helicopter and pilot only; the player is never moved by hand.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::air_pure::*;
use crate::rescue::transit_aid;
use crate::road::Ctx;
use crate::world::{belongs, clear};
use crate::{
    Channel, Entity, Intent, Loadout, Make, NONE, Point as Pos, Prompt, Spawned, World,
    flat as distance, valid,
};
use pandamart_island::Deeds;

pub(crate) const AIRCRAFT: &str = "swift";
pub(crate) const PILOT: &str = "s_m_x_aa_yachtcaptainmid_00";
const DRIVER_SEAT: i32 = -1;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FlightPhase {
    SearchPickup,
    Aircraft,
    Pilot,
    Seat,
    Reposition,
    Approach,
    Waiting,
    Boarding,
    Climb,
    Cruise,
    SearchLanding,
    LineUp,
    Descent,
    Exit,
}
use FlightPhase as Phase;

pub(crate) struct Flight {
    pub(crate) rescue: bool,
    rescue_touchdown: Option<u64>,
    pub(crate) client: Entity,
    target: Pos,
    origin: Pos,
    /// When the owned helipad may be probed again (v7 `pad_retry`).
    pad_retry: u64,
    pickup_focus: Option<Pos>,
    pickup: Pos,
    pub(crate) phase: FlightPhase,
    since: u64,
    last: u64,
    next: u64,
    trial: usize,
    task: Option<u64>,
    pub(crate) heli: Entity,
    pub(crate) pilot: Entity,
    pub(crate) pos: Pos,
    pub(crate) heading: f32,
    skid: f32,
    rotor: f32,
    pub(crate) speed: f32,
    altitude: f32,
    landing: Pos,
    parachute: Parachute,
    cancelled: bool,
    returning: bool,
    stream_focus: Option<Pos>,
    models: bool,
}

impl Flight {
    fn new(me: Entity, from: Pos, to: Pos, now: u64) -> Self {
        Self {
            rescue: false,
            rescue_touchdown: None,
            client: me,
            // Never ask for collision at a missing-ground sentinel's altitude.
            target: [to[0], to[1], to[2].clamp(0.0, 400.0)],
            origin: from,
            pad_retry: now,
            pickup_focus: None,
            pickup: from,
            phase: Phase::SearchPickup,
            since: now,
            last: now,
            next: now,
            trial: 0,
            task: None,
            heli: NONE,
            pilot: NONE,
            pos: from,
            heading: heading(from, to),
            skid: 0.0,
            rotor: 0.0,
            speed: 0.0,
            altitude: cruise_z(from, to),
            landing: from,
            parachute: Parachute::Checking,
            cancelled: false,
            returning: false,
            stream_focus: None,
            models: false,
        }
    }

    /// Where to meet, while the player is still expected there.
    pub(crate) fn marker(&self) -> Option<Pos> {
        (!self.cancelled
            && !self.returning
            && matches!(
                self.phase,
                Phase::Aircraft
                    | Phase::Pilot
                    | Phase::Seat
                    | Phase::Reposition
                    | Phase::Approach
                    | Phase::Waiting
            ))
        .then_some(if self.heli == NONE {
            self.pickup
        } else {
            self.pos
        })
    }

    /// The pad the aircraft is flying to, pinned on the map only while it is too far from
    /// where it was called to be found on foot (v7 `Flight::marker`'s `landing`).
    pub(crate) fn landing(&self) -> Option<Pos> {
        (matches!(self.phase, Phase::Reposition | Phase::Approach)
            && self.pickup.iter().all(|n| n.is_finite())
            && distance(self.origin, self.pickup) > 25.)
            .then_some(self.pickup)
    }

    /// The host's streaming focus is ours right now.
    pub(crate) fn streaming(&self) -> bool {
        self.stream_focus.is_some()
    }

    fn change(&mut self, phase: Phase, now: u64) {
        self.phase = phase;
        self.since = now;
        self.next = now;
        self.speed = 0.0;
    }

    fn retry_pickup(&mut self, now: u64, out: &mut Vec<Intent>) {
        // Keep the aircraft, its pilot and the next untried ring. A failed final check is
        // not a new order; give the helipad two seconds before it is probed again.
        self.pad_retry = now + 2000;
        self.change(Phase::SearchPickup, now);
        out.push(Intent::Status(
            "Pickup area blocked. Looking for another landing spot.",
        ));
    }

    fn course(&self) -> Pos {
        if self.returning {
            self.pickup
        } else {
            self.target
        }
    }

    fn abort(&mut self, now: u64, out: &mut Vec<Intent>) {
        if self.cancelled {
            return;
        }
        self.cancelled = true;
        match self.phase {
            Phase::Climb
            | Phase::Cruise
            | Phase::SearchLanding
            | Phase::LineUp
            | Phase::Descent => {
                self.returning = true;
                self.trial = 0;
                self.change(Phase::Climb, now);
                out.push(Intent::Status(
                    "Flight cancelled. Returning to the pickup point.",
                ));
            }
            Phase::Exit => {}
            _ => out.push(Intent::Status("Helicopter pickup cancelled.")),
        }
    }
}

fn exists(w: &mut impl World, e: Entity) -> bool {
    e != NONE && w.body(e).is_some()
}

fn position(f: &Flight, out: &mut Vec<Intent>) {
    let pitch = if matches!(f.phase, Phase::Cruise | Phase::LineUp) {
        -(f.speed * 0.002).min(0.1)
    } else {
        0.0
    };
    out.push(Intent::Place {
        entity: f.heli,
        pos: f.pos,
        pitch,
        heading: f.heading,
    });
}

fn prompt(out: &mut Vec<Intent>, p: Prompt) {
    out.push(Intent::Prompt(Channel::Ride, Some(p)));
}

fn free_models(f: &mut Flight, out: &mut Vec<Intent>) {
    if f.models {
        out.push(Intent::Release(AIRCRAFT));
        out.push(Intent::Release(PILOT));
        f.models = false;
    }
}

/// Release only the two entities made for this trip. Never delete a vehicle from under a
/// passenger.
pub(crate) fn release(w: &mut impl World, f: &mut Flight, out: &mut Vec<Intent>) {
    free_models(f, out);
    let (h, p) = (f.heli, f.pilot);
    if belongs(w, h, AIRCRAFT) {
        // A pickup cancelled on approach must not drop a frozen aircraft onto the street.
        let airborne_pickup = matches!(
            f.phase,
            Phase::SearchPickup
                | Phase::Aircraft
                | Phase::Pilot
                | Phase::Seat
                | Phase::Reposition
                | Phase::Approach
        );
        let seats = w.body(h).map_or(0, |b| b.seats);
        let empty = airborne_pickup
            && (1..=15).contains(&seats)
            && (0..seats).all(|seat| w.seat_free(h, seat));
        let driver = w.occupant(h, DRIVER_SEAT);
        let our_driver = belongs(w, p, PILOT);
        if empty
            && (driver == NONE || driver == p && our_driver)
            && (!exists(w, f.client) || !w.seated(f.client, h))
        {
            if our_driver {
                out.push(Intent::Delete(p));
            }
            out.push(Intent::Delete(h));
            return;
        }
        out.push(Intent::Freeze(h, false));
        out.push(Intent::NoLongerNeeded(h));
    }
    if belongs(w, p, PILOT) {
        out.push(Intent::BlockEvents(p, false));
        out.push(Intent::NoLongerNeeded(p));
    }
}

fn driver_in_seat(w: &mut impl World, f: &Flight) -> bool {
    w.occupant(f.heli, DRIVER_SEAT) == f.pilot
        && w.body(f.pilot).is_some_and(|b| b.model == PILOT && !b.dead)
}

// Occupancy tests include our own helicopter. Clear the old site vertically first.
fn climbing_from_pickup(f: &mut Flight, dt: f32) -> bool {
    let hover = f.pickup[2] + 35.0;
    if f.pos[2] >= hover {
        return false;
    }
    if vertical(f, hover, 12.0, dt) {
        f.speed = 0.0;
    }
    true
}

/// The surface under a skid sample: the pad's slab on the owned helipad, else the ground.
fn surface(w: &mut impl World, f: &Flight, paid_pad: bool, u: f32, v: f32, h: f32) -> Option<f32> {
    if paid_pad {
        slab_height(w, u, v, f.heli)
    } else {
        w.ground([u, v, h])
    }
}

/// Check the ground, water, skids, rotor disk, vertical approach and nearby vehicles. On the
/// owned helipad every sample is the slab's own height (v7 `paid_pad`).
fn pad(w: &mut impl World, f: &Flight, at: Pos, pickup: bool, deeds: Deeds) -> Option<Pos> {
    let [x, y, base] = at;
    let local = distance(if pickup { f.origin } else { f.course() }, at) < 87.0;
    let known_floor = (pickup || f.returning) && local;
    let from_z = if local {
        (base + 45.0).min(f.altitude - 10.0)
    } else {
        f.altitude - 10.0
    };
    let paid_pad = island_surface(at, deeds);
    let z = surface(w, f, paid_pad, x, y, from_z)?;
    if known_floor && (z - base).abs() > 3.0 {
        return None;
    }
    // Do not strand the passenger on a rooftop: a path, road or open field. The pad's own
    // approaches are the island's.
    if !known_floor && !paid_pad {
        let here = [x, y, z];
        let walk = w.safe_coord([x, y, z + 0.5]);
        if !walk.is_some_and(|p| walkable(here, p))
            && !w.road_node(here).is_some_and(|(p, _)| near_road(here, p))
            && !open_field(z, |dx, dy| {
                let p = [x + dx, y + dy, z + 4.0];
                let h = w.ground(p)?;
                let wet = w.water(p).is_some_and(|wz| wz > h - 0.4);
                (!wet).then_some(h)
            })
        {
            return None;
        }
    }
    if w.water([x, y, z + 4.0]).is_some_and(|wz| wz > z - 0.4) {
        return None;
    }
    if !clear(w, [x, y, z + 0.5], [x, y, f.altitude - 9.0], f.heli) {
        return None;
    }
    for j in 0..8 {
        let (s, c) = (j as f32 * std::f32::consts::FRAC_PI_4).sin_cos();
        let floor = surface(w, f, paid_pad, x + c * 2.6, y + s * 2.6, z + 4.0)?;
        if (floor - z).abs() > 0.4 {
            return None;
        }
        let (u, v) = (x + c * f.rotor, y + s * f.rotor);
        if !clear(w, [x, y, z + 1.1], [u, v, z + 1.1], f.heli)
            || !clear(w, [u, v, z + 1.5], [u, v, f.altitude - 9.0], f.heli)
        {
            return None;
        }
    }
    let site = [x, y, z];
    (w.vehicle_within(site, f.rotor) == Some(false)).then_some(site)
}

fn search_pickup<W: World>(c: &mut Ctx<'_, W>, f: &mut Flight, dt: f32) -> Option<&'static str> {
    let now = c.s.frame.ms;
    if now < f.next {
        return None;
    }
    // Platinum only checks the nearest ring, then asks for the truck.
    if f.rescue && (f.trial >= 8 || now.saturating_sub(f.since) >= 2500 || f.heli != NONE) {
        return Some("No clear landing zone. Armored pickup requested.");
    }
    f.next = now + if f.rescue { 12 } else { 60 };
    if f.heli != NONE {
        if !belongs(c.w, f.heli, AIRCRAFT)
            || !driver_in_seat(c.w, f)
            || c.w.seated(f.client, f.heli)
        {
            return Some("Helicopter pickup interrupted.");
        }
        if climbing_from_pickup(f, dt) {
            position(f, c.out);
            f.next = now;
            return None;
        }
    } else if f.rotor == 0.0 {
        // Only streaming the models has a timeout.
        if !c.w.model_ready(AIRCRAFT) || !c.w.model_ready(PILOT) {
            return (now.saturating_sub(f.since) > 20_000)
                .then_some("Helicopter models unavailable.");
        }
        let Some((lo, hi)) = c.w.dimensions(AIRCRAFT) else {
            return Some("The helicopter is unavailable.");
        };
        f.skid = (-lo[2]).clamp(0.5, 3.0) + 0.08;
        f.rotor = (-lo[1]).max(hi[1]).max(-lo[0]).max(hi[0]).max(7.0) + 0.75;
    }
    let player = c.s.pos;
    let clearance = f.rotor.max(11.0);
    // The owner's helipad is the first candidate of a booked ride, never of Platinum's.
    let preferred = if f.rescue {
        None
    } else {
        owned_pad(f.origin, true, c.deeds)
    };
    let use_pad = preferred.is_some_and(|_| now >= f.pad_retry);
    let spot = if let Some(p) = preferred.filter(|_| use_pad) {
        // If the owner called from the H, wait for them to step off it.
        if distance(player, p) < clearance {
            prompt(c.out, Prompt::StepOffPad(clearance));
            f.next = now + 250;
            return None;
        }
        f.pad_retry = now + 2000;
        p
    } else {
        let (spot, focus) = pickup_probe(f.origin, f.trial);
        if f.trial >= PICKUP_LOCAL && f.pickup_focus != Some(focus) {
            c.out.push(Intent::RequestCollision(focus));
            f.pickup_focus = Some(focus);
            f.next = now + 600;
            return None;
        }
        if f.trial.is_multiple_of(8) {
            prompt(c.out, Prompt::Searching(distance(f.origin, spot)));
        }
        f.trial += 1;
        if distance(player, spot) < clearance {
            return None;
        }
        spot
    };
    c.out.push(Intent::RequestCollision(spot));
    let site = pad(c.w, f, spot, true, c.deeds);
    if site.is_none() && use_pad && wait_for_pad(f.trial, f.since, now) {
        // The island's panels stream individually: hold the search here for a while.
        f.next = now + 350;
        f.pad_retry = f.next;
        prompt(c.out, Prompt::PadWaiting);
        return None;
    }
    let site = site?;
    f.pickup = site;
    if f.heli != NONE {
        f.change(Phase::Reposition, now);
        return None;
    }
    if !c.s.can_spawn {
        return Some("The helicopter is unavailable. Try again later.");
    }
    f.pos = [
        site[0],
        site[1],
        site[2] + if f.rescue { 24.0 } else { 35.0 },
    ];
    f.heading = heading(site, f.target);
    *c.ticket += 1;
    c.out.push(Intent::Spawn {
        ticket: *c.ticket,
        make: Make::Vehicle,
        model: AIRCRAFT,
        at: [site[0], site[1], f.pos[2], f.heading.to_degrees()],
    });
    f.task = Some(*c.ticket);
    f.change(Phase::Aircraft, now);
    None
}

fn finish_task<W: World>(c: &mut Ctx<'_, W>, f: &mut Flight) -> Option<&'static str> {
    let now = c.s.frame.ms;
    let Some(task) = f.task else {
        return Some("The pickup is unavailable.");
    };
    let e = match c.w.spawned(task) {
        Spawned::Pending => {
            return (now.saturating_sub(f.since) > 31_000).then_some("The pickup did not respond.");
        }
        Spawned::Failed => NONE,
        Spawned::Ready(e) => e,
    };
    f.task = None;
    let model = if f.phase == Phase::Aircraft {
        AIRCRAFT
    } else {
        PILOT
    };
    if !belongs(c.w, e, model) {
        return Some("The helicopter is unavailable.");
    }
    c.out.push(Intent::Mission(e));
    if f.phase == Phase::Aircraft {
        f.heli = e;
        if f.cancelled {
            return Some("Helicopter pickup cancelled.");
        }
        c.out.push(Intent::Freeze(e, true));
        c.out.push(Intent::Engine(e, true));
        position(f, c.out);
        *c.ticket += 1;
        c.out.push(Intent::Spawn {
            ticket: *c.ticket,
            make: Make::Ped,
            model: PILOT,
            at: [
                f.pickup[0],
                f.pickup[1],
                f.pickup[2],
                f.heading.to_degrees(),
            ],
        });
        f.task = Some(*c.ticket);
        f.change(Phase::Pilot, now);
    } else {
        f.pilot = e;
        free_models(f, c.out);
        if f.cancelled {
            return Some("Helicopter pickup cancelled.");
        }
        if !belongs(c.w, f.heli, AIRCRAFT) || !c.w.seat_free(f.heli, DRIVER_SEAT) {
            return Some("The helicopter is unavailable.");
        }
        c.out.push(Intent::BlockEvents(e, true));
        c.out.push(Intent::Seat {
            ped: e,
            car: f.heli,
            seat: DRIVER_SEAT,
        });
        f.change(Phase::Seat, now);
    }
    None
}

/// Recheck the skids' footprint after streaming and again near touchdown. On the owned helipad
/// the slab itself must stand under the centre and every skid sample (v7 `island_surface`).
fn final_clear(w: &mut impl World, f: &Flight, [x, y, z]: Pos, deeds: Deeds) -> bool {
    let top = (f.pos[2] - f.skid - 0.2).min(z + 15.0);
    if top > z + 0.7 {
        for [dx, dy] in [[0.0, 0.0], [-2.0, 0.0], [2.0, 0.0], [0.0, -2.0], [0.0, 2.0]] {
            if !clear(w, [x + dx, y + dy, z + 0.5], [x + dx, y + dy, top], f.heli) {
                return false;
            }
        }
    }
    if island_surface([x, y, z], deeds) {
        return supported_pad([x, y, z], |u, v| slab_height(w, u, v, f.heli));
    }
    top <= z + 0.7 || w.ground([x, y, top]).is_some_and(|h| (h - z).abs() <= 0.45)
}

fn go_around(f: &mut Flight, now: u64, out: &mut Vec<Intent>) {
    if f.phase == Phase::Approach {
        f.retry_pickup(now, out);
    } else {
        f.change(Phase::Climb, now);
        out.push(Intent::Status(
            "Landing area blocked. Looking for another spot.",
        ));
    }
}

fn descend<W: World>(c: &mut Ctx<'_, W>, f: &mut Flight, dt: f32) {
    let now = c.s.frame.ms;
    let pickup = f.phase == Phase::Approach;
    let site = if pickup { f.pickup } else { f.landing };
    let h = f.heli;
    let left = f.pos[2] - site[2] - f.skid;
    if now >= f.next {
        f.next = now + 250;
        c.out.push(Intent::RequestCollision(site));
        if left < 40.0 && !final_clear(c.w, f, site, c.deeds) {
            go_around(f, now, c.out);
            return;
        }
    }
    let fast = pickup && f.rescue;
    if fast && left <= 8.0 && c.rescue.deploy(f.pos, site, f.heading, now) {
        position(f, c.out);
        return;
    }
    let limit = if fast {
        (left * 1.8).clamp(1.7, 15.0)
    } else {
        (left * 0.65).clamp(1.1, if pickup { 7.0 } else { 17.0 })
    };
    let landed = vertical(f, site[2] + f.skid, limit, dt);
    position(f, c.out);
    if !landed {
        return;
    }
    let raised = island_surface(site, c.deeds);
    if raised {
        // The normal ground snap would settle on the soil underneath. Validate the actual
        // footprint even between the timed probes, and never snap to the ground.
        if !final_clear(c.w, f, site, c.deeds) {
            go_around(f, now, c.out);
            return;
        }
    }
    // v7 settles the gear first, so an aircraft left above the ground is put down again on
    // every tick until it reads there.
    if !raised {
        c.out.push(Intent::OnGround(h));
    }
    // The route is predictive. Confirm the actual aircraft reached the site before
    // cutting power or asking the passenger to exit.
    let actual = c.w.body(h).map_or([f32::NAN; 3], |b| b.pos);
    if !touchdown_ok(f.pos, actual, raised) {
        if pickup || raised {
            go_around(f, now, c.out);
        } else {
            prompt(c.out, Prompt::Settling);
        }
        return;
    }
    c.out.push(Intent::Engine(h, false));
    if pickup {
        f.trial = 0;
        if f.rescue {
            f.rescue_touchdown = Some(now);
        }
        f.change(Phase::Waiting, now);
        c.out.push(Intent::Status(if f.rescue {
            "PandaMed   Your flight is ready. Boarding now."
        } else {
            "Your helicopter has landed. Hold Y within 15 m to board."
        }));
    } else {
        f.change(Phase::Exit, now);
        c.out.push(Intent::LeaveVehicle(f.client));
        c.out.push(Intent::Status(if f.returning {
            "Back at the pickup point."
        } else {
            "The helicopter has landed."
        }));
    }
}

fn check_parachute(l: &mut impl Loadout, f: &mut Flight, now: u64) {
    if !f.parachute.pending() || now < f.next {
        return;
    }
    f.next = now + 125;
    let count = l.ready().then(|| l.parachutes()).flatten().map(i64::from);
    f.parachute
        .check(count, now.saturating_sub(f.since) >= 5000, || {
            l.give_parachute()
        });
}

fn board<W: World>(
    c: &mut Ctx<'_, W>,
    l: &mut impl Loadout,
    f: &mut Flight,
    aboard: bool,
) -> Option<&'static str> {
    let (now, s) = (c.s.frame.ms, c.s);
    let (h, my_pos) = (f.heli, s.pos);
    let d = distance(my_pos, f.pickup);
    let elapsed = now.saturating_sub(f.since);
    if aboard {
        if !driver_in_seat(c.w, f) {
            return Some("The pilot is no longer at the controls.");
        }
        if f.rescue {
            c.rescue.onboard();
        }
        if f.phase == Phase::Waiting {
            f.change(Phase::Boarding, now);
        }
        check_parachute(l, f, now);
        if now.saturating_sub(f.since) >= 1200 && !f.parachute.pending() {
            c.out.push(Intent::Engine(h, true));
            f.pos = c.w.body(h).map_or(f.pos, |b| b.pos);
            f.change(Phase::Climb, now);
            c.out.push(Intent::Status(match f.parachute {
                Parachute::Issued => {
                    "Parachute provided. Cancel the flight to return to the pickup point."
                }
                Parachute::Carried => {
                    "Taking off. Cancel the flight to return to the pickup point."
                }
                _ => "Parachute unconfirmed. Stay aboard until landing.",
            }));
        }
    } else if pickup_expired(distance(f.origin, f.pickup), d, elapsed) {
        return Some("The helicopter pickup expired.");
    } else if f.phase == Phase::Waiting {
        if f.rescue
            && f.rescue_touchdown
                .is_none_or(|at| now.saturating_sub(at) > 6500)
        {
            return Some("Unable to board. Armored pickup requested.");
        }
        if can_board(my_pos, f.pickup) {
            prompt(
                c.out,
                if f.rescue {
                    Prompt::Evacuating
                } else {
                    Prompt::HoldToBoard(d)
                },
            );
            let pressed = s.pressed == Some(Channel::Ride) && !s.menu_open;
            if (f.rescue || pressed)
                && (!f.rescue || !s.interior)
                && driver_in_seat(c.w, f)
                && c.w.seat_free(h, 0)
                && !s.in_any_vehicle
            {
                if f.rescue {
                    c.rescue.seating(now);
                }
                c.out.push(Intent::Seat {
                    ped: f.client,
                    car: h,
                    seat: 0,
                });
                f.change(Phase::Boarding, now);
            }
        } else {
            prompt(c.out, Prompt::Helicopter(d));
        }
    } else if elapsed > 3000 {
        f.change(Phase::Waiting, now);
        c.out.push(Intent::Status(if f.rescue {
            "PandaMed   Retrying your seat."
        } else {
            "The seat was not available. Hold Y to try again."
        }));
    }
    None
}

fn path_blocked(w: &mut impl World, f: &Flight, course: Pos, left: f32) -> bool {
    let t = (100.0 / left).min(1.0);
    let ahead = [
        f.pos[0] + (course[0] - f.pos[0]) * t,
        f.pos[1] + (course[1] - f.pos[1]) * t,
        f.pos[2],
    ];
    let dx = (course[0] - f.pos[0]) / left;
    let dy = (course[1] - f.pos[1]) / left;
    [0.0, -f.rotor, f.rotor].into_iter().any(|side| {
        let offset = |p: Pos| [p[0] - side * dy, p[1] + side * dx, p[2] - 4.0];
        !clear(w, offset(f.pos), offset(ahead), f.heli)
    })
}

fn focus_ground(f: &mut Flight, at: Pos, out: &mut Vec<Intent>) {
    out.push(Intent::RequestCollision(at));
    out.push(Intent::Focus(at));
    f.stream_focus = Some(at);
}

fn travel<W: World>(c: &mut Ctx<'_, W>, f: &mut Flight, dt: f32) {
    let now = c.s.frame.ms;
    let course = f.course();
    let left = distance(f.pos, course);
    match f.phase {
        Phase::Climb => {
            if vertical(f, f.altitude, 18.0, dt) {
                f.change(
                    if f.trial == 0 {
                        Phase::Cruise
                    } else {
                        Phase::SearchLanding
                    },
                    now,
                );
            }
        }
        Phase::Cruise => {
            if now >= f.next {
                f.next = now + 240;
                if left <= 400.0 {
                    c.out.push(Intent::RequestCollision(course));
                }
                if left > 12.0 && path_blocked(c.w, f, course, left) {
                    if f.altitude < 600.0 {
                        f.altitude += 60.0;
                        f.change(Phase::Climb, now);
                    } else if !f.returning {
                        f.returning = true;
                        f.trial = 0;
                        c.out.push(Intent::Status(
                            "Flight path blocked. Returning to the pickup point.",
                        ));
                    } else {
                        f.target = [f.pos[0], f.pos[1], f.pickup[2]];
                        f.returning = false;
                        f.trial = 0;
                        f.change(Phase::SearchLanding, now);
                        c.out.push(Intent::Status(
                            "Route blocked. Looking for a place to land.",
                        ));
                    }
                    return;
                }
                prompt(
                    c.out,
                    Prompt::Cruise {
                        rescue: f.rescue,
                        returning: f.returning,
                        left,
                    },
                );
            }
            if horizontal(f, course, 58.0, dt) {
                f.change(Phase::SearchLanding, now);
                c.out
                    .push(Intent::Status("Looking for a clear landing area."));
            }
        }
        Phase::SearchLanding => {
            if now < f.next {
                return;
            }
            // The owner's helipad is the first probe of a drop-off within reach of it.
            let (spot, focus) = if !f.returning && f.trial == 0 {
                owned_pad(course, false, c.deeds)
                    .map_or_else(|| landing_probe(course, f.trial), |p| (p, p))
            } else {
                landing_probe(course, f.trial)
            };
            let radius = distance(course, spot);
            prompt(c.out, Prompt::LandingSearch(radius));
            if f.stream_focus != Some(focus) {
                let initial = f.stream_focus.is_none();
                focus_ground(f, focus, c.out);
                f.next = now + if initial { 2500 } else { 600 };
                if f.trial == LOCAL_PROBES {
                    c.out.push(Intent::Status(
                        "No clear spot nearby. Widening the landing search.",
                    ));
                }
                return;
            }
            f.next = now + 90;
            c.out.push(Intent::RequestCollision(spot));
            let result = pad(c.w, f, spot, false, c.deeds);
            if result.is_none()
                && wait_for_pad(f.trial, f.since, now)
                && island_surface(spot, c.deeds)
            {
                f.next = now + 350;
                return;
            }
            // Only advance after probing: a go-around resumes at the next point.
            f.trial += 1;
            if let Some(site) = result {
                f.landing = site;
                focus_ground(f, site, c.out);
                f.change(Phase::LineUp, now);
                prompt(
                    c.out,
                    Prompt::LandingFound {
                        rescue: f.rescue,
                        returning: f.returning,
                        away: distance(course, site),
                    },
                );
            }
            return;
        }
        Phase::LineUp => {
            let site = f.landing;
            let remaining = distance(f.pos, site);
            if now >= f.next {
                f.next = now + 240;
                if remaining > 12.0 && path_blocked(c.w, f, site, remaining) {
                    f.change(Phase::SearchLanding, now);
                    c.out.push(Intent::Status(
                        "Approach blocked. Looking for another spot.",
                    ));
                    return;
                }
            }
            if horizontal(f, site, 15.0, dt) {
                f.change(Phase::Descent, now);
            }
        }
        _ => return,
    }
    position(f, c.out);
}

fn step<W: World>(
    c: &mut Ctx<'_, W>,
    l: &mut impl Loadout,
    f: &mut Flight,
) -> Option<&'static str> {
    let (now, s) = (c.s.frame.ms, c.s);
    let dt = (now.saturating_sub(f.last) as f32 * 0.001).min(0.15);
    f.last = now;
    if f.task.is_some() {
        return finish_task(c, f);
    }
    if f.rescue
        && matches!(
            f.phase,
            Phase::SearchPickup
                | Phase::Seat
                | Phase::Reposition
                | Phase::Approach
                | Phase::Waiting
        )
        && !c.rescue.awaiting_air()
    {
        return Some("PandaMed pickup ended.");
    }
    if f.cancelled
        && !f.returning
        && matches!(
            f.phase,
            Phase::SearchPickup
                | Phase::Seat
                | Phase::Reposition
                | Phase::Approach
                | Phase::Waiting
                | Phase::Boarding
        )
    {
        return Some("Helicopter pickup cancelled.");
    }
    if f.phase == Phase::SearchPickup {
        return search_pickup(c, f, dt);
    }
    if !belongs(c.w, f.heli, AIRCRAFT) {
        return Some("Helicopter service ended.");
    }
    let aboard = c.w.seated(f.client, f.heli);
    if f.rescue
        && aboard
        && !f.cancelled
        && !f.returning
        && matches!(
            f.phase,
            Phase::Climb
                | Phase::Cruise
                | Phase::SearchLanding
                | Phase::LineUp
                | Phase::Descent
                | Phase::Exit
        )
    {
        transit_aid(s, c.out);
    }
    let elapsed = now.saturating_sub(f.since);
    match f.phase {
        Phase::Seat => {
            if driver_in_seat(c.w, f) {
                f.change(Phase::Approach, now);
                c.out.push(Intent::Status(if f.rescue {
                    "PandaMed   Armed medics inbound."
                } else {
                    "Your helicopter is coming in to land."
                }));
            } else if elapsed > 5000 {
                return Some("The pilot could not board.");
            }
        }
        Phase::Reposition => {
            if aboard || !driver_in_seat(c.w, f) {
                return Some("Helicopter pickup interrupted.");
            }
            let site = f.pickup;
            let left = distance(f.pos, site);
            let height = (site[2] + 35.0).max(f.pos[2]);
            if f.pos[2] < height {
                if vertical(f, height, 12.0, dt) {
                    f.speed = 0.0;
                }
            } else {
                if now >= f.next && left > 0.05 {
                    f.next = now + 240;
                    if path_blocked(c.w, f, site, left) {
                        f.retry_pickup(now, c.out);
                        return None;
                    }
                }
                if horizontal(f, site, 15.0, dt) {
                    f.change(Phase::Approach, now);
                }
            }
            position(f, c.out);
        }
        Phase::Approach => {
            let d = distance(s.pos, f.pickup);
            if f.rescue && (elapsed > 11000 || d > 18.0) {
                return Some("Landing blocked. Armored pickup requested.");
            }
            if d < f.rotor.max(11.0) && !aboard {
                prompt(c.out, Prompt::StepAway(d));
                f.speed = 0.0;
                f.next = now;
                return None;
            }
            prompt(c.out, Prompt::Landing(d));
            descend(c, f, dt);
        }
        Phase::Waiting | Phase::Boarding => return board(c, l, f, aboard),
        Phase::Exit => {
            if !aboard || elapsed > 12_000 {
                if f.rescue && !aboard && !f.cancelled && !f.returning {
                    transit_aid(s, c.out);
                }
                return Some(if f.returning {
                    "Back at the pickup point."
                } else {
                    "Flight complete."
                });
            }
            if elapsed > 3500 {
                prompt(c.out, Prompt::PressToGetOut);
            }
        }
        Phase::Climb | Phase::Cruise | Phase::SearchLanding | Phase::LineUp | Phase::Descent => {
            if !aboard {
                return Some("You left the helicopter.");
            }
            if !f.returning && !driver_in_seat(c.w, f) {
                f.abort(now, c.out);
            }
            if matches!(f.phase, Phase::LineUp | Phase::Descent) && f.stream_focus.is_none() {
                let site = f.landing;
                focus_ground(f, site, c.out);
            }
            if f.phase == Phase::Descent {
                descend(c, f, dt);
            } else {
                travel(c, f, dt);
            }
        }
        _ => return Some("Helicopter unavailable."),
    }
    None
}

/// Start a flight to `to`, or say why not.
pub(crate) fn begin<W: World>(
    c: &mut Ctx<'_, W>,
    to: Pos,
    rescue: bool,
) -> Result<Flight, &'static str> {
    let (s, me) = (c.s, c.s.frame.owner.actor);
    if !s.ready {
        return Err("Helicopter service unavailable.");
    }
    if !valid(to) || !valid_route(s.pos, to) {
        return Err("Set a waypoint at least 100 m away.");
    }
    if s.interior || s.in_any_vehicle {
        return Err("Go outside on foot to call the helicopter.");
    }
    let mut f = Flight::new(me, s.pos, to, s.frame.ms);
    f.rescue = rescue;
    c.out.push(Intent::Request(AIRCRAFT));
    c.out.push(Intent::Request(PILOT));
    f.models = true;
    Ok(f)
}

pub(crate) fn tick<W: World>(
    c: &mut Ctx<'_, W>,
    l: &mut impl Loadout,
    flight: &mut Option<Flight>,
    cancel: bool,
) {
    let Some(f) = flight.as_mut() else { return };
    let (now, me) = (c.s.frame.ms, c.s.frame.owner.actor);
    if cancel {
        if f.rescue {
            c.rescue.cancel();
        }
        f.abort(now, c.out);
    }
    if now.saturating_sub(f.last) < 8 {
        return;
    }
    if c.s.paused || !c.s.ready {
        if f.stream_focus.take().is_some() {
            c.out.push(Intent::ClearFocus);
        }
        f.since += now.saturating_sub(f.last);
        f.last = now;
        return;
    }
    let ended = if f.client != me || c.s.dead {
        if f.task.is_some() {
            f.cancelled = true;
            finish_task(c, f)
        } else {
            Some("Helicopter service ended.")
        }
    } else {
        step(c, l, f)
    };
    if (ended.is_some()
        || !matches!(
            f.phase,
            Phase::SearchLanding | Phase::LineUp | Phase::Descent
        ))
        && f.stream_focus.take().is_some()
    {
        c.out.push(Intent::ClearFocus);
    }
    if let Some(reason) = ended {
        release(c.w, f, c.out);
        *flight = None;
        c.out.push(Intent::Prompt(Channel::Ride, None));
        c.out.push(Intent::Status(reason));
    }
}
