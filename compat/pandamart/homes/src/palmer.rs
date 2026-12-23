//! Clear ambient occupants from owned homes and protect arriving owners (shoppalmer.rs, the
//! homes part): the grounds around each door, the room's shell, and the few guard models a
//! site's own guard or an attacker may be. All changes belong to one validated character in
//! one save generation. The businesses, operations, airfield, island and parking lot sites
//! stay with their slices; the cruise ship has none here.
use crate::way::{
    BELVILLE, CUBA_UPSTAIRS, Deeds, EAST_GRACE, Kind, MOTEL_ROOM, MOTEL_SUITE, MOTOR_LODGE,
    PENTHOUSE, SKY_LOFT, VICE_SEVEN_CONDO, WATSON, WATSON_GATE, WAYS, is_deed,
};
use crate::*;
use std::collections::HashMap;

/// The Watson Bay safehouse and Palmer warehouse belong to the same faction (script_hashes.tsv,
/// rel_gang_la_polilla_negra). Only the dedicated guard was observed on GuardStay. The other
/// four regular models in the ped catalogue need a direct attack at Watson as well.
pub const POLILLA: u32 = 0x6548_cab1;
pub const POLILLA_MEMBERS: [u64; 4] = [
    0xb71c_a950_f8ea_dfe5,
    0x99aa_b817_c549_b47e,
    0xa761_2a34_7c55_134d,
    0x9739_bbf7_7830_0c33,
];

/// Each released ambient guard's model and group in GuardStay, in the order of shopempire::OPS
/// (the fifth is the Palmer dock, PALMER). A group by itself also includes civilians.
pub const PALMER: usize = 4;
pub const GUARDS: [(u64, u32); 5] = [
    (0x9bf5_4474_92ae_efe2, 0x0072_a73d),
    (0x6ee1_5340_10e2_4b98, 0x618c_aa60),
    (0x575a_b5e9_b004_66e4, 0xcc7d_7358),
    (0x760b_4753_9ccb_62ef, 0x8c74_960f),
    (0xe3a7_4c7b_8720_055e, POLILLA),
];
/// GuardCheck, The Vault: a business's bouncers.
pub const BOUNCER: (u64, u32) = (0xf634_49a8_e51d_b6a3, 0x94a3_15b3);
/// Private security models from shopguards::TIERS, also used by hired staff. Require the guard
/// group and a released ambient ped.
pub const SECURITY: [u64; 5] = [
    0x4c52_6f3b_ba2d_8444,
    0x416b_e529_f932_4d33,
    0x0f02_0235_cf8c_75c3,
    0x338c_29cb_996d_7d58,
    0xb665_2b39_f971_b7f6,
];
pub const GUARD_GROUP: u32 = 0xb85c_6736;
pub const LOW_BOUNCER: u64 = 0x3b0b_6383_38d4_0714;
/// The relationship group the mod sets an owned site's guards to.
pub const ALLY: u32 = 0xa448_ef1c;
/// The Watson compound's free-roam script (compoundlapolillanegrasafehouse) and its guard.
pub const COMPOUND: u32 = 0x70e9_7b95;
pub const SAFEHOUSE_GUARD: u64 = 0xaf5f_9c9e_b910_f948;

// The front drive faces southeast: the same Watson deed at both ends of the property.
const WATSON_DRIVE: Point = [-4565.0, -2956.0, 3.2];

pub fn guard_model(model: u64) -> bool {
    GUARDS.iter().any(|g| g.0 == model)
        || SECURITY.contains(&model)
        || model == BOUNCER.0
        || model == LOW_BOUNCER
}

/// A site: a way's grounds (a home, a garage or a business's door).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Site {
    Way(u32),
}

impl Site {
    pub fn label(self) -> &'static str {
        match self {
            Self::Way(WATSON) => "watson",
            Self::Way(key) => WAYS
                .iter()
                .find(|w| w.key == key)
                .map_or("Persistence Road Garage", |w| w.name),
        }
    }

    /// The caller supplies the current player's inventory counts (`count`).
    pub fn owns_with(self, count: impl Fn(u32) -> bool, deeds: &Deeds) -> bool {
        match self {
            // A native inventory item alone must not authorize access to a home purchased and
            // persisted by PandaMart.
            Self::Way(key) if is_deed(key) => deeds.has(key),
            Self::Way(key) => count(key),
        }
    }

    pub fn candidate(self, model: u64) -> bool {
        guard_model(model) || (self == Self::Way(WATSON) && POLILLA_MEMBERS.contains(&model))
    }

    pub fn accepts(self, model: u64, group: u32, attacking: bool) -> bool {
        if self == Self::Way(WATSON) && group == POLILLA && POLILLA_MEMBERS.contains(&model) {
            return attacking;
        }
        let pair = (model, group);
        if pair == BOUNCER || pair == (LOW_BOUNCER, BOUNCER.1) {
            // The Vault's bouncers belong to the businesses slice: never taken at a home.
            return false;
        }
        if group == GUARD_GROUP {
            return SECURITY.contains(&model) || GUARDS.iter().any(|g| g.0 == model);
        }
        let Some(faction) = GUARDS.iter().position(|g| *g == pair) else {
            return false;
        };
        // Only preempt a location's own guard (the Palmer dock is its own operation, not
        // here). Elsewhere there must be a direct attack against the current owner at this
        // exact site.
        attacking || (self == Self::Way(WATSON) && faction == PALMER)
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Area {
    pub site: Site,
    pub at: Point,
    pub radius: f32,
    pub exterior: bool,
}

impl Area {
    /// Exterior guard limits in metres. The second number adds distance only for the arriving
    /// player. The guard must still be on the site. Conservative estimates around existing
    /// entrance points, not measured parcel outlines.
    pub fn perimeter(self) -> Option<(f32, f32)> {
        if !self.exterior {
            return None;
        }
        Some(match self.site {
            // The driveway gets its own short reach; the lawn at the blip is a storey below.
            Site::Way(WATSON) if self.at == WATSON_DRIVE => (17., 12.),
            Site::Way(WATSON) if self.at == [WATSON_GATE[0], WATSON_GATE[1], WATSON_GATE[2]] => {
                (4., 3.)
            }
            Site::Way(WATSON) => (32., 14.),
            Site::Way(MOTEL_ROOM | MOTEL_SUITE | MOTOR_LODGE) => (6., 3.),
            // Keep the unit below independent.
            Site::Way(CUBA_UPSTAIRS) => (5., 1.75),
            Site::Way(_) if self.radius > 9. => (20., 12.),
            Site::Way(_) => (14., 10.),
        })
    }

    /// Search from the player across the whole site. The nearest interior anchor can be much
    /// smaller than its yard.
    pub fn search(self) -> f32 {
        match self.site {
            Site::Way(WATSON) => 104.,
            _ => 76.,
        }
    }
}

fn point([x, y, z, _]: Place) -> Point {
    [x, y, z]
}

/// Resolve the nearest location before checking its deed. Owning a room must not turn the
/// neighbouring motel's doorway into owned ground.
pub fn areas() -> &'static Vec<Area> {
    static AREAS: std::sync::OnceLock<Vec<Area>> = std::sync::OnceLock::new();
    AREAS.get_or_init(|| {
        let mut areas = Vec::new();
        for w in &WAYS {
            if w.kind == Kind::Business {
                continue;
            }
            let radius = match w.key {
                WATSON => 18.0,
                MOTEL_ROOM | MOTEL_SUITE | MOTOR_LODGE | CUBA_UPSTAIRS => 5.0,
                _ if w.made.is_none() => 9.0,
                _ => 12.0,
            };
            areas.push(Area {
                site: Site::Way(w.key),
                at: point(w.door()),
                radius,
                exterior: true,
            });
        }
        // The far edge of the Hold Y gate lies outside the driveway check.
        areas.push(Area {
            site: Site::Way(WATSON),
            at: WATSON_DRIVE,
            radius: 9.,
            exterior: true,
        });
        areas.push(Area {
            site: Site::Way(WATSON),
            at: point(WATSON_GATE),
            radius: 4.,
            exterior: true,
        });
        // Some homes have a separate furnished interior, including Vice Seven's remote shell.
        for room in &room::table().rooms {
            let Some(key) = room
                .home
                .filter(|k| WAYS.iter().any(|w| w.key == *k && w.kind != Kind::Business))
            else {
                continue;
            };
            areas.push(Area {
                site: Site::Way(key),
                at: room.at,
                radius: room.radius.min(28.0),
                exterior: false,
            });
        }
        areas
    })
}

/// The site whose circle holds a place, the nearest one first.
pub fn locate(pos: Point) -> Option<Area> {
    if !pos.iter().all(|n| n.is_finite()) {
        return None;
    }
    let mut best = f32::INFINITY;
    let mut found = None;
    for &area in areas() {
        let d = dist(pos, area.at);
        if d <= area.radius && d < best {
            best = d;
            found = Some(area);
        }
    }
    found
}

/// Resolve entrances before checking a deed. An unowned door or yard takes precedence over
/// the approach to an owned neighbour.
pub fn perimeter(pos: Point, approach: bool) -> Option<Area> {
    if !pos.iter().all(|c| c.is_finite()) {
        return None;
    }
    let mut best = f32::INFINITY;
    let mut result = None;
    for &a in areas() {
        let Some((gate, margin)) = a.perimeter() else {
            continue;
        };
        if (pos[2] - a.at[2]).abs() > 7. {
            continue;
        }
        let limit = if approach { gate + margin } else { gate };
        let d = (pos[0] - a.at[0]).hypot(pos[1] - a.at[1]);
        if d <= limit && d < best {
            result = Some(a);
            best = d;
        }
    }
    result
}

pub fn guard_area(pos: Point) -> Option<Area> {
    locate(pos).or_else(|| perimeter(pos, false))
}

pub fn approach_area(pos: Point) -> Option<Area> {
    guard_area(pos).or_else(|| perimeter(pos, true))
}

pub fn local(area: Area, player: Point, guard: Point) -> bool {
    (player[2] - guard[2]).abs() <= 12.
        && dist(player, guard) <= area.search()
        && guard_area(guard).is_some_and(|a| a.site == area.site)
}

/// A guard's approach zone extends onto public streets. Despawning is restricted to the deed
/// itself. A separate room must match its live interior even if it shares the same XY as
/// another shop or apartment.
pub type Interior = (&'static str, u32, Point, f32);

pub fn grounds(area: Area, at: Point) -> bool {
    let Some(a) = locate(at).filter(|a| a.site == area.site) else {
        return false;
    };
    if !a.exterior || (at[2] - a.at[2]).abs() > 4.0 {
        return false;
    }
    let radius = match a.site {
        // A curbside lift pickup isn't a yard.
        Site::Way(SKY_LOFT | VICE_SEVEN_CONDO | PENTHOUSE) => return false,
        Site::Way(MOTEL_ROOM | MOTEL_SUITE | MOTOR_LODGE) => 2.2,
        Site::Way(CUBA_UPSTAIRS) => return (at[2] - a.at[2]).abs() < 1.75 && dist(at, a.at) <= 2.2,
        Site::Way(WATSON) => a.radius,
        Site::Way(EAST_GRACE | BELVILLE) => 5.0,
        Site::Way(_) => 4.0,
    };
    dist(at, a.at) <= radius
}

/// Whether a place is on the owner's property: in a room, only its own shell within the
/// room's circle; outdoors, on the grounds.
pub fn on_property(
    area: Option<Area>,
    inside: Option<Interior>,
    at: Point,
    shell: u32,
) -> Option<&'static str> {
    if !at.iter().all(|c| c.is_finite()) {
        return None;
    }
    if shell != 0 {
        let (label, expected, center, radius) = inside?;
        return (shell == expected && dist(at, center) <= radius).then_some(label);
    }
    area.filter(|&a| grounds(a, at)).map(|a| a.site.label())
}

/// The room whose circle holds the player, nearest first (shoprooms.rs `nearby_interior`):
/// use the furnished shell even when the deed points to a different building.
pub fn interior_sites() -> &'static Vec<(Site, Point, f32)> {
    static SITES: std::sync::OnceLock<Vec<(Site, Point, f32)>> = std::sync::OnceLock::new();
    SITES.get_or_init(|| {
        let mut sites = Vec::new();
        for way in &WAYS {
            if way.kind == Kind::Business {
                continue;
            }
            let (at, radius) = match room::table().rooms.iter().find(|r| r.home == Some(way.key)) {
                Some(room) => (room.at, room.radius),
                None => (
                    [way.interior[0], way.interior[1], way.interior[2] + 1.],
                    10.,
                ),
            };
            sites.push((Site::Way(way.key), at, radius));
        }
        sites
    })
}

pub fn nearby_interior(pos: Point) -> Option<(Site, Point, f32)> {
    interior_sites()
        .iter()
        .copied()
        .filter_map(|s| {
            let d = dist(pos, s.1);
            (d <= s.2 + 8.).then_some((d, s))
        })
        .min_by(|a, b| a.0.total_cmp(&b.0))
        .map(|(_, s)| s)
}

/// The room the player is in, when it is his (shoprooms.rs `owned_interior`): label, the
/// shell at the room's middle, its place and radius.
pub fn owned_interior(
    pos: Point,
    ready: bool,
    deeds: &Deeds,
    count: &dyn Fn(u32) -> bool,
    shell_at: &dyn Fn(Point) -> u32,
) -> Option<Interior> {
    if !ready {
        return None;
    }
    let (site, at, radius) = nearby_interior(pos)?;
    if !site.owns_with(count, deeds) {
        return None;
    }
    let shell = shell_at(at);
    (shell != 0).then_some((site.label(), shell, at, radius))
}

/// Whether a guard of the Watson compound's free-roam script is the compound's own.
pub fn compound_guard(script: u32, thread: u32, owner: u32, model: u64, group: u32) -> bool {
    script == COMPOUND
        && thread != 0
        && thread == owner
        && group == POLILLA
        && (model == GUARDS[PALMER].0
            || model == SAFEHOUSE_GUARD
            || POLILLA_MEMBERS.contains(&model))
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Change {
    pub site: Site,
    pub group: u32,
    pub blocked_by_us: bool,
    pub last_cancel: Option<u64>,
}

impl Change {
    pub fn cancel_attack(&mut self, fighting: bool, now: u64) -> bool {
        if !fighting {
            self.last_cancel = None;
            return false;
        }
        // A task can survive the group change (Palmer census, 102358). Retry only if the
        // Watson guard still targets this owner. Do not interrupt ordinary tasks on each
        // room tick.
        if let Some(last) = self.last_cancel
            && (self.site != Site::Way(WATSON) || now.saturating_sub(last) < 1_500)
        {
            return false;
        }
        self.last_cancel = Some(now);
        true
    }

    pub fn applies(&self, site: Site, current: u32) -> bool {
        self.site == site && current == ALLY
    }

    /// Ambient AI can return to its original faction while the owner is still on site. Leave a
    /// new, unrelated group entirely alone.
    pub fn reset(&self, site: Site, current: u32) -> bool {
        self.site == site && current == self.group
    }
}

/// A person near the player: handle, model, place.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Person {
    pub ped: Entity,
    pub model: u64,
    pub at: Point,
}

/// The host's readings for one clearance tick.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub me: Entity,
    pub pos: Point,
    pub generation: u64,
    pub ready: bool,
    /// No cutscene, no title objective, the player alive.
    pub free: bool,
    /// The inventory counts of the current player (`count(key) > 0`).
    pub count: &'a dyn Fn(u32) -> bool,
    /// People within reach of the player (the player excluded).
    pub people: &'a [Person],
    /// v7 `ambient_guest`: a live ambient ped that is nobody's companion. The host answers
    /// `palmer::ambient` (exists, of its model, no player, no mission entity, no script, no cop,
    /// not dead) AND `unaccompanied_guest` (not in a vehicle; its relationship group not
    /// `rel_player`, `rel_player_ally` or the player's own; not a member of the player's group;
    /// not a protected model: a protagonist, a herring gull; not one of the mod's own actors).
    /// Only such a one may be deleted.
    pub ambient: &'a dyn Fn(Entity, u64) -> bool,
    /// The running script's hash and thread id (v7 `SCRIPT_HASH`, `THREAD_ID`).
    pub script: u32,
    pub thread: u32,
    /// A mission entity of a script (its owner) that is no player, no cop, not dead and
    /// unaccompanied as `ambient` says; `None` otherwise. For the Watson compound's guards.
    pub owner_of: &'a dyn Fn(Entity, u64) -> Option<u32>,
    pub fighting: &'a dyn Fn(Entity) -> bool,
    /// The relationship group and whether events are blocked, read with the intents emitted so
    /// far applied, as a script tick's own native effects are.
    pub group: &'a dyn Fn(Entity, &[Intent]) -> u32,
    pub shell: &'a dyn Fn(Entity) -> u32,
    pub shell_at: &'a dyn Fn(Point) -> u32,
    pub events_blocked: &'a dyn Fn(Entity, &[Intent]) -> bool,
}

impl Default for Sight<'_> {
    fn default() -> Self {
        Self {
            me: [0; 2],
            pos: [0.0; 3],
            generation: 0,
            ready: false,
            free: false,
            count: &|_| false,
            people: &[],
            ambient: &|_, _| false,
            script: 0,
            thread: 0,
            owner_of: &|_, _| None,
            fighting: &|_| false,
            group: &|_, _| 0,
            shell: &|_| 0,
            shell_at: &|_| 0,
            events_blocked: &|_, _| false,
        }
    }
}

/// The clearance state of one world: the guards changed, keyed by full handle and model.
/// Never restore a group on a reused handle.
#[derive(Default)]
pub struct Dock {
    /// Until when the Watson compound's own guards are looked for after he left (v7
    /// `CHECK_COMPOUND_UNTIL`), and when the look last ran.
    compound_until: u64,
    next_compound: u64,
    generation: u64,
    next_scan: u64,
    changed: HashMap<(Entity, u64), Change>,
    /// The last tick's changes, drained each tick; kept so its storage is reused.
    previous: HashMap<(Entity, u64), Change>,
}

impl Dock {
    fn current(&mut self, generation: u64, ready: bool) -> bool {
        // World handles cannot be used after a load, even on a same-save reload.
        if self.generation != generation || !ready {
            self.changed.clear();
            self.next_scan = 0;
            self.generation = generation;
        }
        ready
    }

    /// The owner's area while he is near it (shoppalmer.rs `owner_area`): the entrance zone
    /// with the deed read at this player.
    pub fn owner_area(&self, pos: Point, sight: &Sight, deeds: &Deeds) -> Option<Area> {
        let area = approach_area(pos)?;
        area.site
            .owns_with(|key| (sight.count)(key), deeds)
            .then_some(area)
    }

    /// The Watson compound's own guards (shoppalmer.rs `compound_tick`), called on the script
    /// tick: while the running script is the compound's, at most every 100 ms, and until 400 ms
    /// after the owner left the grounds, a mission entity owned by this thread of a guard
    /// model in the Polilla group, no player, no cop, not dead and unaccompanied, is deleted.
    pub fn compound_tick(&mut self, now: u64, sight: &Sight, deeds: &Deeds, out: &mut Vec<Intent>) {
        if now >= self.compound_until
            || now < self.next_compound
            || sight.script != COMPOUND
            || !sight.ready
        {
            return;
        }
        self.next_compound = now + 100;
        if sight.me == [0; 2] || !sight.free {
            return;
        }
        let Some(area) = self
            .owner_area(sight.pos, sight, deeds)
            .filter(|a| a.site == Site::Way(WATSON))
        else {
            return;
        };
        for person in sight
            .people
            .iter()
            .filter(|p| dist(p.at, sight.pos) <= area.search() && p.ped != sight.me && p.model != 0)
        {
            if !local(area, sight.pos, person.at) {
                continue;
            }
            let Some(owner) = (sight.owner_of)(person.ped, person.model) else {
                continue;
            };
            let group = (sight.group)(person.ped, out);
            if compound_guard(sight.script, sight.thread, owner, person.model, group) {
                out.push(Intent::DeleteAmbient(person.ped));
            }
        }
    }

    /// Called on the maker thread with the current player: rescan near an owned site on each
    /// tick (a guard may stream in or become ambient well after arrival), the owned room's
    /// people vacated, the site's guards made friendly to the owner and their events blocked,
    /// and everything restored when either party left. The host rechecks the full handle and
    /// model before touching a guard and again before returning it to the title.
    pub fn tick(&mut self, now: u64, sight: &Sight, deeds: &Deeds, out: &mut Vec<Intent>) {
        if !self.current(sight.generation, sight.ready) || now < self.next_scan {
            return;
        }
        let owned = self.owner_area(sight.pos, sight, deeds);
        self.next_scan = now + if owned.is_some() { 95 } else { 200 };
        let active = owned.filter(|_| sight.free);
        // The Watson compound repopulates on its own: its guards are looked for by the script
        // tick for a moment after he left too (v7 `CHECK_COMPOUND_UNTIL`).
        self.compound_until = if active.is_some_and(|a| a.site == Site::Way(WATSON)) {
            now + 400
        } else {
            0
        };
        let inside = if sight.free {
            owned_interior(sight.pos, true, deeds, sight.count, sight.shell_at)
        } else {
            None
        };
        let mut previous = std::mem::take(&mut self.previous);
        std::mem::swap(&mut previous, &mut self.changed);
        if active.is_some() || inside.is_some() {
            let reach = active
                .map_or(0., Area::search)
                .max(inside.map_or(0., |(_, _, center, r)| dist(center, sight.pos) + r));
            for person in sight
                .people
                .iter()
                .filter(|p| dist(p.at, sight.pos) <= reach && p.ped != sight.me && p.model != 0)
            {
                let (ped, model, at) = (person.ped, person.model, person.at);
                let guard = active.filter(|&a| local(a, sight.pos, at));
                let near_room = inside.is_some_and(|(_, _, center, r)| dist(center, at) <= r);
                if near_room || guard.is_some() {
                    let shell = (sight.shell)(ped);
                    let mut label = on_property(active, inside, at, shell);
                    // Only site guards or an NPC actively attacking the owner qualify on the
                    // outer grounds, never a passing civilian.
                    if label.is_none()
                        && shell == 0
                        && let Some(a) = guard
                    {
                        let fighting = (sight.fighting)(ped);
                        let group = (sight.group)(ped, out);
                        if (fighting && locate(at).is_some_and(|parcel| parcel.site == a.site))
                            || (a.site.candidate(model) && a.site.accepts(model, group, fighting))
                        {
                            label = Some(a.site.label());
                        }
                    }
                    if label.is_some() {
                        // vacate: a live ambient guest, deleted by its owning handle.
                        if (sight.ambient)(ped, model) {
                            out.push(Intent::DeleteAmbient(ped));
                            previous.remove(&(ped, model));
                            continue;
                        }
                    }
                }
                let Some(area) = guard else {
                    continue;
                };
                let site = area.site;
                if !site.candidate(model) || !(sight.ambient)(ped, model) {
                    continue;
                }
                let key = (ped, model);
                let fighting = (sight.fighting)(ped);
                let group = (sight.group)(ped, out);
                // Never change a scripted character.
                if !previous.contains_key(&key) && !site.accepts(model, group, fighting) {
                    continue;
                }
                let mut change = if let Some(mut old) = previous.remove(&key) {
                    if old.reset(site, group) {
                        out.push(Intent::SetRelation(ped, ALLY));
                        if (sight.group)(ped, out) != ALLY {
                            previous.insert(key, old);
                            continue;
                        }
                        if site != Site::Way(WATSON) {
                            old.last_cancel = None;
                        }
                    } else if !old.applies(site, group) {
                        previous.insert(key, old);
                        continue;
                    }
                    if (old.blocked_by_us || (site == Site::Way(WATSON) && fighting))
                        && !(sight.events_blocked)(ped, out)
                    {
                        out.push(Intent::BlockEvents(ped, true));
                        if !old.blocked_by_us {
                            old.blocked_by_us = (sight.events_blocked)(ped, out);
                        }
                    }
                    old
                } else {
                    let blocked = (sight.events_blocked)(ped, out);
                    out.push(Intent::SetRelation(ped, ALLY));
                    if (sight.group)(ped, out) != ALLY {
                        continue;
                    }
                    if !blocked {
                        out.push(Intent::BlockEvents(ped, true));
                    }
                    let after = (sight.events_blocked)(ped, out);
                    Change {
                        site,
                        group,
                        blocked_by_us: !blocked && after,
                        last_cancel: None,
                    }
                };
                if change.cancel_attack(fighting, now) {
                    out.push(Intent::ClearTasks(ped, true));
                }
                self.changed.insert(key, change);
            }
        }
        // Either party left, ownership changed or a story event started. A script that took
        // over the character owns its new assignments.
        for ((ped, model), change) in previous.drain() {
            if !(sight.ambient)(ped, model) {
                continue;
            }
            let original = change.group;
            if (sight.group)(ped, out) == ALLY {
                out.push(Intent::SetRelation(ped, original));
            }
            if change.blocked_by_us {
                out.push(Intent::BlockEvents(ped, false));
            }
        }
        self.previous = previous;
    }
}
