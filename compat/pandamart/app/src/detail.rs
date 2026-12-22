// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
mod children;
mod special;
#[derive(Default, Clone, Copy)]
pub enum Garage {
    #[default]
    Empty,
    Busy,
    Browsing {
        several: bool,
    },
    Reviewing {
        armed: bool,
    },
}
#[derive(Default, Clone, Copy)]
pub struct Police {
    pub stars: u8,
    pub mission: bool,
    pub looking_away: bool,
    pub road_active: bool,
    pub marker_metres: Option<f32>,
}

use crate::{Group, Item, Pin, Shop, catalog::product};
use children::{HOMES, PAGES, Page};
use pandamart_core::K::{self, *};
use pandamart_ship::{Destination::*, Goal};

/// Per-action observations: the same INI setting can price several homes.
#[derive(Default, Clone, Copy)]
pub struct Live<'a> {
    /// Resolved text supplied by a host fixture, never read from a running game.
    pub names: &'a [(u32, &'a str)],
    pub cars: &'a [crate::Parked<'a>],
    pub hidden: &'a [u32],
    pub disabled: &'a [u32],
    pub loading: &'a [u32],
    pub medical_pending: bool,
    pub installed: &'a [u32],
    pub active_pets: &'a [u32],
    pub garage: Garage,
    pub guards: [bool; 3],
    pub waiting: bool,
    pub police: Police,
    pub ride: Option<u32>,
    pub dealer_active: bool,
    pub supplies: [u32; 7],
    pub owed: u32,
    pub stock_sale: Option<u32>,
    pub main_home: Option<u32>,
    pub aboard: bool,
    pub voyage: Option<Goal>,
    pub no_walkways: bool,
    pub gym_unavailable: bool,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Chip {
    Dollars(u32),
    Free,
    NoCharge,
    Checkout,
    Yours,
    State(&'static str),
    Count(usize, usize),
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Target {
    Buy,
    Ask,
    Open,
    Gps(Pin),
    Sail(Goal),
    Furniture,
    Lot,
    Disabled(&'static str),
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Row {
    pub key: u32,
    pub label: &'static str,
    pub target: Target,
    pub product: Option<&'static str>,
    pub price: Option<u32>,
    pub progress: Option<(usize, usize)>,
}
impl Row {
    const fn new(key: u32, label: &'static str, target: Target) -> Self {
        Self {
            key,
            label,
            target,
            product: None,
            price: None,
            progress: None,
        }
    }
    fn quote(mut self, product: Option<&'static str>, price: u32) -> Self {
        self.product = product;
        self.price = Some(price);
        self
    }
}
// Max: 15 aircraft links plus Set waypoint, or 15 home links.
#[derive(Debug)]
pub struct Detail {
    pub key: u32,
    pub name: &'static str,
    pub parent: Option<u32>,
    pub chip: Chip,
    pub count: usize,
    rows: [Row; 16],
    enabled: usize,
    len: usize,
}
impl Detail {
    pub fn buttons(&self) -> &[Row] {
        &self.rows[..self.enabled]
    }
    pub fn states(&self) -> &[Row] {
        &self.rows[self.enabled..self.len]
    }
}
const SHIP: u32 = 0x4352_5553;
pub(crate) const AIRFIELD: u32 = 0xfac1_0001;
pub(crate) const COMPANY: u32 = 0x504d_434f;
const ISLAND: u32 = 0x504d_4901;
pub(crate) const LOT: u32 = 0x504c_00ff;

impl Detail {
    fn new(key: u32, name: &'static str, parent: Option<u32>, chip: Chip, count: usize) -> Self {
        Self {
            key,
            name,
            parent,
            chip,
            count,
            rows: [Row::new(0, "", Target::Disabled("")); 16],
            enabled: 0,
            len: 0,
        }
    }
    // phoneapp::actions: hide first, then move state lines behind enabled buttons.
    fn push(&mut self, live: &Live<'_>, mut row: Row) {
        if live.hidden.contains(&row.key) {
            return;
        }
        if live.loading.contains(&row.key) {
            row.target = Target::Disabled("Loading");
        } else if live.disabled.contains(&row.key) {
            row.target = Target::Disabled("Unavailable");
        }
        if let Target::Disabled(_) = row.target {
            self.rows[self.len] = row;
        } else {
            self.rows
                .copy_within(self.enabled..self.len, self.enabled + 1);
            self.rows[self.enabled] = row;
            self.enabled += 1;
        }
        self.len += 1;
    }
}
impl Shop<'_> {
    pub(crate) fn owns(&self, k: K) -> bool {
        self.ledger.units(product(k)) != 0
    }
    fn installed(&self, page: Page, low: u32, k: Option<K>) -> bool {
        let (_, id, title, _) = page;
        // A price key is not a fixture ID. Only the upgrade prices are per-parent.
        self.live.installed.contains(&((id & !255) | low))
            || (title == "Upgrades" && k.is_some_and(|k| self.owns(k)))
    }
    fn nested(&self, page: Page) -> Option<Detail> {
        let (parent, key, title, options) = page;
        if self.item(parent)?.count == 0
            || self.live.loading.contains(&parent)
            || self.live.loading.contains(&key)
            || self.live.hidden.contains(&key)
            || self.live.disabled.contains(&key)
        {
            return None;
        }
        let have = options
            .iter()
            .filter(|&&(low, _, _, k)| self.installed(page, low, k))
            .count();
        let mut d = Detail::new(
            key,
            title,
            Some(parent),
            Chip::Count(have, options.len()),
            0,
        );
        for &(low, name, verb, k) in options {
            let id = (key & !255) | low;
            let reason =
                if title == "Customize" && matches!(low, 3..=5 | 7) && self.live.gym_unavailable {
                    Some("Unavailable")
                } else if self.installed(page, low, k) {
                    Some(match title {
                        "Crew" => "Hired",
                        "Deck" => "In place",
                        _ if name == "Butler" => "Hired",
                        _ => "Installed",
                    })
                } else if title == "Customize" && low == 7 && !self.installed(page, 3, None) {
                    Some("Buy the kettlebell first")
                } else if title == "Upgrades"
                    && low == 1
                    && self.item(parent)?.group == Group::Businesses
                    && !self.installed(page, 0, options[0].3)
                {
                    Some("First upgrade required")
                } else {
                    None
                };
            let price = k.map_or(0, |k| self.cfg.get(k) as u32);
            let row = if let Some(tag) = reason {
                Row::new(id, name, Target::Disabled(tag))
            } else {
                Row::new(id, verb, Target::Buy)
            };
            d.push(&self.live, row.quote(k.map(product), price));
        }
        Some(d)
    }
    pub fn detail(&self, key: u32, free: bool) -> Option<Detail> {
        if let Some(&page) = PAGES.iter().find(|p| p.1 == key) {
            return self.nested(page);
        }
        let i = *self.item(key)?;
        let chip = match i.price {
            _ if free => Chip::Free,
            Some(0) => Chip::NoCharge,
            Some(v) => Chip::Dollars(v),
            None => Chip::Checkout,
        };
        let mut d = Detail::new(key, i.name, None, chip, i.count);
        if self.live.loading.contains(&key) {
            d.chip = Chip::State("Loading");
            return Some(d);
        }
        if i.group == Group::Medical && self.live.medical_pending {
            d.chip = Chip::State("Payment pending");
            return Some(d);
        }
        let owned = i.count > 0;
        let mut edit = false;
        match key {
            SHIP if owned => self.cruise(&mut d),
            ISLAND if owned => edit = self.island(&mut d, free),
            LOT if owned => self.parking(&mut d, free),
            _ if i.group == Group::Vehicles => self.manager(&mut d),
            _ if i.group == Group::Empire => self.empire(&mut d, i, free),
            _ if i.group == Group::Bribes => self.police(&mut d),
            _ if i.group == Group::Guards => self.guards(&mut d, i),
            _ if i.group == Group::Medical => self.medical(&mut d, i, free),
            _ if matches!(i.group, Group::Transport | Group::Dealer) => self.service(&mut d),
            _ if i.group >= Group::Predators => self.pets(&mut d, i, free),
            _ if matches!(i.group, Group::Helicopters | Group::Planes) => {
                if i.name == "jet" {
                    d.chip = Chip::State("Unavailable");
                } else if !self.owns(GARAGE_AIRFIELD) {
                    if self.item(AIRFIELD).is_some() {
                        d.push(&self.live, Row::new(AIRFIELD, "View hangar", Target::Open));
                    }
                } else if owned {
                    d.chip = Chip::Yours;
                    d.push(
                        &self.live,
                        Row::new(i.valet?, "Request aircraft", Target::Ask),
                    );
                } else {
                    self.buy(&mut d, i, free);
                }
            }
            _ if i.valet.is_some() => self.buy(&mut d, i, free),
            _ if owned => {
                d.chip = Chip::Yours;
                if let Some(&(_, way, _)) = HOMES.iter().find(|h| h.0 == key) {
                    let action = 0x5354_4100 | way;
                    let row = if self.live.main_home == Some(key) {
                        Row::new(action, "Your stash is here", Target::Disabled("Main home"))
                    } else {
                        Row::new(action, "Make it your main home", Target::Ask)
                    };
                    d.push(&self.live, row);
                    edit = true;
                }
            }
            _ => self.buy(&mut d, i, free),
        }
        if owned {
            for &page in PAGES.iter().filter(|p| p.0 == key) {
                let mut row = Row::new(page.1, page.2, Target::Open);
                let have = page
                    .3
                    .iter()
                    .filter(|&&(low, _, _, k)| self.installed(page, low, k))
                    .count();
                row.progress = Some((have, page.3.len()));
                d.push(&self.live, row);
            }
            if let Some(valet) = i.valet
                && !matches!(i.group, Group::Helicopters | Group::Planes)
            {
                d.push(&self.live, Row::new(valet, "Call valet", Target::Ask));
            }
        }
        if let Some(pin) = Pin::for_listing(key) {
            d.push(
                &self.live,
                Row::new(pin.key(), "Set waypoint", Target::Gps(pin)),
            );
        }
        if key == AIRFIELD && owned {
            // Alphabetical across both aircraft classes, independent of list sort.
            for a in self
                .list(Group::Helicopters, false)
                .chain(self.list(Group::Planes, false))
                .filter(|a| a.count > 0 && a.name != "jet")
            {
                d.push(&self.live, Row::new(a.key, a.name, Target::Open));
            }
            let first = usize::from(
                d.buttons()
                    .first()
                    .is_some_and(|r| matches!(r.target, Target::Gps(_))),
            );
            d.rows[first..d.enabled].sort_unstable_by(|a, b| {
                let folded = |k| {
                    self.title(k)
                        .unwrap_or_default()
                        .bytes()
                        .map(|b| b.to_ascii_lowercase())
                };
                folded(a.key).cmp(folded(b.key))
            });
        }
        if edit {
            d.push(
                &self.live,
                Row::new(key, "Edit furniture", Target::Furniture),
            );
        }
        Some(d)
    }
    fn buy(&self, d: &mut Detail, i: Item, free: bool) {
        let Some(price) = i.price else { return };
        let price = if free { 0 } else { price };
        let label = match i.key {
            COMPANY => "Acquire",
            ISLAND => "Buy island",
            _ if i.count > 0 => "Buy another",
            _ if price == 0 => "Get it free",
            _ => "Buy",
        };
        d.push(
            &self.live,
            Row::new(i.key, label, Target::Buy).quote(i.product, price),
        );
    }
    fn cruise(&self, d: &mut Detail) {
        d.chip = Chip::Yours;
        d.push(
            &self.live,
            Row::new(
                SHIP,
                if self.live.aboard {
                    "Go ashore"
                } else {
                    "Go aboard"
                },
                Target::Ask,
            ),
        );
        let packs = [
            (CRUISE_TERRACE, "Owner's terrace", "Buy owner's terrace"),
            (CRUISE_GYM, "Sun deck gym", "Buy sun deck gym"),
            (CRUISE_CREW, "Crew", "Buy crew"),
            (CRUISE_SECURITY, "Private Security", "Buy private Security"),
            (CRUISE_PARTY, "Party Boat", "Buy party Boat"),
            (CRUISE_STASH, "Cash Stashes", "Buy cash Stashes"),
        ];
        for (i, (k, name, label)) in packs.into_iter().enumerate() {
            if i >= 3 && self.live.no_walkways {
                break;
            }
            let id = 0x4352_5401 + i as u32;
            let row = if k == CRUISE_GYM && self.live.gym_unavailable {
                Row::new(id, name, Target::Disabled("Unavailable"))
            } else if self.owns(k) {
                Row::new(id, name, Target::Disabled("In place"))
            } else {
                Row::new(id, label, Target::Buy).quote(Some(product(k)), self.cfg.get(k) as u32)
            };
            d.push(&self.live, row);
        }
        for (i, (dest, label)) in [
            (South, "Sail south of Fisher Island"),
            (OpenSea, "Sail to the open sea"),
            (East, "Sail east of Fisher Island"),
            (Dalton, "Sail to Dalton Island"),
            (Keys, "Sail to the Keys"),
            (Harbour, "Sail to Port Vice City harbour"),
        ]
        .into_iter()
        .enumerate()
        {
            let goal = Goal::Fixed(dest);
            let text = if self.live.voyage == Some(goal) {
                "Skip to arrival"
            } else {
                label
            };
            d.push(
                &self.live,
                Row::new(0x4352_5501 + i as u32, text, Target::Sail(goal)),
            );
        }
        d.push(
            &self.live,
            Row::new(
                0x4352_5507,
                if self.live.voyage.is_some() {
                    "Set a new course"
                } else {
                    "Sail to waypoint"
                },
                Target::Sail(Goal::Waypoint),
            ),
        );
    }
}
