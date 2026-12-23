//! The layout editor (shopfurniture.rs `Editor`, `Session`, `update`, `confirm`). A preview
//! borrows the real prop; only confirmation writes a save record.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.

use crate::departments::{DEPARTMENTS, department};
use crate::layout::{Layout, Placement};
use crate::probe::{Clearance, Sample, clear_world, measured_floor};
use crate::props::{Made, Part, Pool, Props, State};
use crate::scene::*;
use crate::{Entity, Intent, Point, plan};
use pandamart_core::{Config, TABLE};
use pandamart_homes::flat;
use pandamart_homes::room::{Extra, Room, gym_piece, table};
use pandamart_vehicles::model_key;
use pandamart_wallet::Wallet;

/// Pad readings collected since the last tick (settings/furniture.rs `Input`). Buttons are
/// edges; `movement` (right, forward), `turn` and `lift` are held values.
#[derive(Default, Debug, Clone, Copy, PartialEq)]
pub struct Input {
    pub movement: [f32; 2],
    pub turn: f32,
    pub lift: f32,
    pub accept: bool,
    pub back: bool,
    pub store: bool,
    pub catalog: bool,
    pub select: i32,
    pub department: i32,
    pub grid: bool,
    pub reset: bool,
}

/// A selection made in the Pandakea phone app, stamped with what it was listed from.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ProductRequest {
    pub kind: u16,
    pub extra: bool,
    pub generation: u64,
    pub revision: u64,
}

/// "Edit furniture" for a home, or a product to preview there.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Request {
    pub home: u32,
    pub product: Option<ProductRequest>,
}

/// What of the Panda Key exists and is owned (slice 9 decides; all false until then).
#[derive(Clone, Copy, Debug, Default)]
pub struct Island {
    pub mansion_owned: bool,
    pub gym_owned: bool,
    /// The mansion's / gym lawn's pieces are wanted in the world now.
    pub mansion_loaded: bool,
    pub gym_loaded: bool,
}

/// The host's readings for one tick.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub player: Point,
    /// GET_GAMEPLAY_CAM_ROT's z as read (radians; degrees beyond 6.30 are converted).
    pub camera: f32,
    /// The save is loaded, and which one it is.
    pub ready: bool,
    pub generation: u64,
    /// `Entry::inside_home()` and `Rooms::room()` of the homes core.
    pub inside: Option<u32>,
    pub room: Option<usize>,
    /// `Entry::owned(home)`.
    pub owned: &'a dyn Fn(u32) -> bool,
    /// `Rooms::extra_list()`: the upgrade props a home should have.
    pub extras: &'a [Extra],
    pub island: Island,
    /// The gym's pieces are available this session.
    pub gym_ready: bool,
    /// A workout is under way.
    pub gym_busy: bool,
    /// Both model hide natives are resolved.
    pub can_hide: bool,
    /// A finished LOS probe's hit point.
    pub ray: &'a dyn Fn(Point, Point) -> Option<Point>,
    /// A finished probe that hit nothing but the player. False when unsure.
    pub clear: &'a dyn Fn(Point, Point) -> bool,
    /// GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD from 10 m.
    pub ground: &'a dyn Fn(f32, f32) -> Option<f32>,
    pub pool: Pool<'a>,
}

impl Default for Sight<'_> {
    fn default() -> Self {
        Self {
            player: [0.; 3],
            camera: 0.,
            ready: false,
            generation: 0,
            inside: None,
            room: None,
            owned: &|_| false,
            extras: &[],
            island: Island::default(),
            gym_ready: false,
            gym_busy: false,
            can_hide: false,
            ray: &|_, _| None,
            clear: &|_, _| false,
            ground: &|_, _| None,
            pool: Pool {
                exists: &|_, _| false,
                made: &[],
                faulted: &[],
                refused: &[],
                table: None,
            },
        }
    }
}

/// A line for the editor's panel or the phone. Data: the core formats nothing in a tick.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Notice {
    Bought(u32),
    Placed,
    Reset,
    Unpaid(pandamart_wallet::Error),
    Line(&'static str),
}

impl Notice {
    /// The v7 line. Allocates: for the host's renderer.
    pub fn text(self) -> String {
        match self {
            Self::Bought(n) => format!(
                "Bought for {}. Save your game to keep it.",
                pandamart_homes::money(n.into())
            ),
            Self::Placed => "Placed. Save your game to keep the change.".into(),
            Self::Reset => "Reset. Save your game to keep the change.".into(),
            Self::Unpaid(e) => e.to_string(),
            Self::Line(s) => s.into(),
        }
    }
}

#[derive(Clone, Default)]
struct Probes {
    floor: Sample<Point, Option<f32>>,
    clearance: Clearance,
}

#[derive(Clone)]
struct Draft {
    probes: Probes,
    g: Group,
    pose: Placement,
    cursor: Point,
    angle: f32,
    // Paid pieces remember the chosen lift above the actual floor.
    lift: Option<f32>,
    started: u64,
    snap: bool,
    error: Option<&'static str>,
    ready: bool,
}

struct Session {
    home: u32,
    generation: u64,
    last: u64,
    selected: u32,
    catalog: bool,
    kind: u16,
    moving: Option<Draft>,
    reset: Option<bool>,
    message: Option<(Notice, u64)>,
}

/// The panel to draw (shopfurniture.rs `panel`), prompts being the host's.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum View {
    /// "Reset this home?" (`all`) or "Reset this item?".
    Reset { all: bool },
    Moving {
        id: u32,
        name: &'static str,
        number: Option<u32>,
        /// Shown only before the piece is bought.
        price: Option<u32>,
        snap: bool,
        heading: f32,
        at: Point,
        ready: bool,
        error: Option<&'static str>,
        on_floor: bool,
    },
    Catalog {
        kind: u16,
        department: usize,
        used: usize,
        capacity: usize,
        needed: usize,
        bought: usize,
        stored: usize,
        action: CatalogAction,
    },
    /// "No movable pieces in this room."
    Empty,
    Item {
        id: u32,
        name: &'static str,
        number: Option<u32>,
        index: usize,
        count: usize,
        original: bool,
        gym: bool,
        stored: bool,
        used: usize,
        capacity: usize,
    },
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CatalogAction {
    /// A: preview (the first copy).
    Preview,
    /// A: retrieve a stored copy free; X: preview a new one.
    RetrieveFree,
    /// A: move the nearest owned copy; X: preview a new one.
    MoveOwned,
}

#[derive(Default)]
pub struct Furniture {
    layout: Layout,
    scene: Scene,
    session: Option<Session>,
    props: Props,
    wanted: Vec<Part>,
    // The save generation each original is hidden under.
    hidden: [Option<u64>; ORIGINALS.len()],
    destination: Option<u32>,
    stamp: (Option<u32>, u64, u64, u64),
    player: Point,
    // A refused request gave the pad back while a session stayed open: v7 takes it again
    // on the next tick (`input::set_active(true)`).
    retake: bool,
    // A preview failed this tick: v7 zeroes LIGHT_UNTIL before its highlight runs.
    dark: bool,
}

impl Furniture {
    pub fn layout(&self) -> &Layout {
        &self.layout
    }
    pub fn layout_mut(&mut self) -> &mut Layout {
        &mut self.layout
    }
    pub fn scene(&self) -> &Scene {
        &self.scene
    }
    pub fn props(&self) -> &[Made] {
        self.props.list()
    }
    pub fn active(&self) -> bool {
        self.session.is_some()
    }
    pub fn save_lines(&self) -> Vec<String> {
        self.layout.lines()
    }
    /// A save was read: the editor closes and the pieces follow at the next tick.
    pub fn restore(&mut self, lines: &[String], out: &mut Vec<Intent>) {
        self.close(out);
        self.layout.restore(lines);
    }

    /// `(destination, save generation, revision, rebuilds)` of Pandakea's listing: rebuild it
    /// when any changes, and stamp a [`ProductRequest`] with the generation and revision.
    pub fn stamp(&self) -> (Option<u32>, u64, u64, u64) {
        self.stamp
    }
    /// `(free slots, rows)` for Pandakea. Allocates.
    pub fn listing(&self, cfg: &Config<'_>) -> (usize, Vec<Product>) {
        self.scene.listing(cfg, self.destination)
    }

    pub fn notice(&self, now: u64) -> Option<Notice> {
        self.session
            .as_ref()?
            .message
            .filter(|m| now < m.1)
            .map(|m| m.0)
    }

    pub fn view(&self, cfg: &Config<'_>) -> Option<View> {
        let s = self.session.as_ref()?;
        let scene = &self.scene;
        if let Some(all) = s.reset {
            return Some(View::Reset { all });
        }
        if let Some(d) = &s.moving {
            let g = &d.g;
            return Some(View::Moving {
                id: g.id,
                name: g.name,
                number: g.number(),
                price: (g.bought() && scene.find(g.id).is_none())
                    .then(|| plan::price(cfg, g.kind.unwrap_or_default())),
                snap: d.snap,
                heading: d.pose.heading,
                at: d.pose.at,
                ready: d.ready,
                error: d.error,
                on_floor: g.on_floor(),
            });
        }
        if s.catalog {
            let item = &plan::CATALOG[s.kind as usize];
            let site = if s.home == KEY { MANSION } else { s.home };
            return Some(View::Catalog {
                kind: s.kind,
                department: department(s.kind),
                used: scene.occupied(site, None),
                capacity: capacity(site),
                needed: item.slots(),
                bought: scene.copies(s.kind).count(),
                stored: scene
                    .copies(s.kind)
                    .filter(|&i| scene.placements[i].stored)
                    .count(),
                action: match scene.reuse(s.kind, self.player) {
                    Some(i) if scene.placements[i].stored => CatalogAction::RetrieveFree,
                    Some(_) => CatalogAction::MoveOwned,
                    None => CatalogAction::Preview,
                },
            });
        }
        let Some(i) = scene.find(s.selected) else {
            return Some(View::Empty);
        };
        let g = &scene.groups[i];
        Some(View::Item {
            id: g.id,
            name: g.name,
            number: g.number(),
            index: scene.indices(self.player).take_while(|&v| v < i).count() + 1,
            count: scene.indices(self.player).count(),
            original: g.original(),
            gym: g.is_gym(),
            stored: scene.placements[i].stored,
            used: scene.occupied(g.site, None),
            capacity: capacity(g.site),
        })
    }

    pub fn close(&mut self, out: &mut Vec<Intent>) {
        self.retake = false;
        if self.session.take().is_some() {
            out.push(Intent::Capture(false));
            out.push(Intent::LightOff);
        }
    }

    // A request means the phone's handoff holds the pad, session or not: give it back. v7
    // leaves an open Session standing (`set_active(false)` and return); the next tick takes
    // the pad again.
    fn refuse(&mut self, out: &mut Vec<Intent>) {
        self.retake = self.session.is_some();
        out.push(Intent::Capture(false));
    }

    /// Whether an entity is one of the editor's props (the host keeps these out of the
    /// homes core's `Sight::objects`, or a room's hide line would strip them).
    pub fn is_our_prop(&self, e: Entity) -> bool {
        self.props
            .list()
            .iter()
            .any(|p| p.state == State::Made && p.entity == e)
    }

    /// One script tick: v7 runs it every 16 ms while editing, else with the room scan.
    #[allow(clippy::too_many_arguments)]
    pub fn tick(
        &mut self,
        now: u64,
        sight: &Sight,
        input: Input,
        request: Option<Request>,
        cfg: &Config<'_>,
        wallet: &mut Wallet,
        out: &mut Vec<Intent>,
    ) {
        self.player = sight.player;
        self.props.poll(now, &sight.pool, out);
        self.sync_scene(sight);
        self.destination = self.destination_of(sight);
        let scene = &self.scene;
        self.stamp = (
            self.destination,
            sight.generation,
            scene.revision,
            scene.builds,
        );
        self.update(now, sight, input, request, cfg, wallet, out);
        if self.scene.revision != self.layout.revision() {
            self.scene.restore(&self.layout);
        }
        self.hide(sight, out);
        if std::mem::take(&mut self.dark) {
            // v7 returns before `highlight` and zeroes LIGHT_UNTIL on the tick a preview fails.
            out.push(Intent::LightOff);
        } else {
            self.light(out);
        }
        self.render(now, sight, out);
    }

    /// Rebuilds the groups when the home in view or its pieces changed.
    fn sync_scene(&mut self, sight: &Sight) {
        let villa = sight.island.mansion_loaded;
        let room = sight.room.filter(|&i| {
            table()
                .rooms
                .get(i)
                .is_some_and(|r| r.home.is_some_and(regular))
        });
        let home = if villa || sight.island.gym_loaded {
            KEY
        } else {
            room.and_then(|i| table().rooms[i].home).unwrap_or(0)
        };
        let originals = sight.can_hide && ORIGINALS.iter().any(|o| o.home == home);
        // The island's extras name their site; a home's upgrades are its channel 1.
        let source = || {
            sight.extras.iter().filter_map(move |e| {
                let take = home != 0
                    && (e.channel != 1 || sight.gym_ready || !gym_piece(e.prop.model))
                    && if e.home == GYM_SITE {
                        home == KEY && sight.island.gym_loaded
                    } else {
                        e.home == home && e.channel == 1 && movable_extra(e.prop.model)
                    };
                take.then_some((e.home, e.prop))
            })
        };
        let scene = &mut self.scene;
        if scene.home != home
            || scene.villa != villa
            || scene.room != room
            || scene.originals != originals
            || !scene.raw.iter().copied().eq(source())
        {
            scene.originals = originals;
            scene.home = home;
            scene.villa = villa;
            scene.room = room;
            scene.raw.clear();
            scene.raw.extend(source());
            scene.rebuild(&self.layout);
        } else if scene.revision != self.layout.revision() {
            scene.restore(&self.layout);
        }
    }

    fn destination_of(&self, sight: &Sight) -> Option<u32> {
        let scene = &self.scene;
        let at = if scene.home == KEY {
            scene.villa && plan::contains(sight.player) && sight.island.mansion_owned
        } else {
            scene.here(
                sight.player,
                sight.inside,
                (sight.owned)(scene.home),
                &sight.island,
            )
        };
        (scene.home != 0 && sight.ready && at && !sight.gym_busy).then_some(scene.home)
    }

    fn here(&self, sight: &Sight) -> bool {
        self.scene.here(
            sight.player,
            sight.inside,
            (sight.owned)(self.scene.home),
            &sight.island,
        )
    }

    #[allow(clippy::too_many_arguments)]
    fn update(
        &mut self,
        now: u64,
        sight: &Sight,
        key: Input,
        request: Option<Request>,
        cfg: &Config<'_>,
        wallet: &mut Wallet,
        out: &mut Vec<Intent>,
    ) {
        let player = sight.player;
        if let Some(Request { home, product }) = request {
            if let Some(item) = product
                && !(home != 0
                    && self.destination == Some(home)
                    && item.generation == sight.generation
                    && item.revision == self.scene.revision
                    && (item.kind as usize) < plan::CATALOG.len())
            {
                // Reopen Pandakea inside the home to choose this item.
                self.refuse(out);
                return;
            }
            if !sight.ready || self.scene.home != home || !self.here(sight) || sight.gym_busy {
                // Enter the home and finish any workout before editing.
                self.refuse(out);
                return;
            }
            if self.session.is_none() {
                out.push(Intent::Capture(true));
            }
            self.session = Some(Session {
                home,
                generation: sight.generation,
                last: now,
                selected: self
                    .scene
                    .nearest(player)
                    .map_or(0, |i| self.scene.groups[i].id),
                catalog: product.is_some(),
                kind: product.map_or(11, |item| item.kind),
                moving: None,
                reset: None,
                message: None,
            });
        }
        let Some(s) = self.session.as_ref() else {
            return;
        };
        if !sight.ready
            || s.generation != sight.generation
            || now.saturating_sub(s.last) > 1500
            || self.scene.home != s.home
            || self
                .scene
                .find(s.selected)
                .is_some_and(|i| !self.scene.local(i, player))
            || !self.here(sight)
            || sight.gym_busy
        {
            self.close(out);
            return;
        }
        if std::mem::take(&mut self.retake) {
            out.push(Intent::Capture(true));
        }
        let Some(mut s) = self.session.take() else {
            return;
        };
        let dt = (now.saturating_sub(s.last) as f32 * 0.001).min(0.10);
        s.last = now;
        let yaw = if !sight.camera.is_finite() {
            0.
        } else if sight.camera.abs() > 6.30 {
            sight.camera.to_radians()
        } else {
            sight.camera
        };
        let room = self.scene.room.and_then(|i| table().rooms.get(i));
        let mut open = true;
        if let Some(Request {
            product: Some(item),
            ..
        }) = request
        {
            // The launch input is consumed: only a new press on the loaded preview confirms.
            s.preview_product(&self.scene, item.extra, player, yaw, room, now);
        } else if let Some(mut d) = s.moving.take() {
            if key.back {
                s.message = None;
            } else if self.scene.find(d.g.id).is_none() && !d.g.bought() {
                s.say("This item is no longer loaded.", now);
            } else {
                match preview_state(&d.g, self.props.list(), sight, key.accept) {
                    Ok(false) if now.saturating_sub(d.started) > 12_000 => {
                        s.say("Furniture took too long to load. Try again.", now);
                        self.dark = true;
                    }
                    Err(why) => {
                        s.say(why, now);
                        self.dark = true;
                    }
                    Ok(ready) => {
                        d.ready = ready;
                        self.steer(&mut d, &key, now, dt, yaw, sight, room);
                        let done = key.accept
                            && d.ready
                            && d.error.is_none()
                            && self.confirm(&mut s, &d, sight, cfg, wallet, now);
                        if !done {
                            s.moving = Some(d);
                        }
                    }
                }
            }
        } else {
            open = s.browse(&self.scene, &mut self.layout, &key, player, yaw, room, now);
        }
        if open {
            self.session = Some(s);
        } else {
            // The B exit: v7's close() stops the highlight with it.
            out.push(Intent::Capture(false));
            out.push(Intent::LightOff);
        }
    }

    #[allow(clippy::too_many_arguments)]
    fn steer(
        &self,
        d: &mut Draft,
        key: &Input,
        now: u64,
        dt: f32,
        yaw: f32,
        sight: &Sight,
        room: Option<&Room>,
    ) {
        let player = sight.player;
        if !d.ready {
            d.probes = Probes::default();
        }
        if key.grid {
            // Leaving the grid keeps the visible placement.
            if d.snap {
                d.cursor = d.pose.at;
                d.angle = d.pose.heading;
            }
            d.snap = !d.snap;
        }
        (d.cursor, d.pose.at) = xform(d.cursor, key.movement, yaw, dt, d.snap);
        (d.angle, d.pose.heading) = turn(d.angle, key, dt, d.snap);
        let g = &d.g;
        let mut floor = if g.site == MANSION {
            plan::ORIGIN[2]
        } else if g.bought() {
            player[2] - 1.0
        } else {
            g.base.at[2]
        };
        let mut missing_floor = false;
        if g.site == GYM_SITE {
            d.pose.at[2] = (sight.ground)(d.pose.at[0], d.pose.at[1]).map_or(floor, |z| z + 0.1);
        } else if g.on_floor() {
            d.pose.at[2] = floor;
        } else {
            if g.bought() && g.site != MANSION {
                // The preview's collision has to be off before sampling.
                if d.ready {
                    let at = d.pose.at;
                    let cached = [at[0], at[1], (floor * 100.).round()];
                    let guess = floor;
                    match d.probes.floor.get(now, cached, key.accept, 32, || {
                        measured_floor(sight.ray, at, guess)
                    }) {
                        Some(z) => floor = z,
                        None => missing_floor = true,
                    }
                } else {
                    missing_floor = true;
                }
            }
            if !missing_floor {
                let lift = lift_above(d.lift, d.cursor[2], floor, key, dt);
                d.lift = Some(lift);
                d.cursor[2] = floor + lift;
                d.pose.at[2] = d.cursor[2];
            }
        }
        let (origin, range) = if g.site == MANSION {
            (plan::ORIGIN, 16.)
        } else if g.site == GYM_SITE {
            (GYM_CENTER, 8.)
        } else {
            (player, 8.)
        };
        for i in 0..2 {
            d.pose.at[i] = d.pose.at[i].clamp(origin[i] - range, origin[i] + range);
            d.cursor[i] = d.cursor[i].clamp(origin[i] - range, origin[i] + range);
        }
        let mut error = check(&self.scene, g, d.pose, player, room).err();
        if error.is_none() && d.ready && missing_floor {
            error = Some("Find a level floor.");
        }
        if error.is_none() && d.ready && g.site != MANSION {
            let pose = d.pose;
            let floor_z = if g.site == GYM_SITE {
                pose.at[2]
            } else {
                floor
            };
            error =
                d.probes
                    .clearance
                    .sample(now, (pose.at, pose.heading, floor_z), key.accept, |i| {
                        clear_world(sight.ray, sight.clear, g, pose, floor_z, i).err()
                    });
        }
        d.error = error;
    }

    /// Buy (if not owned yet) and write the place. True when the preview is done with.
    fn confirm(
        &mut self,
        s: &mut Session,
        d: &Draft,
        sight: &Sight,
        cfg: &Config<'_>,
        wallet: &mut Wallet,
        now: u64,
    ) -> bool {
        let g = &d.g;
        if !sight.ready || s.generation != sight.generation {
            return false;
        }
        let mut paid = None;
        if g.bought() && !self.layout.owned(s.home, g.id) {
            let kind = g.kind.unwrap_or_default();
            if !self.layout.can_grant(s.home, g.id) || !self.layout.has_placement_slot(s.home, g.id)
            {
                s.say("Storage is full.", now);
                return false;
            }
            let price = plan::price(cfg, kind);
            if price > 0 {
                let name = TABLE[plan::CATALOG[kind as usize].key as usize].key;
                if let Err(e) = wallet.charge(cfg, name) {
                    s.message = Some((Notice::Unpaid(e), now + 1950));
                    return false;
                }
                paid = Some(price);
            }
            if !self.layout.grant(s.home, g.id) {
                return false;
            }
        }
        if !self.layout.set(s.home, g.id, Some(d.pose)) {
            if paid.is_none() {
                s.say("Unable to save the placement.", now);
                return false;
            }
            // Paid for and no place for it: it goes to storage.
            self.layout.set(s.home, g.id, None);
        }
        s.catalog = false;
        s.selected = g.id;
        s.message = Some(match paid {
            Some(n) => (Notice::Bought(n), now + 2200),
            None => (Notice::Placed, now + 1950),
        });
        true
    }

    // The engine keeps a hide until its exact inverse is called. Another save can own the
    // same house, so the generation is part of the state.
    fn hide(&mut self, sight: &Sight, out: &mut Vec<Intent>) {
        let scene = &self.scene;
        let active =
            (scene.originals && sight.ready && self.here(sight)).then_some(sight.generation);
        for (last, item) in self.hidden.iter_mut().zip(&ORIGINALS) {
            let next = active.filter(|_| {
                scene.home == item.home
                    && scene
                        .find(item.id)
                        .is_some_and(|i| scene.placements[i].stored)
            });
            if *last != next {
                let (at, radius, model) = (item.at, item.radius, model_key(item.model));
                if last.is_some() {
                    out.push(Intent::UnhideModel { at, radius, model });
                }
                if next.is_some() {
                    out.push(Intent::HideModel { at, radius, model });
                }
                *last = next;
            }
        }
    }

    fn light(&self, out: &mut Vec<Intent>) {
        let Some(s) = self.session.as_ref().filter(|s| s.reset != Some(true)) else {
            return;
        };
        let (g, pose, color) = if let Some(d) = &s.moving {
            let color = if d.error.is_some() {
                [255, 35, 24]
            } else if !d.ready {
                [255, 184, 35]
            } else {
                [34, 255, 90]
            };
            (&d.g, d.pose, color)
        } else {
            if s.catalog {
                return;
            }
            let Some(i) = self.scene.find(s.selected) else {
                return;
            };
            (
                &self.scene.groups[i],
                self.scene.placements[i],
                [30, 198, 255],
            )
        };
        if pose.stored {
            return;
        }
        let mut at = pose.at;
        if let Some(k) = g.kind {
            let corners = plan::footprint(g.shape(pose));
            for i in 0..2 {
                at[i] = plan::ORIGIN[i] + (corners[0][i] + corners[2][i]) * 0.5;
            }
            at[2] += plan::height(k).min(1.5) + 0.28;
        } else {
            at[2] += 0.63;
        }
        out.push(Intent::Light { at, color });
    }

    /// The props of what stands, the previewed piece at its previewed pose instead.
    fn render(&mut self, now: u64, sight: &Sight, out: &mut Vec<Intent>) {
        let draft = self.session.as_ref().and_then(|u| u.moving.as_ref());
        self.wanted.clear();
        let wanted = &mut self.wanted;
        let mut add = |g: &Group, p: Placement, preview: bool| {
            if p.stored {
                return;
            }
            for i in 0..g.parts.len() {
                wanted.push(Part {
                    site: g.site,
                    key: (g.id, i as u8),
                    prop: g.part(i, p),
                    preview,
                });
            }
        };
        for (g, p) in self.scene.groups.iter().zip(&self.scene.placements) {
            if !draft.is_some_and(|d| d.g.id == g.id) {
                add(g, *p, false);
            }
        }
        if let Some(d) = draft {
            add(&d.g, d.pose, true);
        }
        let restarted = draft.filter(|d| d.started == now).map(|d| d.g.id);
        self.props
            .sync(now, &sight.pool, &mut self.wanted, restarted, out);
    }
}

// A finished load is not enough: never charge for a group if a part vanished or is solid.
fn preview_state(
    g: &Group,
    props: &[Made],
    sight: &Sight,
    accept: bool,
) -> Result<bool, &'static str> {
    let mut ready = true;
    for (i, piece) in g.parts.iter().enumerate() {
        let Some(p) = props.iter().find(|p| {
            !p.dropped
                && p.site == g.site
                && p.key == (g.id, i as u8)
                && p.prop.model == piece.model
        }) else {
            ready = false;
            continue;
        };
        if p.state == State::Failed {
            return Err("Furniture failed to load. Try again.");
        }
        if p.state != State::Made || !p.preview {
            ready = false;
        } else if accept && !(sight.pool.exists)(p.entity, p.prop.model) {
            return Err("Furniture disappeared. Try again.");
        }
    }
    Ok(ready)
}

pub fn xform(
    mut cursor: Point,
    movement: [f32; 2],
    yaw: f32,
    dt: f32,
    snap: bool,
) -> (Point, Point) {
    let r = movement[0].hypot(movement[1]);
    if r.is_finite() && r > 0.0 {
        let [dx, dy, _] = rotate([movement[0], movement[1], 0.], yaw);
        let v = 3.1 * r.min(1.).powi(2) * dt / r;
        cursor[0] += dx * v;
        cursor[1] += dy * v;
    }
    let mut at = cursor;
    if snap {
        for x in &mut at[..2] {
            *x = (*x * 4.).round() * 0.25;
        }
    }
    (cursor, at)
}

/// `(continuous, visible)` heading: a D-pad tap goes to the next exact 15 degree mark.
pub fn turn(angle: f32, key: &Input, dt: f32, snap: bool) -> (f32, f32) {
    let angle = if key.select < 0 {
        ((angle / 15.).floor() - key.select as f32) * 15.
    } else if key.select > 0 {
        ((angle / 15.).ceil() - key.select as f32) * 15.
    } else {
        angle - key.turn * dt * 95.
    }
    .rem_euclid(360.);
    let visible = if snap {
        ((angle / 15.).round() * 15.).rem_euclid(360.)
    } else {
        angle
    };
    (angle, visible)
}

pub fn lift_above(previous: Option<f32>, z: f32, floor: f32, key: &Input, dt: f32) -> f32 {
    if key.store {
        0.
    } else {
        (previous.unwrap_or(z - floor) + key.lift * dt * 0.65).clamp(0., 1.20)
    }
}

// v7 sweeps 3.14 rad last, not pi.
#[allow(clippy::approx_constant)]
fn pick_spot(scene: &Scene, g: &Group, pos: Point, yaw: f32, room: Option<&Room>) -> Placement {
    let mut p = Placement {
        at: pos,
        heading: 0.,
        stored: false,
    };
    p.at[2] = if scene.home == KEY {
        plan::ORIGIN[2]
    } else {
        pos[2] - 1.0
    };
    for r in [2.25, 3.25, 4.25, 5.25, 6.25] {
        for ang in [
            0., 0.45, -0.45, 0.9, -0.9, 1.35, -1.35, 1.8, -1.8, 2.25, -2.25, 2.7, -2.7, 3.14,
        ] {
            let d = rotate([0., r, 0.], yaw + ang);
            p.at[0] = pos[0] + d[0];
            p.at[1] = pos[1] + d[1];
            if check(scene, g, p, pos, room).is_ok() {
                return p;
            }
        }
    }
    p.at[0] = pos[0];
    p.at[1] = pos[1] + 2.;
    p
}

fn offset_index(i: usize, d: i32, len: usize) -> usize {
    (i as i32 + d).rem_euclid(len as i32) as usize
}

impl Session {
    fn say(&mut self, text: &'static str, now: u64) {
        self.message = Some((Notice::Line(text), now + 1950));
    }

    #[allow(clippy::too_many_arguments)]
    fn start_move(
        &mut self,
        scene: &Scene,
        g: Group,
        pos: Point,
        yaw: f32,
        r: Option<&Room>,
        now: u64,
    ) {
        if !scene.has_space(&g) {
            self.say("Store a piece to make room first.", now);
            return;
        }
        let mut pose = scene.find(g.id).map_or(STORED, |i| scene.placements[i]);
        let from_storage = pose.stored;
        if pose.stored {
            pose = if g.bought() {
                pick_spot(scene, &g, pos, yaw, r)
            } else {
                g.base
            };
        }
        if scene.home != KEY && (flat(pose.at, pos) > 7.0 || (pose.at[2] - pos[2]).abs() > 2.0) {
            self.say("Stand closer to this piece before moving it.", now);
            return;
        }
        self.message = None;
        self.moving = Some(Draft {
            probes: Probes::default(),
            g,
            pose,
            cursor: pose.at,
            angle: pose.heading,
            lift: from_storage.then_some(0.),
            started: now,
            snap: false,
            error: None,
            ready: false,
        });
    }

    fn preview_product(
        &mut self,
        scene: &Scene,
        extra: bool,
        pos: Point,
        yaw: f32,
        r: Option<&Room>,
        now: u64,
    ) {
        if let Some(g) = scene.product(self.kind, extra, pos) {
            self.start_move(scene, g, pos, yaw, r, now);
        } else {
            self.say("No room for another copy.", now);
        }
    }

    /// No preview running. False closes the editor.
    #[allow(clippy::too_many_arguments)]
    fn browse(
        &mut self,
        scene: &Scene,
        layout: &mut Layout,
        key: &Input,
        pos: Point,
        yaw: f32,
        r: Option<&Room>,
        now: u64,
    ) -> bool {
        if let Some(all) = self.reset {
            if key.back {
                self.reset = None;
            } else if key.select != 0 {
                self.reset = Some(!all);
            } else if key.accept {
                self.reset = None;
                let safe = scene
                    .groups
                    .iter()
                    .filter(|g| all || g.id == self.selected)
                    .all(|g| g.bought() || g.base_clear_of_player(pos));
                if !safe {
                    self.say("Stand clear of the original furniture first.", now);
                    return true;
                }
                if all {
                    layout.reset(self.home);
                } else if let Some(i) = scene.find(self.selected) {
                    let g = &scene.groups[i];
                    if !g.bought()
                        && (!scene.has_space(g)
                            || (scene.home == KEY && check(scene, g, g.base, pos, r).is_err())
                            || scene.groups.iter().zip(&scene.placements).any(|(b, p)| {
                                b.id != g.id
                                    && !p.stored
                                    && *p != b.base
                                    && !clearance(g, g.base, b, *p)
                            }))
                    {
                        self.say("Make space at the original spot first.", now);
                        return true;
                    }
                    layout.set(self.home, self.selected, None);
                }
                self.message = Some((Notice::Reset, now + 1950));
            }
            return true;
        }
        if key.back {
            if self.catalog {
                self.catalog = false;
                self.message = None;
                return true;
            }
            return false;
        }
        if key.catalog {
            if self.home == KEY && (!scene.villa || !plan::contains(pos)) {
                self.say("Open the catalog inside your mansion.", now);
                return true;
            }
            self.message = None;
            self.catalog = !self.catalog;
        } else if self.catalog {
            if key.department != 0 {
                self.message = None;
                let section =
                    offset_index(department(self.kind), key.department, DEPARTMENTS.len());
                self.kind = DEPARTMENTS[section].0;
            } else if key.select != 0 {
                self.message = None;
                self.kind =
                    offset_index(self.kind as usize, key.select, plan::CATALOG.len()) as u16;
            } else if key.accept || (key.store && scene.copies(self.kind).next().is_some()) {
                self.preview_product(scene, !key.accept, pos, yaw, r, now);
            }
        } else if let Some(i) = scene
            .find(self.selected)
            .filter(|&i| scene.local(i, pos))
            .or_else(|| scene.nearest(pos))
        {
            let g = &scene.groups[i];
            self.selected = g.id;
            if key.select != 0 {
                self.message = None;
                let count = scene.indices(pos).count();
                if let Some(n) = scene.indices(pos).position(|v| v == i)
                    && let Some(index) = scene.indices(pos).nth(offset_index(n, key.select, count))
                {
                    self.selected = scene.groups[index].id;
                }
            } else if key.reset {
                self.reset = Some(false);
                self.message = None;
            } else if g.original() {
                let hidden = scene.placements[i].stored;
                if key.store && !hidden {
                    if layout.set(self.home, g.id, Some(STORED)) {
                        self.say("Hidden. Press A to restore it.", now);
                    } else {
                        self.say("Cannot save another change at this home.", now);
                    }
                } else if key.accept && hidden {
                    if !g.base_clear_of_player(pos) {
                        self.say("Stand clear of the original furniture first.", now);
                    } else if scene
                        .groups
                        .iter()
                        .zip(&scene.placements)
                        .any(|(b, p)| b.id != g.id && !p.stored && !clearance(g, g.base, b, *p))
                    {
                        self.say("Clear the original spot first.", now);
                    } else if layout.set(self.home, g.id, None) {
                        self.say("Restored to its original spot.", now);
                    }
                }
            } else if key.store {
                if scene.placements[i].stored {
                    self.say("Press A to take this out of storage.", now);
                } else if layout.set(self.home, g.id, Some(STORED)) {
                    let text = if g.home_bed() {
                        "Bed stored. Press A to put it back before sleeping."
                    } else {
                        "In storage. Press A to put it back."
                    };
                    self.say(text, now);
                } else {
                    self.say("Storage is full. The item is still in place.", now);
                }
            } else if key.accept {
                self.start_move(scene, g.clone(), pos, yaw, r, now);
            }
        }
        true
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn precise_turns_and_floor_return_work_without_stick_drift() {
        let left = Input {
            select: -1,
            ..Input::default()
        };
        let right = Input {
            select: 1,
            ..Input::default()
        };
        assert_eq!(turn(0., &left, 0.016, false), (15., 15.));
        assert_eq!(turn(0., &right, 0.032, false), (345., 345.));
        assert_eq!(turn(359., &left, 0.1, true).1, 0.);
        assert_eq!(turn(31., &right, 0., false).1, 30.);
        let held = Input {
            turn: -1.,
            ..Input::default()
        };
        let mut angle = 0.;
        for _ in 0..9 {
            angle = turn(angle, &held, 0.01, true).0;
        }
        assert_eq!(turn(angle, &Input::default(), 0., true).1, 15.);
        let drop = Input {
            store: true,
            lift: 1.,
            ..Input::default()
        };
        assert_eq!(lift_above(Some(1.0), 5., 4., &drop, 0.05), 0.);
        assert_eq!(
            lift_above(Some(0.), 35.53, 35.51, &Input::default(), 0.),
            0.
        );
        assert_eq!(lift_above(None, 13.81, 13.84, &Input::default(), 0.), 0.);
        assert_eq!(lift_above(Some(0.5), 4., 3.1, &Input::default(), 0.), 0.5);
    }

    #[test]
    fn editor_snap_retains_subgrid_movement_and_camera_axes() {
        let mut cursor = [0.; 3];
        let mut at = cursor;
        for _ in 0..5 {
            (cursor, at) = xform(cursor, [0., 1.], std::f32::consts::FRAC_PI_2, 0.016, true);
        }
        assert_eq!(at, [-0.25, 0., 0.]);
        assert_ne!(at, cursor);
        assert_eq!(xform(cursor, [0.; 2], 0., 0.016, false).1, cursor);
    }

    #[test]
    fn a_preview_in_the_full_mansion_needs_a_stored_piece_first() {
        let mut scene = Scene {
            home: KEY,
            villa: true,
            ..Scene::default()
        };
        for (i, &p) in plan::DEFAULTS.iter().enumerate() {
            let g = Group::from_plan(MANSION, VILLA + i as u32, p, plan::ORIGIN);
            scene.placements.push(g.base);
            scene.groups.push(g);
        }
        let plant = Group::copy(KEY, 11, 0);
        assert!(!scene.has_space(&plant));
        scene.placements[10] = STORED;
        assert!(scene.has_space(&plant));
        let player = add(plan::ORIGIN, [-4., -4., 1.02]);
        let p = pick_spot(&scene, &plant, player, 0., None);
        assert!(check(&scene, &plant, p, player, None).is_ok());
    }
}
