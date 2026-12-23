//! Pets are bought per property (shoppets.rs). Only the active animal at each physical spot
//! is spawned; switching between animals already owned there is free.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::species::{SPECIES, Species};
use pandamart_core::Config;
use pandamart_homes::fixture::Fixtures;
use pandamart_homes::way::{VICE_SEVEN_CONDO, WAYS, Way, is_home, upper_home};
use pandamart_wallet::{Prices, Wallet};

const BASE: u32 = 0x5054_0000;
/// The fixture groups of the four original pets, by slot.
pub const LEGACY: [&str; 4] = ["pet:macaw", "pet:cat", "pet:dog", "pet:iguana"];
pub const COUNT: usize = SPECIES.len();
pub const SLOTS: usize = 5;

pub fn species(id: usize) -> Option<&'static Species> {
    SPECIES.get(id)
}

/// The species' name as v7's status lines give it (`SPECIES[id].name`: "Blue-and-yellow
/// macaw", "Rescue cat", "Green iguana"). v7's shorter names are log labels only.
pub fn name(id: usize) -> &'static str {
    SPECIES[id].name
}

/// Only species that passed v7's live room test with its safety checks.
pub fn available(id: usize) -> bool {
    matches!(id, 0..=10 | 12..=19 | 21..=28 | 30..=52)
}

/// Cats and dogs at every home; the rest at upper and luxury homes.
pub fn eligible(w: &Way, id: usize) -> bool {
    is_home(w) && (matches!(SPECIES[id].group, "Cats" | "Dogs") || upper_home(w.key))
}

/// The condo used to be upper tier: its old save bits, spots and free switches stay.
pub fn supports(w: &Way, id: usize) -> bool {
    w.key == VICE_SEVEN_CONDO || eligible(w, id)
}

/// The phone's button key for species `id` at way index `way`.
pub fn action(way: usize, id: usize) -> u32 {
    BASE | (way as u32) << 8 | id as u32
}

/// One home's animals, a bit per species.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct Animals {
    pub owned: u64,
    pub active: u64,
}

impl Animals {
    pub fn has(self, id: usize) -> bool {
        self.owned & (1 << id) != 0
    }
    pub fn selected(self, id: usize) -> bool {
        self.active & (1 << id) != 0
    }
    pub fn select(&mut self, id: usize) {
        self.owned |= 1 << id;
        self.active &= !slot_mask(SPECIES[id].slot);
        self.active |= 1 << id;
    }
}

fn slot_mask(slot: usize) -> u64 {
    SPECIES
        .iter()
        .enumerate()
        .filter(|(_, p)| p.slot == slot)
        .fold(0, |m, (id, _)| m | 1 << id)
}

fn decode(w: &Way, owned: u64, active: u64) -> Animals {
    let mut pets = Animals::default();
    for (id, species) in SPECIES.iter().enumerate() {
        let bit = 1u64 << id;
        if owned & bit == 0 || !supports(w, id) {
            continue;
        }
        pets.owned |= bit;
        if active & bit != 0 && pets.active & slot_mask(species.slot) == 0 {
            pets.select(id);
        }
    }
    pets
}

/// The phone button of one species at one home.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Button {
    /// Not his home, not eligible, or the species is unavailable.
    Hidden,
    AtHome,
    Pending,
    Switch,
    Free,
    Price(u32),
}

/// What happened to an order.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Status {
    /// "Buy {home} first."
    BuyFirst(usize),
    /// "Another pet order is pending."
    Pending,
    /// "Pet care is unavailable. No payment taken."
    CareUnavailable,
    /// "{name} not bought. {why}."
    NotBought {
        id: usize,
        why: pandamart_wallet::Error,
    },
    /// "{name} is now at {home}."
    NowAt { id: usize, way: usize },
}

#[derive(Clone, Copy)]
struct Order {
    key: u32,
    generation: u64,
}

/// The host's readings for an order.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    /// The save is ready, and its generation.
    pub ready: bool,
    pub generation: u64,
    pub owned: &'a dyn Fn(u32) -> bool,
    /// Every query the passive watch and the placement check need is available.
    pub care_ready: bool,
    /// shopconfig's free mode.
    pub free: bool,
}

/// Every home's animals.
#[derive(Default)]
pub struct Pets {
    homes: Vec<(u32, Animals)>,
    pending: Option<Order>,
}

impl Pets {
    pub fn of(&self, home: u32) -> Animals {
        self.homes
            .iter()
            .find(|h| h.0 == home)
            .map_or_else(Animals::default, |h| h.1)
    }

    fn set(&mut self, home: u32, pets: Animals) {
        match self.homes.iter_mut().find(|h| h.0 == home) {
            Some(h) => h.1 = pets,
            None => {
                self.homes.push((home, pets));
                self.homes.sort_by_key(|h| h.0);
            }
        }
    }

    /// The species standing at each spot of `home`.
    pub fn current(&self, home: u32) -> [Option<usize>; SLOTS] {
        let flags = self.of(home).active;
        std::array::from_fn(|slot| {
            let id = (flags & slot_mask(slot)).trailing_zeros() as usize;
            (id < COUNT && available(id)).then_some(id)
        })
    }

    fn order(&self, key: u32) -> Option<(usize, &'static Way, usize)> {
        let id = (key & 255) as usize;
        if key & 0xffff_0000 != BASE || id >= COUNT || !available(id) {
            return None;
        }
        let h = (key >> 8 & 255) as usize;
        let w = WAYS.get(h)?;
        (eligible(w, id) || (w.key == VICE_SEVEN_CONDO && self.of(w.key).has(id)))
            .then_some((h, w, id))
    }

    pub fn button(&self, cfg: &Config<'_>, way: usize, id: usize, sight: &Sight) -> Button {
        let Some((_, w, _)) = self.order(action(way, id)) else {
            return Button::Hidden;
        };
        if !sight.ready || !(sight.owned)(w.key) {
            return Button::Hidden;
        }
        let pets = self.of(w.key);
        let cost = cost(cfg, id, sight.free);
        if pets.selected(id) {
            Button::AtHome
        } else if self.pending.is_some_and(|p| p.key == action(way, id)) {
            Button::Pending
        } else if pets.has(id) {
            Button::Switch
        } else if cost == 0 {
            Button::Free
        } else {
            Button::Price(cost)
        }
    }

    /// A phone button pressed; served by the next `tick`.
    pub fn ask(&mut self, key: u32, sight: &Sight) -> Option<Status> {
        let (h, w, _) = self.order(key)?;
        if !sight.ready || !(sight.owned)(w.key) {
            return Some(Status::BuyFirst(h));
        }
        if self.pending.is_some() {
            return Some(Status::Pending);
        }
        self.pending = Some(Order {
            key,
            generation: sight.generation,
        });
        None
    }

    /// Serve the pending order: charge (new animals only), select, and switch the fixture
    /// group of an original pet or a perched bird on.
    pub fn tick(
        &mut self,
        cfg: &Config<'_>,
        sight: &Sight,
        wallet: &mut Wallet,
        fixtures: &mut Fixtures,
    ) -> Option<Status> {
        let order = self.pending.take()?;
        if !sight.ready || order.generation != sight.generation {
            return None;
        }
        let (way, w, id) = self.order(order.key)?;
        let mut pets = self.of(w.key);
        if !(sight.owned)(w.key) || pets.selected(id) {
            return None;
        }
        if !sight.care_ready {
            return Some(Status::CareUnavailable);
        }
        if !pets.has(id) && cost(cfg, id, sight.free) != 0 {
            let name = pandamart_core::TABLE[SPECIES[id].price as usize].key;
            if let Err(why) = wallet.charge(cfg, name) {
                return Some(Status::NotBought { id, why });
            }
        }
        pets.select(id);
        self.set(w.key, pets);
        let slot = SPECIES[id].slot;
        if id < LEGACY.len() || slot == 0 {
            fixtures.set(w.key, LEGACY[slot], true);
        }
        Some(Status::NowAt { id, way })
    }

    /// `pets <home> <owned> <active>` lines for the host's save.
    pub fn save_lines(&self) -> Vec<String> {
        self.homes
            .iter()
            .filter(|h| h.1.owned != 0)
            .map(|(h, p)| format!("pets {h:08x} {:x} {:x}", p.owned, p.active))
            .collect()
    }

    /// A save read. Restore the homes core's fixtures first: a home without a `pets` line
    /// takes the animals its original fixture groups say.
    pub fn restore(&mut self, lines: &[String], fixtures: &Fixtures) {
        self.homes.clear();
        self.pending = None;
        for line in lines {
            let mut words = line.split_whitespace();
            if words.next() != Some("pets") {
                continue;
            }
            let (Some(h), Some(mask), Some(on), None) =
                (words.next(), words.next(), words.next(), words.next())
            else {
                continue;
            };
            let (Ok(h), Ok(mask), Ok(on)) = (
                u32::from_str_radix(h, 16),
                u64::from_str_radix(mask, 16),
                u64::from_str_radix(on, 16),
            ) else {
                continue;
            };
            if let Some(w) = WAYS.iter().find(|w| w.key == h && is_home(w)) {
                self.set(h, decode(w, mask, on));
            }
        }
        for w in WAYS.iter().filter(|w| is_home(w)) {
            if self.homes.iter().any(|h| h.0 == w.key) {
                continue;
            }
            let mut pets = Animals::default();
            for (id, group) in LEGACY.iter().enumerate() {
                if supports(w, id) && fixtures.has(w.key, group) {
                    pets.select(id);
                }
            }
            if pets.owned != 0 {
                self.set(w.key, pets);
            }
        }
    }
}

/// The price of a new animal at one home.
pub fn cost(cfg: &Config<'_>, id: usize, free: bool) -> u32 {
    let prices = if free { Prices::Free } else { Prices::Normal };
    prices
        .quote(cfg, pandamart_core::TABLE[SPECIES[id].price as usize].key)
        .unwrap_or(0)
}
