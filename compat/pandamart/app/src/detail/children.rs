// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../../LICENSE-PandaMart-MIT.txt.
//! v7 shopentry WAYS order/indices (not alphabetical), checked against
//! shoprooms.txt group props, shopstaff posts and shoppacks class filters.
use pandamart_core::K::{self, *};
// Home, WAYS index, upper/luxury.
pub(super) const HOMES: &[(u32, u32, bool)] = &[
    (0x01c6_75fb, 18, true),
    (0x16aa_abe0, 19, false),
    (0x242f_09fb, 20, false),
    (0x2bfc_1c7d, 21, false),
    (0x398a_64a7, 22, false),
    (0x3bbf_01dd, 23, false),
    (0x5c9c_70e7, 24, false),
    (0x85e7_36e9, 25, false),
    (0xcb30_8c9e, 26, true),
    (0x504d_4801, 28, false),
    (0x504d_4802, 29, false),
    (0x504d_4803, 30, false),
    (0x504d_4804, 31, true),
    (0x504d_4805, 32, true),
    (0x504d_4806, 33, false),
];
// Reuse identical fixture specs; use the original low byte for the button,
// never its position in a filtered list. None is unpriced decor.
pub(super) type OptionRow = (u32, &'static str, &'static str, Option<K>);
pub(super) type Page = (u32, u32, &'static str, &'static [OptionRow]);
const F_POSTER: OptionRow = (10, "Garage poster", "Add garage poster", None);
const F_GARAGE_SHELF: OptionRow = (11, "Steel shelf", "Buy steel shelf", Some(GARAGE_SHELF));
const F_GARAGE_TOOLS: OptionRow = (12, "Tool cabinet", "Buy tool cabinet", Some(GARAGE_TOOLS));
const F_GARAGE_BENCH: OptionRow = (
    13,
    "Bench vice and grinder",
    "Buy bench vice and grinder",
    Some(GARAGE_BENCH),
);
const F_BENCH_LUXURY: OptionRow = (4, "Bench press", "Buy bench press", Some(BENCH_LUXURY));
const F_SNACKS_LUXURY: OptionRow = (6, "Snack machine", "Buy snack machine", Some(SNACKS_LUXURY));
const F_DECOR: OptionRow = (10, "Rugs and plants", "Add rugs and plants", None);
const F_HOUSEKEEPER_LUXURY: OptionRow = (
    14,
    "Housekeeper",
    "Buy housekeeper",
    Some(HOUSEKEEPER_LUXURY),
);
const F_BUTLER: OptionRow = (19, "Butler", "Hire butler", Some(BUTLER));
const F_KETTLEBELL_BUDGET: OptionRow = (3, "Kettlebell", "Buy kettlebell", Some(KETTLEBELL_BUDGET));
const F_ROOM_SERVICE: OptionRow = (14, "Room service", "Buy room service", Some(ROOM_SERVICE));
const F_KETTLEBELL_MID: OptionRow = (3, "Kettlebell", "Buy kettlebell", Some(KETTLEBELL_MID));
const F_TREADMILL_MID: OptionRow = (5, "Treadmill", "Buy treadmill", Some(TREADMILL_MID));
const F_HOUSEKEEPER_MID: OptionRow = (14, "Housekeeper", "Buy housekeeper", Some(HOUSEKEEPER_MID));
const F_FRIDGE_MID: OptionRow = (1, "Fridge", "Buy fridge", Some(FRIDGE_MID));
const F_WARDROBE_MID: OptionRow = (9, "Wardrobe", "Buy wardrobe", Some(WARDROBE_MID));
const F_TV_MID: OptionRow = (8, "TV", "Buy tV", Some(TV_MID));
const F_COOK: OptionRow = (18, "Cook", "Buy cook", Some(COOK));
const F_KETTLEBELL_UPPER: OptionRow = (3, "Kettlebell", "Buy kettlebell", Some(KETTLEBELL_UPPER));
const F_BENCH_UPPER: OptionRow = (4, "Bench press", "Buy bench press", Some(BENCH_UPPER));
const F_TREADMILL_UPPER: OptionRow = (5, "Treadmill", "Buy treadmill", Some(TREADMILL_UPPER));
const F_KETTLEBELL2_UPPER: OptionRow = (
    7,
    "53 lb kettlebell",
    "Buy 53 lb kettlebell",
    Some(KETTLEBELL2_UPPER),
);
const F_HOUSEKEEPER_UPPER: OptionRow = (
    14,
    "Housekeeper",
    "Buy housekeeper",
    Some(HOUSEKEEPER_UPPER),
);
const F_FRIDGE_LUXURY: OptionRow = (1, "Fridge", "Buy fridge", Some(FRIDGE_LUXURY));
const F_KETTLEBELL_LUXURY: OptionRow = (3, "Kettlebell", "Buy kettlebell", Some(KETTLEBELL_LUXURY));
const F_TREADMILL_LUXURY: OptionRow = (5, "Treadmill", "Buy treadmill", Some(TREADMILL_LUXURY));
const F_KETTLEBELL2_LUXURY: OptionRow = (
    7,
    "53 lb kettlebell",
    "Buy 53 lb kettlebell",
    Some(KETTLEBELL2_LUXURY),
);
const F_WARDROBE_LUXURY: OptionRow = (9, "Wardrobe", "Buy wardrobe", Some(WARDROBE_LUXURY));
const F_WARDROBE_UPPER: OptionRow = (9, "Wardrobe", "Buy wardrobe", Some(WARDROBE_UPPER));
const F_WARDROBE_BUDGET: OptionRow = (9, "Wardrobe", "Buy wardrobe", Some(WARDROBE_BUDGET));

// (parent key, page key, title, child specs)
#[rustfmt::skip]
pub(super) const PAGES:&[Page]=&[
    (0xd113_02f8, 0x5041_00ff, "Customize", &[
        F_POSTER,
        F_GARAGE_SHELF,
        F_GARAGE_TOOLS,
        F_GARAGE_BENCH,
    ]),
    (0xba1c_a319, 0x5041_08ff, "Customize", &[
        F_POSTER,
        F_GARAGE_SHELF,
        F_GARAGE_TOOLS,
        F_GARAGE_BENCH,
    ]),
    (0x01c6_75fb, 0x5041_12ff, "Customize", &[
        F_BENCH_LUXURY,
        F_SNACKS_LUXURY,
        F_DECOR,
        F_HOUSEKEEPER_LUXURY,
        F_BUTLER,
    ]),
    (0x16aa_abe0, 0x5041_13ff, "Customize", &[
        F_KETTLEBELL_BUDGET,
        F_DECOR,
        F_ROOM_SERVICE,
    ]),
    (0x242f_09fb, 0x5041_14ff, "Customize", &[
        F_KETTLEBELL_MID,
        F_TREADMILL_MID,
        F_DECOR,
        F_HOUSEKEEPER_MID,
    ]),
    (0x2bfc_1c7d, 0x5041_15ff, "Customize", &[
        F_FRIDGE_MID,
        F_KETTLEBELL_MID,
        F_TREADMILL_MID,
        F_WARDROBE_MID,
        F_DECOR,
        F_HOUSEKEEPER_MID,
    ]),
    (0x398a_64a7, 0x5041_16ff, "Customize", &[
        F_FRIDGE_MID,
        F_KETTLEBELL_MID,
        F_TREADMILL_MID,
        F_HOUSEKEEPER_MID,
    ]),
    (0x3bbf_01dd, 0x5041_17ff, "Customize", &[
        F_KETTLEBELL_BUDGET,
    ]),
    (0x5c9c_70e7, 0x5041_18ff, "Customize", &[
        F_KETTLEBELL_MID,
        F_TREADMILL_MID,
        F_TV_MID,
        F_WARDROBE_MID,
        F_HOUSEKEEPER_MID,
        F_COOK,
    ]),
    (0x85e7_36e9, 0x5041_19ff, "Customize", &[
        F_KETTLEBELL_BUDGET,
        F_DECOR,
        F_ROOM_SERVICE,
    ]),
    (0xcb30_8c9e, 0x5041_1aff, "Customize", &[
        F_KETTLEBELL_UPPER,
        F_BENCH_UPPER,
        F_TREADMILL_UPPER,
        F_KETTLEBELL2_UPPER,
        F_DECOR,
        F_HOUSEKEEPER_UPPER,
    ]),
    (0x504d_4801, 0x5041_1cff, "Customize", &[
        F_KETTLEBELL_MID,
        F_TREADMILL_MID,
        F_WARDROBE_MID,
        F_DECOR,
        F_HOUSEKEEPER_MID,
    ]),
    (0x504d_4802, 0x5041_1dff, "Customize", &[
        F_KETTLEBELL_MID,
        F_TREADMILL_MID,
        F_WARDROBE_MID,
        F_DECOR,
        F_HOUSEKEEPER_MID,
    ]),
    (0x504d_4803, 0x5041_1eff, "Customize", &[
        F_KETTLEBELL_BUDGET,
        F_DECOR,
        F_ROOM_SERVICE,
    ]),
    (0x504d_4804, 0x5041_1fff, "Customize", &[
        F_FRIDGE_LUXURY,
        F_KETTLEBELL_LUXURY,
        F_BENCH_LUXURY,
        F_TREADMILL_LUXURY,
        F_KETTLEBELL2_LUXURY,
        F_WARDROBE_LUXURY,
        F_DECOR,
        F_HOUSEKEEPER_LUXURY,
    ]),
    (0x504d_4805, 0x5041_20ff, "Customize", &[
        F_KETTLEBELL_UPPER,
        F_BENCH_UPPER,
        F_TREADMILL_UPPER,
        F_KETTLEBELL2_UPPER,
        F_WARDROBE_UPPER,
        F_DECOR,
        F_HOUSEKEEPER_UPPER,
    ]),
    (0x504d_4806, 0x5041_21ff, "Customize", &[
        F_KETTLEBELL_BUDGET,
        F_WARDROBE_BUDGET,
        F_DECOR,
        F_HOUSEKEEPER_MID,
    ]),
    (0x4d4a_6161, 0x5550_00ff, "Upgrades", &[
        (0, "Longer opening hours", "Buy longer opening hours", Some(UP_BUMP_1)),
        (1, "Pastry counter", "Buy pastry counter", Some(UP_BUMP_2)),
        (2, "Night safe", "Buy night safe", Some(UP_BUMP_SAFE)),
    ]),
    (0xea17_bc53, 0x5550_01ff, "Upgrades", &[
        (0, "Second wash bay", "Buy second wash bay", Some(UP_WASH_1)),
        (1, "Detailing service", "Buy detailing service", Some(UP_WASH_2)),
        (2, "Night safe", "Buy night safe", Some(UP_WASH_SAFE)),
    ]),
    (0x58b6_a980, 0x5550_02ff, "Upgrades", &[
        (0, "Terrace seating", "Buy terrace seating", Some(UP_RIVERBANK_1)),
        (1, "Happy hour", "Buy happy hour", Some(UP_RIVERBANK_2)),
        (2, "Night safe", "Buy night safe", Some(UP_RIVERBANK_SAFE)),
    ]),
    (0xd77b_c105, 0x5550_03ff, "Upgrades", &[
        (0, "Live music nights", "Buy live music nights", Some(UP_ANCHOR_1)),
        (1, "Seafood kitchen", "Buy seafood kitchen", Some(UP_ANCHOR_2)),
        (2, "Night safe", "Buy night safe", Some(UP_ANCHOR_SAFE)),
    ]),
    (0x58e5_6bff, 0x5550_04ff, "Upgrades", &[
        (0, "Second lift", "Buy second lift", Some(UP_CUSTOMS_1)),
        (1, "Paint booth", "Buy paint booth", Some(UP_CUSTOMS_2)),
        (2, "Night safe", "Buy night safe", Some(UP_CUSTOMS_SAFE)),
    ]),
    (0x9d02_47d1, 0x5550_05ff, "Upgrades", &[
        (0, "Guest DJs", "Buy guest DJs", Some(UP_VAULT_1)),
        (1, "VIP tables", "Buy vIP tables", Some(UP_VAULT_2)),
        (2, "Night safe", "Buy night safe", Some(UP_VAULT_SAFE)),
    ]),
    (0x23c5_7523, 0x5550_06ff, "Upgrades", &[
        (0, "Second stage", "Buy second stage", Some(UP_CABARET_1)),
        (1, "Champagne room", "Buy champagne room", Some(UP_CABARET_2)),
        (2, "Night safe", "Buy night safe", Some(UP_CABARET_SAFE)),
    ]),
    (0x9bfe_bfda, 0x5550_07ff, "Upgrades", &[
        (0, "Group classes", "Buy group classes", Some(UP_DYNAMIX_1)),
        (1, "Personal training", "Buy personal training", Some(UP_DYNAMIX_2)),
        (2, "Night safe", "Buy night safe", Some(UP_DYNAMIX_SAFE)),
    ]),
    (0xd48c_5976, 0x5550_08ff, "Upgrades", &[
        (0, "Coffee refills", "Buy coffee refills", Some(UP_BAYSIDE_1)),
        (1, "Lunch specials", "Buy lunch specials", Some(UP_BAYSIDE_2)),
        (2, "Night safe", "Buy night safe", Some(UP_BAYSIDE_SAFE)),
    ]),
    (0xda7a_582f, 0x5550_09ff, "Upgrades", &[
        (0, "Accessory bundles", "Buy accessory bundles", Some(UP_ELECTRIC_1)),
        (1, "Repair contracts", "Buy repair contracts", Some(UP_ELECTRIC_2)),
        (2, "Night safe", "Buy night safe", Some(UP_ELECTRIC_SAFE)),
    ]),
    (0xed77_b2ec, 0x5550_0aff, "Upgrades", &[
        (0, "Trade-ins", "Buy trade-ins", Some(UP_EMPOWERED_1)),
        (1, "Home installation", "Buy home installation", Some(UP_EMPOWERED_2)),
        (2, "Night safe", "Buy night safe", Some(UP_EMPOWERED_SAFE)),
    ]),
    (0x637c_ec4f, 0x5550_0bff, "Upgrades", &[
        (0, "Cold storage", "Buy cold storage", Some(UP_LIQUOR_1)),
        (1, "Special orders", "Buy special orders", Some(UP_LIQUOR_2)),
        (2, "Night safe", "Buy night safe", Some(UP_LIQUOR_SAFE)),
    ]),
    (0xd72e_7e9f, 0x5550_0cff, "Upgrades", &[
        (0, "Breakfast specials", "Buy breakfast specials", Some(UP_PEEWEES_1)),
        (1, "Catering orders", "Buy catering orders", Some(UP_PEEWEES_2)),
        (2, "Night safe", "Buy night safe", Some(UP_PEEWEES_SAFE)),
    ]),
    (0x6387_3468, 0x5550_0dff, "Upgrades", &[
        (0, "Hair care products", "Buy hair care products", Some(UP_SALON_1)),
        (1, "Bridal packages", "Buy bridal packages", Some(UP_SALON_2)),
        (2, "Night safe", "Buy night safe", Some(UP_SALON_SAFE)),
    ]),
    (0xe3e0_0000, 0x5550_80ff, "Upgrades", &[
        (0, "Bulk supplier", "Buy bulk supplier", Some(UP_TRAILER_BULK)),
        (1, "Premium product", "Buy premium product", Some(UP_TRAILER_PREMIUM)),
        (2, "Bigger stockroom", "Buy bigger stockroom", Some(UP_TRAILER_STOCKROOM)),
    ]),
    (0xe3e0_0010, 0x5550_81ff, "Upgrades", &[
        (0, "Bulk supplier", "Buy bulk supplier", Some(UP_GROW_BULK)),
        (1, "Premium product", "Buy premium product", Some(UP_GROW_PREMIUM)),
        (2, "Bigger stockroom", "Buy bigger stockroom", Some(UP_GROW_STOCKROOM)),
    ]),
    (0xe3e0_0020, 0x5550_82ff, "Upgrades", &[
        (0, "Bulk supplier", "Buy bulk supplier", Some(UP_WAREHOUSE_BULK)),
        (1, "Premium product", "Buy premium product", Some(UP_WAREHOUSE_PREMIUM)),
        (2, "Bigger stockroom", "Buy bigger stockroom", Some(UP_WAREHOUSE_STOCKROOM)),
    ]),
    (0xe3e0_0030, 0x5550_83ff, "Upgrades", &[
        (0, "Bulk supplier", "Buy bulk supplier", Some(UP_LAB_BULK)),
        (1, "Premium product", "Buy premium product", Some(UP_LAB_PREMIUM)),
        (2, "Bigger stockroom", "Buy bigger stockroom", Some(UP_LAB_STOCKROOM)),
    ]),
    (0xe3e0_0040, 0x5550_84ff, "Upgrades", &[
        (0, "Bulk supplier", "Buy bulk supplier", Some(UP_DOCK_BULK)),
        (1, "Premium product", "Buy premium product", Some(UP_DOCK_PREMIUM)),
        (2, "Bigger stockroom", "Buy bigger stockroom", Some(UP_DOCK_STOCKROOM)),
    ]),
    (0xe3e0_0050, 0x5550_85ff, "Upgrades", &[
        (0, "Bulk supplier", "Buy bulk supplier", Some(UP_WESTLINE_BULK)),
        (1, "Premium product", "Buy premium product", Some(UP_WESTLINE_PREMIUM)),
        (2, "Bigger stockroom", "Buy bigger stockroom", Some(UP_WESTLINE_STOCKROOM)),
    ]),
    (0xe3e0_0060, 0x5550_86ff, "Upgrades", &[
        (0, "Bulk supplier", "Buy bulk supplier", Some(UP_NORTHWOOD_BULK)),
        (1, "Premium product", "Buy premium product", Some(UP_NORTHWOOD_PREMIUM)),
        (2, "Bigger stockroom", "Buy bigger stockroom", Some(UP_NORTHWOOD_STOCKROOM)),
    ]),
    (0xd7be_a08e, 0x5943_00ff, "Crew", &[
        (0, "Deckhand", "Hire deckhand", Some(YACHT_DECKHAND)),
        (1, "Bartender", "Hire bartender", Some(YACHT_BARTENDER)),
        (2, "Steward", "Hire steward", Some(YACHT_STEWARD)),
    ]),
    (0xd7be_a08e, 0x5943_00fe, "Deck", &[
        (16, "Sun deck", "Buy sun deck", Some(YACHT_SUN_DECK)),
        (17, "Dining table", "Buy dining table", Some(YACHT_DINING_TABLE)),
        (18, "Lounge table", "Buy lounge table", Some(YACHT_LOUNGE_TABLE)),
    ]),
    (0x20be_ddd0, 0x5943_01ff, "Crew", &[
        (0, "Deckhand", "Hire deckhand", Some(YACHT_DECKHAND)),
        (1, "Bartender", "Hire bartender", Some(YACHT_BARTENDER)),
        (2, "Steward", "Hire steward", Some(YACHT_STEWARD)),
    ]),
    (0x20be_ddd0, 0x5943_01fe, "Deck", &[
        (16, "Sun deck", "Buy sun deck", Some(YACHT_SUN_DECK)),
        (18, "Lounge table", "Buy lounge table", Some(YACHT_LOUNGE_TABLE)),
    ]),
];
