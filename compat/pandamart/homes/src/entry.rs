//! A way into the properties the player owns (shopentry.rs, house-entry work, 2026-12-10):
//! standing at a property's door with the shop on, the hint panel offers "Y  Enter <name>";
//! Y puts the player inside the interior the table names (pinned first, entered when
//! IS_INTERIOR_READY says so or after 8 s); standing where he came in, "Y  Leave" puts him
//! back outside the door, facing away from it. Only for properties the player's inventory
//! holds or the save keeps as a deed. In memory only; the title's files are not touched.
use crate::doors::{self, Access, Door, DoorStatus, LiveDoor};
use crate::room::Rooms;
use crate::way::*;
use crate::way::{approaches, resumed_visit, within_belville};
use crate::*;

/// Allow time to finish the exit animation and pin the normal entry. Moving away, changing
/// character or changing save cancels the handoff.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Patient {
    pub session: (u64, Entity),
    pub home: u32,
    /// The frame clock (ms since the start) when the ambulance arrived.
    pub arrived_ms: u64,
}

pub fn patient_entry(
    pending: &mut Option<Patient>,
    session: (u64, Entity),
    door: Option<(u32, f32)>,
    now: u64,
) -> bool {
    let Some(p) = pending.as_ref() else {
        return false;
    };
    // The time since the ambulance arrived, not since the start.
    let elapsed = now.saturating_sub(p.arrived_ms);
    if session != p.session
        || elapsed > 6000
        || (elapsed > 500 && !door.is_some_and(|(key, distance)| key == p.home && distance <= 1.5))
    {
        *pending = None;
        return false;
    }
    if elapsed < 2500 {
        return false;
    }
    *pending = None;
    true
}

/// A home's map blip at its door while owned (the title marks the garages itself).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Blip {
    pub key: u32,
    pub at: Point,
    /// The title's text label for the blip: the label of the title's own blip at that
    /// building where there is one (run 91), else 0 (the safehouse sprite's own name).
    pub label: u32,
}

/// The title's text label for a mod-made home's blip.
fn home_label(key: u32) -> u32 {
    match key {
        // "Pegassi Residences"
        PENTHOUSE => 0xe8e1_9f36,
        // "Bayside Apartment"
        BAYSIDE => 0x33d5_374f,
        // "Port Gellhorn Motel"
        MOTEL_ROOM | MOTEL_SUITE | MOTOR_LODGE => 0x25da_b739,
        _ => 0,
    }
}

/// The host's readings for one step.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub me: Entity,
    pub pos: Point,
    pub in_vehicle: bool,
    /// GET_INTERIOR_AT_COORDS of a place and GET_INTERIOR_FROM_ENTITY of the player.
    pub interior_at: &'a dyn Fn(Point) -> u32,
    pub interior_of_me: u32,
    pub interior_ready: &'a dyn Fn(u32) -> bool,
    /// IS_LOAD_SCENE_LOADED of the door area.
    pub scene_loaded: bool,
    /// Whether a load sphere can start at all (a host without the native says false: the
    /// leave then puts at once, as a refused start does).
    pub scene_ok: bool,
    /// The inventory item counts of the current player (`count(key) > 0`), read every 4 s.
    pub count: &'a dyn Fn(u32) -> bool,
    /// The mod's save is ready (modsave::ready).
    pub ready: bool,
    pub pressed: bool,
    /// A set at one of the mod's gym pieces is under way: no door move then.
    pub gym_set_live: bool,
    /// Any of the game's own prompts shows (the Leave line then reaches 1 m only).
    pub any_game_prompt: bool,
    /// Belville's shell at its inside place (the walked-in check).
    pub belville_shell: u32,
    /// The registry's live doors, for the owner access.
    pub doors: &'a [LiveDoor],
    pub door_status: &'a dyn Fn(&Door, &[Intent]) -> Option<DoorStatus>,
}

impl Default for Sight<'_> {
    fn default() -> Self {
        Self {
            me: [0; 2],
            pos: [0.0; 3],
            in_vehicle: false,
            interior_at: &|_| 0,
            interior_of_me: 0,
            interior_ready: &|_| false,
            scene_loaded: false,
            scene_ok: false,
            count: &|_| false,
            ready: false,
            pressed: false,
            gym_set_live: false,
            any_game_prompt: false,
            belville_shell: 0,
            doors: &[],
            door_status: &|_, _| None,
        }
    }
}

/// The ways' state: where he is, what is owned (refreshed every 4 s), the pinned shell, the
/// doors' access and the home blips.
#[derive(Default)]
pub struct Entry {
    pub at: Where,
    /// Per way: owned (refreshed every few seconds).
    owned: u64,
    owned_at: u64,
    /// The save's deeds as read this tick (a deed is owned the moment its line is in the save).
    deeds: Deeds,
    /// The way whose interior was pinned because the player came near.
    pinned: Option<(usize, u32)>,
    access: Access,
    session: (u64, Entity),
    walked_in: bool,
    next: u64,
    /// The ambulance's handoff into a home (slice 12 sets it; the entry takes it here).
    pub patient: Option<Patient>,
    blips: Vec<Blip>,
}

fn nearby_owner(pos: Point, owned: u64, ready: bool) -> Option<usize> {
    let key = doors::nearby(pos)?;
    WAYS.iter()
        .position(|w| w.key == key)
        .filter(|&i| ready && owned >> i & 1 == 1)
}

impl Entry {
    /// Whether the player owns the way with this property key: a deed as read this tick from
    /// the save, an inventory item as last read (every 4 s).
    pub fn owned(&self, key: u32) -> bool {
        if is_deed(key) {
            return self.deeds.has(key);
        }
        way_of(key).is_some_and(|i| self.owned >> i & 1 == 1)
    }

    /// The home occupied via a mod door, or via a physical entrance in Belville.
    pub fn inside_home(&self) -> Option<u32> {
        match self.at {
            // (A deed home only while the deed is his; still in while the door area loads.)
            Where::Inside { i, .. } | Where::Leaving { i, .. } => {
                Some(WAYS[i].key).filter(|key| !is_deed(*key) || self.owned(*key))
            }
            Where::Outside if self.walked_in && self.owned(BELVILLE) => Some(BELVILLE),
            _ => None,
        }
    }

    /// The home whose door the player is going through now (its room is being made).
    pub fn entering_home(&self) -> Option<u32> {
        match self.at {
            Where::Entering { i, .. } => Some(WAYS[i].key),
            _ => None,
        }
    }

    pub fn pinned(&self) -> Option<(usize, u32)> {
        self.pinned
    }

    pub fn blips(&self) -> &[Blip] {
        &self.blips
    }

    pub fn doors(&self) -> &Access {
        &self.access
    }

    /// On every call of the shop's hook (150 ms at most). The host validates every intent
    /// again before applying it and reads its effect back.
    pub fn tick(
        &mut self,
        f: Frame,
        sight: &Sight,
        deeds: &Deeds,
        rooms: &mut Rooms,
        out: &mut Vec<Intent>,
    ) {
        let now = f.ms;
        let me = sight.me;
        if me == [0; 2] || now < self.next {
            return;
        }
        self.deeds = if sight.ready {
            *deeds
        } else {
            Deeds::default()
        };
        self.next = now + ENTRY_MS;
        let pos = sight.pos;
        let belville_inside = [-1443.49, 2993.86, 15.24, 0.0];
        let walked_in = within_belville(pos)
            && self.owned(BELVILLE)
            && sight.belville_shell != 0
            && (sight.interior_at)([belville_inside[0], belville_inside[1], belville_inside[2]])
                == sight.belville_shell
            && sight.interior_of_me == sight.belville_shell;
        self.walked_in = walked_in;
        let session = (f.owner.generation, me);
        if self.session != session {
            // Never reuse a panel handle or an in-progress terrace move in another world, or a
            // character's deed on the next character.
            if self.session.0 != f.owner.generation {
                self.access = Access::default();
            } else {
                self.access.reset_player();
            }
            self.session = session;
            self.owned_at = 0;
            if matches!(self.at, Where::Inside { i, .. } | Where::Entering { i, .. } | Where::Leaving { i, .. } if (WAYS[i].key == PENTHOUSE || needs_ready_room(WAYS[i].key)))
            {
                self.at = Where::Outside;
            }
        }
        if now >= self.owned_at {
            self.owned_at = now + OWNED_MS;
            let mut owned = 0u64;
            for (i, w) in WAYS.iter().enumerate() {
                let mine = if is_deed(w.key) {
                    sight.ready && deeds.has(w.key)
                } else {
                    (sight.count)(w.key)
                };
                owned |= u64::from(mine) << i;
            }
            self.owned = owned;
            // The mod's own homes get a map blip at their door while owned.
            self.blips.clear();
            for w in WAYS
                .iter()
                .enumerate()
                .filter(|(i, w)| owned >> *i & 1 == 1 && is_home(w))
                .map(|(_, w)| w)
            {
                let d = w.door();
                self.blips.push(Blip {
                    key: w.key,
                    at: [d[0], d[1], d[2] - 0.5],
                    label: home_label(w.key),
                });
            }
        }
        // The line goes through the prompt arbiter (the nearest spot's line shows); the press
        // is taken before it is offered.
        let pressed = sight.pressed && !sight.gym_set_live;
        let ready = sight.ready;
        let owner = nearby_owner(pos, self.owned, ready);
        if ready {
            self.access.tick(
                now,
                owner.map(|i| WAYS[i].key),
                pos,
                sight.doors,
                sight.door_status,
                out,
            );
        } else {
            self.access = Access::default();
        }
        // (A deed is read as of this tick: one gone from the save ends the claim at once, and
        // the visit is not resumed from the 4 s list that still has it.)
        if matches!(self.at, Where::Inside { i, .. } | Where::Entering { i, .. } if (WAYS[i].key == PENTHOUSE || needs_ready_room(WAYS[i].key)) && (!ready || !self.owned(WAYS[i].key)))
        {
            self.at = Where::Outside;
        }
        let mut owned_now = self.owned;
        for (i, w) in WAYS.iter().enumerate() {
            if is_deed(w.key) {
                let mine = sight.ready && deeds.has(w.key);
                owned_now = (owned_now & !(1 << i)) | (u64::from(mine) << i);
            }
        }
        if matches!(self.at, Where::Outside)
            && let Some(visit @ Where::Inside { i, .. }) =
                resumed_visit(pos, &owned_slice(&owned_now), ready, now, |inside| {
                    let shell = (sight.interior_at)([inside[0], inside[1], inside[2]]);
                    let here = sight.interior_of_me;
                    Shell {
                        shell,
                        here,
                        valid: here == shell
                            && here != 0
                            && (sight.interior_ready)(here)
                            && !sight.in_vehicle,
                    }
                })
        {
            rooms.prepare(WAYS[i].key);
            self.at = visit;
            // A queued Door press belongs to the old visit, never this exit.
            out.push(Intent::Offer(Source::Door, None));
            return;
        }
        let owner = owner.filter(|&i| {
            WAYS[i].key == PENTHOUSE
                && (matches!(self.at, Where::Outside)
                    || matches!(self.at, Where::Inside { i: j, .. } if i == j))
        });
        if let Some(i) = owner {
            let w = &WAYS[i];
            let on_foot = !sight.in_vehicle;
            let inside = w.inside();
            let shell = (sight.interior_at)([inside[0], inside[1], inside[2]]);
            if on_foot && doors::terrace(pos) {
                // A story load can leave the owner outside the glass and outside the room
                // radius. Keep a manual way in even when this build has no registered door
                // there. The next Leave must lead to the street, never back onto the balcony.
                out.push(Intent::Offer(Source::Door, Some((0.0, Line::Enter(i)))));
                if pressed {
                    if self.pinned != Some((i, shell)) {
                        if let Some((_, old)) = self.pinned.take().filter(|p| p.1 != 0) {
                            out.push(Intent::UnpinInterior(old));
                        }
                        if shell != 0 {
                            out.push(Intent::PinInterior(shell));
                        }
                        self.pinned = Some((i, shell));
                    }
                    rooms.prepare(w.key);
                    self.at = Where::Entering {
                        i,
                        since: now,
                        interior: shell,
                        from: w.door(),
                    };
                }
                return;
            }
            // Walked in through the actual panel or resumed in the room: adopt the visit in
            // place so the normal gym exit works.
            if on_foot
                && matches!(self.at, Where::Outside)
                && pos[2] < 187.9
                && shell != 0
                && sight.interior_of_me == shell
            {
                rooms.prepare(w.key);
                self.at = Where::Inside {
                    i,
                    interior: shell,
                    from: w.door(),
                    since: now,
                };
            }
        }
        match self.at {
            Where::Outside => {
                let in_vehicle = sight.in_vehicle;
                let owned = owned_slice(&self.owned);
                let nearby = approaches(pos, &owned, ready);
                let at_door = nearby
                    .clone()
                    .filter_map(|(i, d, h)| h.filter(|_| !in_vehicle).map(|h| (i, d, h)))
                    .min_by(|a, b| a.1.total_cmp(&b.1));
                // The interior is pinned once the player is within 40 m: the nearest one (run
                // 100: two motel rooms 10 m apart).
                let near = at_door.map(|a| a.0).or_else(|| {
                    nearby
                        .clone()
                        .filter(|(_, d, _)| *d < PIN_NEAR)
                        .min_by(|a, b| a.1.total_cmp(&b.1))
                        .map(|a| a.0)
                });
                // The one pinned before is let go when that changes (a move from one way to
                // another, run 94).
                if near != self.pinned.map(|p| p.0) {
                    if let Some((_, interior)) = self.pinned.take().filter(|p| p.1 != 0) {
                        out.push(Intent::UnpinInterior(interior));
                    }
                    if let Some(i) = near {
                        let inside = WAYS[i].inside();
                        let interior = (sight.interior_at)([inside[0], inside[1], inside[2]]);
                        if interior != 0 {
                            out.push(Intent::PinInterior(interior));
                        }
                        self.pinned = Some((i, interior));
                    }
                }
                let medical = patient_entry(
                    &mut self.patient,
                    self.session,
                    at_door
                        .filter(|(i, _, _)| is_home(&WAYS[*i]) && ready)
                        .map(|(i, d, _)| (WAYS[i].key, d)),
                    now,
                );
                match at_door {
                    Some((i, distance, heading)) => {
                        out.push(Intent::Offer(
                            Source::Door,
                            Some((distance, Line::Enter(i))),
                        ));
                        if pressed || medical {
                            let mut interior = self.pinned.filter(|p| p.0 == i).map_or(0, |p| p.1);
                            if interior == 0 {
                                let inside = WAYS[i].inside();
                                interior = (sight.interior_at)([inside[0], inside[1], inside[2]]);
                                if interior != 0 {
                                    out.push(Intent::PinInterior(interior));
                                    self.pinned = Some((i, interior));
                                }
                            }
                            // Its props (if the mod furnishes it) are made first. Where he stands
                            // now is where he goes back to.
                            rooms.prepare(WAYS[i].key);
                            let from = [pos[0], pos[1], pos[2] - 0.7, heading];
                            self.at = Where::Entering {
                                i,
                                since: now,
                                interior,
                                from,
                            };
                        }
                    }
                    None => out.push(Intent::Offer(Source::Door, None)),
                }
            }
            Where::Entering {
                i,
                since,
                mut interior,
                from,
            } => {
                out.push(Intent::Offer(Source::Door, Some((0.0, Line::Entering(i)))));
                let inside = WAYS[i].inside();
                if WAYS[i].key == WATSON {
                    // The gate may stream before the house. An initial zero is not a pinned
                    // shell, so resolve it again while waiting.
                    out.push(Intent::Collision([inside[0], inside[1], inside[2]]));
                    if interior == 0 {
                        interior = (sight.interior_at)([inside[0], inside[1], inside[2]]);
                        if interior != 0 {
                            out.push(Intent::PinInterior(interior));
                            self.pinned = Some((i, interior));
                        }
                    }
                }
                let ready = interior != 0 && (sight.interior_ready)(interior);
                let furnished = rooms.prepared(WAYS[i].key);
                if needs_ready_room(WAYS[i].key) && !ready && now >= since + READY_WAIT_MS {
                    rooms.cancel_prepare(WAYS[i].key);
                    self.at = Where::Outside;
                    out.push(Intent::Offer(Source::Door, None));
                    out.push(Intent::Status(Status::HomeLoading));
                } else if ready && furnished || now >= since + READY_WAIT_MS {
                    out.push(Intent::Put(me, inside));
                    out.push(Intent::Offer(Source::Door, Some((0.0, Line::Leave(i)))));
                    self.at = Where::Inside {
                        i,
                        interior,
                        from,
                        since: now,
                    };
                } else {
                    self.at = Where::Entering {
                        i,
                        since,
                        interior,
                        from,
                    };
                }
            }
            Where::Inside {
                i,
                interior,
                from,
                since,
            } => {
                let w = &WAYS[i];
                let inside = w.inside();
                let here = sight.interior_of_me;
                // While one of the game's prompts shows (a kettlebell, a fridge of the game's)
                // the Leave line reaches 1 m only: in a small home the bed and kettlebell stand
                // within 2.5 m of where he came in (run 514).
                let reach = if sight.any_game_prompt {
                    1.0
                } else if w.key == CUBA_UPSTAIRS {
                    1.65
                } else {
                    DOOR_NEAR
                };
                let vertical = if w.key == CUBA_UPSTAIRS { 1.4 } else { 3.0 };
                let d = flat(pos, [inside[0], inside[1], inside[2]]);
                if d < reach && (pos[2] - inside[2]).abs() < vertical {
                    out.push(Intent::Offer(Source::Door, Some((d, Line::Leave(i)))));
                    if pressed {
                        out.push(Intent::Collision([from[0], from[1], from[2]]));
                        out.push(Intent::LoadScene([from[0], from[1], from[2]], 50.0));
                        out.push(Intent::Offer(Source::Door, Some((0.0, Line::Leaving(i)))));
                        self.at = Where::Leaving {
                            i,
                            since: now,
                            from,
                            scene: sight.scene_ok,
                        };
                    }
                } else {
                    out.push(Intent::Offer(Source::Door, None));
                    // Out another way: 60 m off, or outdoors at another owned home's door (run
                    // 177: the motel suite's door, 12 m from the motel room, offered nothing while
                    // he still counted as in the room). The title can move a restored player back
                    // to the street: re-arm that same entrance, as for Watson's gate.
                    let owned = owned_slice(&self.owned);
                    let at_other_door = approaches(pos, &owned, ready).any(|(j, _, h)| {
                        h.is_some()
                            && (j != i
                                || matches!(
                                    w.key,
                                    WATSON
                                        | EAST_GRACE
                                        | MOTOR_LODGE
                                        | SKY_LOFT
                                        | STAR_POINT
                                        | CUBA_UPSTAIRS
                                ))
                    });
                    if (here == 0 && at_other_door && now > since + 4000)
                        || (d > 60.0 && here != interior)
                        || (w.key == PENTHOUSE && pos[2] < 170.0)
                    {
                        self.at = Where::Outside;
                    }
                }
            }
            Where::Leaving {
                i,
                since,
                from,
                scene,
            } => {
                let loaded = scene && sight.scene_loaded;
                if loaded || !scene || now >= since + LEAVE_WAIT_MS {
                    out.push(Intent::Put(me, from));
                    if scene {
                        out.push(Intent::StopScene);
                    }
                    out.push(Intent::Offer(Source::Door, None));
                    self.at = Where::Outside;
                } else {
                    out.push(Intent::Offer(Source::Door, Some((0.0, Line::Leaving(i)))));
                }
            }
        }
    }
}

/// The ownership bits as the slice `resumed_visit` and `approaches` read.
fn owned_slice(owned: &u64) -> [bool; WAYS.len()] {
    let mut s = [false; WAYS.len()];
    for (i, b) in s.iter_mut().enumerate() {
        *b = owned >> i & 1 == 1;
    }
    s
}
