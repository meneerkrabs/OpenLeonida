//! Staff (shopstaff.rs, owner: "Npc servants"): people the mod keeps at fixed posts while
//! the player is in the home, each with a calm standing scenario and a service line. A home's
//! housekeeper (every home but the trailer), the condo's cook and the penthouse's butler appear
//! inside that home (design\\staff.txt, STAFF.md). Made as the yachts' crew are, let go when
//! he leaves; never saved as entities: the fixture flags are the save. The cruise ship's crew
//! (posts staffed while he is near them in the docked ship) stay with slice 1, and pets with 6b.
use crate::fixture::Fixtures;
use crate::way::{
    BAYSIDE, BEACH_HOUSE, BELVILLE, CUBA_UPSTAIRS, EAST_GRACE, KEY_LENTO_HOUSE, MOTEL_ROOM,
    MOTEL_SUITE, MOTOR_LODGE, PENTHOUSE, SKY_LOFT, STAR_POINT, VICE_SEVEN_CONDO, WATSON,
};
use crate::*;

/// When a post is staffed.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum When {
    /// While he is in the home's room.
    InHome,
}

/// A post: who, the home whose fixture flags gate it and those groups, the model, the place
/// (x, y, the floor's height, heading in degrees: 0 north, 90 west), the service line and what
/// it says after, and the idle scenario name.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Post {
    pub who: &'static str,
    pub home: u32,
    pub groups: &'static [&'static str],
    pub model: &'static str,
    pub at: Place,
    pub when: When,
    pub line: Option<Service>,
    pub scen: &'static str,
}

pub const PENTHOUSE_KEY: u32 = PENTHOUSE;
pub const BUTLER: &str = "staff:butler";
const HOUSEKEEPER: &str = "s_f_x_aa_mansionstaffhousekeeper_00";
const SWEEP: &str = "stand_sweep_withpushbroom";
const MEAL: Option<Service> = Some(Service::Meal);

const fn keeper(home: u32, at: Place) -> Post {
    Post {
        who: "housekeeper",
        home,
        groups: &["staff"],
        model: HOUSEKEEPER,
        at,
        when: When::InHome,
        line: MEAL,
        scen: SWEEP,
    }
}

/// Key Lento House's housekeeper (runs 681-686), then every other home's staff from the
/// designer's design\\staff.txt (each 2 m or more from every Hold Y line of its home): no staff
/// in the trailer, a cook in the condo only.
pub const POSTS: [Post; 16] = [
    Post {
        who: "housekeeper",
        home: KEY_LENTO_HOUSE,
        groups: &["staff"],
        model: HOUSEKEEPER,
        at: [-2346.90, -5570.00, 3.43, 295.0],
        when: When::InHome,
        line: MEAL,
        scen: SWEEP,
    },
    keeper(PENTHOUSE, [-17.30, -931.40, 183.37, 270.0]),
    keeper(MOTEL_ROOM, [-5366.95, 3489.15, 65.80, 130.0]),
    keeper(MOTEL_SUITE, [-5361.69, 3479.69, 65.80, 130.0]),
    keeper(BAYSIDE, [-470.60, 1241.60, 7.09, 170.0]),
    keeper(WATSON, [-4578.20, -2928.60, 5.23, 145.0]),
    keeper(VICE_SEVEN_CONDO, [1360.25, 1379.25, 11.31, 200.0]),
    // Back to the north counter, facing the kitchen floor south of the dining table.
    Post {
        who: "cook",
        home: VICE_SEVEN_CONDO,
        groups: &["staff:cook"],
        model: "s_m_x_aa_kitchenstaffformal_00",
        at: [1356.60, 1384.95, 11.34, 30.0],
        when: When::InHome,
        line: MEAL,
        scen: "stand_clean_counter",
    },
    keeper(BEACH_HOUSE, [-2321.20, -5521.80, 5.64, 180.0]),
    // North of the stash in the gym, facing the arrival.
    Post {
        who: "butler",
        home: PENTHOUSE,
        groups: &[BUTLER],
        model: "s_m_x_aa_barstaffformal_00",
        at: [-9.65, -963.02, 183.38, 240.0],
        when: When::InHome,
        line: Some(Service::Ready),
        scen: "dps_stand",
    },
    keeper(BELVILLE, [-1441.05, 2996.82, 14.24, 115.0]),
    keeper(EAST_GRACE, [-1416.25, 2998.42, 13.84, 170.0]),
    keeper(MOTOR_LODGE, [-5354.33, 3466.37, 65.80, 130.0]),
    keeper(SKY_LOFT, [-1026.28, -1008.69, 35.51, 200.0]),
    keeper(STAR_POINT, [-7441.73, 669.36, 2.67, 60.0]),
    keeper(CUBA_UPSTAIRS, [-1143.42, 205.54, 5.41, 190.0]),
];

/// A service line reaches this far (flat; run 694: at 1.8 m the terrace housekeeper took the
/// minibar's Y, 1.65 m from her).
pub const STAFF_NEAR: f32 = 1.4;
/// A creation older than this is taken as failed.
pub const TASK_MS: u64 = 30_000;
/// Her interior is checked this long after she was set up.
pub const CHECK_MS: u64 = 3000;
/// Her idle is looked at once a second from 4 s to 8 s (5: done).
pub const IDLE_FROM_MS: u64 = 4000;
pub const STAND: &str = "dps_stand";
/// A service's line is shown this long; the butler's longer (his report).
pub const STAFF_NOTICE_MS: u64 = 4000;
pub const READY_NOTICE_MS: u64 = 6500;

/// Whether `home` has a post for fixture group `group` (a housekeeper's "staff", a cook's
/// "staff:cook"): the rooms list the group for that home and its Customize page sells it.
pub fn has_place(home: u32, group: &str) -> bool {
    POSTS
        .iter()
        .any(|p| p.when == When::InHome && p.home == home && p.groups.first() == Some(&group))
}

/// Whether a cook of `home` is hired: his is the meal, the housekeeper's line is the tidy-up.
pub fn cook_hired(home: u32, fixtures: &Fixtures) -> bool {
    has_place(home, "staff:cook") && fixtures.has(home, "staff:cook")
}

/// A post's line and what it says after: a home's housekeeper tidies up while the home's cook
/// is hired.
pub fn line_of(post: usize, fixtures: &Fixtures) -> Option<Service> {
    let p = POSTS.get(post)?;
    if p.groups.first() == Some(&"staff") && cook_hired(p.home, fixtures) {
        return Some(Service::Tidy);
    }
    p.line
}

/// The butler's estimate: the same figures as the phone, read after the meal. Cash stays at
/// each business. If the books are busy (None) the butler gives no estimate.
pub fn report(rows: Option<&[(u32, bool, u32)]>) -> Option<i64> {
    let rows = rows?;
    let mut owned = rows.iter().filter(|(_, mine, _)| *mine).peekable();
    owned.peek()?;
    let total: i64 = owned.map(|(_, _, amount)| i64::from(*amount)).sum();
    Some(total)
}

/// A person being made or made.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Member {
    pub post: usize,
    /// The maker thread that owns it; a new maker takes the staff over.
    pub maker: u32,
    pub since: u64,
    pub entity: Entity,
    pub set_up: bool,
    /// When she was set up, and whether her interior was checked (3 s on).
    pub set_at: u64,
    pub checked: bool,
    /// Let go on the next tick to be made again (made outside his interior).
    pub redo: bool,
    /// Asked once and not made: the post stays empty for the rest of the visit (v7 keeps
    /// the member as a placeholder so the post is not asked again).
    pub failed: bool,
    /// How often her idle was looked at (5: done).
    pub idle_checked: u8,
    /// The service location (her post, a metre up).
    pub at: Option<Point>,
}

impl Member {
    /// Still being made.
    pub fn pending(&self) -> bool {
        self.entity == [0; 2] && !self.failed
    }
}

/// The host's readings for one staff tick.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub me: Entity,
    pub pos: Point,
    pub maker: Option<u32>,
    /// The home whose room the player is in (the maker's room), and the one he came into.
    pub room_home: Option<u32>,
    pub inside: Option<u32>,
    pub here: u32,
    pub exists: &'a dyn Fn(Entity) -> bool,
    pub interior_of: &'a dyn Fn(Entity) -> u32,
    pub using_scenario: &'a dyn Fn(Entity) -> bool,
    /// Finished creations: `(post, entity)`; `[0; 2]` for a failed task.
    pub made: &'a [(usize, Entity)],
    pub faulted: &'a [usize],
    pub spawn_allowed: bool,
    /// A workout at one of the mod's gym pieces is under way (the butler then declines).
    pub gym_set_live: bool,
    /// The player's health, for what the meal's line says.
    pub health: i32,
    pub max_health: u32,
    /// The business books (slice 7) for the butler's estimate: key, mine, takings.
    pub books: Option<&'a [(u32, bool, u32)]>,
}

impl Default for Sight<'_> {
    fn default() -> Self {
        Self {
            health: 0,
            max_health: 0,
            me: [0; 2],
            pos: [0.0; 3],
            maker: None,
            room_home: None,
            inside: None,
            here: 0,
            exists: &|_| false,
            interior_of: &|_| 0,
            using_scenario: &|_| false,
            made: &[],
            faulted: &[],
            spawn_allowed: false,
            gym_set_live: false,
            books: None,
        }
    }
}

#[derive(Default)]
pub struct Staff {
    members: Vec<Member>,
    /// Posts made again this visit (once: the condo's two made outside his interior were not
    /// drawn).
    remade: Vec<usize>,
    /// The post whose line was held: its service on the next maker tick.
    pressed: Option<usize>,
    /// The service's line, shown until then.
    pub notice: Option<(Notice, u64)>,
}

impl Staff {
    /// The posts staffed now, one bit a post: their home's groups on, he in the home.
    pub fn wanted(&self, sight: &Sight, fixtures: &Fixtures) -> u32 {
        let inside = sight.room_home.filter(|home| sight.inside == Some(*home));
        POSTS
            .iter()
            .enumerate()
            .filter(|(_, p)| match p.when {
                When::InHome => inside == Some(p.home),
            })
            .filter(|(_, p)| p.groups.iter().all(|g| fixtures.has(p.home, g)))
            .fold(0, |bits, (i, _)| bits | 1 << i)
    }

    /// A post's line was held: its service on the next maker tick.
    pub fn press(&mut self, post: usize) {
        self.pressed = Some(post);
    }

    /// The nearest staffed post's line (the prompt source shows it): distance, the line and
    /// the post (none for a notice, which shows first).
    pub fn line(
        &self,
        now: u64,
        pos: Point,
        fixtures: &Fixtures,
    ) -> Option<(f32, Line, Option<usize>)> {
        if let Some((notice, until)) = self.notice
            && now < until
        {
            return Some((0.0, Line::Notice(notice), None));
        }
        self.members
            .iter()
            .filter_map(|s| {
                let at = s.at?;
                let service = line_of(s.post, fixtures)?;
                let d = flat(at, pos);
                (d < STAFF_NEAR && (at[2] - pos[2]).abs() < 2.0).then_some((
                    d,
                    Line::Staff(service),
                    Some(s.post),
                ))
            })
            .min_by(|a, b| a.0.total_cmp(&b.0))
    }

    pub fn is_staff(&self, ped: Entity) -> bool {
        self.members.iter().any(|m| m.entity == ped && !m.pending())
    }

    pub fn members(&self) -> &[Member] {
        &self.members
    }

    /// On the rooms' maker thread, every tick: the wanted posts staffed (one person asked a
    /// tick, inside the guard), the others let go; a held line's service.
    pub fn tick(&mut self, now: u64, sight: &Sight, fixtures: &Fixtures, out: &mut Vec<Intent>) {
        let Some(maker) = sight.maker else {
            return;
        };
        let want = self.wanted(sight, fixtures);
        // Let go: posts no longer wanted (not while a redo is pending). A creation under way is
        // dropped too: its result is left to the title.
        let mut i = 0;
        while i < self.members.len() {
            let m = &self.members[i];
            if want >> m.post & 1 == 1 && !m.redo {
                i += 1;
                continue;
            }
            let m = self.members.remove(i);
            if (sight.exists)(m.entity) {
                out.push(Intent::MissionEntity(m.entity));
                out.push(Intent::DeleteStaff(m.entity));
            }
        }
        self.remade.retain(|p| want >> *p & 1 == 1);
        // Polls: a finished task yields its entity; a failed or timed-out ask leaves the post
        // empty for the visit (nobody is made again until he leaves and returns).
        for k in (0..self.members.len()).rev() {
            if !self.members[k].pending() {
                continue;
            }
            let post = self.members[k].post;
            let made = sight.made.iter().find(|(p, _)| *p == post).map(|(_, e)| *e);
            let failed = matches!(made, Some(e) if e == [0; 2])
                || sight.faulted.contains(&post)
                || (made.is_none() && now > self.members[k].since + TASK_MS);
            if failed {
                self.members[k].failed = true;
            } else if let Some(e) = made {
                self.members[k].entity = e;
            }
        }
        // A new maker owns nothing yet: it takes the staff over. Set-ups and checks.
        for k in 0..self.members.len() {
            if self.members[k].entity == [0; 2] {
                continue;
            }
            let p = &POSTS[self.members[k].post];
            let m = &mut self.members[k];
            if m.maker != maker {
                out.push(Intent::MissionEntity(m.entity));
                m.maker = maker;
            }
            // 3 s on: in his interior? Made again once a visit if not.
            if m.set_up && !m.checked && now >= m.set_at + CHECK_MS {
                m.checked = true;
                let hers = (sight.interior_of)(m.entity);
                let his = sight.here;
                if his != 0 && hers != his && !self.remade.contains(&m.post) {
                    self.remade.push(m.post);
                    m.redo = true;
                }
            }
            if !m.set_up {
                m.set_up = true;
                m.set_at = now;
                let e = m.entity;
                out.push(Intent::StaffHeading(e, p.at[3]));
                out.push(Intent::BlockEvents(e, true));
                out.push(Intent::KeepTask(e));
                out.push(Intent::FleeAttributes(e));
                out.push(Intent::Invincible(e));
                out.push(Intent::Scenario {
                    entity: e,
                    name: p.scen,
                });
                m.at = Some([p.at[0], p.at[1], p.at[2] + 1.0]);
            }
            // Her idle not taken: the plain stand. Looked at once a second from 4 s to 8 s.
            if m.set_up
                && m.idle_checked < 5
                && now >= m.set_at + IDLE_FROM_MS + 1000 * u64::from(m.idle_checked)
            {
                if p.scen == STAND || (sight.using_scenario)(m.entity) {
                    m.idle_checked = 5;
                } else {
                    m.idle_checked += 1;
                    if m.idle_checked == 5 {
                        out.push(Intent::Scenario {
                            entity: m.entity,
                            name: STAND,
                        });
                    }
                }
            }
        }
        // A press can land a tick after the player leaves the room.
        if let Some(post) = self.pressed.take()
            && let Some(service) = line_of(post, fixtures).filter(|_| want >> post & 1 == 1)
        {
            let butler = POSTS[post].groups == [BUTLER];
            if butler {
                let present = self.members.iter().any(|st| {
                    st.post == post
                        && !st.redo
                        && st.at.is_some_and(|a| {
                            (a[2] - sight.pos[2]).abs() < 2.0 && flat(a, sight.pos) < STAFF_NEAR
                        })
                });
                if !present {
                    return;
                }
                if sight.gym_set_live {
                    self.notice = Some((Notice::GymBusy, now + STAFF_NOTICE_MS));
                    return;
                }
                out.push(Intent::Meal(sight.me));
                out.push(Intent::CleanUp(sight.me));
                out.push(Intent::Sweat(sight.me, 0.0));
                out.push(Intent::RestoreStamina(sight.me));
                self.notice = Some((
                    Notice::Ready {
                        takings: report(sight.books),
                    },
                    now + READY_NOTICE_MS,
                ));
                return;
            }
            match service {
                Service::Tidy => self.notice = Some((Notice::Tidy, now + STAFF_NOTICE_MS)),
                Service::Meal | Service::Ready => {
                    out.push(Intent::Meal(sight.me));
                    // "Health restored" only when health was below the maximum (shophome.rs `act`).
                    let restored = sight.max_health > 0 && sight.health < sight.max_health as i32;
                    self.notice = Some((Notice::Meal { restored }, now + STAFF_NOTICE_MS));
                }
            }
        }
        // Ask one missing person a tick, inside the guard.
        let Some(post) = (0..POSTS.len())
            .find(|i| want >> *i & 1 == 1 && !self.members.iter().any(|m| m.post == *i))
        else {
            return;
        };
        if !sight.spawn_allowed {
            return;
        }
        let p = &POSTS[post];
        out.push(Intent::AskStaff {
            post,
            model: pandamart_vehicles::model_key(p.model),
            at: [p.at[0], p.at[1], p.at[2]],
            // The task's heading cell takes radians (run 735).
            heading: p.at[3].to_radians(),
        });
        self.members.push(Member {
            post,
            maker,
            since: now,
            entity: [0; 2],
            set_up: false,
            set_at: 0,
            checked: false,
            redo: false,
            failed: false,
            idle_checked: 0,
            at: None,
        });
    }
}
