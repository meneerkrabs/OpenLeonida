//! The yacht in the world (shopyacht.rs on the rooms' maker thread): recognizing his yacht,
//! the settle window after a move, crew at their deck spots, deck packs and the bartender's
//! line. Every effect is an [`Intent`] for the host's single script-tick owner; nothing here
//! calls the title. v7's `LARP_YACHT_TEST` switches (to_berth, board, held) are test-only and
//! are not ported: a normal correction never moves the player.
use crate::*;

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pose {
    pub at: Point,
    /// GET_ENTITY_HEADING: radians, 0 north, counter-clockwise.
    pub heading: f32,
}

/// A crew member being made or made.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Mate {
    pub role: usize,
    /// The maker thread that owns it; a new maker takes the crew over.
    pub maker: u32,
    pub since: u64,
    pub entity: Entity,
    pub set_up: bool,
}

impl Mate {
    pub fn pending(&self) -> bool {
        self.entity == [0; 2]
    }
}

/// A deck prop asked of the rooms' maker, kept until let go.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Decor {
    pub pack: usize,
    pub model: u64,
    /// The place in the yacht's frame it was asked at (to find it) and its attach offset.
    pub place: [f32; 3],
    pub heading: f32,
    pub at: Point,
    pub attached: bool,
}

/// The window after our own move of a hull during which a yacht of that model near a berth is
/// reacquired as his (the game gives a moved yacht a new pool entry).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Settle {
    pub hull: Entity,
    pub y: usize,
    pub t0: u64,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Notice {
    /// "Your {yacht} is at {berth}."
    Berth { y: usize, berth: usize },
    /// "Boat pickup at {location}, {metres} m away."
    Pickup { location: &'static str, metres: u32 },
    /// "No clear water nearby. Request your boat near a marina."
    NoWater,
    /// A drink from the bartender (shophome's fridge line).
    Drink,
}

/// The prompt line the bartender's post offers this tick.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Line {
    /// "Hold Y   Have a drink" with its flat distance.
    Drink(f32),
}

/// Everything the world may ask of the host, in v7 call order. The host validates each one
/// again before applying it and reads its effect back.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    RequestCollision(Point),
    /// SET_ENTITY_AS_MISSION_ENTITY of a crew member a new maker took over.
    MissionEntity(Entity),
    /// DELETE_PED of a crew member let go.
    DeleteCrew {
        role: usize,
        entity: Entity,
    },
    /// ATTACH_ENTITY_TO_ENTITY at the deck spot, then BLOCK_EVENTS, KEEP_TASK, FLEE_ATTRIBUTES
    /// and INVINCIBLE. Offset is x right, y forward, z up in the hull's frame; turn in degrees.
    AttachCrew {
        role: usize,
        entity: Entity,
        hull: Entity,
        offset: [f32; 3],
        turn: f32,
    },
    /// VI_CREATE_PED_FROM_MODEL_ASYNC of a role's model at a deck spot in the world.
    MakeCrew {
        role: usize,
        at: Point,
        heading: f32,
    },
    /// A deck prop asked of the rooms' maker with no collision until attached.
    AskProp {
        pack: usize,
        model: u64,
        at: Point,
        heading: f32,
    },
    /// The rooms' maker's prop of a pack no longer wanted (until = now).
    ReleaseProp {
        model: u64,
        at: Point,
    },
    /// FREEZE_ENTITY_POSITION off, then ATTACH_ENTITY_TO_ENTITY with collision.
    AttachProp {
        pack: usize,
        entity: Entity,
        hull: Entity,
        offset: [f32; 3],
        turn: f32,
    },
    /// The prompt source's line this tick; `None` withdraws it.
    Offer(Option<Line>),
    /// The prompt was held beside the bartender: shophome's drink (15 minutes on, health full).
    Drink,
    /// A notice to show until its time.
    Notice(Notice),
}

/// A live hull of an owned yacht model within [`DELIVERY_NEAR`].
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Sighted {
    pub handle: Entity,
    pub pose: Pose,
    pub entry: usize,
    pub model: u64,
    /// GET_PED_IN_VEHICLE_SEAT(hull, -1).
    pub driver: Option<Entity>,
}

/// One tick's observations. The host supplies them from the title; the core never reads memory.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    /// The save is ready (modsave::ready).
    pub ready: bool,
    pub maker: u32,
    pub me: Entity,
    pub player: Point,
    /// Live hulls of the yacht models near the player.
    pub near: &'a [Sighted],
    /// Every handle the world holds that still exists, with where it is.
    pub poses: &'a [(Entity, Pose)],
    /// Results of pending crew creations: `(role, entity)`, `[0; 2]` for a failed task.
    pub made: &'a [(usize, Entity)],
    /// Props the rooms' maker made: `(pack, model, asked at, entity)`.
    pub props: &'a [(usize, u64, Point, Entity)],
    /// The script entity table has room (RESERVE_FOR_GAME) and the ped task type resolves.
    pub spawn_allowed: bool,
    /// The prompt's key is held this tick.
    pub pressed: bool,
}

#[derive(Default)]
pub struct World {
    generation: u64,
    /// His yacht: handle and index in YACHTS.
    pub his: Option<(Entity, usize)>,
    pub settle: Option<Settle>,
    pub crew: Vec<Mate>,
    pub decor: Vec<Decor>,
    next_scan: u64,
    /// A failed creation is tried again after the next scan, as v7's failed ask is.
    next_make: u64,
    pub notice: Option<(Notice, u64)>,
}

/// Where a handle the world holds is, if it still exists.
fn pose(sight: &Sight, e: Entity) -> Option<Pose> {
    sight.poses.iter().find(|(h, _)| *h == e).map(|(_, p)| *p)
}

impl World {
    /// Drop everything on a new save generation.
    pub fn reset(&mut self, generation: u64) {
        if self.generation != generation {
            *self = Self {
                generation,
                ..Self::default()
            };
        }
    }

    pub fn his_yacht(&self) -> Option<Entity> {
        self.his.map(|h| h.0)
    }

    pub fn is_mod_actor(&self, ped: Entity) -> bool {
        self.crew.iter().any(|m| m.entity == ped)
    }

    /// A verified delivery in water, or a move read back within 2 m: his yacht, with or without
    /// the settle window after our own move.
    pub fn associate(&mut self, generation: u64, h: Entity, y: usize, now: u64, moved: bool) {
        self.reset(generation);
        self.his = Some((h, y));
        if moved {
            self.settle = Some(Settle {
                hull: h,
                y,
                t0: now,
            });
        }
    }

    /// A notice to show; `until == 0` starts it on the next tick.
    pub fn announce(&mut self, generation: u64, notice: Notice, until: u64) {
        self.reset(generation);
        self.notice = Some((notice, until));
    }

    pub fn busy(&self) -> bool {
        !self.crew.is_empty() || !self.decor.is_empty() || self.settle.is_some()
    }

    pub fn tick(&mut self, f: Frame, hired: &Hired, sight: &Sight, out: &mut Vec<Intent>) {
        if !sight.ready {
            return;
        }
        self.reset(f.owner.generation);
        let now = f.ms;
        if now >= self.next_scan {
            self.next_scan = now + SCAN_MS;
            self.scan(now, sight, hired);
        }
        self.crew_tick(now, hired, sight, out);
        self.decor_tick(hired, sight, out);
        self.drink_tick(now, sight, out);
    }

    fn scan(&mut self, now: u64, sight: &Sight, hired: &Hired) {
        if let Some((h, _)) = self.his
            && pose(sight, h).is_none()
        {
            self.his = None;
        }
        // A moved yacht gets a new pool entry: the settle window keeps the reacquisition open.
        if let Some(s) = self.settle
            && (now > s.t0 + SETTLE_CHECKS_MS[2]
                || (pose(sight, s.hull).is_none() && now > s.t0 + SETTLE_LOST_MS))
        {
            self.settle = None;
        }
        for s in sight.near {
            if s.handle == [0; 2] {
                continue;
            }
            let Some(y) =
                (0..YACHTS.len()).find(|&i| hired.owned(i) && YACHTS[i].model_key() == s.model)
            else {
                continue;
            };
            // In its driver's seat: his yacht. A matching model by itself never moves a boat.
            if s.driver == Some(sight.me) {
                if self.his.map(|x| x.0) != Some(s.handle) {
                    self.his = Some((s.handle, y));
                }
                continue;
            }
            // His yacht's handle lost after the move: on a berth's very spot at any time, or
            // within 25 m of one in the settle window after our own move of that model.
            let on_spot = BERTHS.iter().any(|b| flat(s.pose.at, b.boat) < ON_SPOT_M);
            if self.his.is_none() && (on_spot || self.settle.is_some_and(|st| st.y == y)) {
                let reach = if on_spot { ON_SPOT_M } else { SETTLE_NEAR_M };
                if BERTHS.iter().any(|b| flat(s.pose.at, b.boat) < reach) {
                    self.his = Some((s.handle, y));
                    if let Some(st) = self.settle.as_mut().filter(|st| st.y == y) {
                        st.hull = s.handle;
                    }
                }
            }
        }
    }

    fn yacht(&self, sight: &Sight) -> Option<(Entity, usize, Pose)> {
        let (h, y) = self.his?;
        Some((h, y, pose(sight, h)?))
    }

    fn crew_tick(&mut self, now: u64, hired: &Hired, sight: &Sight, out: &mut Vec<Intent>) {
        // Polls: a finished task yields its entity; a failed or timed-out ask is dropped and,
        // unlike v7's stale mate, tried again after the next scan.
        for i in (0..self.crew.len()).rev() {
            let m = &mut self.crew[i];
            if !m.pending() {
                continue;
            }
            let made = sight
                .made
                .iter()
                .find(|(r, _)| *r == m.role)
                .map(|(_, e)| *e);
            let failed = matches!(made, Some(e) if e == [0; 2])
                || (made.is_none() && now > m.since + CREW_TASK_MS);
            if failed {
                self.crew.remove(i);
                self.next_make = now + SCAN_MS;
            } else if let Some(e) = made {
                m.entity = e;
            }
        }
        // A new maker owns nothing yet: it takes the crew over.
        for m in self
            .crew
            .iter_mut()
            .filter(|m| !m.pending() && m.maker != sight.maker)
        {
            out.push(Intent::MissionEntity(m.entity));
            m.maker = sight.maker;
        }
        let yacht = self.yacht(sight);
        let near = yacht.is_some_and(|(_, _, p)| flat(p.at, sight.player) < CREW_NEAR);
        let far = yacht.is_none_or(|(_, _, p)| flat(p.at, sight.player) > CREW_FAR);
        let wanted: u8 = match yacht {
            Some((_, y, _)) if near || (!far && !self.crew.is_empty()) => {
                (0..ROLES.len()).fold(0, |m, r| m | (hired.crew(y, r) as u8) << r)
            }
            _ => 0,
        };
        let wants = |r: usize| wanted & (1 << r) != 0;
        // Let go: far, gone or no longer hired. A pending ask is left to finish.
        let mut i = 0;
        while i < self.crew.len() {
            if wants(self.crew[i].role) || self.crew[i].pending() {
                i += 1;
                continue;
            }
            let m = self.crew.remove(i);
            out.push(Intent::DeleteCrew {
                role: m.role,
                entity: m.entity,
            });
        }
        let Some((v, y, pose)) = yacht else {
            return;
        };
        // Set up the ones made: attached at the spot, kept, standing (no scenario: a ped
        // attached while it plays one stays where it stood when the yacht moves off).
        for m in self.crew.iter_mut().filter(|m| !m.pending() && !m.set_up) {
            m.set_up = true;
            let sp = YACHTS[y].spots[m.role];
            out.push(Intent::AttachCrew {
                role: m.role,
                entity: m.entity,
                hull: v,
                offset: [sp[1], sp[0], sp[2]],
                turn: sp[3],
            });
        }
        // Make one missing member per tick, inside the guard.
        let Some(r) =
            (0..ROLES.len()).find(|r| wants(*r) && !self.crew.iter().any(|m| m.role == *r))
        else {
            return;
        };
        if !sight.spawn_allowed || now < self.next_make {
            return;
        }
        let sp = YACHTS[y].spots[r];
        let at = YACHTS[y].on(pose.at, pose.heading, [sp[0], sp[1], sp[2]]);
        let heading = (pose.heading.to_degrees() + sp[3]).rem_euclid(360.0);
        out.push(Intent::MakeCrew {
            role: r,
            at,
            heading,
        });
        self.crew.push(Mate {
            role: r,
            maker: sight.maker,
            since: now,
            entity: [0; 2],
            set_up: false,
        });
    }

    fn decor_tick(&mut self, hired: &Hired, sight: &Sight, out: &mut Vec<Intent>) {
        let yacht = self.yacht(sight);
        let near = yacht.is_some_and(|(_, _, p)| flat(p.at, sight.player) < CREW_NEAR);
        let far = yacht.is_none_or(|(_, _, p)| flat(p.at, sight.player) > CREW_FAR);
        let keep = yacht.filter(|_| near || (!far && !self.decor.is_empty()));
        // Let go: packs no longer wanted (far, gone or taken out).
        let mut i = 0;
        while i < self.decor.len() {
            if keep.is_some_and(|(_, y, _)| hired.deck(y, self.decor[i].pack)) {
                i += 1;
                continue;
            }
            let d = self.decor.remove(i);
            out.push(Intent::ReleaseProp {
                model: d.model,
                at: d.at,
            });
        }
        let Some((v, y, pose)) = keep else {
            return;
        };
        // Ask the ones missing.
        for prop in DECKS[y].iter().filter(|x| hired.deck(y, x.pack)) {
            let model = pandamart_vehicles::model_key(prop.model);
            if self
                .decor
                .iter()
                .any(|d| d.model == model && d.place == prop.place)
            {
                continue;
            }
            let at = YACHTS[y].on(
                pose.at,
                pose.heading,
                [prop.place[1], prop.place[0], prop.place[2]],
            );
            let heading = (pose.heading.to_degrees() + prop.heading).rem_euclid(360.0);
            out.push(Intent::AskProp {
                pack: prop.pack,
                model,
                at,
                heading,
            });
            self.decor.push(Decor {
                pack: prop.pack,
                model,
                place: prop.place,
                heading: prop.heading,
                at,
                attached: false,
            });
        }
        // Attach the ones made (with collision).
        for d in self.decor.iter_mut().filter(|d| !d.attached) {
            let Some((_, _, _, entity)) = sight
                .props
                .iter()
                .find(|(pack, model, at, _)| *pack == d.pack && *model == d.model && *at == d.at)
            else {
                continue;
            };
            out.push(Intent::AttachProp {
                pack: d.pack,
                entity: *entity,
                hull: v,
                offset: d.place,
                turn: d.heading,
            });
            d.attached = true;
        }
    }

    fn drink_tick(&mut self, now: u64, sight: &Sight, out: &mut Vec<Intent>) {
        if let Some((notice, until)) = &mut self.notice {
            if *until == 0 {
                *until = now + NOTICE_MS;
            }
            if now < *until {
                out.push(Intent::Notice(*notice));
                out.push(Intent::Offer(None));
                return;
            }
            self.notice = None;
        }
        let bar = self
            .crew
            .iter()
            .find(|m| m.role == BARTENDER && !m.pending())
            .and_then(|m| pose(sight, m.entity));
        // The deck rocks: 2.5 m up or down still counts as beside him.
        let d = bar
            .filter(|p| (p.at[2] - sight.player[2]).abs() < DRINK_ROCK)
            .map(|p| flat(p.at, sight.player))
            .filter(|d| *d < DRINK_NEAR);
        let Some(d) = d else {
            out.push(Intent::Offer(None));
            return;
        };
        out.push(Intent::Offer(Some(Line::Drink(d))));
        if sight.pressed {
            out.push(Intent::Drink);
            self.notice = Some((Notice::Drink, now + DRINK_NOTICE_MS));
        }
    }
}
