//! Fixtures a home's owner buys in PandaMart (shoppacks.rs): a pack is one of the home's
//! switchable fixture groups with a price and a line of text. An owned home's page has a
//! "Customize" button (a catalogue row whose parent is the home) that opens the home's packs.
//! The rows are listed only while the home is owned. Buying charges through the wallet, then
//! the group is switched on: the props appear at once if he is inside, the per-save state
//! keeps them.
use crate::fixture::{FIXTURE_GROUPS, Fixtures, group_bit};
use crate::staff;
use crate::way::*;
use crate::way::{Kind, WAYS, Way, class_of, is_home, motel, upper_home, way_of};
use crate::*;
use pandamart_core::{Config, TABLE};
use pandamart_wallet::Wallet;

/// The packs' catalogue keys: 0x5041_0000 | home's way index << 8 | the group's bit.
pub const KEY_BASE: u32 = 0x5041_0000;
const KEY_MASK: u32 = 0xffff_0000;
/// The low byte of a home's Customize row.
pub const CUSTOMIZE: u8 = 0xff;

/// A pack: its group, its name in the app, one line of fact, the price settings by class
/// (budget, mid, upper, luxury; none: no charge), and the group it needs first.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Pack {
    pub group: &'static str,
    pub name: &'static str,
    pub about: &'static str,
    pub prices: Option<[pandamart_core::K; 4]>,
    pub needs: Option<&'static str>,
}

use pandamart_core::K::*;

/// UPGRADES.md's table; the 53 lb kettlebell is a second purchase at two thirds of the pair's
/// price; the shower at the fridge's. The garage packs: one price in every class.
pub const PACKS: [Pack; 16] = [
    Pack {
        group: "fridge",
        name: "Fridge",
        about: "A fridge with food in it. Hold Y at it to eat: {meal} pass and your health fills up.",
        prices: Some([FRIDGE_BUDGET, FRIDGE_MID, FRIDGE_UPPER, FRIDGE_LUXURY]),
        needs: None,
    },
    Pack {
        group: "shower",
        name: "Shower",
        about: "A shower. Hold Y in it to get clean: {shower} pass.",
        prices: Some([SHOWER_BUDGET, SHOWER_MID, SHOWER_UPPER, SHOWER_LUXURY]),
        needs: None,
    },
    Pack {
        group: "workout:kettlebell",
        name: "Kettlebell",
        about: "A 35 lb kettlebell. Press Y at it for the game's kettlebell swings.",
        prices: Some([
            KETTLEBELL_BUDGET,
            KETTLEBELL_MID,
            KETTLEBELL_UPPER,
            KETTLEBELL_LUXURY,
        ]),
        needs: None,
    },
    Pack {
        group: "workout:kettlebell2",
        name: "53 lb kettlebell",
        about: "A 53 lb kettlebell beside the first. Press Y at it for heavier swings.",
        prices: Some([
            KETTLEBELL2_BUDGET,
            KETTLEBELL2_MID,
            KETTLEBELL2_UPPER,
            KETTLEBELL2_LUXURY,
        ]),
        needs: Some("workout:kettlebell"),
    },
    Pack {
        group: "workout:treadmill",
        name: "Treadmill",
        about: "A treadmill. Press Y at it to run.",
        prices: Some([
            TREADMILL_BUDGET,
            TREADMILL_MID,
            TREADMILL_UPPER,
            TREADMILL_LUXURY,
        ]),
        needs: None,
    },
    Pack {
        group: "workout:bench",
        name: "Bench press",
        about: "A weight bench with a barbell. Press Y at it to bench press.",
        prices: Some([BENCH_BUDGET, BENCH_MID, BENCH_UPPER, BENCH_LUXURY]),
        needs: None,
    },
    Pack {
        group: "snacks",
        name: "Snack machine",
        about: "The gym's WORK BAR machine, with the game's own menu.",
        prices: Some([SNACKS_BUDGET, SNACKS_MID, SNACKS_UPPER, SNACKS_LUXURY]),
        needs: None,
    },
    Pack {
        group: "tv",
        name: "TV",
        about: "A TV on a stand.",
        prices: Some([TV_BUDGET, TV_MID, TV_UPPER, TV_LUXURY]),
        needs: None,
    },
    Pack {
        group: "wardrobe",
        name: "Wardrobe",
        about: "A wardrobe for the bedroom.",
        prices: Some([
            WARDROBE_BUDGET,
            WARDROBE_MID,
            WARDROBE_UPPER,
            WARDROBE_LUXURY,
        ]),
        needs: None,
    },
    Pack {
        group: "decor",
        name: "Rugs and plants",
        about: "Rugs and plants for the rooms. No charge.",
        prices: None,
        needs: None,
    },
    Pack {
        group: "garage:storage",
        name: "Steel shelf",
        about: "A five-level steel shelf in the corner. Clears the boxes and loose toolboxes.",
        prices: Some([GARAGE_SHELF; 4]),
        needs: None,
    },
    Pack {
        group: "garage:tools",
        name: "Tool cabinet",
        about: "A red tool cabinet with a socket set, a tool board with hand tools, and a trolley jack.",
        prices: Some([GARAGE_TOOLS; 4]),
        needs: None,
    },
    Pack {
        group: "garage:bench",
        name: "Bench vice and grinder",
        about: "A vice and a bench grinder on the workbench.",
        prices: Some([GARAGE_BENCH; 4]),
        needs: None,
    },
    Pack {
        group: "staff",
        name: "Housekeeper",
        about: "A housekeeper, on hand whenever you are home. Hold Y beside her for a meal: {meal} pass and your health fills up.",
        prices: Some([
            HOUSEKEEPER_MID,
            HOUSEKEEPER_MID,
            HOUSEKEEPER_UPPER,
            HOUSEKEEPER_LUXURY,
        ]),
        needs: None,
    },
    Pack {
        group: "staff:cook",
        name: "Cook",
        about: "A cook, in the kitchen whenever you are home. Hold Y beside him for a meal: {meal} pass and your health fills up.",
        prices: Some([COOK; 4]),
        needs: None,
    },
    Pack {
        group: "staff:butler",
        name: "Butler",
        about: "Hold Y beside him in the gym for a meal and a clean-up. In {meal}, your health and stamina fill up and he reports takings awaiting collection.",
        prices: Some([BUTLER; 4]),
        needs: None,
    },
];

/// A garage's free decor (UPGRADES.md: the garage poster).
pub const GARAGE_DECOR: Pack = Pack {
    group: "decor",
    name: "Garage poster",
    about: "A poster above the shelf corner. No charge.",
    prices: None,
    needs: None,
};

/// The motels' staff: room service (design\\STAFF.md), at a budget price.
pub const ROOM_SERVICE_PACK: Pack = Pack {
    group: "staff",
    name: "Room service",
    about: "Room service, brought by a housekeeper while you are in. Hold Y beside her for a meal: {meal} pass and your health fills up.",
    prices: Some([pandamart_core::K::ROOM_SERVICE; 4]),
    needs: None,
};

/// The housekeeper's text while the home's cook is hired (STAFF.md).
pub const TIDY_ABOUT: &str = "A housekeeper who keeps the rooms tidy whenever you are home.";

/// The current offers: the workout equipment a home sells by its class. Keep legacy paid
/// fixtures in saves; these also decide which new purchases are available.
pub fn gym_offer(home: u32, group: &str) -> bool {
    match group {
        "workout:kettlebell" => true,
        "workout:treadmill" => class_of(home) != Class::Budget,
        "workout:bench" | "workout:kettlebell2" => upper_home(home),
        _ => false,
    }
}

/// Only advertise a mod-created exercise if the gym is available this session.
pub fn gym_unavailable(group: &str, gym_ready: bool) -> bool {
    matches!(
        group,
        "workout:kettlebell"
            | "workout:kettlebell2"
            | "workout:treadmill"
            | "workout:bench"
            | "ship:gym"
    ) && !gym_ready
}

pub fn pack(group: &str) -> Option<&'static Pack> {
    PACKS.iter().find(|p| p.group == group)
}

/// A garage (no mod-made home) whose room table has groups.
pub fn is_garage(key: u32) -> bool {
    WAYS.iter()
        .any(|w| w.key == key && !is_home(w) && w.kind == Kind::Garage)
}

/// The pack of `group` as `home` sells it (a garage's decor is its poster).
pub fn pack_in(home: u32, group: &str) -> Option<&'static Pack> {
    if group.starts_with("workout:") && !gym_offer(home, group) {
        return None;
    }
    if group == "staff:butler" && !staff::has_place(home, group) {
        return None;
    }
    if group == "decor" && is_garage(home) {
        return Some(&GARAGE_DECOR);
    }
    if group == "staff" && motel(home) {
        return Some(&ROOM_SERVICE_PACK);
    }
    pack(group)
}

/// A way whose packs are sold: a mod-made home, or a garage with groups.
pub fn sells(w: &Way, fixtures: &Fixtures) -> bool {
    is_home(w) || (w.kind == Kind::Garage && !fixtures.groups_of(w.key).is_empty())
}

fn way(i: usize, fixtures: &Fixtures) -> Option<&'static Way> {
    WAYS.get(i).filter(|w| sells(w, fixtures))
}

pub fn key(way: usize, bit: u8) -> u32 {
    KEY_BASE | (way as u32) << 8 | u32::from(bit)
}

pub fn is_ours(key: u32) -> bool {
    key & KEY_MASK == KEY_BASE
}

/// The home of a Customize row's key.
pub fn customize_home(key: u32, fixtures: &Fixtures) -> Option<&'static Way> {
    (is_ours(key) && key & 0xff == u32::from(CUSTOMIZE))
        .then(|| way((key >> 8 & 0xff) as usize, fixtures))
        .flatten()
}

/// Whether row `key` (a Customize row or a pack) is a home's Customize row.
pub fn is_customize(key: u32, fixtures: &Fixtures) -> bool {
    customize_home(key, fixtures).is_some()
}

/// Whether row `key` belongs to a garage: the phone then shows it under Garages, not Homes.
pub fn of_garage(key: u32, fixtures: &Fixtures) -> bool {
    customize_home(key, fixtures)
        .or_else(|| parts(key, fixtures).map(|p| p.0))
        .is_some_and(|w| is_garage(w.key))
}

/// The home and group of a pack's key (none for another module's key: the bodyguards' tiers
/// are not packs). Old phone requests can refer to equipment a home no longer sells.
pub fn parts(key: u32, fixtures: &Fixtures) -> Option<(&'static Way, &'static str)> {
    if !is_ours(key) {
        return None;
    }
    let w = way((key >> 8 & 0xff) as usize, fixtures)?;
    let group = FIXTURE_GROUPS.get((key & 0xff) as usize)?;
    if group.starts_with("pet:") {
        return None;
    }
    if group.starts_with("workout:")
        && (!gym_offer(w.key, group) || !fixtures.groups_of(w.key).contains(group))
    {
        return None;
    }
    Some((w, group))
}

/// A pack's text with `{meal}` and `{shower}` filled from the settings (shopconfig::fill).
/// Outside the tick.
pub fn fill(cfg: &Config<'_>, text: &str) -> String {
    text.replace(
        "{meal}",
        &count(crate::life::int(cfg, MEAL_MINUTES), "minute", "minutes"),
    )
    .replace(
        "{shower}",
        &count(crate::life::int(cfg, SHOWER_MINUTES), "minute", "minutes"),
    )
}

/// The price setting of a pack in a home (by class); none for the free decor.
pub fn setting(home: u32, p: &Pack) -> Option<&'static str> {
    p.prices
        .map(|k| TABLE[k[class_of(home) as usize] as usize].key)
}

/// The v7 quote of a pack in a home.
pub fn price(cfg: &Config<'_>, home: u32, p: &Pack) -> u32 {
    setting(home, p).and_then(|k| cfg.price(k)).unwrap_or(0)
}

/// The phone app's description of row `key`: the page it is a button of (a Customize row: its
/// home's; a pack: its home's Customize row), its name and its text. The text's `{meal}` and
/// `{shower}` are filled by the host from the settings (shopconfig::fill).
pub fn detail(row: u32, fixtures: &Fixtures) -> Option<(u32, &'static str, &'static str)> {
    if let Some(w) = customize_home(row, fixtures) {
        let text = if is_garage(w.key) {
            "Add to garage. What you buy is in place at once if you are inside, and stays with the garage."
        } else {
            "Add to home. What you buy is in place at once if you are inside, and stays with the home."
        };
        return Some((w.key, "Customize", text));
    }
    let (w, group) = parts(row, fixtures)?;
    let p = pack_in(w.key, group)?;
    let about = if group == "staff" && staff::cook_hired(w.key, fixtures) {
        TIDY_ABOUT
    } else {
        p.about
    };
    let i = way_of(w.key)?;
    Some((key(i, CUSTOMIZE), p.name, about))
}

/// What blocks buying `group` in `home` now, for the row: none, or the reason.
pub fn blocked(fixtures: &Fixtures, home: u32, p: &Pack, gym_ready: bool) -> Option<Blocked> {
    if gym_unavailable(p.group, gym_ready) {
        return Some(Blocked::GymUnavailable);
    }
    if let Some(n) = p.needs
        && !fixtures.has(home, n)
    {
        return Some(Blocked::NeedsFirst(group_bit(n)? as usize));
    }
    None
}

/// The live state of one row.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum State {
    /// A Customize page: `installed of total`.
    Page {
        done: usize,
        total: usize,
    },
    /// "Unavailable" (the gym is off this session).
    Unavailable(u32),
    /// "Installed" (the butler: "Hired").
    Installed {
        hired: bool,
    },
    /// The button shows the reason and the price.
    Blocked(Blocked, u32),
    Offer(u32),
    Paying,
}

/// The rows' live state (buttons on the homes' pages) and the keys to hide (packs of homes
/// not owned). `owned(key)` is the phone's last count.
pub fn live(
    fixtures: &Fixtures,
    cfg: &Config<'_>,
    owned: &dyn Fn(u32) -> bool,
    gym_ready: bool,
    paying: Option<u32>,
) -> (Vec<(u32, State)>, Vec<u32>) {
    let mut live = Vec::new();
    let mut hidden = Vec::new();
    for (i, w) in WAYS.iter().enumerate().filter(|(_, w)| sells(w, fixtures)) {
        let groups: Vec<&str> = fixtures
            .groups_of(w.key)
            .into_iter()
            .filter(|g| pack_in(w.key, g).is_some())
            .collect();
        if groups.is_empty() {
            continue;
        }
        let page = key(i, CUSTOMIZE);
        if !owned(w.key) {
            hidden.push(page);
            for group in &groups {
                if let Some(bit) = group_bit(group) {
                    hidden.push(key(i, bit));
                }
            }
            continue;
        }
        let all = groups.len();
        let have = groups.iter().filter(|g| fixtures.has(w.key, g)).count();
        live.push((
            page,
            State::Page {
                done: have,
                total: all,
            },
        ));
        for group in &groups {
            let Some(bit) = group_bit(group) else {
                continue;
            };
            let k = key(i, bit);
            let Some(p) = pack_in(w.key, group) else {
                continue;
            };
            let cost = price(cfg, w.key, p);
            let state = if paying == Some(k) {
                State::Paying
            } else if gym_unavailable(group, gym_ready) {
                State::Unavailable(cost)
            } else if fixtures.has(w.key, group) {
                State::Installed {
                    hired: *group == crate::staff::BUTLER,
                }
            } else if let Some(why) = blocked(fixtures, w.key, p, gym_ready) {
                State::Blocked(why, cost)
            } else {
                State::Offer(cost)
            };
            live.push((k, state));
        }
    }
    (live, hidden)
}

/// A purchase asked for and not yet paid, and one paid on a later tick.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub enum Buying {
    #[default]
    Idle,
    Asked(u32),
    Paying {
        number: u64,
        key: u32,
        price: u32,
    },
}

/// A purchase in progress (shoppacks.rs `State`): the app asks, the host's tick pays and
/// settles on later ticks of the same save generation.
#[derive(Default)]
pub struct Packs {
    generation: u64,
    buying: Buying,
}

/// A refusal of an ask.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Refusal {
    Unknown,
    NotOwned,
    Installed {
        way: usize,
        pack: usize,
    },
    NotBought {
        way: usize,
        pack: usize,
        why: Blocked,
    },
    Busy,
}

/// An accepted ask: what will be charged on the next tick.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Due {
    pub key: u32,
    pub way: usize,
    pub group: &'static str,
    pub pack: usize,
    pub price: u32,
}

/// A settled purchase.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Receipt {
    pub key: u32,
    pub way: usize,
    pub group: &'static str,
    pub pack: usize,
    pub price: u32,
    /// The wallet's transaction, when something was charged.
    pub number: Option<u64>,
}

impl Packs {
    pub fn buying(&self) -> Buying {
        self.buying
    }

    /// The shop's menu asked for row `key`: checked here, charged on the next tick. A
    /// Customize row lists the home's packs (a page, not a purchase).
    pub fn ask(
        &mut self,
        key: u32,
        fixtures: &Fixtures,
        cfg: &Config<'_>,
        owned: &dyn Fn(u32) -> bool,
        gym_ready: bool,
        generation: u64,
    ) -> Result<Option<Due>, Refusal> {
        if customize_home(key, fixtures).is_some() {
            return Ok(None);
        }
        let Some((w, group)) = parts(key, fixtures) else {
            return Err(Refusal::Unknown);
        };
        let Some(p) = pack_in(w.key, group) else {
            return Err(Refusal::Unknown);
        };
        let way = way_of(w.key).ok_or(Refusal::Unknown)?;
        let pack = PACKS
            .iter()
            .position(|x| x.group == p.group && x.name == p.name)
            .ok_or(Refusal::Unknown)?;
        if !owned(w.key) {
            return Err(Refusal::NotOwned);
        }
        if fixtures.has(w.key, group) {
            return Err(Refusal::Installed { way, pack });
        }
        if let Some(why) = blocked(fixtures, w.key, p, gym_ready) {
            return Err(Refusal::NotBought { way, pack, why });
        }
        if self.buying != Buying::Idle {
            return Err(Refusal::Busy);
        }
        self.generation = generation;
        self.buying = Buying::Asked(key);
        Ok(Some(Due {
            key,
            way,
            group,
            pack,
            price: price(cfg, w.key, p),
        }))
    }

    /// Starts an asked purchase: the wallet charges once (a free pack installs at once) and
    /// the receipt is settled on a later tick. A delayed ticket belongs to the save that
    /// ordered it.
    pub fn pay(
        &mut self,
        cfg: &Config<'_>,
        fixtures: &mut Fixtures,
        wallet: &mut Wallet,
        generation: u64,
    ) -> Result<Option<Receipt>, Error> {
        if self.generation != generation {
            self.buying = Buying::Idle;
            return Err(Error::Stale);
        }
        let Buying::Asked(key) = self.buying else {
            return Err(Error::Stale);
        };
        let (way, group, pack, _) = self.parts_of(key)?;
        let cost = price(cfg, WAYS[way].key, &PACKS[pack]);
        if cost == 0 {
            // The free pack switches on at once, as v7's pay does; nothing moves.
            fixtures.set(WAYS[way].key, group, true);
            self.buying = Buying::Idle;
            return Ok(Some(Receipt {
                key,
                way,
                group,
                pack,
                price: 0,
                number: None,
            }));
        }
        let name = setting(WAYS[way].key, &PACKS[pack]).ok_or(Error::Unknown)?;
        match wallet.charge(cfg, name) {
            Ok(tx) => {
                self.buying = Buying::Paying {
                    number: tx.number,
                    key,
                    price: cost,
                };
                Ok(None)
            }
            Err(e) => {
                self.buying = Buying::Idle;
                Err(Error::Payment(e))
            }
        }
    }

    /// Settles a paid purchase on a later tick of the same save: the group is switched on.
    pub fn settle(
        &mut self,
        fixtures: &mut Fixtures,
        generation: u64,
    ) -> Result<Option<Receipt>, Error> {
        if self.generation != generation {
            self.buying = Buying::Idle;
            return Err(Error::Stale);
        }
        let Buying::Paying { number, key, price } = self.buying else {
            return Ok(None);
        };
        let (way, group, pack, _) = self.parts_of(key)?;
        fixtures.set(WAYS[way].key, group, true);
        self.buying = Buying::Idle;
        Ok(Some(Receipt {
            key,
            way,
            group,
            pack,
            price,
            number: Some(number),
        }))
    }

    /// The text for the player after a settled purchase.
    pub fn status(&self, r: &Receipt) -> Status {
        if r.group == "staff:butler" {
            return Status::Butler {
                cost: r.number.map(|_| r.price),
            };
        }
        if r.number.is_some() {
            Status::Bought {
                pack: r.pack,
                way: r.way,
            }
        } else {
            Status::Added {
                pack: r.pack,
                way: r.way,
            }
        }
    }

    fn parts_of(&self, key: u32) -> Result<(usize, &'static str, usize, &'static Pack), Error> {
        let i = (key >> 8 & 0xff) as usize;
        let w = WAYS.get(i).ok_or(Error::Unknown)?;
        let group = FIXTURE_GROUPS
            .get((key & 0xff) as usize)
            .ok_or(Error::Unknown)?;
        let p = pack_in(w.key, group).ok_or(Error::Unknown)?;
        let pack = PACKS
            .iter()
            .position(|x| x.group == p.group && x.name == p.name)
            .ok_or(Error::Unknown)?;
        Ok((i, group, pack, p))
    }
}
