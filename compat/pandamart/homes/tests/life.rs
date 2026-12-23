//! Bed, fridge, shower and work-out (shophome.rs): the lines, the wake chooser, the lie-down
//! with its fade, the refusals and the save asked after sleeping.
mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_homes::fixture::Fixtures;
use pandamart_homes::life::*;
use pandamart_homes::way::*;
use pandamart_homes::{Intent, Line, Notice, Point, Source};
use pandamart_wallet::Wallet;

type BedAxes = (u64, Point, Point, Point, (Point, Point));

/// A home, its bed and clock, and the host's effect of each intent.
struct Room {
    life: Life,
    fixtures: Fixtures,
    wallet: Wallet,
    cfg: Config<'static>,
    now: u64,
    pos: Point,
    home: Option<u32>,
    beds: Vec<(u64, Point, bool)>,
    axes: Vec<BedAxes>,
    using: bool,
    b_down: bool,
    wanted: bool,
    game_prompt: bool,
    faded: bool,
    writes: u64,
    clock: (u32, u32),
    health: i32,
    all: Vec<Intent>,
    heading: f32,
}

const ME: [u64; 2] = [1, 1];
const BED: Point = [-2677.40, -6052.80, 3.16];
const BED_MODEL: u64 = 42;

impl Room {
    fn trailer() -> Self {
        let catalog = Box::leak(Box::new(Catalog::bundled()));
        Self {
            life: Life::default(),
            fixtures: Fixtures::default(),
            wallet: funded(100),
            cfg: Config::new(catalog),
            now: 0,
            pos: BED,
            home: Some(TRAILER),
            beds: Vec::new(),
            axes: Vec::new(),
            using: false,
            b_down: false,
            wanted: false,
            game_prompt: false,
            faded: false,
            writes: 0,
            clock: (22, 30),
            health: 40,
            all: Vec::new(),
            heading: 0.0,
        }
    }

    fn step_with(&mut self, pressed: bool, chooser: [bool; 4]) -> Vec<Intent> {
        self.now += STEP_MS;
        let dims = |_: u64| Some(([-0.5, -1.0, 0.0], [0.5, 1.0, 0.8]));
        let axes = self.axes.clone();
        let bed_axes = move |_: Point| axes.clone();
        let sight = Sight {
            me: ME,
            pos: self.pos,
            home: self.home,
            fixtures: &self.fixtures,
            on_foot: true,
            wanted: self.wanted,
            in_combat: false,
            interaction_target: false,
            game_prompt: self.game_prompt,
            beds: &self.beds,
            dims: &dims,
            bed_axes: &bed_axes,
            using_scenario: self.using,
            b_down: self.b_down,
            chooser,
            clock: self.clock,
            health: self.health,
            max_health: 200,
            heading: self.heading,
            stamina: 50.0,
            max_stamina: 100.0,
            faded_out: self.faded,
            writes: self.writes,
            ready: true,
        };
        let mut out = Vec::new();
        self.life.tick(
            at(self.now),
            &self.cfg,
            &sight,
            Pressed { home: pressed },
            &mut self.wallet,
            &mut out,
        );
        for i in &out {
            match *i {
                Intent::AddClock(h, m) => {
                    let t = (self.clock.0 * 60 + self.clock.1 + h * 60 + m) % 1440;
                    self.clock = (t / 60, t % 60);
                }
                Intent::Heal(_) => self.health = 200,
                Intent::FadeOut => self.faded = true,
                Intent::FadeRevoke => self.faded = false,
                _ => {}
            }
        }
        self.all.extend_from_slice(&out);
        out
    }
    fn step(&mut self) -> Vec<Intent> {
        self.step_with(false, [false; 4])
    }
    fn press(&mut self) -> Vec<Intent> {
        self.step_with(true, [false; 4])
    }
    fn line(&mut self) -> Option<Line> {
        let out = self.step();
        last_offer(&out, Source::Home).flatten().map(|l| l.1)
    }
    fn wait(&mut self, ms: u64) {
        for _ in 0..ms.div_ceil(STEP_MS) {
            self.step();
        }
    }
}

#[test]
fn the_nearest_spot_offers_its_line_only_in_the_home_entered() {
    let mut r = Room::trailer();
    assert_eq!(r.line(), Some(Line::Sleep { save: true }));
    r.pos = [-2683.10, -6052.87, 3.07];
    assert_eq!(r.line(), Some(Line::Eat));
    // 1.6 m flat and 2.2 m in height.
    r.pos = [-2683.10 + 1.7, -6052.87, 3.07];
    assert_eq!(r.line(), None);
    r.pos = [-2683.10, -6052.87, 5.4];
    assert_eq!(r.line(), None);
    r.pos = [-2683.10, -6052.87, 3.07];
    r.home = None;
    assert_eq!(r.line(), None, "not through a door: no lines");
    r.home = Some(TRAILER);
    r.game_prompt = true;
    assert_eq!(r.line(), None, "the game's own prompt wins");
    // A paid fridge has its line only while bought, at its prop.
    let mut k = Room::trailer();
    k.home = Some(KEY_LENTO_HOUSE);
    k.pos = [-2347.95, -5567.70, 3.44];
    assert_eq!(k.line(), Some(Line::Eat));
    k.fixtures.set(KEY_LENTO_HOUSE, "fridge", false);
    assert_eq!(k.line(), None);
}

#[test]
fn eating_passes_time_heals_and_says_so() {
    let mut r = Room::trailer();
    r.pos = [-2683.10, -6052.87, 3.07];
    r.step();
    r.press();
    assert_eq!(r.health, 200);
    assert_eq!(r.clock, (22, 45), "15 minutes");
    assert_eq!(r.line(), Some(Line::Notice(Notice::Ate { restored: true })));
    r.wait(NOTICE_MS);
    r.press();
    assert_eq!(
        r.line(),
        Some(Line::Notice(Notice::Ate { restored: false })),
        "already full"
    );
}

#[test]
fn a_shower_cleans_and_weights_train() {
    let mut r = Room::trailer();
    r.home = Some(BAYSIDE);
    r.pos = [-477.07, 1234.99, 7.10];
    r.step();
    r.press();
    assert!(has(&r.all, Intent::CleanUp(ME)));
    assert_eq!(r.line(), Some(Line::Notice(Notice::Showered)));
    let mut w = Room::trailer();
    w.home = Some(PENTHOUSE);
    w.pos = [0.73, -965.49, 183.34];
    w.step();
    w.press();
    for i in [
        Intent::RestoreStamina(ME),
        Intent::Sweat(ME, 100.0),
        Intent::Train,
    ] {
        assert!(has(&w.all, i), "{i:?}");
    }
    assert!(matches!(w.line(), Some(Line::Notice(Notice::WorkedOut { minutes })) if minutes > 0));
}

#[test]
fn the_wake_chooser_steps_hours_goes_back_and_sleeps() {
    let mut r = Room::trailer();
    r.step();
    r.press();
    assert!(has(&r.all, Intent::Chooser(true)));
    let Some(Line::Choose { wake, .. }) = r.line() else {
        panic!("chooser")
    };
    r.step_with(false, [false, true, false, false]);
    assert!(matches!(r.line(), Some(Line::Choose { wake: w, .. }) if w == (wake + 1) % 24));
    r.step_with(false, [true, false, false, false]);
    assert!(matches!(r.line(), Some(Line::Choose { wake: w, .. }) if w == wake));
    // B: back, nothing happens.
    r.step_with(false, [false, false, false, true]);
    assert_eq!(r.line(), Some(Line::Sleep { save: true }));
    assert_eq!((r.clock, r.health), ((22, 30), 40));
    // Gone after 30 s idle, and 3 m away.
    r.press();
    r.wait(CHOOSE_MS + STEP_MS);
    assert_eq!(r.line(), Some(Line::Sleep { save: true }));
    r.press();
    r.pos = [BED[0] + 3.5, BED[1], BED[2]];
    r.step();
    assert!(r.line().is_none());
    // A with no bed object: the sleep at once to the chosen hour, then the save is asked.
    r.pos = BED;
    r.step();
    r.press();
    let Some(Line::Choose { wake, .. }) = r.line() else {
        panic!("chooser")
    };
    r.step_with(false, [false, false, true, false]);
    assert_eq!(r.clock, (wake, 0));
    assert_eq!(r.health, 200);
    r.step();
    assert_eq!(
        r.wallet.funds().cash + r.wallet.funds().buckme,
        99,
        "$1 out, and kept"
    );
    r.writes += 1;
    r.step();
    assert_eq!(r.life.notice.map(|n| n.0), Some(Notice::GameSaved));
}

fn with_bed() -> Room {
    let mut r = Room::trailer();
    r.axes = vec![(
        BED_MODEL,
        BED,
        [1.0, 0.0, 0.0],
        [0.0, 1.0, 0.0],
        ([-0.5, -1.0, 0.0], [0.5, 1.0, 0.8]),
    )];
    r.step();
    r.press();
    r.step_with(false, [false, false, true, false]);
    r
}

#[test]
fn a_lie_down_fades_sleeps_and_gets_up() {
    let mut r = with_bed();
    assert!(
        r.all
            .iter()
            .any(|i| matches!(i, Intent::Lie { recline: true, .. }))
    );
    assert_eq!(r.clock, (22, 30), "not yet asleep");
    assert!(r.life.bed_camera().is_none(), "not down yet");
    r.using = true;
    r.step();
    assert!(r.life.bed_camera().is_some());
    r.wait(DOWN_MS + 3 * STEP_MS);
    assert!(has(&r.all, Intent::FadeOut));
    r.wait(3 * STEP_MS);
    assert!(has(&r.all, Intent::NormalExit(ME)));
    assert!(has(&r.all, Intent::FadeRevoke), "the screen is given back");
    assert!(!r.faded);
    assert_eq!(r.health, 200);
    assert!(r.clock != (22, 30));
}

#[test]
fn b_before_the_fade_gets_him_up_without_sleep_and_never_lying_sleeps_at_once() {
    let mut r = with_bed();
    r.using = true;
    r.step();
    r.b_down = true;
    r.step();
    assert!(has(&r.all, Intent::NormalExit(ME)));
    assert!(!has(&r.all, Intent::FadeOut));
    assert_eq!((r.clock, r.health), ((22, 30), 40));
    assert_eq!(r.life.notice.map(|n| n.0), Some(Notice::GotUp));
    let mut n = with_bed();
    n.wait(LIE_MS + 2 * STEP_MS);
    assert!(has(&n.all, Intent::ClearTasks(ME, true)));
    assert_eq!(n.health, 200);
}

#[test]
fn a_load_during_the_fade_gives_the_screen_back() {
    let mut r = with_bed();
    r.using = true;
    r.step();
    for _ in 0..60 {
        if r.faded {
            break;
        }
        r.step();
    }
    assert!(r.faded && r.health == 40, "dark, not yet asleep");
    let mut reset = Vec::new();
    r.life.reset(&mut reset);
    assert!(reset.is_empty(), "no chooser was up");
    r.using = false;
    r.step();
    assert!(!r.faded);
    assert!(r.life.lie().is_none());
    assert_eq!(r.health, 40);
}

#[test]
fn a_strangers_bed_needs_to_be_unmarked_and_no_trouble() {
    let mut r = Room::trailer();
    r.home = None;
    r.beds = vec![(BED_MODEL, BED, false)];
    r.wait(SCAN_MS);
    assert_eq!(r.line(), Some(Line::Sleep { save: false }));
    r.wanted = true;
    assert_eq!(r.line(), None);
    r.wanted = false;
    r.beds = vec![(BED_MODEL, BED, true)];
    r.wait(SCAN_MS + STEP_MS);
    assert_eq!(r.line(), None, "a safehouse bed has its own prompt");
    assert_eq!(bed_offer(true, true), Some(true));
    assert_eq!(bed_offer(false, true), None);
}

#[test]
fn the_helpers_keep_v7s_numbers() {
    assert_eq!(bed_reach(None), 2.4);
    assert_eq!(bed_reach(Some(([-1.0, -1.5, 0.0], [1.0, 1.5, 0.5]))), 3.4);
    assert_eq!(minutes_to(22, 30, 8), 570);
    assert_eq!(minutes_to(8, 0, 8), 1440);
    assert_eq!(clock_text(20, 0), "8:00 pm");
    assert_eq!(clock(135), (2, 15));
    assert!(beds().0.len() > 1);
}

#[test]
fn he_gets_up_facing_where_he_stood_and_a_load_withdraws_the_chooser() {
    let mut r = Room::trailer();
    r.heading = 2.5;
    let r = with_bed_in(r);
    let lie = r.life.lie().expect("lying");
    assert_eq!(lie.stand[3], 2.5);
    let mut c = Room::trailer();
    c.step();
    c.press();
    assert!(c.life.chooser().is_some());
    let mut reset = Vec::new();
    c.life.reset(&mut reset);
    assert_eq!(reset, vec![Intent::Chooser(false)]);
    assert!(c.life.chooser().is_none());
}

/// The lie-down begun (the bed object found, the chooser answered), on `r`.
fn with_bed_in(mut r: Room) -> Room {
    r.axes = vec![(
        BED_MODEL,
        BED,
        [1.0, 0.0, 0.0],
        [0.0, 1.0, 0.0],
        ([-0.5, -1.0, 0.0], [0.5, 1.0, 0.8]),
    )];
    r.step();
    r.press();
    r.step_with(false, [false, false, true, false]);
    r
}
