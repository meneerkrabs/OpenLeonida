//! The fourteen storefronts of shopbusiness v7 (business.rs `BUSINESSES`) with their upgrades
//! (shopupgrades.rs `BIZ_UPS`), in v7 settlement order.
// Data: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Point, joaat};
use pandamart_core::{K, TABLE};

#[derive(Clone, Copy, Debug)]
pub struct Upgrade {
    pub name: &'static str,
    pub what: &'static str,
    pub price: K,
}

#[derive(Clone, Copy, Debug)]
pub struct Store {
    pub key: u32,
    pub name: &'static str,
    pub kind: &'static str,
    /// Where the takings are collected: x, y, z and the heading to face.
    pub spot: [f32; 4],
    /// The map marker, when it is not the collection spot.
    pub blip: Option<Point>,
    pub label: u32,
    pub partnership: bool,
    pub price: K,
    pub per_day: K,
    /// Tier 1, tier 2 (needs tier 1), night safe.
    pub upgrades: [Upgrade; 3],
}

/// The wallet's ledger name of a setting.
pub fn setting(k: K) -> &'static str {
    TABLE[k as usize].key
}

/// The company pays a dividend and has no collection spot, upgrades or marker.
pub const COMPANY: usize = STORES.len();
pub const COMPANY_KEY: u32 = 0x504d_434f;

pub const STORES: [Store; 14] = [
    Store {
        key: joaat("larp_business_bump_and_grind_coffee"),
        name: "Bump & Grind Coffee",
        kind: "coffee shop",
        spot: [-1371.89, 786.62, 4.55, 30.0],
        blip: None,
        label: 0x4bf3_07af,
        partnership: false,
        price: K::BIZ_BUMP_PRICE,
        per_day: K::BIZ_BUMP_DAY,
        upgrades: [
            Upgrade {
                name: "Longer opening hours",
                what: "Opens two hours longer.",
                price: K::UP_BUMP_1,
            },
            Upgrade {
                name: "Pastry counter",
                what: "Sells pastries with the coffee.",
                price: K::UP_BUMP_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_BUMP_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_ron_car_wash_salton"),
        name: "RON Car Wash - Salton",
        kind: "car wash",
        spot: [-1986.52, 197.81, 3.35, 165.0],
        blip: None,
        label: 0x290b_13ef,
        partnership: false,
        price: K::BIZ_WASH_PRICE,
        per_day: K::BIZ_WASH_DAY,
        upgrades: [
            Upgrade {
                name: "Second wash bay",
                what: "Washes two cars at once.",
                price: K::UP_WASH_1,
            },
            Upgrade {
                name: "Detailing service",
                what: "Cleans cars inside as well.",
                price: K::UP_WASH_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_WASH_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_riverbank_waterside_bar"),
        name: "Riverbank Waterside Bar",
        kind: "bar",
        spot: [-1220.63, -125.60, 2.20, 285.0],
        blip: None,
        label: 0xa2d0_9ceb,
        partnership: false,
        price: K::BIZ_RIVERBANK_PRICE,
        per_day: K::BIZ_RIVERBANK_DAY,
        upgrades: [
            Upgrade {
                name: "Terrace seating",
                what: "Tables on the waterside terrace.",
                price: K::UP_RIVERBANK_1,
            },
            Upgrade {
                name: "Happy hour",
                what: "Cheap drinks at six, more guests all night.",
                price: K::UP_RIVERBANK_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_RIVERBANK_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_the_rusty_anchor"),
        name: "The Rusty Anchor",
        kind: "Keys bar",
        spot: [-2245.72, -5276.69, 3.64, 15.0],
        blip: None,
        label: 0x4d22_8969,
        partnership: false,
        price: K::BIZ_ANCHOR_PRICE,
        per_day: K::BIZ_ANCHOR_DAY,
        upgrades: [
            Upgrade {
                name: "Live music nights",
                what: "A band on Friday and Saturday.",
                price: K::UP_ANCHOR_1,
            },
            Upgrade {
                name: "Seafood kitchen",
                what: "Serves food from the catch.",
                price: K::UP_ANCHOR_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_ANCHOR_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_vice_auto_customs"),
        name: "Vice Auto Customs",
        kind: "car tuning shop",
        spot: [-1618.10, 397.96, 3.35, 210.0],
        blip: None,
        label: 0x4af2_946e,
        partnership: false,
        price: K::BIZ_CUSTOMS_PRICE,
        per_day: K::BIZ_CUSTOMS_DAY,
        upgrades: [
            Upgrade {
                name: "Second lift",
                what: "Works on two cars at once.",
                price: K::UP_CUSTOMS_1,
            },
            Upgrade {
                name: "Paint booth",
                what: "Paints cars in house.",
                price: K::UP_CUSTOMS_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_CUSTOMS_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_the_vault"),
        name: "The Vault",
        kind: "nightclub",
        spot: [-785.22, 487.56, 3.43, 0.0],
        blip: None,
        label: 0x142b_7313,
        partnership: false,
        price: K::BIZ_VAULT_PRICE,
        per_day: K::BIZ_VAULT_DAY,
        upgrades: [
            Upgrade {
                name: "Guest DJs",
                what: "A known DJ every weekend.",
                price: K::UP_VAULT_1,
            },
            Upgrade {
                name: "VIP tables",
                what: "Bottle service at reserved tables.",
                price: K::UP_VAULT_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_VAULT_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_delights_cabaret"),
        name: "Delights Cabaret",
        kind: "strip club",
        spot: [-6373.50, 3575.50, 7.72, 90.0],
        blip: Some([-6361.54, 3588.88, 8.0]),
        label: 0x263e_0d6a,
        partnership: false,
        price: K::BIZ_CABARET_PRICE,
        per_day: K::BIZ_CABARET_DAY,
        upgrades: [
            Upgrade {
                name: "Second stage",
                what: "A second stage in the back room.",
                price: K::UP_CABARET_1,
            },
            Upgrade {
                name: "Champagne room",
                what: "A private room for big spenders.",
                price: K::UP_CABARET_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_CABARET_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_dynamix_fitness"),
        name: "Dynamix Fitness",
        kind: "gym partnership",
        spot: [-372.50, 1510.60, 2.95, 260.0],
        blip: None,
        label: 0xa5d2_a9d0,
        partnership: true,
        price: K::BIZ_DYNAMIX_PRICE,
        per_day: K::BIZ_DYNAMIX_DAY,
        upgrades: [
            Upgrade {
                name: "Group classes",
                what: "Sell passes for group classes.",
                price: K::UP_DYNAMIX_1,
            },
            Upgrade {
                name: "Personal training",
                what: "Offer one-on-one coaching.",
                price: K::UP_DYNAMIX_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_DYNAMIX_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_247_bayside"),
        name: "247 - Bayside",
        kind: "convenience store partnership",
        spot: [-436.56, 1631.85, 4.03, 240.0],
        blip: None,
        label: 0x5912_4834,
        partnership: true,
        price: K::BIZ_BAYSIDE_PRICE,
        per_day: K::BIZ_BAYSIDE_DAY,
        upgrades: [
            Upgrade {
                name: "Coffee refills",
                what: "Sell refill passes for morning coffee.",
                price: K::UP_BAYSIDE_1,
            },
            Upgrade {
                name: "Lunch specials",
                what: "Pair sandwiches with a cold drink.",
                price: K::UP_BAYSIDE_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_BAYSIDE_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_electric_boulevard"),
        name: "Electric Boulevard",
        kind: "retail partnership",
        spot: [-372.30, 1557.43, 3.00, 59.0],
        blip: None,
        label: 0x6d81_d31d,
        partnership: true,
        price: K::BIZ_ELECTRIC_PRICE,
        per_day: K::BIZ_ELECTRIC_DAY,
        upgrades: [
            Upgrade {
                name: "Accessory bundles",
                what: "Sell cases and chargers together.",
                price: K::UP_ELECTRIC_1,
            },
            Upgrade {
                name: "Repair contracts",
                what: "Take on repairs for local businesses.",
                price: K::UP_ELECTRIC_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_ELECTRIC_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_empowered_electronics"),
        name: "Empowered Electronics",
        kind: "retail partnership",
        spot: [-1311.53, 2890.51, 11.45, 359.0],
        blip: None,
        label: 0x2ac2_8a8b,
        partnership: true,
        price: K::BIZ_EMPOWERED_PRICE,
        per_day: K::BIZ_EMPOWERED_DAY,
        upgrades: [
            Upgrade {
                name: "Trade-ins",
                what: "Resell refurbished electronics.",
                price: K::UP_EMPOWERED_1,
            },
            Upgrade {
                name: "Home installation",
                what: "Offer delivery and home setup.",
                price: K::UP_EMPOWERED_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_EMPOWERED_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_liquor_store_nw_1st"),
        name: "Liquor Store",
        kind: "liquor store partnership",
        spot: [-1293.06, -395.30, 3.29, 136.5],
        blip: None,
        label: 0x6676_6cdb,
        partnership: true,
        price: K::BIZ_LIQUOR_PRICE,
        per_day: K::BIZ_LIQUOR_DAY,
        upgrades: [
            Upgrade {
                name: "Cold storage",
                what: "Keep more stock chilled.",
                price: K::UP_LIQUOR_1,
            },
            Upgrade {
                name: "Special orders",
                what: "Source rare bottles on request.",
                price: K::UP_LIQUOR_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_LIQUOR_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_peewees_belville"),
        name: "Peewees - Belville",
        kind: "diner partnership",
        spot: [-1390.30, 2868.32, 11.16, 335.0],
        blip: None,
        label: 0x9147_5d35,
        partnership: true,
        price: K::BIZ_PEEWEES_PRICE,
        per_day: K::BIZ_PEEWEES_DAY,
        upgrades: [
            Upgrade {
                name: "Breakfast specials",
                what: "Pair breakfast sandwiches with coffee.",
                price: K::UP_PEEWEES_1,
            },
            Upgrade {
                name: "Catering orders",
                what: "Supply lunches for local offices.",
                price: K::UP_PEEWEES_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_PEEWEES_SAFE,
            },
        ],
    },
    Store {
        key: joaat("larp_business_salon_belle"),
        name: "Salon Belle",
        kind: "salon partnership",
        spot: [-1303.60, 819.02, 6.60, 157.6],
        blip: None,
        label: 0xa7ec_d6d7,
        partnership: true,
        price: K::BIZ_SALON_PRICE,
        per_day: K::BIZ_SALON_DAY,
        upgrades: [
            Upgrade {
                name: "Hair care products",
                what: "Sell shampoo and conditioner to regulars.",
                price: K::UP_SALON_1,
            },
            Upgrade {
                name: "Bridal packages",
                what: "Book styling appointments for wedding parties.",
                price: K::UP_SALON_2,
            },
            Upgrade {
                name: "Night safe",
                what: "Your takings wait longer.",
                price: K::UP_SALON_SAFE,
            },
        ],
    },
];
