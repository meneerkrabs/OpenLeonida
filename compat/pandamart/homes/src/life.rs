//! Things to do at home (shophome.rs): sleep in a bed, eat from a fridge, shower, work out.
//! In the mod's homes the game offers no prompt of its own at beds, fridges, showers,
//! wardrobes, TVs or gym pieces, so the mod offers these itself: a line at the spot, and on
//! Hold Y the effect through intents. The line shows within 1.6 m (flat) of the object, only
//! in the home the player came into through its door.
use crate::fixture::Fixtures;
use crate::way::{
    BAYSIDE, BEACH_HOUSE, BELVILLE, CUBA_UPSTAIRS, KEY_LENTO_HOUSE, MOTEL_ROOM, MOTEL_SUITE,
    MOTOR_LODGE, PENTHOUSE, SKY_LOFT, STAR_POINT, TRAILER, VICE_SEVEN_CONDO, WATSON,
};
use crate::*;
use pandamart_core::{Config, K};
use pandamart_wallet::Wallet;

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Spot {
    Bed,
    Fridge,
    Shower,
    Weights,
}

impl Spot {
    pub fn line(self) -> &'static str {
        match self {
            Self::Bed => "Hold Y   Sleep",
            Self::Fridge => "Hold Y   Eat",
            Self::Shower => "Hold Y   Shower",
            Self::Weights => "Hold Y   Work out",
        }
    }
}

/// (home key, kind, the object's place, the switchable fixture group of a fixture the mod
/// adds, "" for a home's own). From the listings of runs 164-167 and the condo's own table.
pub const SPOTS: &[(u32, Spot, Point, &str)] = &[
    // Vice Seven Condo (the First Pointe flat): the flat's own fridge and shower.
    (
        VICE_SEVEN_CONDO,
        Spot::Fridge,
        [1354.18, 1383.23, 11.31],
        "",
    ),
    (
        VICE_SEVEN_CONDO,
        Spot::Shower,
        [1354.40, 1376.79, 11.31],
        "",
    ),
    // Belville, original fridge and shower. Both beds are ordinary game objects.
    (BELVILLE, Spot::Fridge, [-1438.91, 2992.44, 14.24], ""),
    (BELVILLE, Spot::Shower, [-1453.04, 2992.71, 14.24], ""),
    // Fridges the mod adds (shoprooms.txt "Kit" rooms). The workout pieces are the game's
    // kettlebells, which carry the game's own "(Y) KETTLEBELL SWINGS": no line of ours there.
    (
        KEY_LENTO_HOUSE,
        Spot::Fridge,
        [-2347.95, -5567.70, 3.44],
        "fridge",
    ),
    (WATSON, Spot::Fridge, [-4575.35, -2927.20, 5.23], "fridge"),
    // (Bayside's fridge: the game's own answers his Y there, so no line of ours.)
    (MOTEL_ROOM, Spot::Fridge, [-5374.48, 3486.47, 65.80], ""),
    (MOTEL_ROOM, Spot::Shower, [-5370.36, 3483.00, 65.80], ""),
    (MOTOR_LODGE, Spot::Fridge, [-5361.86, 3463.69, 65.80], ""),
    (MOTOR_LODGE, Spot::Shower, [-5357.74, 3460.22, 65.80], ""),
    (
        SKY_LOFT,
        Spot::Fridge,
        [-1023.33, -1009.16, 35.51],
        "fridge",
    ),
    // Star Point House, ground-floor kitchen counter by the coffee maker.
    (STAR_POINT, Spot::Fridge, [-7452.89, 665.39, 2.67], ""),
    // Little Cuba's native double mattress is in the bed list.
    (CUBA_UPSTAIRS, Spot::Fridge, [-1143.35, 203.28, 5.41], ""),
    (CUBA_UPSTAIRS, Spot::Shower, [-1142.79, 211.59, 5.41], ""),
    (MOTEL_SUITE, Spot::Fridge, [-5369.23, 3476.99, 65.80], ""),
    (BEACH_HOUSE, Spot::Fridge, [-2317.08, -5528.87, 5.64], ""),
    // Watson Bay House: the bunk beds and the low bath upstairs.
    (WATSON, Spot::Shower, [-4584.93, -2935.22, 5.21], ""),
    // Leonida Keys Trailer: its fridge, and the built-in bed at its east end.
    (TRAILER, Spot::Fridge, [-2683.10, -6052.87, 3.07], ""),
    (TRAILER, Spot::Bed, [-2677.40, -6052.80, 3.16], ""),
    // Pegassi Penthouse: the gym's power rack and dumbbell rack, and its own under-counter fridge.
    (PENTHOUSE, Spot::Weights, [0.73, -965.49, 183.34], ""),
    (PENTHOUSE, Spot::Weights, [-6.38, -969.70, 183.34], ""),
    (PENTHOUSE, Spot::Fridge, [-16.23, -928.28, 183.37], ""),
    // Bayside Apartment: its bath.
    (BAYSIDE, Spot::Shower, [-477.07, 1234.99, 7.10], ""),
];

/// How far (flat) a spot's line reaches.
pub const SPOT_NEAR: f32 = 1.6;
/// The tick runs at most this often.
pub const STEP_MS: u64 = 120;
/// The wake chooser goes after 30 s idle or 3 m away.
pub const CHOOSE_MS: u64 = 30_000;
pub const CHOOSE_FAR: f32 = 3.0;
/// Not lying within this: the sleep at once, as before.
pub const LIE_MS: u64 = 6000;
/// 3.5 s after he is down the screen fades.
pub const DOWN_MS: u64 = 3500;
/// The fade is given back after this whatever happens.
pub const FADE_MAX_MS: u64 = 10_000;
/// The dark is waited for this long before the sleep anyway.
pub const DARK_MS: u64 = 2000;
/// Up again: kept where he stood within this.
pub const UP_MS: u64 = 3000;
/// A result line shows this long.
pub const NOTICE_MS: u64 = 4000;
pub const GOT_UP_MS: u64 = 2500;
/// No save seen this long after sleeping: the nudge is dropped.
pub const NUDGE_MS: u64 = 30_000;
/// The pool pass: once a second, four a second while a bed is near.
pub const SCAN_MS: u64 = 1000;
pub const BED_SCAN_MS: u64 = 250;
/// Beds are looked for within this of the player.
pub const BED_NEAR: f32 = 3.4;

/// The bed's lie-down (the owner, 2026-12-12; design\\ANIMATIONS.md B1/B2): the story bed's
/// own recline started on the mattress; 3.5 s after he is down the screen fades, the sleep is
/// the same as before, he gets up by the scenario's own exit. Not lying within 6 s: the sleep
/// at once. B before the fade: he gets up, no sleep.
pub const LIE_TYPE: u32 = 0xb83c_2322;
pub const LYING_TYPE: u32 = 0xa5ef_17d5;
/// The recline's heading from the lying one's: a quarter turn.
pub const RECLINE_TURN: f32 = std::f32::consts::FRAC_PI_2;
/// The recline's place from the mattress's middle toward the head.
pub const RECLINE_REACH: f32 = 1.15;
/// Bed models the recline does not fit (Watson Bay House's bunk bed).
pub const LYING_ONLY: [u64; 1] = [0x7cdb_9c7c_53dc_d64d];
/// The fade's request key (joaat of "larp_home_sleep") and its length.
pub const FADE_KEY: u32 = 0x98b2_4d3b;
pub const FADE_MS: u32 = 800;

/// The beds (shophome_beds.txt) and the game's own bed markers, by model key.
pub fn beds() -> &'static (Vec<u64>, [u64; 2]) {
    static BEDS: std::sync::OnceLock<(Vec<u64>, [u64; 2])> = std::sync::OnceLock::new();
    BEDS.get_or_init(|| {
        let beds = include_str!("../shophome_beds.txt")
            .lines()
            .map(str::trim)
            .filter(|l| !l.is_empty() && !l.starts_with('#'))
            .map(pandamart_vehicles::model_key)
            .collect();
        let marks = ["prop_am_code_ib_bed_01a", "prop_am_code_ib_bed_nb15b_01a"]
            .map(pandamart_vehicles::model_key);
        (beds, marks)
    })
}

/// A bed within reach: the story safehouses have their own sleep prompt, so a native marker
/// stays present while its action prompt flickers. Outside a home only an unmarked bed
/// counts; inside, every bed is his.
pub fn bed_offer(in_home: bool, marked: bool) -> Option<bool> {
    (in_home || !marked).then_some(in_home)
}

/// How far from a bed's place its line reaches: its longer side and 0.6 m, 2.4 m at least.
pub fn bed_reach(dims: Option<(Point, Point)>) -> f32 {
    dims.map_or(2.4, |(lo, hi)| {
        ((hi[0] - lo[0]).max(hi[1] - lo[1]) + 0.6).clamp(2.4, 3.4)
    })
}

/// "8:00 pm" from 20, 0.
pub fn clock_text(h: u32, m: u32) -> String {
    crate::clock_text(h, m)
}

/// The minutes from (h, m) to the hour `wake` (on the hour), the next day when it is not
/// later today; never 0.
pub fn minutes_to(h: u32, m: u32, wake: u32) -> u32 {
    let now = h * 60 + m;
    let to = wake * 60;
    let d = (to + 1440 - now) % 1440;
    if d == 0 { 1440 } else { d }
}

/// The wake time being chosen at a bed (shophome.rs `Choose`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Choose {
    pub at: Point,
    pub hour: u32,
    pub since: u64,
    /// Whether the bed was his when the chooser opened (the save is asked only then).
    pub owned: bool,
}

/// A lie-down under way (shophome.rs `Lie`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Lie {
    pub at: Point,
    /// Where he stood before (and his heading): after getting up, if he drops or ends up
    /// away from it within 3 s, he is put back there.
    pub stand: Place,
    pub owned: bool,
    pub since: u64,
    pub down: Option<u64>,
    /// 0 lying, 1 fading out, 2 up again.
    pub stage: u8,
    pub staged: u64,
}

/// The save after sleeping in a bed of his (shophome.rs `Nudge`): the title saves its story
/// container shortly after a money request of the mod's, so $1 is taken through the one money
/// route, and kept.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Nudge {
    /// 0: take $1; 1: waiting; 2: give $1 (only when the $1 could not be taken); 3: waiting;
    /// 4: watching the save.
    pub step: u8,
    pub since: u64,
    pub writes: u64,
}

/// A bed object with its axes: model, place, right, forward, box.
pub type BedAxes = (u64, Point, Point, Point, (Point, Point));

/// The host's readings for one tick.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub me: Entity,
    pub pos: Point,
    /// The home he came into through its door.
    pub home: Option<u32>,
    pub fixtures: &'a Fixtures,
    pub on_foot: bool,
    /// GET_PLAYER_WANTED_LEVEL > 0.
    pub wanted: bool,
    pub in_combat: bool,
    /// GET_PLAYER_INTERACTION_TARGET_ENTITY gave something: the game offers its own.
    pub interaction_target: bool,
    /// One of the game's own prompts shows (read at most four times a second).
    pub game_prompt: bool,
    /// Beds within 3.4 m: model, place, whether a native bed marker stands within 3 m.
    pub beds: &'a [(u64, Point, bool)],
    /// GET_MODEL_DIMENSIONS by model: the box about the origin (min corner, max corner).
    pub dims: &'a dyn Fn(u64) -> Option<(Point, Point)>,
    /// Bed objects within 0.5 m of the bed's place, with their axes: model, place, right,
    /// forward, box. Read at the lie-down only.
    pub bed_axes: &'a dyn Fn(Point) -> Vec<BedAxes>,
    /// The player uses a scenario (IS_PED_USING_ANY_SCENARIO) and B is held.
    pub using_scenario: bool,
    pub b_down: bool,
    /// The chooser's buttons this tick: Left, Right, A, B.
    pub chooser: [bool; 4],
    /// The clock, health and stamina.
    pub clock: (u32, u32),
    pub health: i32,
    pub max_health: u32,
    /// The player's heading in radians (restored when he gets up).
    pub heading: f32,
    pub stamina: f32,
    pub max_stamina: f32,
    pub faded_out: bool,
    /// The title's save writes so far (modsave::writes).
    pub writes: u64,
    /// The save's ready state and generation.
    pub ready: bool,
}

impl Default for Sight<'_> {
    fn default() -> Self {
        Self {
            me: [0; 2],
            pos: [0.0; 3],
            home: None,
            fixtures: &EMPTY,
            on_foot: true,
            wanted: false,
            in_combat: false,
            interaction_target: false,
            game_prompt: false,
            beds: &[],
            dims: &|_| None,
            bed_axes: &|_| Vec::new(),
            using_scenario: false,
            b_down: false,
            chooser: [false; 4],
            clock: (12, 0),
            health: 100,
            max_health: 100,
            heading: 0.0,
            stamina: 100.0,
            max_stamina: 100.0,
            faded_out: false,
            writes: 0,
            ready: true,
        }
    }
}

#[derive(Default)]
pub struct Life {
    pub notice: Option<(Notice, u64)>,
    choosing: Option<Choose>,
    /// The hour he wakes at, once chosen (taken by the sleep).
    pub wake: Option<u32>,
    lie: Option<Lie>,
    lie_cam: Option<([Point; 4], Point)>,
    /// The sleep's fade: 0 none, 1 asked, 2 out, 3 to give back.
    fade: u8,
    fade_since: u64,
    nudge: Option<Nudge>,
    next: u64,
    /// The last bed scan: when the next is due, what it found.
    scan: (u64, Option<(u64, Point, bool)>),
    known_reach: Vec<(u64, f32)>,
    /// The place of the thing whose line is offered now (for a prompt drawn at it).
    pub prompt_at: Option<Point>,
}

static EMPTY: Fixtures = Fixtures { flags: Vec::new() };

/// What the player holds this tick: the home line's Y.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct Pressed {
    pub home: bool,
}

impl Life {
    /// A load: a lie-down under way ends without a trace (the fade given back by the load
    /// itself); the wake chooser and the nudge go with it.
    pub fn reset(&mut self, out: &mut Vec<Intent>) {
        if self.lie.is_some() && self.fade != 0 {
            self.fade = 3;
        }
        self.lie = None;
        self.lie_cam = None;
        if self.choosing.is_some() {
            // The chooser is withdrawn (v7 `set_chooser(false)`).
            out.push(Intent::Chooser(false));
        }
        self.choosing = None;
        self.wake = None;
        self.nudge = None;
    }

    pub fn lie(&self) -> Option<Lie> {
        self.lie
    }

    /// The set camera wanted now: while he lies, until the sleep is done or B.
    pub fn bed_camera(&self) -> Option<([Point; 4], Point)> {
        match self.lie {
            Some(l) if l.stage < 2 && l.down.is_some() => self.lie_cam,
            _ => None,
        }
    }

    /// A save of the title asked as after sleeping (tests).
    pub fn ask_save(&mut self, writes: u64) {
        self.nudge = Some(Nudge {
            step: 0,
            since: 0,
            writes,
        });
    }

    /// On the hook, every 120 ms: the wake chooser, a lie-down, then the nearest spot's line.
    pub fn tick(
        &mut self,
        f: Frame,
        cfg: &Config<'_>,
        sight: &Sight,
        pressed: Pressed,
        wallet: &mut Wallet,
        out: &mut Vec<Intent>,
    ) {
        let now = f.ms;
        self.nudge(now, sight.writes, wallet);
        if now < self.next {
            return;
        }
        self.next = now + STEP_MS;
        self.fades(now, out);
        if self.choose_step(now, sight, cfg, out) {
            return;
        }
        if self.lie_step(now, sight, cfg, out) {
            out.push(Intent::Offer(Source::Home, None));
            return;
        }
        let spot = sight.home.and_then(|key| {
            SPOTS
                .iter()
                .filter(|s| s.0 == key && (s.3.is_empty() || sight.fixtures.has(key, s.3)))
                .filter_map(|s| {
                    // A stored upgrade has no eat prompt; the paid fridge's spot is its prop.
                    let at = if s.3 == "fridge" {
                        sight.fixtures.fridge_at(key)?
                    } else {
                        s.2
                    };
                    ((sight.pos[2] - at[2]).abs() < 2.2).then(|| (flat(sight.pos, at), s.1, at))
                })
                .filter(|s| s.0 < SPOT_NEAR)
                .min_by(|a, b| a.0.total_cmp(&b.0))
        });
        // A fridge, shower or workout line yields to the game's own prompt there.
        let spot = spot.filter(|_| !sight.game_prompt);
        let bed = self.bed_near(now, sight);
        let nearest = match (spot, bed) {
            (Some(a), Some(b)) => Some(if a.0 <= b.0 {
                (a.0, a.1, a.2, a.1 == Spot::Bed)
            } else {
                (b.0, Spot::Bed, b.1, b.2)
            }),
            (Some(a), None) => Some((a.0, a.1, a.2, a.1 == Spot::Bed)),
            (None, Some(b)) => Some((b.0, Spot::Bed, b.1, b.2)),
            (None, None) => None,
        };
        if let Some((notice, _)) = self.notice.filter(|n| now < n.1) {
            out.push(Intent::Offer(
                Source::Home,
                Some((0.0, Line::Notice(notice))),
            ));
            return;
        }
        let Some((d, kind, at, owned)) = nearest else {
            self.prompt_at = None;
            out.push(Intent::Offer(Source::Home, None));
            return;
        };
        self.prompt_at = Some(at);
        let line = match kind {
            Spot::Bed if owned => Line::Sleep { save: true },
            Spot::Bed => Line::Sleep { save: false },
            Spot::Fridge => Line::Eat,
            Spot::Shower => Line::Shower,
            Spot::Weights => Line::WorkOut,
        };
        out.push(Intent::Offer(Source::Home, Some((d, line))));
        if !pressed.home {
            return;
        }
        // The bed: the wake time first (choose_step), then the game's lie-down (else the sleep
        // at once).
        if kind == Spot::Bed {
            let h = (sight.clock.0 + int(cfg, K::SLEEP_HOURS)) % 24;
            self.choosing = Some(Choose {
                at: sight.pos,
                hour: h,
                since: now,
                owned,
            });
            out.push(Intent::Chooser(true));
            return;
        }
        self.act(now, sight, cfg, kind, out);
    }

    /// The wake time being chosen, a step: true while it holds the home's line. Left/Right an
    /// hour less or more, A the sleep (the lie-down, else at once), B back; gone after 30 s
    /// idle or 3 m away.
    fn choose_step(
        &mut self,
        now: u64,
        sight: &Sight,
        cfg: &Config<'_>,
        out: &mut Vec<Intent>,
    ) -> bool {
        let Some(c) = self.chooser() else {
            return false;
        };
        let [left, right, a, b] = sight.chooser;
        let far = flat(sight.pos, c.at) > CHOOSE_FAR;
        if b || far || now > c.since + CHOOSE_MS {
            self.choosing = None;
            out.push(Intent::Chooser(false));
            out.push(Intent::Offer(Source::Home, None));
            return true;
        }
        if left {
            self.choosing = Some(Choose {
                hour: (c.hour + 23) % 24,
                since: now,
                ..c
            });
        }
        if right {
            self.choosing = Some(Choose {
                hour: (c.hour + 1) % 24,
                since: now,
                ..c
            });
        }
        if a {
            let (wake, owned) = (c.hour, c.owned);
            self.choosing = None;
            out.push(Intent::Chooser(false));
            self.wake = Some(wake);
            let bed_at = self.prompt_at.unwrap_or(sight.pos);
            if !self.start_lie(now, sight, bed_at, owned, out) {
                self.act(now, sight, cfg, Spot::Bed, out);
                if owned {
                    self.start_nudge(now, sight.writes);
                }
            }
            return true;
        }
        let c = self.choosing.unwrap();
        out.push(Intent::Offer(
            Source::Home,
            Some((
                0.0,
                Line::Choose {
                    hour: sight.clock.0,
                    minute: sight.clock.1,
                    wake: c.hour,
                },
            )),
        ));
        true
    }

    /// The wake chooser under way.
    pub fn chooser(&self) -> Option<Choose> {
        self.choosing
    }

    /// The lie-down begins: the recline on the bed's mattress (its middle from the bed's place,
    /// axes and size; 0.55 m up), along the bed's longer side. False if no bed (the sleep at once).
    fn start_lie(
        &mut self,
        now: u64,
        sight: &Sight,
        bed_at: Point,
        owned: bool,
        out: &mut Vec<Intent>,
    ) -> bool {
        // Where bed objects overlap, the smallest footprint: the bed itself.
        let found = (sight.bed_axes)(bed_at);
        let Some((model, p, r, fw, (lo, hi))) = found.into_iter().min_by(|a, b| {
            let area = |d: &(u64, Point, Point, Point, (Point, Point))| {
                (d.4.1[0] - d.4.0[0]) * (d.4.1[1] - d.4.0[1])
            };
            area(a).total_cmp(&area(b))
        }) else {
            return false;
        };
        let (cx, cy) = ((lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0);
        let top = (lo[2] + 0.55).min(hi[2]);
        // Along the bed's forward axis (its length in every bed seen); the other only when
        // that side is clearly longer.
        let axis = if hi[0] - lo[0] > 1.25 * (hi[1] - lo[1]) {
            r
        } else {
            fw
        };
        let recline = !LYING_ONLY.contains(&model);
        let blen = if axis == fw {
            hi[1] - lo[1]
        } else {
            hi[0] - lo[0]
        };
        let recline_shift = (RECLINE_REACH - blen / 2.0).clamp(-0.3, 0.05);
        let shift = if recline { recline_shift } else { 0.4 };
        let at = [
            p[0] + r[0] * cx + fw[0] * cy + axis[0] * shift,
            p[1] + r[1] * cx + fw[1] * cy + axis[1] * shift,
            p[2] + top,
        ];
        // The scenario's heading points from his head to his feet; a bed's forward axis points
        // to its head.
        let heading = (-axis[0]).atan2(axis[1])
            + std::f32::consts::PI
            + if recline { RECLINE_TURN } else { 0.0 };
        // The set camera: beyond the foot on either side, then beside the bed on either side.
        let len = blen;
        let side = [axis[1], -axis[0]];
        let mid = [
            p[0] + r[0] * cx + fw[0] * cy,
            p[1] + r[1] * cx + fw[1] * cy,
            p[2] + top,
        ];
        let at_ = |back: f32, aside: f32| {
            [
                mid[0] - axis[0] * back + side[0] * aside,
                mid[1] - axis[1] * back + side[1] * aside,
                mid[2] + 1.6,
            ]
        };
        let tries = [
            at_(len / 2.0 + 1.8, 0.9),
            at_(len / 2.0 + 1.8, -0.9),
            at_(0.0, 2.6),
            at_(0.0, -2.6),
        ];
        let look = [mid[0] + axis[0] * 0.3, mid[1] + axis[1] * 0.3, mid[2] + 0.1];
        self.lie_cam = Some((tries, look));
        out.push(Intent::Lie {
            entity: sight.me,
            at,
            heading,
            recline,
            sit: false,
        });
        self.lie = Some(Lie {
            at,
            // His heading before lying down, put back when he gets up.
            stand: [sight.pos[0], sight.pos[1], sight.pos[2], sight.heading],
            owned,
            since: now,
            down: None,
            stage: 0,
            staged: now,
        });
        true
    }

    /// A lie-down under way, a step: true while it holds the home's line.
    fn lie_step(
        &mut self,
        now: u64,
        sight: &Sight,
        cfg: &Config<'_>,
        out: &mut Vec<Intent>,
    ) -> bool {
        let Some(mut l) = self.lie else {
            return false;
        };
        let me = sight.me;
        match l.stage {
            0 => {
                if sight.using_scenario && l.down.is_none() {
                    l.down = Some(now);
                }
                match l.down {
                    // Never down: the sleep at once, as before.
                    None if now >= l.since + LIE_MS => {
                        out.push(Intent::ClearTasks(me, true));
                        self.lie = None;
                        self.finish_sleep(now, sight, cfg, l.owned, out);
                        return true;
                    }
                    None => {}
                    // B: up by the scenario's own exit, no sleep.
                    Some(_) if sight.b_down => {
                        out.push(Intent::NormalExit(me));
                        out.push(Intent::ClearTasks(me, false));
                        l.stage = 2;
                        l.staged = now;
                        self.wake = None;
                        self.notice = Some((Notice::GotUp, now + GOT_UP_MS));
                    }
                    // Up again some other way, or gone: no sleep.
                    Some(_) if !sight.using_scenario || flat(sight.pos, l.at) > 4.0 => {
                        self.lie = None;
                        self.wake = None;
                        self.notice = Some((Notice::GotUp, now + GOT_UP_MS));
                        return true;
                    }
                    Some(t) if now >= t + DOWN_MS => {
                        self.fade = 1;
                        l.stage = 1;
                        l.staged = now;
                    }
                    Some(_) => {}
                }
                self.lie = Some(l);
                true
            }
            1 => {
                if sight.faded_out || now >= l.staged + DARK_MS {
                    // Up by the scenario's own exit.
                    out.push(Intent::NormalExit(me));
                    out.push(Intent::ClearTasks(me, false));
                    let owned = l.owned;
                    l.stage = 2;
                    l.staged = now;
                    self.lie = Some(l);
                    self.finish_sleep(now, sight, cfg, owned, out);
                    self.fade = 3;
                } else {
                    self.lie = Some(l);
                }
                true
            }
            _ => {
                // Up again: kept where he stood if he drops or strays.
                let st = l.stand;
                let dropped = sight.pos[2] < st[2].min(l.at[2]) - 0.8;
                let away =
                    flat(sight.pos, [st[0], st[1], st[2]]) > 4.0 && flat(sight.pos, l.at) > 4.0;
                if dropped || away {
                    out.push(Intent::Put(me, st));
                    self.lie = None;
                } else if now >= l.staged + UP_MS {
                    self.lie = None;
                } else {
                    self.lie = Some(l);
                }
                false
            }
        }
    }

    fn start_nudge(&mut self, now: u64, writes: u64) {
        self.nudge = Some(Nudge {
            step: 0,
            since: now,
            writes,
        });
    }

    /// The sleep itself: the clock, health, the line, the save asked (his home's bed).
    fn finish_sleep(
        &mut self,
        now: u64,
        sight: &Sight,
        cfg: &Config<'_>,
        owned: bool,
        out: &mut Vec<Intent>,
    ) {
        self.act(now, sight, cfg, Spot::Bed, out);
        if owned {
            self.start_nudge(now, sight.writes);
        }
    }

    /// On the maker thread, every tick: the sleep's fade asked or given back.
    pub fn fades(&mut self, now: u64, out: &mut Vec<Intent>) {
        match self.fade {
            1 => {
                out.push(Intent::FadeOut);
                self.fade_since = now;
                self.fade = 2;
            }
            2 if now >= self.fade_since + FADE_MAX_MS => {
                self.fade = 3;
            }
            3 => {
                out.push(Intent::FadeRevoke);
                self.fade = 0;
            }
            _ => {}
        }
    }

    /// A bed within reach of the player on foot, when he may sleep (not wanted, not in a
    /// fight, the game offering nothing of its own there): its flat distance and place. One
    /// pool pass a second; four a second while a bed is near.
    fn bed_near(&mut self, now: u64, sight: &Sight) -> Option<(f32, Point, bool)> {
        if now >= self.scan.0 {
            let in_home = sight.home.is_some();
            let found = if !sight.on_foot {
                None
            } else {
                sight
                    .beds
                    .iter()
                    .min_by(|a, b| flat(sight.pos, a.1).total_cmp(&flat(sight.pos, b.1)))
                    .and_then(|b| bed_offer(in_home, b.2).map(|owned| (b.0, b.1, owned)))
            };
            self.scan = (
                now + if found.is_some() {
                    BED_SCAN_MS
                } else {
                    SCAN_MS
                },
                found,
            );
        }
        let (model, at, owned) = self.scan.1?;
        let d = flat(at, sight.pos);
        // In reach anywhere beside the bed, whatever he faces: a bed's place is one end of it,
        // so the reach is its length and 0.6 m (2.4 m at least).
        let reach = match self.known_reach.iter().find(|x| x.0 == model) {
            Some(&(_, r)) => r,
            None => {
                let r = bed_reach((sight.dims)(model));
                self.known_reach.push((model, r));
                r
            }
        };
        if d > reach || (at[2] - sight.pos[2]).abs() > 2.0 || sight.wanted || sight.in_combat {
            return None;
        }
        if sight.interaction_target || sight.game_prompt {
            return None;
        }
        Some((d, at, owned))
    }

    /// Does the kind's thing for the player (shophome.rs `act`); answers the line to show.
    fn act(
        &mut self,
        now: u64,
        sight: &Sight,
        cfg: &Config<'_>,
        kind: Spot,
        out: &mut Vec<Intent>,
    ) -> Notice {
        let me = sight.me;
        let h0 = sight.health;
        let notice = match kind {
            Spot::Bed => match self.wake.take() {
                Some(wake) => {
                    let (h, m) = sight.clock;
                    let d = minutes_to(h, m, wake);
                    out.push(Intent::AddClock(d / 60, d % 60));
                    out.push(Intent::Heal(me));
                    Notice::Slept {
                        wake: Some(wake),
                        hours: 0,
                    }
                }
                None => {
                    // No hour chosen: shopconfig's sleep_hours.
                    let h = int(cfg, K::SLEEP_HOURS);
                    out.push(Intent::AddClock(h, 0));
                    out.push(Intent::Heal(me));
                    Notice::Slept {
                        wake: None,
                        hours: h,
                    }
                }
            },
            Spot::Fridge => {
                let (h, m) = clock(int(cfg, K::MEAL_MINUTES));
                out.push(Intent::AddClock(h, m));
                out.push(Intent::Heal(me));
                // "Health restored" only when health was below the maximum.
                Notice::Ate {
                    restored: sight.max_health > 0 && h0 < sight.max_health as i32,
                }
            }
            Spot::Shower => {
                out.push(Intent::CleanUp(me));
                let (h, m) = clock(int(cfg, K::SHOWER_MINUTES));
                out.push(Intent::AddClock(h, m));
                Notice::Showered
            }
            Spot::Weights => {
                let minutes = int(cfg, K::WORKOUT_MINUTES);
                let (h, m) = clock(minutes);
                out.push(Intent::AddClock(h, m));
                out.push(Intent::RestoreStamina(me));
                out.push(Intent::Sweat(me, 100.0));
                // The stamina rank's gain, once an in-game day (slice 6b's fitness core).
                out.push(Intent::Train);
                Notice::WorkedOut { minutes }
            }
        };
        self.notice = Some((notice, now + NOTICE_MS));
        notice
    }

    /// The save after sleeping in a bed of his: $1 out through the one money route and kept;
    /// when nothing could be taken, $1 in alone; then the title's writes are watched.
    fn nudge(&mut self, now: u64, writes: u64, wallet: &mut Wallet) {
        let Some(n) = self.nudge else {
            return;
        };
        if now > n.since + NUDGE_MS {
            self.nudge = None;
            return;
        }
        match n.step {
            0 => {
                // A refused charge (no money that pays): the income alone. A paid charge: no
                // $1 back (with BuckMe full the $1 back brought up the game's limit box after
                // every sleep).
                let next = if wallet.withdraw(1).is_ok() { 4 } else { 2 };
                self.nudge = Some(Nudge { step: next, ..n });
            }
            2 => {
                let _ = wallet.deposit(1);
                self.nudge = Some(Nudge { step: 4, ..n });
            }
            _ => {
                if writes > n.writes {
                    self.notice = Some((Notice::GameSaved, now + 3000));
                    self.nudge = None;
                }
            }
        }
    }
}

/// A setting's whole number (shopconfig::int).
pub fn int(cfg: &Config<'_>, k: K) -> u32 {
    cfg.get(k).round().clamp(0.0, u32::MAX as f64) as u32
}

/// Minutes as (hours, minutes) for ADD_TO_CLOCK_TIME (shopconfig::clock).
pub fn clock(minutes: u32) -> (u32, u32) {
    (minutes / 60, minutes % 60)
}
