// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
mod names;
mod roots;
use super::Live;
use pandamart_core::{Config, K, TABLE, VEHICLE_CAPACITY};
use pandamart_wallet::MuutatieAdapter;
use pandamart_wallet::Wallet;
use roots::ROOTS;
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum Group {
    Cars,
    Bikes,
    Trucks,
    Boats,
    Helicopters,
    Planes,
    Other,
    Vehicles,
    Garages,
    Homes,
    Businesses,
    Empire,
    Bribes,
    Guards,
    Transport,
    Medical,
    Dealer,
    Predators,
    Birds,
    Cats,
    Dogs,
    Reptiles,
    Exotics,
}
use Group::*;
impl Group {
    pub fn name(self) -> &'static str {
        match self {
            Cars => "Cars",
            Bikes => "Motorcycles & bicycles",
            Trucks => "Trucks, vans & service",
            Boats => "Boats",
            Helicopters => "Helicopters",
            Planes => "Planes",
            Other => "Other",
            Vehicles => "My Vehicles",
            Garages => "Garages",
            Homes => "Homes",
            Businesses => "Businesses",
            Empire => "Empire",
            Bribes => "Bribes",
            Guards => "Bodyguards",
            Transport => "Private transport",
            Medical => "Medical cover",
            Dealer => "Arms dealer",
            Predators => "Predators",
            Birds => "Birds",
            Cats => "Cats",
            Dogs => "Dogs",
            Reptiles => "Reptiles",
            Exotics => "Exotics",
        }
    }
}
pub struct Tab {
    pub name: &'static str,
    pub groups: &'static [Group],
}
// on_tab filters in first-detail order, not TABS membership order.
pub const TABS: [Tab; 8] = [
    Tab {
        name: "Vehicles",
        groups: &[
            Cars,
            Bikes,
            Trucks,
            Boats,
            Helicopters,
            Planes,
            Other,
            Vehicles,
        ],
    },
    Tab {
        name: "Homes",
        groups: &[Garages, Homes],
    },
    Tab {
        name: "Businesses",
        groups: &[Businesses],
    },
    Tab {
        name: "Drugs",
        groups: &[Empire],
    },
    Tab {
        name: "Bribes",
        groups: &[Bribes],
    },
    Tab {
        name: "Guards",
        groups: &[Guards],
    },
    Tab {
        name: "Services",
        groups: &[Transport, Medical, Dealer],
    },
    Tab {
        name: "Pets",
        groups: &[Predators, Birds, Cats, Dogs, Reptiles, Exotics],
    },
];
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Item {
    pub key: u32,
    pub name: &'static str,
    pub group: Group,
    pub product: Option<&'static str>,
    pub price: Option<u32>,
    pub count: usize,
    pub(crate) valet: Option<u32>,
}

pub(crate) fn product(k: K) -> &'static str {
    TABLE[k as usize].key
}

pub(crate) trait Owned {
    fn units(&self, k: &str) -> usize;
}
impl<A: MuutatieAdapter> Owned for Wallet<A> {
    fn units(&self, k: &str) -> usize {
        self.count(k)
    }
}

/// One immutable snapshot: no order changes between quoting and displaying a page.
/// Build on catalogue/ledger change, not during input or redraw.
pub struct Shop<'a> {
    pub(crate) cfg: &'a Config<'a>,
    pub(crate) ledger: &'a dyn Owned,
    pub(crate) live: Live<'a>,
    pub profile: u64,
    names: std::collections::BTreeMap<u32, String>,
    items: Vec<Item>,
    priced: Vec<usize>,
    pub(crate) business: bool,
}
impl<'a> Shop<'a> {
    pub fn new<A: MuutatieAdapter>(
        cfg: &'a Config<'a>,
        wallet: &'a Wallet<A>,
        live: Live<'a>,
    ) -> Self {
        let mut items = Vec::with_capacity(ROOTS.len() + VEHICLE_CAPACITY);
        for &(key, group, name, k) in ROOTS {
            let product = k.map(product);
            items.push(Item {
                key,
                group,
                name,
                product,
                price: product.and_then(|k| cfg.price(k)),
                count: product.map_or(0, |p| wallet.count(p)),
                valet: None,
            });
        }
        let owns = |g| items.iter().any(|i| i.group == g && i.count > 0);
        let business = owns(Businesses);
        let show_empire = business || owns(Empire);
        // The valet key uses original file order, NOT the alphabetised Config slots.
        for (i, line) in include_str!("../../src/vehicles.tsv").lines().enumerate() {
            let (id, model) = line.split_once('\t').expect("bundled TSV");
            let key = u32::from_str_radix(id.trim_start_matches("0x"), 16).expect("bundled spec");
            let Some(price) = cfg.price(model) else {
                continue;
            };
            items.push(Item {
                key,
                group: roots::vehicle(model),
                name: model,
                product: Some(model),
                price: Some(price),
                count: wallet.count(model),
                valet: Some(0x5641_0000 + i as u32),
            });
        }
        let names = names::resolve(&items, live.names);
        items.retain(|i| (show_empire || i.group != Empire) && !live.hidden.contains(&i.key));
        let fixed = |g| matches!(g, Empire | Guards);
        items.sort_by(|a, b| {
            a.group.cmp(&b.group).then_with(|| {
                if fixed(a.group) {
                    return core::cmp::Ordering::Equal;
                }
                names
                    .get(&a.key)
                    .map_or(a.name, String::as_str)
                    .bytes()
                    .map(|b| b.to_ascii_lowercase())
                    .cmp(
                        names
                            .get(&b.key)
                            .map_or(b.name, String::as_str)
                            .bytes()
                            .map(|b| b.to_ascii_lowercase()),
                    )
            })
        });
        let mut priced: Vec<_> = (0..items.len()).collect();
        priced.sort_unstable_by_key(|&n| {
            let i = items[n];
            (
                i.group,
                if fixed(i.group) {
                    0
                } else {
                    i.price.unwrap_or(u32::MAX)
                },
                n,
            )
        });
        Self {
            cfg,
            ledger: wallet,
            live,
            profile: wallet.profile(),
            names,
            items,
            priced,
            business,
        }
    }
    /// Resolved listing text, independent of the model/product string.
    pub fn title(&self, key: u32) -> Option<&str> {
        Some(
            self.names
                .get(&key)
                .map_or(self.item(key)?.name, String::as_str),
        )
    }
    pub fn item(&self, key: u32) -> Option<&Item> {
        self.items.iter().find(|i| i.key == key)
    }
    pub fn groups(&self, tab: usize) -> impl Iterator<Item = Group> + '_ {
        TABS.get(tab)
            .into_iter()
            .flat_map(|t| t.groups.iter().copied())
            .filter(|&g| self.list(g, false).len() != 0)
    }
    pub fn list(&self, group: Group, by_price: bool) -> impl ExactSizeIterator<Item = &Item> + '_ {
        let first = self.items.partition_point(|i| i.group < group);
        let end = self.items.partition_point(|i| i.group <= group);
        (first..end).map(move |n| &self.items[if by_price { self.priced[n] } else { n }])
    }
}
