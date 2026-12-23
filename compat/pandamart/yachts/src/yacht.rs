//! The two yachts, their crew roles, deck packs, berths and the frame geometry of shopyacht.rs.
use pandamart_core::K;
use pandamart_vehicles::model_key;

pub type Point = [f32; 3];

/// Catalogue keys of the crew rows: `0x5943_0000 | yacht << 8 | low`.
pub const KEY_BASE: u32 = 0x5943_0000;
const KEY_MASK: u32 = 0xffff_0000;
pub const CREW_PAGE: u32 = 0xff;
pub const DECK_PAGE: u32 = 0xfe;
pub const PACK_BASE: u32 = 0x10;

/// A yacht: its model, catalogue key, shop name, price setting, the crew's deck spots in its
/// frame (forward, right, a standing ped's root above the origin, turn from the bow in degrees),
/// one per role in [`ROLES`] order, and where the player is put aboard.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Yacht {
    pub model: &'static str,
    pub key: u32,
    pub name: &'static str,
    pub price: K,
    pub spots: [[f32; 4]; 3],
    pub board: [f32; 3],
}

impl Yacht {
    pub fn model_key(self) -> u64 {
        model_key(self.model)
    }
    pub fn price(self, cfg: &pandamart_core::Config<'_>) -> Option<u32> {
        cfg.price(self.model)
    }
    /// The world point of a place in the yacht's frame (forward, right, up) at `origin` with
    /// `heading` in radians (0 north, counter-clockwise).
    pub fn on(self, origin: Point, heading: f32, place: [f32; 3]) -> Point {
        on_boat(origin, heading, place)
    }
}

pub const YACHTS: [Yacht; 2] = [
    Yacht {
        model: "yakuruna",
        key: 0xd7be_a08e,
        name: "Yakuruna yacht",
        price: K::YACHT_YAKURUNA,
        // design\yacht-decks.txt: the foredeck, the cockpit's aft end, the aft deck's port side.
        spots: [
            [11.6, 0.0, 2.97, 180.0],
            [-7.5, 0.0, 3.12, 0.0],
            [-7.8, -1.75, 3.12, 270.0],
        ],
        board: [-6.4, 0.6, 3.2],
    },
    Yacht {
        model: "dibnah",
        key: 0x20be_ddd0,
        name: "Dibnah yacht",
        price: K::YACHT_DIBNAH,
        // the foredeck, the after deck, the swim platform.
        spots: [
            [10.25, 0.0, 2.77, 180.0],
            [-7.4, 1.25, 2.42, 180.0],
            [-11.75, 0.0, 1.52, 180.0],
        ],
        board: [-6.4, -0.5, 2.5],
    },
];

/// A crew role: name, ped model and price setting.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Role {
    pub name: &'static str,
    pub model: &'static str,
    pub price: K,
}

pub const ROLES: [Role; 3] = [
    Role {
        name: "Deckhand",
        model: "cmp_hotel_m_00",
        price: K::YACHT_DECKHAND,
    },
    Role {
        name: "Bartender",
        model: "cs_hotel_bartender",
        price: K::YACHT_BARTENDER,
    },
    Role {
        name: "Steward",
        model: "s_f_x_aa_barstaffformal_00",
        price: K::YACHT_STEWARD,
    },
];
pub const BARTENDER: usize = 1;

/// A berth: its name, where the yacht lies (x, y, heading in degrees) in open water clear of
/// jetties, and where the player waits while it settles (a jetty near it), if anywhere.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Berth {
    pub name: &'static str,
    pub boat: [f32; 3],
    pub wait: Option<[f32; 4]>,
}

/// Run 651's berth steps: no jetty within 40 m, depth 4.1-4.3 m against a draft of 1.8-2.3 m.
pub const BERTHS: [Berth; 2] = [
    Berth {
        name: "Dalton Island marina",
        boat: [-1092.30, -2292.80, 0.0],
        wait: Some([-1104.19, -2297.34, 2.4, 30.0]),
    },
    Berth {
        name: "open water off the Keys",
        boat: [-2164.20, -5985.00, 90.0],
        wait: None,
    },
];

/// How long after a move the player is put aboard again (the hull settles first).
pub const BOARD_AFTER_MS: u64 = 4000;
/// Settle checks after a move, from shopyacht.rs's `due` table.
pub const SETTLE_CHECKS_MS: [u64; 3] = [5_000, 15_000, 30_000];
/// A settle whose hull vanished is kept this long, then dropped.
pub const SETTLE_LOST_MS: u64 = 15_000;
/// Crew and decor are made within [`CREW_NEAR`] of the yacht and let go beyond [`CREW_FAR`].
pub const CREW_NEAR: f32 = 80.0;
pub const CREW_FAR: f32 = 160.0;
/// Search radius for the live yacht and fresh personal deliveries.
pub const DELIVERY_NEAR: f32 = 250.0;
/// A hull held at a far berth is let go within this of it.
pub const HOLD_NEAR: f32 = 200.0;
/// The bartender's drink line reaches this far (flat).
pub const DRINK_NEAR: f32 = 2.0;
/// The deck may rock this much (metres up or down) and the line still counts as beside him.
pub const DRINK_ROCK: f32 = 2.5;
/// The world is scanned once per second.
pub const SCAN_MS: u64 = 1000;
/// A crew creation older than this is taken as failed.
pub const CREW_TASK_MS: u64 = 30_000;
/// A notice is shown for this long once first offered.
pub const NOTICE_MS: u64 = 6000;
/// A drink's notice lasts this long.
pub const DRINK_NOTICE_MS: u64 = 4000;
/// A yacht of his model on a berth's very spot (3 m) is his; after our own move, within 25 m.
pub const ON_SPOT_M: f32 = 3.0;
pub const SETTLE_NEAR_M: f32 = 25.0;
/// A surveyed berth is preferred only within this of the player.
pub const BERTH_PREFER_M: f32 = 100.0;

/// A deck pack: name and price setting.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Pack {
    pub name: &'static str,
    pub price: K,
}

pub const PACKS: [Pack; 3] = [
    Pack {
        name: "Sun deck",
        price: K::YACHT_SUN_DECK,
    },
    Pack {
        name: "Dining table",
        price: K::YACHT_DINING_TABLE,
    },
    Pack {
        name: "Lounge table",
        price: K::YACHT_LOUNGE_TABLE,
    },
];

/// One prop of a pack on a yacht: its pack, model, place in the yacht's frame (x right,
/// y forward, z the deck's height) and heading from the bow.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct DeckProp {
    pub pack: usize,
    pub model: &'static str,
    pub place: [f32; 3],
    pub heading: f32,
}

/// The packs' props per yacht (design\yacht-decks.txt on run 653's deck maps).
pub const DECKS: [&[DeckProp]; 2] = [
    &[
        DeckProp {
            pack: 0,
            model: "mint_yacht_sunbed_01a",
            place: [-0.15, 8.40, 2.50],
            heading: 90.0,
        },
        DeckProp {
            pack: 0,
            model: "mint_yacht_sunbed_01a",
            place: [-0.75, -5.50, 4.45],
            heading: 90.0,
        },
        DeckProp {
            pack: 1,
            model: "mint_yacht_dining_table_01a",
            place: [0.0, -5.10, 2.20],
            heading: 90.0,
        },
        DeckProp {
            pack: 2,
            model: "mint_yacht_coffee_table_01d",
            place: [0.0, -5.10, 2.20],
            heading: 90.0,
        },
    ],
    &[
        DeckProp {
            pack: 0,
            model: "mint_yacht_sunbed_01a",
            place: [1.05, -6.25, 3.95],
            heading: 0.0,
        },
        DeckProp {
            pack: 0,
            model: "mint_yacht_sunbed_01a",
            place: [1.05, -8.15, 3.95],
            heading: 0.0,
        },
        DeckProp {
            pack: 0,
            model: "mint_yacht_coffee_table_01b",
            place: [-1.10, -8.55, 3.95],
            heading: 0.0,
        },
        DeckProp {
            pack: 2,
            model: "mint_yacht_coffee_table_01d",
            place: [0.0, 7.65, 2.10],
            heading: 0.0,
        },
    ],
];

/// Packs that share one spot on a yacht: buying one takes the other out.
pub const SHARED: [(usize, usize, usize); 1] = [(0, 1, 2)];

pub fn has_pack(y: usize, p: usize) -> bool {
    DECKS.get(y).is_some_and(|d| d.iter().any(|x| x.pack == p))
}

pub fn shared(y: usize, p: usize) -> Option<usize> {
    SHARED
        .iter()
        .find(|s| s.0 == y && (s.1 == p || s.2 == p))
        .map(|s| if s.1 == p { s.2 } else { s.1 })
}

/// The props of a bought pack on a yacht.
pub fn props(y: usize, p: usize) -> impl Iterator<Item = &'static DeckProp> {
    DECKS[y].iter().filter(move |d| d.pack == p)
}

pub fn is_ours(key: u32) -> bool {
    key & KEY_MASK == KEY_BASE
}

pub fn is_crew_page(key: u32) -> bool {
    is_ours(key) && key & 0xff == CREW_PAGE
}

pub fn is_deck_page(key: u32) -> bool {
    is_ours(key) && key & 0xff == DECK_PAGE
}

pub fn yacht_of(key: u32) -> Option<&'static Yacht> {
    YACHTS.iter().find(|y| y.key == key)
}

pub fn key(yacht: usize, low: u32) -> u32 {
    KEY_BASE | (yacht as u32) << 8 | low
}

/// What a row of ours is: a yacht's Crew page, its Deck page, a crew role or a deck pack.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Item {
    CrewPage,
    DeckPage,
    Role(usize),
    Pack(usize),
}

pub fn parts(key: u32) -> Option<(usize, Item)> {
    if !is_ours(key) {
        return None;
    }
    let y = (key >> 8 & 0xff) as usize;
    YACHTS.get(y)?;
    match key & 0xff {
        CREW_PAGE => Some((y, Item::CrewPage)),
        DECK_PAGE => Some((y, Item::DeckPage)),
        r if (r as usize) < ROLES.len() => Some((y, Item::Role(r as usize))),
        p if (PACK_BASE..PACK_BASE + PACKS.len() as u32).contains(&p)
            && has_pack(y, (p - PACK_BASE) as usize) =>
        {
            Some((y, Item::Pack((p - PACK_BASE) as usize)))
        }
        _ => None,
    }
}

/// The price setting of a purchasable row; pages have none.
pub fn setting(item: Item) -> Option<K> {
    match item {
        Item::Role(r) => Some(ROLES[r].price),
        Item::Pack(p) => Some(PACKS[p].price),
        _ => None,
    }
}

/// The catalogue rows: each yacht's Crew page and roles, its Deck page and packs, in v7 order.
pub fn rows() -> Vec<(u32, Item, usize)> {
    let mut v = Vec::new();
    for (i, _) in YACHTS.iter().enumerate() {
        v.push((key(i, CREW_PAGE), Item::CrewPage, i));
        for r in 0..ROLES.len() {
            v.push((key(i, r as u32), Item::Role(r), i));
        }
        v.push((key(i, DECK_PAGE), Item::DeckPage, i));
        for p in 0..PACKS.len() {
            if has_pack(i, p) {
                v.push((key(i, PACK_BASE + p as u32), Item::Pack(p), i));
            }
        }
    }
    v
}

/// The model keys of the yachts as the vehicle pool holds them.
pub fn models() -> Vec<u64> {
    YACHTS.iter().map(|y| y.model_key()).collect()
}

/// Flat distance (x, y).
pub fn flat(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

/// Distance in three axes.
pub fn dist(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2) + (a[2] - b[2]).powi(2)).sqrt()
}

/// A point of a hull's frame (forward, right, up) in the world: `heading` in radians, 0 north,
/// counter-clockwise (GET_ENTITY_HEADING).
pub fn on_boat(o: Point, h: f32, p: [f32; 3]) -> Point {
    let (fw, rt) = ([-h.sin(), h.cos()], [h.cos(), h.sin()]);
    [
        o[0] + fw[0] * p[0] + rt[0] * p[1],
        o[1] + fw[1] * p[0] + rt[1] * p[1],
        o[2] + p[2],
    ]
}
