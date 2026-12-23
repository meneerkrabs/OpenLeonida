//! The movable pieces of the home in view and the rules for where they may stand
//! (shopfurniture.rs `Group`, `Scene`, `check`).
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.

use crate::departments::{DEPARTMENTS, department};
use crate::layout::{Layout, Placement};
use crate::{Island, Point, plan};
use pandamart_homes::room::{GYM_PIECES, Room, table};
use pandamart_homes::way::{WAYS, is_home, way_of};
use pandamart_homes::{Prop, dist, flat};
use pandamart_vehicles::model_key;
use std::sync::OnceLock;

/// The Panda Key: one layout home for its mansion and its gym (shopisland.rs).
pub const KEY: u32 = 0x504d_4901;
pub const MANSION: u32 = 0x504d_4903;
pub const GYM_SITE: u32 = 0x504d_4908;
pub const BELVILLE: u32 = pandamart_homes::way::BELVILLE;

// Legacy saves use 0x01CCKK (copy CC, product KK). Every old ID is preserved. Purchases from
// product 255 on use 0x02KKKKCC, so a second sofa can never become product 256 on reload.
const PURCHASE: u32 = 0x1_0000;
const EXTENDED: u32 = 0x0200_0000;
pub const COPIES: u32 = 256;
pub const HOUSE_SLOTS: usize = 48;
pub(crate) const VILLA: u32 = 0x200;
/// A gym station's id is this plus its index in [`GYM_PIECES`].
pub const GYM: u32 = 0x300;
const GYM_NAMES: [&str; 4] = [
    "35 lb kettlebell",
    "53 lb kettlebell",
    "Treadmill",
    "Weight bench",
];
pub const GYM_CENTER: Point = [-7653.2, -5608.85, 3.2];
pub(crate) const STORED: Placement = Placement {
    at: [0.; 3],
    heading: 0.,
    stored: true,
};

pub fn purchase_id(kind: u16, copy: u32) -> u32 {
    debug_assert!(copy < COPIES);
    if kind < 255 {
        PURCHASE | (copy << 8) | u32::from(kind)
    } else {
        EXTENDED | (u32::from(kind) << 8) | copy
    }
}

/// `(kind, copy)` of a purchase id.
pub fn purchase_parts(id: u32) -> Option<(u16, u32)> {
    if id >> 16 == PURCHASE >> 16 && id & 0xff != 0xff {
        Some(((id & 0xff) as u16, (id >> 8) & 0xff))
    } else if id & 0xff00_0000 == EXTENDED {
        let kind = (id >> 8) as u16;
        (kind >= 255).then_some((kind, id & 0xff))
    } else {
        None
    }
}

fn known_purchase(id: u32) -> Option<(u16, u32)> {
    purchase_parts(id).filter(|&(kind, _)| (kind as usize) < plan::CATALOG.len())
}

pub(crate) fn add(a: Point, b: Point) -> Point {
    std::array::from_fn(|i| a[i] + b[i])
}
fn sub(a: Point, b: Point) -> Point {
    std::array::from_fn(|i| a[i] - b[i])
}
pub(crate) fn rotate([x, y, z]: Point, angle: f32) -> Point {
    let (s, c) = angle.sin_cos();
    [c * x - s * y, s * x + c * y, z]
}
/// A home the mod makes (its doors and room); garages keep their fixtures.
pub(crate) fn regular(home: u32) -> bool {
    way_of(home).is_some_and(|i| is_home(&WAYS[i]))
}
fn portable(model: u64) -> Option<u16> {
    // Independent pieces only. Supported objects and interactive fixtures belong to the
    // room or upgrade that supplied them.
    plan::kind_of(model).filter(|&k| matches!(k, 0..=5 | 8 | 10 | 11 | 16..=18))
}

// Decorative variants without a Pandakea listing: a comparable footprint for clearance.
fn variant(model: u64) -> Option<(u16, &'static str)> {
    static MODELS: OnceLock<[(u64, u16, &str); 7]> = OnceLock::new();
    MODELS
        .get_or_init(|| {
            [
                ("mint_rug_01a", 16, "Area rug"),
                ("mint_rug_10a", 16, "Area rug"),
                ("veg_pot_flwr_arrng_med_01", 11, "Flowers"),
                ("veg_pot_floral_lrg_02", 10, "Large flowers"),
                ("veg_pot_bougainvillea_sml_01", 11, "Bougainvillea"),
                ("veg_tree_palm_date_sml_03", 10, "Palm"),
                ("prop_am_gym_vending_machine_01a", 14, "Snack machine"),
            ]
            .map(|(m, k, n)| (model_key(m), k, n))
        })
        .iter()
        .find(|m| m.0 == model)
        .map(|&(_, k, name)| (k, name))
}

fn upgrade_kind(model: u64) -> Option<u16> {
    portable(model)
        .or_else(|| plan::kind_of(model).filter(|&k| matches!(k, 9 | 13 | 14 | 68)))
        .or_else(|| variant(model).map(|v| v.0))
}

// A side table registered by the pet pack is a macaw perch: only room-table side tables are
// taken, never loose copies from the upgrade channel.
fn base_root(model: u64) -> Option<u16> {
    portable(model)
        .or_else(|| plan::kind_of(model).filter(|&k| matches!(k, 6 | 13 | 15 | 20 | 100)))
        .or_else(|| variant(model).map(|v| v.0))
}

fn tabletop(model: u64) -> Option<u16> {
    static ITEMS: OnceLock<[(u64, u16); 8]> = OnceLock::new();
    ITEMS
        .get_or_init(|| {
            [
                ("prop_am_orn_bowl_01a", 3),
                ("prop_am_books_01a", 3),
                ("prop_am_book_art_stack_01a", 3),
                ("prop_am_light_table_01a", 6),
                ("prop_am_light_table_02a", 15),
                ("prop_am_light_globe_lamp_01b", 15),
                ("prop_am_radio_alarm_01b", 15),
                ("mint_frame_photo_04h", 15),
            ]
            .map(|(m, k)| (model_key(m), k))
        })
        .iter()
        .find(|i| i.0 == model)
        .map(|i| i.1)
}

// Each accessory stays with exactly one support, even beside identical units.
fn support(r: &Room, model: u64, at: Point) -> Option<usize> {
    let kind = tabletop(model)?;
    r.props
        .iter()
        .enumerate()
        .filter_map(|(i, p)| {
            let d = flat(at, p.at);
            (d < 0.55
                && (0.20..=0.90).contains(&(at[2] - p.at[2]))
                && base_root(p.model).is_some_and(|k| {
                    k == kind || (k == 15 && model == model_key("prop_am_book_art_stack_01a"))
                }))
            .then_some((i, d))
        })
        .min_by(|a, b| a.1.total_cmp(&b.1))
        .map(|(i, _)| i)
}

/// The catalog kind of a room's own prop that the editor owns, so the room's maker must
/// not make it too.
pub fn base_kind(r: &Room, model: u64, at: Point) -> Option<u16> {
    if !r.home.is_some_and(regular) {
        return None;
    }
    base_root(model).or_else(|| base_root(r.props[support(r, model, at)?].model))
}

fn is_bar(model: u64) -> bool {
    model == model_key("prop_am_barbell_benchpress_castiron_01a")
}

/// For [`pandamart_homes::room::Rooms::set_claim`]: the props the editor makes, so the
/// homes' maker must not.
pub fn claims(room: &Room, channel: Option<u8>, prop: &Prop) -> bool {
    if !room.home.is_some_and(regular) {
        return false;
    }
    match channel {
        None => base_kind(room, prop.model, prop.at).is_some(),
        Some(1) => movable_extra(prop.model),
        Some(_) => false,
    }
}

/// Whether the editor owns a channel-1 extra of a home (shopfurniture.rs `is_movable`).
pub fn movable_extra(model: u64) -> bool {
    pandamart_homes::room::gym_piece(model)
        || is_bar(model)
        || upgrade_kind(model).is_some()
        || model == model_key("prop_am_tv_04a")
}

/// One selectable piece and the props it is made of.
#[derive(Clone, Debug)]
pub struct Group {
    pub site: u32,
    pub id: u32,
    /// The catalog kind; `None` for a gym station.
    pub kind: Option<u16>,
    pub name: &'static str,
    /// Where it stands by default.
    pub base: Placement,
    pub parts: Vec<Prop>,
}

impl Group {
    /// Fixed map decor, hidden and shown but never spawned.
    pub fn original(&self) -> bool {
        ORIGINALS
            .iter()
            .any(|o| o.id == self.id && o.home == self.site)
    }
    pub fn is_gym(&self) -> bool {
        self.kind.is_none()
    }
    pub fn home_bed(&self) -> bool {
        !self.bought() && self.site != MANSION && self.kind == Some(13)
    }
    /// Pieces with a player interaction stay at floor level.
    pub fn on_floor(&self) -> bool {
        self.is_gym() || self.home_bed() || (!self.bought() && matches!(self.kind, Some(14 | 68)))
    }
    pub fn bought(&self) -> bool {
        self.id >= PURCHASE
    }
    fn new(site: u32, id: u32, kind: Option<u16>, parts: Vec<Prop>) -> Self {
        let first = parts[0];
        let name = match kind {
            None => GYM_NAMES[(id - GYM) as usize],
            Some(k) => variant(first.model).map_or(plan::CATALOG[k as usize].name, |v| v.1),
        };
        Self {
            site,
            id,
            name,
            kind,
            base: Placement {
                at: first.at,
                heading: first.heading,
                stored: false,
            },
            parts,
        }
    }
    pub(crate) fn from_plan(site: u32, id: u32, item: plan::Placement, origin: Point) -> Self {
        let parts = plan::pieces(&[item])
            .into_iter()
            .map(|(name, p, heading)| Prop {
                model: model_key(name),
                at: add(origin, p),
                heading,
                nosnap: true,
                tilt: 0.,
            })
            .collect();
        let mut g = Self::new(site, id, Some(item.kind), parts);
        g.base = Placement {
            at: add(origin, [item.x, item.y, 0.]),
            heading: item.heading,
            stored: false,
        };
        g
    }
    /// A purchased (or to be purchased) copy of a catalog item.
    pub fn copy(home: u32, kind: u16, copy: u32) -> Self {
        let site = if home == KEY { MANSION } else { home };
        let item = plan::Placement {
            kind,
            x: 0.,
            y: 0.,
            heading: 0.,
        };
        Self::from_plan(site, purchase_id(kind, copy), item, [0.; 3])
    }
    /// The copy's number, from 1; `None` for a fixture.
    pub fn number(&self) -> Option<u32> {
        purchase_parts(self.id).map(|p| p.1 + 1)
    }
    fn default_pose(&self) -> Placement {
        if self.bought() { STORED } else { self.base }
    }
    pub(crate) fn base_clear_of_player(&self, pos: Point) -> bool {
        if self.is_gym() {
            flat(self.base.at, pos) > 1.35
        } else {
            !plan::blocks_player(self.shape(self.base), pos)
        }
    }
    pub fn shape(&self, p: Placement) -> plan::Placement {
        let [x, y, _] = sub(p.at, plan::ORIGIN);
        plan::Placement {
            kind: self.kind.unwrap_or_default(),
            x,
            y,
            heading: p.heading,
        }
    }
    /// The prop of part `index` when the group stands at `p`.
    pub fn part(&self, index: usize, p: Placement) -> Prop {
        let e = self.parts[index];
        let angle = p.heading - self.base.heading;
        Prop {
            at: add(p.at, rotate(sub(e.at, self.base.at), angle.to_radians())),
            nosnap: e.nosnap
                || (!self.is_gym() && !self.bought() && p.at[2] > self.base.at[2] + 0.01),
            heading: e.heading + angle,
            ..e
        }
    }
}

/// A model can appear twice and an upgrade changes list order: the id is of model and place.
pub fn fixture_id(model: u64, at: Point) -> u32 {
    let mut h = (model as u32) ^ ((model >> 32) as u32);
    for v in at {
        h = (h ^ v.to_bits()).wrapping_mul(16_777_619);
    }
    0x8000 | (h & 0x7fff)
}

// The room renderer and the prompts resolve the same confirmed place.
fn room_pose(
    base: Placement,
    saved: Placement,
    bounds: Option<(Point, f32)>,
    bought: bool,
) -> Placement {
    if bounds.is_none_or(|(at, r)| flat(at, saved.at) > r || (at[2] - saved.at[2]).abs() > 9.)
        || (!bought && dist(base.at, saved.at) > 12.)
    {
        base
    } else {
        saved
    }
}

/// Where a home's interactive fixture (wardrobe, fridge) now is: `None` while stored
/// (shopfurniture.rs `fixture_pose`). Allocation free.
pub fn fixture_pose(layout: &Layout, home: u32, prop: Prop) -> Option<(Point, f32)> {
    let bounds = table()
        .rooms
        .iter()
        .find(|r| r.home == Some(home))
        .map(|r| (r.at, r.radius));
    let base = Placement {
        at: prop.at,
        heading: prop.heading,
        stored: false,
    };
    let saved = layout
        .get(home, fixture_id(prop.model, prop.at))
        .unwrap_or(base);
    if saved.stored {
        return None;
    }
    let p = room_pose(base, saved, bounds, false);
    Some((p.at, p.heading))
}

/// Fixed map decor: one measured pivot each, never derived from a purchase or a save.
pub struct Original {
    pub home: u32,
    pub id: u32,
    pub label: &'static str,
    pub model: &'static str,
    pub at: Point,
    pub heading: f32,
    pub radius: f32,
}

pub const ORIGINALS: [Original; 3] = [
    Original {
        home: BELVILLE,
        id: 0x0400,
        label: "Hall runner (original)",
        model: "mint_rug_runner_01a",
        at: [-1436.99, 2998.15, 14.24],
        heading: 180.,
        radius: 0.50,
    },
    Original {
        home: BELVILLE,
        id: 0x0401,
        label: "Lounge runner (original)",
        model: "mint_rug_runner_01a",
        at: [-1449.36, 2994.01, 14.24],
        heading: 90.,
        radius: 0.50,
    },
    Original {
        home: BELVILLE,
        id: 0x0402,
        label: "Garage cabinet (original)",
        model: "mint_oldcabinet_wood_01a",
        at: [-1432.75, 2996.17, 14.25],
        heading: 0.,
        radius: 0.50,
    },
];

impl Original {
    fn group(&self) -> Option<Group> {
        Some(Group {
            site: self.home,
            id: self.id,
            kind: Some(plan::kind_of(model_key(self.model))?),
            name: self.label,
            base: Placement {
                at: self.at,
                heading: self.heading,
                stored: false,
            },
            parts: Vec::new(),
        })
    }
}

/// One Pandakea listing row (settings/furniture.rs `Product`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Product {
    pub kind: u16,
    pub name: &'static str,
    pub department: &'static str,
    pub price: u32,
    pub slots: usize,
    pub bought: usize,
    pub stored: usize,
}

#[derive(Default)]
pub struct Scene {
    pub(crate) originals: bool,
    pub(crate) home: u32,
    pub(crate) room: Option<usize>,
    pub(crate) villa: bool,
    pub(crate) bounds: Option<(Point, f32)>,
    /// The upgrade props the groups were built from: (site, prop).
    pub(crate) raw: Vec<(u32, Prop)>,
    pub(crate) groups: Vec<Group>,
    pub(crate) placements: Vec<Placement>,
    pub(crate) revision: u64,
    /// Counts rebuilds: a new upgrade changes the free slots without a layout change.
    pub(crate) builds: u64,
}

impl Scene {
    pub fn home(&self) -> u32 {
        self.home
    }
    pub fn groups(&self) -> &[Group] {
        &self.groups
    }
    pub fn placements(&self) -> &[Placement] {
        &self.placements
    }

    pub(crate) fn rebuild(&mut self, layout: &Layout) {
        let room = self
            .room
            .and_then(|i| table().rooms.get(i))
            .filter(|r| r.home == Some(self.home) && regular(self.home));
        self.builds += 1;
        self.groups.clear();
        self.bounds = room.map(|r| (r.at, r.radius));
        if self.villa {
            for (i, &p) in plan::DEFAULTS.iter().enumerate() {
                self.groups
                    .push(Group::from_plan(MANSION, VILLA + i as u32, p, plan::ORIGIN));
            }
        }
        if let Some(r) = room {
            let mut attachments = vec![Vec::new(); r.props.len()];
            for p in &r.props {
                if let Some(i) = support(r, p.model, p.at) {
                    attachments[i].push(Prop {
                        nosnap: true,
                        tilt: 0.,
                        ..*p
                    });
                }
            }
            for (i, p) in r.props.iter().enumerate() {
                if let Some(kind) = base_root(p.model) {
                    let mut parts = vec![Prop { tilt: 0., ..*p }];
                    parts.append(&mut attachments[i]);
                    self.groups
                        .push(Group::new(self.home, 0x1000 + i as u32, Some(kind), parts));
                }
            }
        }
        for &(site, e) in &self.raw {
            if let Some(i) = GYM_PIECES.iter().position(|s| model_key(s) == e.model) {
                let mut parts = vec![e];
                if i == 3 {
                    parts.extend(
                        self.raw
                            .iter()
                            .filter(|(k, p)| {
                                *k == site && is_bar(p.model) && flat(e.at, p.at) < 0.86
                            })
                            .map(|x| x.1),
                    );
                }
                self.groups
                    .push(Group::new(site, GYM + i as u32, None, parts));
            } else if let Some(k) = upgrade_kind(e.model) {
                let mut parts = vec![e];
                if k == 9 {
                    parts.extend(
                        self.raw
                            .iter()
                            .filter(|(key, p)| {
                                *key == site
                                    && p.model == model_key("prop_am_tv_04a")
                                    && flat(e.at, p.at) < 0.5
                                    && (0.2..1.2).contains(&(p.at[2] - e.at[2]))
                            })
                            .map(|x| x.1),
                    );
                }
                self.groups
                    .push(Group::new(site, fixture_id(e.model, e.at), Some(k), parts));
            }
        }
        if self.originals {
            self.groups.extend(
                ORIGINALS
                    .iter()
                    .filter(|item| item.home == self.home)
                    .filter_map(Original::group),
            );
        }
        self.restore(layout);
    }

    /// Purchased copies and saved places read again (allocates only when pieces are added).
    pub(crate) fn restore(&mut self, layout: &Layout) {
        self.revision = layout.revision();
        self.groups.retain(|g| !g.bought());
        if self.home != KEY || self.villa {
            for id in layout.owned_ids(self.home) {
                if let Some((k, copy)) = known_purchase(id) {
                    self.groups.push(Group::copy(self.home, k, copy));
                }
            }
        }
        self.placements.clear();
        for g in &self.groups {
            let fallback = g.default_pose();
            let pose = match layout.get(self.home, g.id) {
                None => fallback,
                Some(p) if g.original() => {
                    if p.stored {
                        STORED
                    } else {
                        fallback
                    }
                }
                Some(p) if p.stored => p,
                Some(p) if self.home == KEY => {
                    let inside = if g.is_gym() {
                        gym_inside(p.at)
                    } else {
                        plan::contains(p.at)
                            && (-0.01..=1.22).contains(&(p.at[2] - plan::ORIGIN[2]))
                    };
                    if inside { p } else { fallback }
                }
                Some(p) => room_pose(fallback, p, self.bounds, g.bought()),
            };
            self.placements.push(pose);
        }
    }

    pub(crate) fn copies(&self, kind: u16) -> impl Iterator<Item = usize> + '_ {
        self.groups
            .iter()
            .enumerate()
            .filter_map(move |(i, g)| (g.bought() && g.kind == Some(kind)).then_some(i))
    }
    /// A stored purchase before the nearest placed copy.
    pub(crate) fn reuse(&self, kind: u16, pos: Point) -> Option<usize> {
        self.copies(kind).min_by_key(|&i| {
            let p = self.placements[i];
            (!p.stored, (dist(pos, p.at) * 100.) as u32)
        })
    }
    pub(crate) fn fresh(&self, kind: u16) -> Option<Group> {
        let mut used = [false; COPIES as usize];
        for i in self.copies(kind) {
            used[(self.groups[i].number().unwrap_or(1) - 1) as usize] = true;
        }
        let copy = used.iter().position(|taken| !taken)?;
        Some(Group::copy(self.home, kind, copy as u32))
    }
    pub(crate) fn product(&self, kind: u16, extra: bool, pos: Point) -> Option<Group> {
        plan::CATALOG.get(kind as usize)?;
        if !extra && let Some(i) = self.reuse(kind, pos) {
            return Some(self.groups[i].clone());
        }
        self.fresh(kind)
    }

    /// Pandakea's listing for the home being edited (`None`: nowhere to deliver).
    /// Allocates: call it when [`crate::Furniture::stamp`] changes.
    pub(crate) fn listing(
        &self,
        cfg: &pandamart_core::Config<'_>,
        home: Option<u32>,
    ) -> (usize, Vec<Product>) {
        let mut items: Vec<_> = plan::CATALOG
            .iter()
            .enumerate()
            .map(|(index, item)| {
                let kind = index as u16;
                Product {
                    kind,
                    name: item.name,
                    department: DEPARTMENTS[department(kind)].1,
                    price: plan::price(cfg, kind),
                    slots: item.slots(),
                    bought: 0,
                    stored: 0,
                }
            })
            .collect();
        let mut free = 0;
        if let Some(key) = home {
            let site = if key == KEY { MANSION } else { key };
            free = capacity(site).saturating_sub(self.occupied(site, None));
            for (group, p) in self.groups.iter().zip(&self.placements) {
                if group.site == site
                    && group.bought()
                    && let Some(kind) = group.kind
                {
                    let row = &mut items[kind as usize];
                    row.bought += 1;
                    row.stored += usize::from(p.stored);
                }
            }
        }
        (free, items)
    }

    pub(crate) fn find(&self, id: u32) -> Option<usize> {
        self.groups.iter().position(|g| g.id == id)
    }
    // The island keeps both sites loaded; only the one he can see takes part.
    pub(crate) fn local(&self, i: usize, pos: Point) -> bool {
        let in_gym = !(self.villa && plan::contains(pos)) && flat(pos, GYM_CENTER) < 6.8;
        self.home != KEY || self.groups[i].is_gym() == in_gym
    }
    pub(crate) fn indices(&self, pos: Point) -> impl Iterator<Item = usize> + '_ {
        (0..self.groups.len()).filter(move |&i| self.local(i, pos))
    }
    pub(crate) fn nearest(&self, pos: Point) -> Option<usize> {
        self.indices(pos).min_by_key(|&i| {
            let p = self.placements[i];
            if p.stored {
                u32::MAX
            } else {
                (dist(pos, p.at) * 100.) as u32
            }
        })
    }
    /// Whether he is where the scene's furniture may be edited.
    pub(crate) fn here(
        &self,
        player: Point,
        inside: Option<u32>,
        deed: bool,
        island: &Island,
    ) -> bool {
        if self.home == KEY {
            (self.villa && plan::contains(player) && island.mansion_owned)
                || (island.gym_owned
                    && flat(player, GYM_CENTER) < 6.8
                    && (player[2] - 4.2).abs() < 1.6)
        } else {
            self.home != 0 && inside == Some(self.home) && deed
        }
    }
    pub(crate) fn occupied(&self, site: u32, except: Option<u32>) -> usize {
        self.groups
            .iter()
            .zip(&self.placements)
            .filter(|(b, p)| b.site == site && Some(b.id) != except && !p.stored)
            .map(|(b, _)| b.parts.len())
            .sum()
    }
    /// An overfull room may still move what stands; restoring from storage obeys the budget.
    pub(crate) fn has_space(&self, g: &Group) -> bool {
        if self.find(g.id).is_some_and(|i| !self.placements[i].stored) {
            return true;
        }
        self.occupied(g.site, Some(g.id)) + g.parts.len() <= capacity(g.site)
    }
}

pub fn capacity(site: u32) -> usize {
    if site == MANSION {
        plan::MAX_SLOTS
    } else {
        HOUSE_SLOTS
    }
}

pub(crate) fn gym_inside([x, y, z]: Point) -> bool {
    (-7657.4..=-7650.15).contains(&x)
        && (-5611.8..=-5606.1).contains(&y)
        && (2.6..=3.85).contains(&z)
}

pub(crate) fn clearance(a: &Group, p: Placement, b: &Group, q: Placement) -> bool {
    if (p.at[2] - q.at[2]).abs() > 2.0 {
        return true;
    }
    // Only another floor covering conflicts with a thin original rug.
    if let (Some(x), Some(y)) = (a.kind, b.kind)
        && (a.original() || b.original())
        && (plan::height(x) < 0.05) != (plan::height(y) < 0.05)
    {
        return true;
    }
    if a.is_gym() || b.is_gym() {
        let radius = |g: &Group| match g.id {
            GYM..=0x301 => 0.28,
            0x302 | 0x303 => 1.2,
            _ => 0.70,
        };
        return flat(p.at, q.at) > radius(a) + radius(b);
    }
    !plan::overlaps(a.shape(p), b.shape(q))
}

/// Why `g` may not stand at `p` (the flat rules; the room's collision is probed separately).
pub(crate) fn check(
    scene: &Scene,
    g: &Group,
    p: Placement,
    player: Point,
    room: Option<&Room>,
) -> Result<(), &'static str> {
    let others = scene
        .groups
        .iter()
        .zip(&scene.placements)
        .filter(|(b, q)| b.id != g.id && !q.stored);
    if p.stored || !p.at.iter().all(|x| x.is_finite()) || !p.heading.is_finite() {
        return Err("Choose a position.");
    }
    if g.is_gym() {
        if scene.home == KEY && !gym_inside(p.at) {
            return Err("Stay on the gym lawn.");
        }
        if flat(player, p.at) < 1.35 {
            return Err("Move away from your feet.");
        }
        if others.clone().any(|(b, q)| !clearance(g, p, b, *q)) {
            return Err("Leave room to exercise.");
        }
    } else {
        let k = g.kind.unwrap_or_default();
        if plan::blocks_player(g.shape(p), player) {
            return Err("Move away from your feet.");
        }
        if scene.home == KEY {
            if p.at[2] < plan::ORIGIN[2] - 0.01
                || !plan::fits_height(k, 3.0 - (p.at[2] - plan::ORIGIN[2]))
            {
                return Err("Check the floor and ceiling.");
            }
            let pieces = others
                .filter(|(b, _)| !b.is_gym())
                .map(|(b, q)| b.shape(*q));
            return plan::check_among(g.shape(p), pieces);
        }
        if others.clone().any(|(b, q)| !clearance(g, p, b, *q)) {
            return Err("Another piece is here.");
        }
    }
    if scene.home != KEY {
        let Some(r) = room else {
            return Err("Enter the home first.");
        };
        if flat(p.at, r.at) > r.radius
            || flat(p.at, player) > 7.0
            || (player[2] - p.at[2]).abs() > 2.0
            || (!g.bought() && dist(p.at, g.base.at) > 11.9)
        {
            return Err("Keep this piece in the room.");
        }
        let blocks = |q: [f32; 4]| {
            if (p.at[2] - q[2]).abs() >= 3. {
                return false;
            }
            let entry = [q[0], q[1], q[2]];
            if flat(p.at, entry) < 2.0 {
                return true;
            }
            if g.is_gym() {
                return flat(p.at, entry) < 2.5;
            }
            let mut relative = g.shape(p);
            for [x, y] in plan::footprint(relative) {
                if (x + plan::ORIGIN[0] - q[0]).hypot(y + plan::ORIGIN[1] - q[1]) < 1.25 {
                    return true;
                }
            }
            relative.kind = 17;
            relative.x = q[0] - plan::ORIGIN[0];
            relative.y = q[1] - plan::ORIGIN[1];
            relative.heading = 0.;
            plan::overlaps(g.shape(p), relative)
        };
        if r.enter.is_some_and(blocks)
            || way_of(scene.home)
                .is_some_and(|i| blocks(WAYS[i].inside()) || blocks(WAYS[i].door()))
        {
            return Err("Keep the entrance clear.");
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn prop(model: &str, at: Point) -> Prop {
        Prop {
            model: model_key(model),
            at,
            heading: 0.,
            nosnap: true,
            tilt: 0.,
        }
    }

    fn belville() -> Scene {
        let mut s = Scene {
            home: BELVILLE,
            originals: true,
            ..Scene::default()
        };
        s.rebuild(&Layout::default());
        s
    }

    #[test]
    fn purchase_ids_preserve_legacy_copies_and_reject_aliases() {
        assert_eq!(purchase_id(0, 1), 0x10100);
        assert_eq!(purchase_id(254, 255), 0x1fffe);
        assert_eq!(purchase_id(255, 0), 0x0200_ff00);
        assert_eq!(purchase_id(256, 0), 0x0201_0000);
        for kind in 0..1024 {
            for copy in [0, 1, 127, 255] {
                assert_eq!(purchase_parts(purchase_id(kind, copy)), Some((kind, copy)));
            }
        }
        for bad in [
            0xffff,
            0x100ff,
            0x1ffff,
            0x20000,
            EXTENDED,
            0x0200_feff,
            0x0301_0000,
        ] {
            assert_eq!(purchase_parts(bad), None);
        }
    }

    #[test]
    fn catalog_pages_cover_every_item_without_reordering_ids() {
        assert_eq!(DEPARTMENTS[0].0, 0);
        assert_eq!(plan::CATALOG.len(), 662);
        for (i, &(first, _)) in DEPARTMENTS.iter().enumerate() {
            let end = DEPARTMENTS
                .get(i + 1)
                .map_or(plan::CATALOG.len(), |d| d.0 as usize);
            assert!((1..=10).contains(&(end - first as usize)));
            for k in first as usize..end {
                assert_eq!(department(k as u16), i);
                assert_eq!(
                    known_purchase(purchase_id(k as u16, 0)).map(|x| x.0),
                    Some(k as u16)
                );
            }
        }
    }

    #[test]
    fn extra_copies_keep_old_save_ids_and_storage_takes_priority() {
        let mut scene = Scene {
            home: KEY,
            villa: true,
            ..Scene::default()
        };
        let first = scene.fresh(2).unwrap();
        assert_eq!(first.id, 0x10002);
        scene.groups.push(first);
        let pos = Placement {
            at: plan::ORIGIN,
            heading: 15.,
            stored: false,
        };
        scene.placements.push(pos);
        let second = scene.fresh(2).unwrap();
        assert_eq!((second.id, second.number()), (0x10102, Some(2)));
        scene.groups.push(second);
        scene.placements.push(STORED);
        assert_eq!(scene.reuse(2, pos.at), Some(1));
        assert_eq!(scene.fresh(2).unwrap().id, 0x10202);
        scene.placements[1] = Placement {
            at: add(pos.at, [2., 0., 0.]),
            ..pos
        };
        assert_eq!(scene.reuse(2, pos.at), Some(0));
        assert_eq!(scene.reuse(2, scene.placements[1].at), Some(1));
        assert_eq!(scene.product(2, true, pos.at).unwrap().id, 0x10202);
        assert!(scene.product(u16::MAX, true, pos.at).is_none());
    }

    #[test]
    fn originals_have_no_parts_and_use_surveyed_footprints() {
        let s = belville();
        let rug = &s.groups[s.find(0x400).unwrap()];
        let lounge = &s.groups[s.find(0x401).unwrap()];
        let cabinet = &s.groups[s.find(0x402).unwrap()];
        for g in [rug, lounge, cabinet] {
            assert!(g.original() && !g.bought() && g.parts.is_empty());
        }
        assert_eq!(s.occupied(BELVILLE, None), 0);
        assert!(clearance(rug, rug.base, lounge, lounge.base));
        let copy = Group::copy(BELVILLE, rug.kind.unwrap(), 0);
        assert!(!clearance(rug, rug.base, &copy, rug.base));
        assert!(clearance(
            rug,
            rug.base,
            &Group::copy(BELVILLE, 0, 0),
            rug.base
        ));
        let bought = Group::copy(BELVILLE, cabinet.kind.unwrap(), 0);
        assert!(!clearance(cabinet, cabinet.base, &bought, cabinet.base));
        let [x, y, z] = cabinet.base.at;
        assert!(!cabinet.base_clear_of_player([x, y, z + 1.]));
        assert!(cabinet.base_clear_of_player([x + 3., y, z + 1.]));
        assert!(rug.base_clear_of_player(rug.base.at));
    }

    #[test]
    fn rotating_the_bench_keeps_the_bar_on_its_rack() {
        let p = Prop {
            nosnap: false,
            ..prop(GYM_PIECES[3], [2., 3., 1.])
        };
        let bar = Prop {
            at: [2.03, 3.57, 1.86],
            nosnap: true,
            ..p
        };
        let g = Group::new(GYM_SITE, GYM + 3, None, vec![p, bar]);
        let dest = Placement {
            at: [14., 10., 5.],
            heading: 90.,
            stored: false,
        };
        let e = g.part(1, dest);
        assert!(dist(e.at, [13.43, 10.03, 5.86]) < 0.001);
        assert!(e.nosnap && !g.part(0, dest).nosnap && e.heading == 90.);
    }

    #[test]
    fn authored_tables_keep_lamps_and_clutter_through_rotation() {
        for home in [0x5c9c_70e7, 0x2bfc_1c7d] {
            let i = table()
                .rooms
                .iter()
                .position(|r| r.home == Some(home))
                .unwrap();
            let room = &table().rooms[i];
            let mut scene = Scene {
                home,
                room: Some(i),
                ..Scene::default()
            };
            scene.rebuild(&Layout::default());
            for (kind, count) in [(3, 3), (6, 2), (15, 2)] {
                let g = scene.groups.iter().find(|g| g.kind == Some(kind)).unwrap();
                assert!(g.parts.len() >= count);
                let [dx, dy, dz] = sub(g.parts[1].at, g.base.at);
                let pose = Placement {
                    at: [1., 2., 3.],
                    heading: g.base.heading + 90.,
                    stored: false,
                };
                let moved = g.part(1, pose);
                assert!(dist(moved.at, [1. - dy, 2. + dx, 3. + dz]) < 0.001);
                assert!(moved.nosnap);
            }
            for p in &room.props {
                if tabletop(p.model).is_some() {
                    assert!(base_kind(room, p.model, p.at).is_some());
                    assert_eq!(
                        scene
                            .groups
                            .iter()
                            .flat_map(|g| &g.parts)
                            .filter(|q| q.model == p.model && q.at == p.at)
                            .count(),
                        1
                    );
                }
            }
        }
    }

    #[test]
    fn pack_groups_follow_the_fixture_id_without_duplicate_screens() {
        let home = 0x5c9c_70e7;
        let e = |model: &str, z| prop(model, [1362.35, 1382.30, z]);
        let stand = e("prop_am_tv_stand_01a", 11.41);
        let screen = e("prop_am_tv_04a", 11.86);
        let bed = e("prop_am_bed_double_02a", 11.41);
        let wardrobe = e("prop_am_wardrobe_01a", 11.41);
        let mut scene = Scene {
            home,
            ..Scene::default()
        };
        for p in [screen, stand, wardrobe, bed] {
            assert!(movable_extra(p.model));
            scene.raw.push((home, p));
        }
        for model in [
            "prop_am_table_side_02a",
            "prop_am_door_res_04a_l",
            "mint_painting_low_02b",
        ] {
            assert!(!movable_extra(model_key(model)));
        }
        scene.rebuild(&Layout::default());
        let tv = &scene.groups[scene.find(fixture_id(stand.model, stand.at)).unwrap()];
        assert_eq!(tv.parts, [stand, screen]);
        assert!(scene.find(fixture_id(screen.model, screen.at)).is_none());
        let b = &scene.groups[scene.find(fixture_id(bed.model, bed.at)).unwrap()];
        assert!(b.home_bed() && b.on_floor());
    }

    #[test]
    fn a_moved_or_stored_fixture_moves_its_prompt() {
        let room = table()
            .rooms
            .iter()
            .find(|r| r.home == Some(0x5c9c_70e7))
            .unwrap();
        let w = prop("prop_am_wardrobe_01a", room.at);
        let id = fixture_id(w.model, w.at);
        let mut layout = Layout::default();
        let home = 0x5c9c_70e7;
        assert_eq!(fixture_pose(&layout, home, w), Some((w.at, 0.)));
        let moved = Placement {
            at: add(room.at, [1., 0., 0.]),
            heading: 90.,
            stored: false,
        };
        assert!(layout.set(home, id, Some(moved)));
        assert_eq!(fixture_pose(&layout, home, w), Some((moved.at, 90.)));
        let outside = Placement {
            at: [0.; 3],
            ..moved
        };
        assert!(layout.set(home, id, Some(outside)));
        assert_eq!(fixture_pose(&layout, home, w), Some((w.at, 0.)));
        assert!(layout.set(home, id, Some(STORED)));
        assert_eq!(fixture_pose(&layout, home, w), None);
    }

    #[test]
    fn locked_fixtures_and_perches_stay_fixed() {
        for name in [
            "prop_am_wardrobe_01a",
            "prop_am_table_side_02a",
            "prop_am_drawers_unit_01b",
            "prop_am_bed_king_02a",
        ] {
            assert_eq!(portable(model_key(name)), None);
        }
        assert!(portable(model_key("veg_pot_snakeplant_int_02")).is_some());
    }

    #[test]
    fn island_gym_and_mansion_only_offer_local_items() {
        let mut scene = Scene {
            home: KEY,
            villa: true,
            ..Scene::default()
        };
        scene.groups.push(Group::from_plan(
            MANSION,
            VILLA,
            plan::DEFAULTS[0],
            plan::ORIGIN,
        ));
        scene.groups.push(Group::new(
            GYM_SITE,
            GYM,
            None,
            vec![prop(GYM_PIECES[0], GYM_CENTER)],
        ));
        scene.placements = vec![STORED, scene.groups[1].base];
        assert_eq!(scene.nearest(plan::ORIGIN), Some(0));
        let terrace = [-7648., -5608., 4.47];
        assert_eq!(scene.indices(terrace).collect::<Vec<_>>(), vec![0]);
        assert_eq!(scene.indices(GYM_CENTER).collect::<Vec<_>>(), vec![1]);
    }
}
