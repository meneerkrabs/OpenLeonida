//! The seven operations and six buyers of shopempire.rs (append only: saves use the indices),
//! the items of shopbag.rs and the piles. Map points: CptnTrainer's map data (CC BY 4.0,
//! upstream GTAVIMap by Jean Ropke) and the game's own blips, as v7 credits them.
// Data: PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_core::K;

#[derive(Clone, Copy, Debug)]
pub struct Op {
    pub name: &'static str,
    pub product: &'static str,
    /// The game's inventory item of the product.
    pub item: u32,
    /// Load and sell-back spot: x, y, z, heading in radians.
    pub spot: [f32; 4],
    /// Whether the game has a pickup that gives this item.
    pub pickup: bool,
    pub model: &'static str,
    pub display: &'static str,
    /// The pile's middle from the spot (metres east, north).
    pub offset: [f32; 2],
    pub price: K,
    pub rate: K,
    pub cap: K,
    pub supply_cap: K,
    pub supply_cost: K,
    pub unit: K,
    /// Bulk supplier, premium product, bigger stockroom (shopupgrades.rs).
    pub upgrades: [K; 3],
}

#[derive(Clone, Copy, Debug)]
pub struct Buyer {
    pub name: &'static str,
    pub spot: [f32; 3],
}

pub const COUNT: usize = 7;

pub const OPS: [Op; COUNT] = [
    Op {
        name: "Sunrise RV Park Trailer",
        product: "pills",
        item: 0x8f9d_8cfa,
        spot: [-3478.90, -4494.40, 3.0, 0.0],
        pickup: true,
        model: "prop_am_com_drugs_pharma_bagged_01a",
        display: "prop_am_pill_bag_01a",
        offset: [3.5, 0.0],
        price: K::OP_TRAILER_PRICE,
        rate: K::OP_TRAILER_RATE,
        cap: K::OP_TRAILER_CAP,
        supply_cap: K::OP_TRAILER_SUPPLY_CAP,
        supply_cost: K::OP_TRAILER_SUPPLY_COST,
        unit: K::OP_TRAILER_UNIT,
        upgrades: [
            K::UP_TRAILER_BULK,
            K::UP_TRAILER_PREMIUM,
            K::UP_TRAILER_STOCKROOM,
        ],
    },
    Op {
        name: "Northern Weed Grow",
        product: "bags of weed",
        item: 0xbefb_879f,
        spot: [-1384.50, 7121.50, 32.2, 0.0],
        pickup: true,
        model: "prop_am_com_drugs_weed_bagged_01a",
        display: "prop_am_weed_bag_01a",
        offset: [-3.5, 0.0],
        price: K::OP_GROW_PRICE,
        rate: K::OP_GROW_RATE,
        cap: K::OP_GROW_CAP,
        supply_cap: K::OP_GROW_SUPPLY_CAP,
        supply_cost: K::OP_GROW_SUPPLY_COST,
        unit: K::OP_GROW_UNIT,
        upgrades: [K::UP_GROW_BULK, K::UP_GROW_PREMIUM, K::UP_GROW_STOCKROOM],
    },
    Op {
        name: "June Warehouse",
        product: "half bricks of cocaine",
        item: 0xc406_8de5,
        spot: [-6500.52, 3558.10, 6.0, 0.0],
        pickup: true,
        model: "prop_am_com_drugs_coke_bagged_01b",
        display: "prop_am_brick_01a",
        offset: [3.5, 0.0],
        price: K::OP_WAREHOUSE_PRICE,
        rate: K::OP_WAREHOUSE_RATE,
        cap: K::OP_WAREHOUSE_CAP,
        supply_cap: K::OP_WAREHOUSE_SUPPLY_CAP,
        supply_cost: K::OP_WAREHOUSE_SUPPLY_COST,
        unit: K::OP_WAREHOUSE_UNIT,
        upgrades: [
            K::UP_WAREHOUSE_BULK,
            K::UP_WAREHOUSE_PREMIUM,
            K::UP_WAREHOUSE_STOCKROOM,
        ],
    },
    Op {
        name: "Farm Fix Lab",
        product: "bags of ecstasy",
        item: 0xed5f_ee9f,
        spot: [-1200.57, 3728.34, 35.43, 0.0],
        pickup: true,
        model: "prop_am_com_drugs_ecstacy_bagged_01a",
        display: "prop_am_drugs_bag_crystals_01a",
        offset: [3.5, 0.0],
        price: K::OP_LAB_PRICE,
        rate: K::OP_LAB_RATE,
        cap: K::OP_LAB_CAP,
        supply_cap: K::OP_LAB_SUPPLY_CAP,
        supply_cost: K::OP_LAB_SUPPLY_COST,
        unit: K::OP_LAB_UNIT,
        upgrades: [K::UP_LAB_BULK, K::UP_LAB_PREMIUM, K::UP_LAB_STOCKROOM],
    },
    Op {
        name: "Palmer Fishing Dock",
        product: "kilos of cocaine",
        item: 0xe60d_02f5,
        spot: [-5355.67, -3131.72, 4.0, 0.0],
        pickup: true,
        model: "prop_am_com_drugs_coke_bagged_07a",
        display: "prop_am_coke_bag_01a",
        offset: [0.0, 3.0],
        price: K::OP_DOCK_PRICE,
        rate: K::OP_DOCK_RATE,
        cap: K::OP_DOCK_CAP,
        supply_cap: K::OP_DOCK_SUPPLY_CAP,
        supply_cost: K::OP_DOCK_SUPPLY_COST,
        unit: K::OP_DOCK_UNIT,
        upgrades: [K::UP_DOCK_BULK, K::UP_DOCK_PREMIUM, K::UP_DOCK_STOCKROOM],
    },
    Op {
        name: "Westline Warehouse",
        product: "bottles of cannabis vape oil",
        item: 0xb090_43fb,
        spot: [-4381.25, -250.50, 13.12, 0.90],
        pickup: false,
        model: "prop_am_weed_bag_01a",
        display: "prop_am_weed_bag_01a",
        offset: [-3.5, 0.0],
        price: K::OP_WESTLINE_PRICE,
        rate: K::OP_WESTLINE_RATE,
        cap: K::OP_WESTLINE_CAP,
        supply_cap: K::OP_WESTLINE_SUPPLY_CAP,
        supply_cost: K::OP_WESTLINE_SUPPLY_COST,
        unit: K::OP_WESTLINE_UNIT,
        upgrades: [
            K::UP_WESTLINE_BULK,
            K::UP_WESTLINE_PREMIUM,
            K::UP_WESTLINE_STOCKROOM,
        ],
    },
    Op {
        name: "Northwood Sawmill",
        product: "skimmed bricks of cocaine",
        item: 0xd298_fd10,
        spot: [-4019.90, 6880.00, 100.40, core::f32::consts::PI],
        pickup: false,
        model: "prop_am_brick_01a",
        display: "prop_am_brick_01a",
        offset: [3.5, 0.0],
        price: K::OP_NORTHWOOD_PRICE,
        rate: K::OP_NORTHWOOD_RATE,
        cap: K::OP_NORTHWOOD_CAP,
        supply_cap: K::OP_NORTHWOOD_SUPPLY_CAP,
        supply_cost: K::OP_NORTHWOOD_SUPPLY_COST,
        unit: K::OP_NORTHWOOD_UNIT,
        upgrades: [
            K::UP_NORTHWOOD_BULK,
            K::UP_NORTHWOOD_PREMIUM,
            K::UP_NORTHWOOD_STOCKROOM,
        ],
    },
];

pub const BUYERS: [Buyer; 6] = [
    Buyer {
        name: "Southside buyer (Illegal Goods Store)",
        spot: [-1711.68, -1814.10, 5.83],
    },
    Buyer {
        name: "Little Haiti buyer (Criminal Front)",
        spot: [-1001.40, 1488.90, 5.50],
    },
    Buyer {
        name: "Port Gellhorn buyer (Criminal Front)",
        spot: [-6336.38, 3281.04, 5.75],
    },
    Buyer {
        name: "Ambrosia buyer (Criminal Front)",
        spot: [-3382.00, 2816.40, 13.50],
    },
    Buyer {
        name: "Leonida Keys buyer (Criminal Front)",
        spot: [-2460.37, -5981.39, 4.40],
    },
    Buyer {
        name: "Pawn Stash buyer",
        spot: [-622.54, 1661.35, 4.01],
    },
];
