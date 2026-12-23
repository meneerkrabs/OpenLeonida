//! shoprescue.rs: one live injury per dispatch, six medics, air first with one road
//! fallback. The medics' defence is shopguards.rs `attackers` and `cover`, decided here from
//! host readings: never the player, staff or passers-by. The v7 offline test drills (forced
//! injury, pursuit staging) are not ported.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::med::Destination;
use crate::world::{Ray, belongs};
use crate::{
    Entity as Ped, Intent, Make, NONE, Point as Pos, Sight, Spawned, THREATS, World, flat as dist,
    slant, valid,
};

pub(crate) const MEDIC: &str = "s_m_x_aa_emt_00";
pub(crate) const BACKUP: &str = "s_m_x_aa_privatesecurityhighend_00";
pub(crate) const AIR_RESPONSE_MS: u64 = 30_000;
pub(crate) const ROAD_RESPONSE_MS: u64 = 45_000;
pub(crate) const REARM_MS: u64 = 90_000;
pub(crate) const ROWS: [f32; 3] = [2.1, -2.1, 0.];
pub(crate) const MEDICS: usize = ROWS.len() * 2;
// Leave a full descent for the last pair even on a slower script tick.
pub(crate) const DEPLOY_MS: u64 = 2_000;
pub(crate) const READY_BY_MS: u64 = DEPLOY_MS + 400;
pub(crate) const DESCENT_MS: u64 = 880;
pub(crate) const TEAM_WINDOW_MS: u64 = READY_BY_MS + DESCENT_MS;
// During a five-star replacement pickup, the fifth serial create finished
// 5.17 s after stopping. Release immediately once the last one settles.
// Bound only the roadside wait, leaving 3.5 s for passenger boarding.
pub(crate) const ROAD_TEAM_MS: u64 = 8_000;

#[derive(Clone, Copy)]
pub(crate) struct Site {
    pub(crate) roof: Pos,
    pub(crate) ground: Pos,
    pub(crate) heading: f32,
    pub(crate) start: u64,
    pub(crate) airborne: bool,
}

impl Site {
    // Three pairs, one on either side of the forward, aft and central
    // sections. Leave the centre free for the aircraft or armored pickup.
    pub(crate) fn position(self, index: usize, progress: f32) -> Pos {
        let t = progress.clamp(0., 1.);
        let (sin, cos) = self.heading.sin_cos();
        let side = if index.is_multiple_of(2) { -1. } else { 1. };
        let r = side * if self.airborne { 2.1 + 2.4 * t } else { 3.8 };
        let f = ROWS[index / 2];
        [
            self.ground[0] + r * cos - f * sin,
            self.ground[1] + r * sin + f * cos,
            self.roof[2] + (self.ground[2] + 1. - self.roof[2]) * t,
        ]
    }
}

#[derive(Clone, Copy)]
pub(crate) struct Task {
    pub(crate) ticket: u64,
    pub(crate) began: u64,
    pub(crate) index: usize,
    pub(crate) site: Site,
}

#[derive(Default, Clone, Copy)]
pub(crate) struct Medic {
    pub(crate) ped: Ped,
    pub(crate) descent: Option<(Site, u64)>,
    pub(crate) check_weapon: u64,
}

pub(crate) struct Incident {
    pub(crate) since: u64,
    pub(crate) deadline: u64,
    pub(crate) paused_at: Option<u64>,
    pub(crate) seat_grace: bool,
    pub(crate) to: Pos,
    pub(crate) order: Option<bool>,
    pub(crate) air: bool,
    pub(crate) boarded: bool,
    pub(crate) boarded_at: Option<u64>,
    pub(crate) finishing: bool,
    pub(crate) site: Option<Site>,
    pub(crate) next: usize,
    pub(crate) retries: u8,
    pub(crate) task: Option<Task>,
    pub(crate) team: [Medic; MEDICS],
    pub(crate) requested: [&'static str; 2],
    pub(crate) model: &'static str,
    pub(crate) scan_at: u64,
    pub(crate) threats: [Ped; THREATS],
    pub(crate) threat_count: usize,
    /// The air pickup fell back to the road; said once.
    pub(crate) fallback: bool,
}

impl Incident {
    pub(crate) fn new(now: u64, to: Pos, air: bool) -> Self {
        Self {
            since: now,
            deadline: now
                + if air {
                    AIR_RESPONSE_MS
                } else {
                    ROAD_RESPONSE_MS
                },
            paused_at: None,
            seat_grace: false,
            to,
            order: Some(air),
            air,
            boarded: false,
            boarded_at: None,
            finishing: false,
            site: None,
            next: 0,
            retries: 0,
            task: None,
            team: [Medic::default(); MEDICS],
            requested: [""; 2],
            model: "",
            scan_at: 0,
            threats: [NONE; THREATS],
            threat_count: 0,
            fallback: false,
        }
    }
    pub(crate) fn staging_road_team(&self, stopped: u64, now: u64) -> bool {
        !self.air
            && !self.boarded
            && !self.finishing
            && now.saturating_sub(stopped) < ROAD_TEAM_MS
            && self.deadline.saturating_sub(now) > 3500
            && (self.next < self.team.len() || self.task.is_some())
    }
    pub(crate) fn settle_spawn(&mut self, index: usize, missing: bool) {
        // Only one task can be outstanding. Retry an empty result once
        // in the same slot, never spawn a second copy of a live medic.
        if missing && self.retries == 0 {
            self.next = index;
            self.retries = 1;
        } else {
            self.retries = 0;
        }
    }
    pub(crate) fn resume(&mut self, now: u64) {
        if let Some(at) = self.paused_at.take() {
            let delta = now.saturating_sub(at);
            self.deadline += delta;
            if let Some(at) = &mut self.boarded_at {
                *at += delta;
            }
        }
    }
    pub(crate) fn seat_requested(&mut self, now: u64) {
        // Allow one pending 3 s seat request to resolve across the cutoff.
        // Retrying a bad seat must not keep the patient protected forever.
        if !self.seat_grace && !self.boarded && !self.finishing && now + 3500 > self.deadline {
            self.deadline = now + 3500;
            self.seat_grace = true;
        }
    }
    pub(crate) fn vehicle_ended(&mut self, now: u64) {
        // Never dispatch another vehicle if a passenger gets out or the
        // trip completes. Only an unsuccessful pickup gets a fallback.
        if self.air && !self.boarded && !self.finishing {
            self.air = false;
            self.deadline = now + ROAD_RESPONSE_MS;
            self.seat_grace = false;
            self.order = Some(false);
            self.site = None;
            self.fallback = true;
        } else {
            self.finishing = true;
        }
    }
    pub(crate) fn check_response(&mut self, now: u64, busy: bool) {
        self.resume(now);
        if self.finishing {
            return;
        }
        if self.order.is_none() && !busy {
            self.vehicle_ended(now);
        } else if self.boarded {
            // Cover the departure for a few seconds after confirmed boarding.
            self.finishing = now.saturating_sub(*self.boarded_at.get_or_insert(now)) >= 8000;
        } else if now >= self.deadline {
            self.vehicle_ended(now);
        }
    }
}

pub(crate) fn critical(then: Option<i32>, health: i32, max: i32) -> bool {
    (1..=10000).contains(&max)
        && (1..=max).contains(&health)
        && health * 100 <= max * 35
        && then.is_some_and(|v| v > health)
}

#[derive(Default)]
pub(crate) struct Rescue {
    player: Ped,
    previous: Option<i32>,
    cooldown: u64,
    pub(crate) active: Option<Incident>,
}

fn team_member(ped: Ped, me: Ped, model: &str) -> bool {
    ped != NONE && ped != me && (model == MEDIC || model == BACKUP)
}

fn ours(w: &mut impl World, ped: Ped, me: Ped, model: &'static str) -> bool {
    team_member(ped, me, model) && belongs(w, ped, model)
}

/// v7 `people_within`'s reach around the patient.
pub(crate) const REACH: f32 = 50.0;

/// v7 `protected_guest_model`: both versions of each protagonist (shoplook::protagonist), the
/// one not controlled too, a herring gull and no model at all; model keys as GET_ENTITY_MODEL
/// reports them.
fn protected_model(model: u64) -> bool {
    matches!(
        model,
        0 | 0xf531_fc25_3ec0_dcaa
            | 0x6b13_b6b4_3f95_9856
            | 0xa6b9_10d6_4a40_0959
            | 0xfbf1_dae4_1545_b75d
            | 0xb743_1d4f_0c0a_634f
    )
}

/// v7 `possible_attacker`: not nobody, the patient, the team or a protagonist.
fn possible_attacker(h: Ped, model: u64, me: Ped, team: &[Ped]) -> bool {
    h != NONE && h != me && !team.contains(&h) && !protected_model(model)
}

/// v7 `defending`: before boarding, whoever fights the patient; once aboard, only an attacker
/// already confirmed, while they still fight the patient or any medic.
fn defending(
    h: Ped,
    prior: Option<&[Ped]>,
    patient: bool,
    responders: impl FnOnce() -> bool,
) -> bool {
    match prior {
        None => patient,
        Some(confirmed) => confirmed.contains(&h) && (patient || responders()),
    }
}

/// v7 `exposed_head`: the probe finished and met nothing before the target, or the target first.
fn exposed_head(ray: Ray, target: Ped) -> bool {
    target != NONE
        && match ray {
            Ray::Clear => true,
            Ray::First(first, _) => first == target,
            Ray::Unfinished => false,
        }
}

/// v7 `medic_target`: split the team across the attackers from this medic's index and limit
/// the synchronous probes per scan to four.
fn medic_target(
    targets: &[Ped],
    index: usize,
    mut visible: impl FnMut(Ped) -> bool,
) -> Option<Ped> {
    if targets.is_empty() {
        return None;
    }
    targets
        .iter()
        .copied()
        .cycle()
        .skip(index % targets.len())
        .take(targets.len().min(4))
        .find(|&h| visible(h))
}

/// shopguards.rs `attackers`, decided here from host readings: the people within 50 m of
/// `origin` who are not the patient, the team or a protagonist, fight the patient (or, once
/// boarded, are confirmed and still fight the patient or a medic), are no player, are not down
/// and are not one of the mod's own actors (`crew` is this core's own, `World::mod_actor` the
/// rest). Never the player, staff or passers-by. Writes at most `THREATS` and returns the
/// count.
#[allow(clippy::too_many_arguments)]
fn attackers(
    w: &mut impl World,
    me: Ped,
    origin: Pos,
    team: &[Ped],
    crew: &[Ped],
    prior: Option<&[Ped]>,
    out: &mut [Ped; THREATS],
    places: &mut [Pos; THREATS],
) -> usize {
    let mut n = 0;
    let mut index = 0;
    while let Some(p) = w.person(index) {
        index += 1;
        let h = p.ped;
        if !(0.3..=REACH).contains(&slant(p.at, origin))
            || !possible_attacker(h, p.model, me, team)
            || crew.contains(&h)
        {
            continue;
        }
        let patient = w.in_combat(h, me) == Some(true);
        let responders = || {
            team.iter()
                .any(|t| *t != NONE && w.body(*t).is_some() && w.in_combat(h, *t) == Some(true))
        };
        if !defending(h, prior, patient, responders) {
            continue;
        }
        // An unreadable player check refuses the person, as v7 refuses everyone without IS_PLAYER.
        if w.is_player(h) != Some(false) || w.dead_or_dying(h) || w.mod_actor(h) {
            continue;
        }
        if n < THREATS {
            out[n] = h;
            places[n] = p.at;
            n += 1;
        }
    }
    n
}

/// v7 `medic_head`: the head bone, only when it is read and lies within 2.2 m of its ped.
fn head(w: &mut impl World, ped: Ped, at: Pos) -> Option<Pos> {
    w.head(ped)
        .filter(|h| valid(*h) && *h != [0.; 3] && slant(*h, at) <= 2.2)
}

/// shopguards.rs `cover`: a medic who is up and not yet fighting is given the first attacker
/// of this scan, from his own index, whose head he can see. `places` are where this scan found
/// the targets. The engine owns the weapon, cover, aim tracking, shots and damage.
fn cover(
    w: &mut impl World,
    medic: Ped,
    targets: &[Ped],
    places: &[Pos],
    index: usize,
) -> Option<Ped> {
    if w.dead_or_dying(medic) || w.in_combat(medic, NONE) == Some(true) {
        return None;
    }
    let at = w.body(medic)?.pos;
    let from = head(w, medic, at)?;
    medic_target(targets, index, |h| {
        let found = targets.iter().zip(places).find(|(t, _)| **t == h);
        found
            .and_then(|(_, &at)| head(w, h, at))
            .is_some_and(|to| exposed_head(w.ray(from, to, medic, crate::SIGHT), h))
    })
}

/// Treat a living patient up to full health.
pub(crate) fn transit_aid(s: &Sight, out: &mut Vec<Intent>) {
    if (1..=10000).contains(&s.max_health) && (1..s.max_health).contains(&s.health) {
        out.push(Intent::SetHealth(s.frame.owner.actor, s.max_health));
    }
}

impl Rescue {
    pub(crate) fn medics(&self) -> impl Iterator<Item = Ped> + '_ {
        self.active
            .iter()
            .flat_map(|i| i.team.iter().map(|m| m.ped))
            .filter(|p| *p != NONE)
    }
    fn incident<T>(&mut self, update: impl FnOnce(&mut Incident) -> T) -> Option<T> {
        self.active.as_mut().filter(|r| !r.finishing).map(update)
    }
    pub(crate) fn order(&mut self) -> Option<(bool, Pos)> {
        self.incident(|i| i.order.take().map(|air| (air, i.to)))
            .flatten()
    }
    pub(crate) fn cancel(&mut self) {
        self.incident(|i| i.finishing = true);
    }
    pub(crate) fn awaiting_road(&mut self) -> bool {
        self.incident(|i| !i.air && !i.boarded).unwrap_or(false)
    }
    pub(crate) fn awaiting_air(&mut self) -> bool {
        self.incident(|i| i.air && !i.boarded).unwrap_or(false)
    }
    pub(crate) fn staging_road_team(&mut self, stopped: u64, now: u64) -> bool {
        self.incident(|i| i.staging_road_team(stopped, now))
            .unwrap_or(false)
    }
    pub(crate) fn seating(&mut self, now: u64) {
        self.incident(|i| i.seat_requested(now));
    }
    pub(crate) fn onboard(&mut self) {
        self.incident(|i| i.boarded = true);
    }
    pub(crate) fn road_site(&mut self, pos: Pos, heading: f32) {
        self.incident(|i| {
            if !i.air && i.site.is_none() {
                i.site = Some(Site {
                    roof: pos,
                    ground: [pos[0], pos[1], pos[2] - 0.6],
                    heading,
                    start: i.since,
                    airborne: false,
                });
            }
        });
    }
    /// Hold the aircraft briefly above the verified landing area while the detail descends.
    pub(crate) fn deploy(&mut self, pos: Pos, ground: Pos, heading: f32, now: u64) -> bool {
        self.incident(|i| {
            if !i.air || i.boarded {
                return false;
            }
            let site = i.site.get_or_insert(Site {
                roof: pos,
                ground,
                heading,
                start: now,
                airborne: true,
            });
            now.saturating_sub(site.start) < TEAM_WINDOW_MS
                && (i.next < i.team.len()
                    || i.task.is_some()
                    || i.team.iter().any(|p| p.descent.is_some()))
        })
        .unwrap_or(false)
    }

    /// Once per tick, before the rides consume this tick's order.
    #[allow(clippy::too_many_arguments)]
    pub(crate) fn tick(
        &mut self,
        s: &Sight,
        w: &mut impl World,
        covered: bool,
        home: Option<Destination>,
        busy: bool,
        crew: [Ped; 3],
        ticket: &mut u64,
        out: &mut Vec<Intent>,
    ) {
        let (me, now) = (s.frame.owner.actor, s.frame.ms);
        if self.active.is_none() && !covered {
            self.previous = None;
            return;
        }
        if !s.ready || s.paused || me == NONE {
            self.previous = None;
            if let Some(i) = &mut self.active {
                i.paused_at.get_or_insert(now);
            }
            return;
        }
        let (health, max) = (s.health, s.max_health);
        let dead = health <= 0 || s.dead;
        let changed = self.player != me;
        self.player = me;
        let before = if changed || dead {
            self.previous = None;
            None
        } else {
            self.previous.replace(health)
        };
        if self.active.is_none() {
            if dead
                || now < self.cooldown
                || !critical(before, health, max)
                || busy
                || !s.can_spawn
                || s.in_any_vehicle
            {
                return;
            }
            let Some(home) = home else { return };
            let [x, y, z, _] = home.door;
            let to = [x, y, z];
            let air = !s.interior && dist(s.pos, to) >= 100.;
            let mut response = Incident::new(now, to, air);
            for (slot, name) in response.requested.iter_mut().zip([MEDIC, BACKUP]) {
                if w.ped_model(name) {
                    out.push(Intent::Request(name));
                    *slot = name;
                }
            }
            self.active = Some(response);
            self.cooldown = now + REARM_MS;
        }
        let Some(i) = self.active.as_mut() else {
            return;
        };
        i.finishing |= changed || dead || !covered;
        i.check_response(now, busy);
        if std::mem::take(&mut i.fallback) {
            out.push(Intent::Status(
                "PandaMed   Landing unavailable. Armored unit en route.",
            ));
        }
        // Stabilise only a living patient during the extraction; never revive.
        if !i.finishing && (1..=10000).contains(&max) {
            let floor = if i.boarded || i.team.iter().any(|m| m.ped != NONE && m.descent.is_none())
            {
                max
            } else {
                max * 2 / 3
            };
            if health < floor {
                out.push(Intent::SetHealth(me, floor));
            }
        }
        units(i, s, w, &crew, ticket, out);
        if i.finishing && i.task.is_none() {
            for model in i.requested {
                if !model.is_empty() {
                    out.push(Intent::Release(model));
                }
            }
            self.active = None;
        }
    }
}

/// A pending create is always polled, including during teardown.
fn units(
    i: &mut Incident,
    s: &Sight,
    w: &mut impl World,
    crew: &[Ped],
    ticket: &mut u64,
    out: &mut Vec<Intent>,
) {
    let (me, pos, now) = (s.frame.owner.actor, s.pos, s.frame.ms);
    if let Some(t) = i.task {
        let spawned = w.spawned(t.ticket);
        if spawned != Spawned::Pending {
            let ped = match spawned {
                Spawned::Ready(e) => e,
                _ => NONE,
            };
            let (idx, site) = (t.index, t.site);
            i.task = None;
            i.settle_spawn(idx, ped == NONE);
            if ours(w, ped, me, i.model) {
                out.push(Intent::Mission(ped));
                out.push(Intent::EquipMedic(ped));
                // A late create still belongs to its original aircraft, even after a
                // switch to the road.
                let descent = site.airborne.then(|| {
                    let began = if now.saturating_sub(site.start) < READY_BY_MS {
                        now
                    } else {
                        now.saturating_sub(DESCENT_MS)
                    };
                    (site, began)
                });
                if descent.is_some() {
                    out.push(Intent::Freeze(ped, true));
                }
                i.team[idx] = Medic {
                    ped,
                    descent,
                    check_weapon: now + 2500,
                };
            }
        } else if now.saturating_sub(t.began) > 31_000 {
            i.task = None;
            i.finishing = true;
        }
    }
    if i.site.is_some() && !i.finishing && !i.boarded && i.model.is_empty() {
        for model in i.requested {
            if !model.is_empty() && w.model_ready(model) {
                i.model = model;
                break;
            }
        }
    }
    if let Some(site) = i.site
        && !i.finishing
        && !i.boarded
        && i.next < i.team.len()
        && i.task.is_none()
        && (!site.airborne || now.saturating_sub(site.start) < DEPLOY_MS)
        && s.can_spawn
        && !i.model.is_empty()
    {
        let index = i.next;
        let [x, y, z] = site.position(index, if site.airborne { 0. } else { 1. });
        *ticket += 1;
        out.push(Intent::Spawn {
            ticket: *ticket,
            make: Make::Ped,
            model: i.model,
            at: [x, y, z, site.heading.to_degrees()],
        });
        i.next += 1;
        i.task = Some(Task {
            ticket: *ticket,
            began: now,
            index,
            site,
        });
    }
    // The detail stays behind for eight seconds. Cover the original scene only.
    let scan = now >= i.scan_at
        && !i.finishing
        && (!i.boarded || i.threat_count > 0)
        && i.team.iter().any(|p| p.ped != NONE);
    // Where this scan found its targets; only read on the tick that scans.
    let mut places = [[0.; 3]; THREATS];
    if scan {
        i.scan_at = now + 300;
        let origin = if i.boarded {
            i.site.map_or(pos, |s| s.ground)
        } else {
            pos
        };
        let team = i.team.map(|p| p.ped);
        let mut found = [NONE; THREATS];
        let n = attackers(
            w,
            me,
            origin,
            &team,
            crew,
            i.boarded.then_some(&i.threats[..i.threat_count]),
            &mut found,
            &mut places,
        );
        i.threats = found;
        i.threat_count = n;
    }
    for (index, m) in i.team.iter_mut().enumerate() {
        if !ours(w, m.ped, me, i.model) {
            *m = Medic::default();
            continue;
        }
        let ped = m.ped;
        if let Some((site, start)) = m.descent {
            let t = now.saturating_sub(start) as f32 / DESCENT_MS as f32;
            let end = t >= 1. || i.finishing || !i.air;
            out.push(Intent::Place {
                entity: ped,
                pos: site.position(index, if end { 1. } else { t }),
                pitch: 0.,
                heading: site.heading,
            });
            if !end {
                continue;
            }
            out.push(Intent::Freeze(ped, false));
            m.descent = None;
        }
        if i.finishing {
            out.push(Intent::RemoveMedic(ped));
            *m = Medic::default();
        } else {
            if m.check_weapon != 0 && now >= m.check_weapon {
                out.push(Intent::CheckWeapon(ped));
                m.check_weapon = 0;
            }
            if scan
                && i.threat_count > 0
                && let Some(target) = cover(
                    w,
                    ped,
                    &i.threats[..i.threat_count],
                    &places[..i.threat_count],
                    index,
                )
            {
                out.push(Intent::Cover { medic: ped, target });
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::flat as dist;
    #[test]
    fn critical_requires_fresh_damage_to_a_living_patient() {
        assert!(critical(Some(92), 62, 178));
        for (a, b, m) in [
            (92, 63, 178),
            (62, 62, 178),
            (50, 60, 178),
            (67, 0, 178),
            (60, 30, 0),
        ] {
            assert!(!critical(Some(a), b, m));
        }
        assert!(!critical(None, 60, 178));
    }

    #[test]
    fn a_possible_attacker_is_never_the_patient_the_team_or_a_protagonist() {
        let (me, ally, target) = ([1, 2], [1, 3], [1, 4]);
        for h in [NONE, me, ally] {
            assert!(!possible_attacker(h, 7, me, &[ally]));
        }
        for model in [
            0,
            0xf531_fc25_3ec0_dcaa,
            0x6b13_b6b4_3f95_9856,
            0xa6b9_10d6_4a40_0959,
            0xfbf1_dae4_1545_b75d,
            0xb743_1d4f_0c0a_634f,
        ] {
            assert!(
                !possible_attacker(target, model, me, &[ally]),
                "{model:016x}"
            );
        }
        assert!(possible_attacker(target, 7, me, &[ally]));
    }

    #[test]
    fn departure_cover_never_expands_to_new_or_inactive_targets() {
        let a = [1, 2];
        let confirmed = [[1, 2], [3, 4]];
        assert!(defending(a, None, true, || unreachable!()));
        assert!(!defending(a, None, false, || true));
        assert!(defending(a, Some(&confirmed), false, || true));
        assert!(!defending(a, Some(&confirmed), false, || false));
        assert!(!defending([9, 8], Some(&confirmed), true, || true));
    }

    #[test]
    fn a_medic_sees_only_an_exposed_head_and_probes_at_most_four_per_scan() {
        let h = [9, 3];
        assert!(exposed_head(Ray::Clear, h));
        assert!(
            exposed_head(Ray::First(h, [0.; 3]), h),
            "the target's own head"
        );
        assert!(
            !exposed_head(Ray::First([9, 2], [0.; 3]), h),
            "a bystander in the way"
        );
        assert!(!exposed_head(Ray::Unfinished, h));
        assert!(!exposed_head(Ray::Clear, NONE));
        let group = [h, [9, 4]];
        assert_eq!(medic_target(&group, 1, |_| true), Some(group[1]));
        assert_eq!(medic_target(&group, 1, |p| p == h), Some(h));
        assert_eq!(medic_target(&group, 0, |_| false), None);
        assert_eq!(medic_target(&[], 3, |_| true), None);
        let mut probes = 0;
        assert_eq!(
            medic_target(&[h; 20], 2, |_| {
                probes += 1;
                false
            }),
            None
        );
        assert_eq!(probes, 4);
    }

    #[test]
    fn blocked_air_tries_road_once_and_never_after_boarding() {
        let mut i = Incident::new(0, [22., 33., 4.], true);
        i.order.take();
        i.vehicle_ended(500);
        assert_eq!(i.order.take(), Some(false));
        i.vehicle_ended(1300);
        assert!(i.finishing && i.order.is_none());
        let mut i = Incident::new(0, [22., 33., 4.], true);
        i.boarded = true;
        i.order.take();
        i.vehicle_ended(2000);
        assert!(i.finishing && i.order.is_none());
    }

    #[test]
    fn failed_landing_leaves_time_for_a_full_armored_response() {
        let mut i = Incident::new(0, [22., 33., 4.], true);
        assert_eq!(i.order.take(), Some(true));
        i.check_response(4950, false);
        assert_eq!(i.order.take(), Some(false));
        i.check_response(30_107, true);
        assert!(!i.finishing && !i.air && !i.boarded);
        i.check_response(4950 + ROAD_RESPONSE_MS, true);
        assert!(i.finishing && i.order.is_none());
    }

    #[test]
    fn late_seat_attempt_has_one_bounded_grace_period_and_departure_cover() {
        let mut i = Incident::new(0, [22., 33., 4.], false);
        i.order.take();
        i.seat_requested(12_000);
        assert!(!i.seat_grace);
        i.paused_at = Some(30_000);
        i.check_response(50_000, true);
        assert_eq!(i.deadline, ROAD_RESPONSE_MS + 20_000);
        i.seat_requested(i.deadline - 100);
        let limit = i.deadline;
        assert_eq!(limit, ROAD_RESPONSE_MS + 23_400);
        i.seat_requested(limit - 100);
        assert_eq!(i.deadline, limit);
        i.check_response(limit - 1, true);
        assert!(!i.finishing);
        i.boarded = true;
        i.check_response(limit, true);
        i.check_response(limit + 7999, true);
        assert!(!i.finishing);
        i.check_response(limit + 8000, true);
        assert!(i.finishing && i.order.is_none());
    }

    #[test]
    fn a_timed_out_air_response_falls_back_but_cancellation_never_does() {
        let mut i = Incident::new(0, [22., 33., 4.], true);
        i.order.take();
        i.check_response(AIR_RESPONSE_MS, true);
        assert_eq!(i.order.take(), Some(false));
        i.check_response(AIR_RESPONSE_MS + ROAD_RESPONSE_MS, true);
        assert!(i.finishing && i.order.is_none());
        let mut i = Incident::new(0, [22., 33., 4.], true);
        i.order.take();
        i.finishing = true;
        i.check_response(AIR_RESPONSE_MS, false);
        assert!(i.finishing && i.order.is_none());
    }

    #[test]
    fn late_ground_team_can_finish_on_a_replacement_truck() {
        let mut i = Incident::new(0, [0.; 3], false);
        // Little Cuba 071943-115. The old window ended at 27.31 s,
        // before the fifth completion and the sixth dispatch.
        i.next = 4;
        assert!(i.staging_road_team(23_030, 27_607));
        i.next = 5;
        assert!(i.staging_road_team(23_030, 28_202));
        i.next = MEDICS;
        assert!(!i.staging_road_team(23_030, 29_300));
        i.next = 5;
        assert!(!i.staging_road_team(23_030, 31_031));
        assert!(!i.staging_road_team(38_000, 41_500));
    }

    #[test]
    fn road_team_wait_is_bounded_and_an_empty_result_retries_only_once() {
        let mut i = Incident::new(0, [0.; 3], false);
        i.next = MEDICS;
        i.settle_spawn(MEDICS - 1, true);
        assert!(i.staging_road_team(1000, 2500));
        assert!(i.staging_road_team(1000, 1000 + TEAM_WINDOW_MS + 370));
        assert!(!i.staging_road_team(1000, 1000 + ROAD_TEAM_MS));
        assert!(!i.staging_road_team(ROAD_RESPONSE_MS - 3000, ROAD_RESPONSE_MS - 1500));
        i.next += 1;
        i.settle_spawn(MEDICS - 1, true);
        assert_eq!(i.next, MEDICS);
        assert!(!i.staging_road_team(1000, 2500));
    }

    #[test]
    fn armored_team_stays_on_flanks_in_every_direction() {
        for octant in 0..8 {
            let heading = octant as f32 * std::f32::consts::FRAC_PI_4;
            let (sin, cos) = heading.sin_cos();
            let site = Site {
                roof: [7., 12., 2.6],
                ground: [7., 12., 2.],
                heading,
                start: 0,
                airborne: false,
            };
            for n in 0..MEDICS {
                let [x, y, z] = site.position(n, 1.);
                for other in 0..n {
                    assert!(dist([x, y, z], site.position(other, 1.)) > 1.9);
                }
                let lateral = (x - 7.) * cos + (y - 12.) * sin;
                assert!((lateral.abs() - 3.8).abs() < 0.001);
                assert_eq!(lateral.is_sign_positive(), n % 2 == 1);
                assert_eq!(z, 3.);
            }
        }
    }

    #[test]
    fn medics_descend_from_rotated_aircraft_and_leave_the_pad_open() {
        let s = Site {
            roof: [0., 0., 9.],
            ground: [0.; 3],
            heading: 1.0,
            start: 0,
            airborne: true,
        };
        let i = Incident::new(0, [0.; 3], true);
        assert_eq!(i.team.len(), 6);
        for n in 0..MEDICS {
            let end = s.position(n, 1.);
            assert_eq!(end[2], 1.);
            assert!(dist(end, [0., 0., 1.]) > 4.);
            assert!(s.position(n, 0.)[2] > s.position(n, 0.5)[2]);
            for other in 0..n {
                for t in [0., 0.5, 1.] {
                    assert!(dist(s.position(n, t), s.position(other, t)) > 1.9);
                }
            }
        }
    }
}
