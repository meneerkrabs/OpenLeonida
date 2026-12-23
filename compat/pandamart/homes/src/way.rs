//! The ways in (shopentry.rs `WAYS`): a property key, its door outside, the place inside,
//! and the class its fixture prices go by (shoppacks.rs). Garages are made from the map
//! point and the interior run 90's survey found there; the mod's homes and the cabaret
//! carry a measured door and place. The garage map points are CptnTrainer's map data
//! (CC BY 4.0, upstream GTAVIMap), as the phone's GPS pins already are.
use crate::*;

/// How a home's fixtures are priced (shoppacks.rs `Class`, UPGRADES.md "Prices").
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Class {
    Budget,
    Mid,
    Upper,
    Luxury,
}

/// What a way is: the title's own garage, a home the mod makes, or a business's door.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Kind {
    Garage,
    Home,
    Business,
}

/// One way in. `interior` is the survey point of the shell (for the resume check); `enter`
/// the place the player is put at (the room table's `enter` where it has one).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Way {
    pub key: u32,
    pub name: &'static str,
    /// The map point at the door (a garage's) or the survey point of the shell.
    pub mark: Point,
    pub interior: Point,
    /// The door outside and the place inside (x, y, z, heading); a garage's are made
    /// from `mark` and `interior`.
    pub made: Option<(Place, Place)>,
    pub kind: Kind,
    /// The room's `enter` (shoprooms.txt): the place inside in place of the way's own.
    pub enter: Option<Place>,
}

pub const PENTHOUSE: u32 = 0x01c6_75fb;
pub const WATSON: u32 = 0x398a_64a7;
pub const VICE_SEVEN_CONDO: u32 = 0x5c9c_70e7;
pub const TRAILER: u32 = 0x3bbf_01dd;
pub const MOTEL_ROOM: u32 = 0x16aa_abe0;
pub const MOTEL_SUITE: u32 = 0x85e7_36e9;
pub const BEACH_HOUSE: u32 = 0xcb30_8c9e;
pub const KEY_LENTO_HOUSE: u32 = 0x2bfc_1c7d;
pub const BAYSIDE: u32 = 0x242f_09fb;

// These properties have no inventory item. Store one h line per deed so older saves with
// a single Belville deed continue to load unchanged.
pub const BELVILLE: u32 = 0x504d_4801;
pub const EAST_GRACE: u32 = 0x504d_4802;
pub const MOTOR_LODGE: u32 = 0x504d_4803;
pub const SKY_LOFT: u32 = 0x504d_4804;
pub const STAR_POINT: u32 = 0x504d_4805;
pub const CUBA_UPSTAIRS: u32 = 0x504d_4806;
pub const DEED_KEYS: [u32; 6] = [
    BELVILLE,
    EAST_GRACE,
    MOTOR_LODGE,
    SKY_LOFT,
    STAR_POINT,
    CUBA_UPSTAIRS,
];

/// The six home deeds are bits 0 to 5 of the save's deed word; the land bit at 31 and the
/// Panda Key's deeds (slice 9) are not read here.
/// The ways, in v7 order: saved pack and main-home action keys use the index.
pub const WAYS: [Way; 34] = [
    Way {
        key: 0xd113_02f8,
        name: "7th Avenue Garage",
        mark: [-1406.87, -698.48, 3.71],
        interior: [-1407.81, -693.08, 2.17],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x2579_7657,
        name: "Atlantic Court Garage",
        mark: [1825.42, 1020.52, 4.0],
        interior: [1819.98, 1020.57, 2.85],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x3ce7_6600,
        name: "Mitchel Auto Center",
        mark: [-5449.5, 3593.83, 68.48],
        interior: [-5442.11, 3595.83, 67.0],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x54b8_0379,
        name: "McClane Garage",
        mark: [-2349.46, -3426.35, 9.65],
        interior: [-2343.72, -3427.03, 8.15],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x4b6d_c92f,
        name: "Store n' Bolt",
        mark: [-2919.57, 4216.14, 24.3],
        interior: [-2926.28, 4212.76, 22.62],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x7223_969a,
        name: "Wyatt Motors",
        mark: [-2681.13, 4032.7, 25.13],
        interior: [-2685.95, 4030.27, 23.47],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x4035_403b,
        name: "Vela Rota Drive Garage",
        mark: [-6836.04, 16.82, 9.45],
        interior: [-6841.39, 16.05, 8.11],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x1d29_20c4,
        name: "Bonita Court Garage",
        mark: [1510.8, 2053.22, 5.94],
        interior: [1507.82, 2057.77, 4.56],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0xba1c_a319,
        name: "Domestic Timbers Garage",
        mark: [-1820.44, 442.46, 3.66],
        interior: [-1825.82, 442.06, 2.5],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x5f52_94a6,
        name: "Scuttlebutt Drive Garage",
        mark: [-2326.72, -5702.18, 4.37],
        interior: [-2325.49, -5705.67, 2.85],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x3a65_e599,
        name: "Paradise Garage",
        mark: [-3988.59, -3005.88, 5.15],
        interior: [-3989.62, -3000.59, 3.9],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0xa5e2_22d4,
        name: "Caledonia Boulevard Garage",
        mark: [-670.73, 1385.55, 3.73],
        interior: [-673.11, 1382.71, 2.08],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x7225_4fb4,
        name: "Thompson Court Garage",
        mark: [1655.13, 443.26, 3.57],
        interior: [1660.64, 442.1, 2.02],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x8239_8b06,
        name: "Shore Court Garage",
        mark: [1951.15, 862.26, 4.71],
        interior: [1947.46, 862.53, 3.22],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x03a8_c82a,
        name: "Del Rio Boulevard Garage",
        mark: [-978.27, 1382.35, 5.05],
        interior: [-978.28, 1376.91, 3.49],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x6a1e_2fa5,
        name: "Southside Storage",
        mark: [-1410.8, -1281.43, 3.39],
        interior: [-1414.22, -1287.09, 2.1],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0xbb1c_2bf6,
        name: "NE 15th Street Garage",
        mark: [-343.35, 1709.15, 3.92],
        interior: [-348.22, 1712.06, 2.04],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    Way {
        key: 0x6b73_f22b,
        name: "Port Gellhorn Station Garage",
        mark: [-6626.43, 3654.51, 5.42],
        interior: [-6628.1, 3659.89, 4.27],
        made: None,
        kind: Kind::Garage,
        enter: None,
    },
    // Property 01c675fb has no name and no place of its own: bought, it is a penthouse at
    // the top of the tower (interior 0x60a01); the door is Pegassi Residences' entrance.
    Way {
        key: PENTHOUSE,
        name: "Pegassi Penthouse",
        mark: [-28.60, -939.30, 9.70],
        interior: [0.47, -943.63, 183.33],
        made: Some((
            [-28.60, -939.30, 10.20, 0.0],
            [-6.43, -966.41, 186.0, 200.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: MOTEL_ROOM,
        name: "Port Gellhorn Motel Room",
        mark: [-5365.56, 3490.00, 65.80],
        interior: [-5369.73, 3486.51, 65.80],
        made: Some((
            [-5365.56, 3490.00, 66.30, 299.0],
            [-5369.95, 3486.62, 66.3, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: BAYSIDE,
        name: "Bayside Apartment",
        mark: [-466.60, 1231.90, 3.80],
        interior: [-475.00, 1232.06, 11.10],
        made: Some((
            [-466.60, 1231.90, 4.30, 270.0],
            [-474.82, 1232.91, 7.9, 90.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: KEY_LENTO_HOUSE,
        name: "Key Lento House",
        mark: [-2349.05, -5566.81, 3.43],
        interior: [-2349.05, -5566.81, 3.43],
        made: Some((
            [-2347.99, -5564.83, 3.06, 330.0],
            [-2348.99, -5566.56, 4.2, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: WATSON,
        name: "Watson Bay House",
        mark: [-4580.71, -2932.35, 5.23],
        interior: [-4580.71, -2932.35, 5.23],
        made: Some((
            [-4590.25, -2926.61, 5.73, 60.0],
            [-4580.72, -2932.11, 5.9, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: TRAILER,
        name: "Leonida Keys Trailer",
        mark: [-2675.45, -6052.9, 3.24],
        interior: [-2682.05, -6051.96, 2.93],
        made: Some((
            [-2675.45, -6052.9, 3.74, 270.0],
            [-2681.99, -6051.73, 3.8, 90.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: VICE_SEVEN_CONDO,
        name: "Vice Seven Condo",
        mark: [-1050.49, -1049.05, 1.56],
        interior: [1359.30, 1381.40, 12.30],
        made: Some((
            [-1050.49, -1049.05, 2.06, 340.0],
            [1361.30, 1382.95, 12.30, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: MOTEL_SUITE,
        name: "Port Gellhorn Motel Suite",
        mark: [-5360.31, 3480.52, 65.80],
        interior: [-5364.48, 3477.03, 65.80],
        made: Some((
            [-5360.31, 3480.52, 66.30, 299.0],
            [-5364.69, 3477.16, 66.3, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: BEACH_HOUSE,
        name: "Key Lento Beach House",
        mark: [-2321.70, -5526.19, 5.64],
        interior: [-2321.70, -5526.19, 5.64],
        made: Some((
            [-2316.04, -5520.29, 6.14, 315.0],
            [-2321.70, -5525.95, 6.2, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    // Not a home: the strip club bought as a business (slice 7). Its owner gets the door line.
    Way {
        key: 0x23c5_7523,
        name: "Delights Cabaret",
        mark: [-6361.60, 3588.82, 6.69],
        interior: [-6373.51, 3575.68, 6.69],
        made: Some((
            [-6359.60, 3588.82, 7.69, 270.0],
            [-6363.20, 3588.80, 7.72, 90.0],
        )),
        kind: Kind::Business,
        enter: None,
    },
    // Appended because saved pack and main-home action keys use the way index.
    Way {
        key: BELVILLE,
        name: "RASPUTIN's vacation home",
        mark: [-1444.20, 2988.01, 14.24],
        interior: [-1443.49, 2993.86, 14.24],
        made: Some((
            [-1444.20, 2986.36, 15.19, 180.0],
            [-1444.20, 2990.02, 15.24, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: EAST_GRACE,
        name: "East Grace House",
        mark: [-1419.24, 2989.50, 13.84],
        interior: [-1414.44, 2995.35, 13.84],
        made: Some((
            [-1419.24, 2987.90, 14.35, 180.0],
            [-1419.24, 2991.40, 14.35, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: MOTOR_LODGE,
        name: "Gellhorn Motor Lodge",
        mark: [-5352.94, 3467.22, 65.80],
        interior: [-5357.11, 3463.73, 65.80],
        made: Some((
            [-5352.94, 3467.22, 66.30, 299.0],
            [-5357.33, 3463.84, 66.30, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    // The west sidewalk on the pedestrian route, clear of trucks (the walkway has no ground).
    Way {
        key: SKY_LOFT,
        name: "Vice Seven Sky Loft",
        mark: [-1068.10, -1015.84, 2.20],
        interior: [-1025.28, -1013.21, 35.51],
        made: Some((
            [-1068.10, -1015.84, 2.70, 70.0],
            [-1025.33, -1012.98, 36.20, 0.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: STAR_POINT,
        name: "Star Point House",
        mark: [-7435.85, 668.13, 2.67],
        interior: [-7444.34, 670.55, 6.68],
        made: Some((
            [-7434.42, 667.67, 3.17, 252.0],
            [-7437.55, 668.68, 3.17, 72.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
    Way {
        key: CUBA_UPSTAIRS,
        name: "Little Cuba Upstairs",
        mark: [-1138.00, 207.10, 5.41],
        interior: [-1142.07, 207.58, 5.41],
        made: Some((
            [-1137.22, 207.24, 5.91, 280.0],
            [-1139.58, 206.82, 5.91, 100.0],
        )),
        kind: Kind::Home,
        enter: None,
    },
];

/// How near (metres, flat) the door or the place inside must be.
pub const DOOR_NEAR: f32 = 2.5;
/// How long the interior may take to be ready before the move anyway (3 s was too short
/// for the Keys house: the player stood on its patio).
pub const READY_WAIT_MS: u64 = 8000;
/// How long the leave waits for the door area at most.
pub const LEAVE_WAIT_MS: u64 = 6000;
/// The interior is pinned once the player is within this of a door.
pub const PIN_NEAR: f32 = 40.0;
/// The ownership is read again every this often.
pub const OWNED_MS: u64 = 4000;
/// The entry's step runs at most this often.
pub const ENTRY_MS: u64 = 150;

// GuardDrive: the lawn at the blip is a full storey below the veranda. Its gate is on the
// other side of the house, outside the 40 m pre-load radius.
pub const WATSON_GATE: Place = [-4551.90, -2961.90, 3.20, 225.0];
const WATSON_YARD: Place = [-4591.60, -2925.75, 2.40, 60.0];

pub fn way_of(key: u32) -> Option<usize> {
    WAYS.iter().position(|w| w.key == key)
}

/// The home class of a way (shoppacks.rs `class_of`).
pub fn class_of(key: u32) -> Class {
    match key {
        TRAILER | MOTEL_ROOM | MOTEL_SUITE | MOTOR_LODGE | CUBA_UPSTAIRS => Class::Budget,
        KEY_LENTO_HOUSE | BAYSIDE | WATSON | VICE_SEVEN_CONDO | BELVILLE | EAST_GRACE => Class::Mid,
        BEACH_HOUSE | STAR_POINT => Class::Upper,
        _ => Class::Luxury,
    }
}

/// A home whose price class is upper or luxury (shoppacks.rs `upper_home`).
pub fn upper_home(key: u32) -> bool {
    matches!(class_of(key), Class::Upper | Class::Luxury)
}

/// The motels: room service instead of a housekeeper.
pub fn motel(key: u32) -> bool {
    matches!(key, MOTEL_ROOM | MOTEL_SUITE | MOTOR_LODGE)
}

/// Whether `key` is one of the six homes kept as a deed line (`h <key>`), not an inventory item.
pub fn deed_bit(key: u32) -> Option<u32> {
    DEED_KEYS.iter().position(|k| *k == key).map(|i| 1 << i)
}

pub fn is_deed(key: u32) -> bool {
    deed_bit(key).is_some()
}

/// Never move an owner or spawn their fixtures in a missing shell. Watson is an inventory
/// purchase but may now be entered from the distant gate.
pub fn needs_ready_room(key: u32) -> bool {
    matches!(key, WATSON | VICE_SEVEN_CONDO) || DEED_KEYS.contains(&key)
}

/// A mod-made home (not a business's door, not a garage).
pub fn is_home(w: &Way) -> bool {
    w.made.is_some() && w.kind == Kind::Home
}

/// The price setting of a home (shop.rs `home_price`): its way index for the six deeds.
pub fn home_price_setting(key: u32) -> Option<&'static str> {
    use pandamart_core::K::*;
    let k = match key {
        PENTHOUSE => HOME_PEGASSI_PENTHOUSE,
        MOTEL_ROOM => HOME_PORT_GELLHORN_MOTEL_ROOM,
        BAYSIDE => HOME_BAYSIDE_APARTMENT,
        KEY_LENTO_HOUSE => HOME_KEY_LENTO_HOUSE,
        WATSON => HOME_WATSON_BAY_HOUSE,
        TRAILER => HOME_LEONIDA_KEYS_TRAILER,
        VICE_SEVEN_CONDO => HOME_VICE_SEVEN_CONDO,
        MOTEL_SUITE => HOME_PORT_GELLHORN_MOTEL_SUITE,
        BEACH_HOUSE => HOME_KEY_LENTO_BEACH_HOUSE,
        BELVILLE => HOME_BELVILLE_POOL_HOUSE,
        EAST_GRACE => HOME_EAST_GRACE,
        MOTOR_LODGE => HOME_MOTOR_LODGE,
        SKY_LOFT => HOME_SKY_LOFT,
        STAR_POINT => HOME_STAR_POINT,
        CUBA_UPSTAIRS => HOME_CUBA_UPSTAIRS,
        _ => return None,
    };
    Some(pandamart_core::TABLE[k as usize].key)
}

/// The mod's home deeds kept in the save (`h <key hex>` lines, modsave tag `h`).
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct Deeds(pub u32);

impl Deeds {
    pub fn has(self, key: u32) -> bool {
        deed_bit(key).is_some_and(|b| self.0 & b != 0)
    }
    /// `buy_deed`: sets the bit once; false when already his or not a deed.
    pub fn buy(&mut self, key: u32) -> bool {
        let Some(b) = deed_bit(key) else {
            return false;
        };
        if self.0 & b == 0 {
            self.0 |= b;
            true
        } else {
            false
        }
    }
    /// One line per deed, so older saves with a single Belville deed load unchanged.
    pub fn lines(self) -> Vec<String> {
        DEED_KEYS
            .iter()
            .filter(|k| self.has(**k))
            .map(|k| format!("h {k:08x}"))
            .collect()
    }
    /// The deeds of a save's lines: only an explicit saved deed confers ownership.
    pub fn restore(&mut self, lines: &[String]) -> bool {
        let mut bits = 0;
        for l in lines {
            let mut it = l.split_whitespace();
            if it.next() != Some("h") {
                continue;
            }
            // Exactly `h <key>`: a line with more words is not a deed record.
            if let Some(k) = it
                .next()
                .and_then(|k| u32::from_str_radix(k, 16).ok())
                .filter(|_| it.next().is_none())
            {
                bits |= deed_bit(k).unwrap_or(0);
            }
        }
        let fresh = bits != self.0;
        self.0 = bits;
        fresh
    }
}

impl Way {
    /// From the door towards the interior's place, flat, of length 1.
    fn inward(&self) -> (f32, f32) {
        let (dx, dy) = (
            self.interior[0] - self.mark[0],
            self.interior[1] - self.mark[1],
        );
        let n = (dx * dx + dy * dy).sqrt().max(0.01);
        (dx / n, dy / n)
    }

    /// Where the player stands to go in, and is put when he leaves: 1 m outside the map
    /// point, facing away from the door.
    pub fn door(&self) -> Place {
        if let Some((door, _)) = self.made {
            return door;
        }
        let (dx, dy) = self.inward();
        [
            self.mark[0] - dx,
            self.mark[1] - dy,
            self.mark[2] + 0.5,
            heading(-dx, -dy),
        ]
    }

    /// Where the player is put inside: 1.5 m in from the map point, facing in; a home the
    /// mod furnishes leads into its own room.
    pub fn inside(&self) -> Place {
        if let Some(enter) = self.enter {
            return enter;
        }
        if let Some((_, inside)) = self.made {
            return inside;
        }
        let (dx, dy) = self.inward();
        [
            self.mark[0] + dx * 1.5,
            self.mark[1] + dy * 1.5,
            self.mark[2] + 0.5,
            heading(dx, dy),
        ]
    }

    /// Horizontal distance for streaming and, if in reach, the exit heading.
    pub fn approach(&self, pos: Point) -> (f32, Option<f32>) {
        let door = self.door();
        let d = flat(pos, [door[0], door[1], door[2]]);
        if self.key == CUBA_UPSTAIRS {
            // The downstairs tenant shares the exact same doorway XY.
            let ok = d < 1.65 && (pos[2] - door[2]).abs() < 1.4;
            return (d, ok.then_some(door[3]));
        }
        if self.key == WATSON {
            let gate = flat(pos, [WATSON_GATE[0], WATSON_GATE[1], WATSON_GATE[2]]);
            if gate < d {
                let ok = gate < 4.0 && (pos[2] - WATSON_GATE[2]).abs() < 2.0;
                return (gate, ok.then_some(WATSON_GATE[3]));
            }
            if pos[2] < 4.25 {
                let yard = flat(pos, [WATSON_YARD[0], WATSON_YARD[1], WATSON_YARD[2]]);
                let ok = yard < 3.5 && (pos[2] - WATSON_YARD[2]).abs() < 2.0;
                return (yard, ok.then_some(WATSON_YARD[3]));
            }
        }
        let ok = d < DOOR_NEAR && (pos[2] - door[2]).abs() < 3.0;
        (d, ok.then_some(door[3]))
    }
}

/// The ways whose door the player may use now: owned, and for a way that needs a ready
/// room only while the save is ready.
pub fn approaches<'a>(
    pos: Point,
    owned: &'a [bool],
    ready: bool,
) -> impl Iterator<Item = (usize, f32, Option<f32>)> + Clone + 'a {
    WAYS.iter()
        .enumerate()
        .filter(move |(i, w)| {
            owned.get(*i) == Some(&true) && (!matches!(w.key, WATSON | VICE_SEVEN_CONDO) || ready)
        })
        .map(move |(i, w)| {
            let (d, h) = w.approach(pos);
            (i, d, h)
        })
}

/// A player can walk in from the driveway or pool without using our front door: Belville's
/// footprint includes the hall and garage but not the driveway or the roof.
pub fn within_belville(pos: Point) -> bool {
    (-1456.0..=-1431.5).contains(&pos[0])
        && (2988.10..=2999.50).contains(&pos[1])
        && (14.0..=16.85).contains(&pos[2])
}

/// Where he is in a visit.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Where {
    #[default]
    Outside,
    /// The key was pressed at way `i`'s door; the interior is pinned.
    Entering {
        i: usize,
        since: u64,
        interior: u32,
        from: Place,
    },
    Inside {
        i: usize,
        interior: u32,
        from: Place,
        since: u64,
    },
    /// Y was held to leave way `i`: the door area loads, then he is put there.
    Leaving {
        i: usize,
        since: u64,
        from: Place,
        scene: bool,
    },
}

/// What the host reads to resume a visit (shopentry.rs `resumed_visit`'s `inspect`): the
/// shell at the place inside, the interior the player is in, and whether he stands on foot
/// in a loaded shell.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Shell {
    pub shell: u32,
    pub here: u32,
    pub valid: bool,
}

/// A save load or character change discards the previous visit. If the new owner is already
/// inside, restore the Leave action without moving anyone.
pub fn resumed_visit(
    pos: Point,
    owned: &[bool],
    ready: bool,
    now: u64,
    mut inspect: impl FnMut(Place) -> Shell,
) -> Option<Where> {
    if !pos.iter().all(|v| v.is_finite()) {
        return None;
    }
    if !ready {
        return None;
    }
    let (i, w) = WAYS.iter().enumerate().find(|(i, w)| {
        let radius = match w.key {
            VICE_SEVEN_CONDO => 10.0,
            SKY_LOFT => 22.0,
            EAST_GRACE => 12.0,
            MOTOR_LODGE | CUBA_UPSTAIRS => 8.0,
            STAR_POINT => 26.0,
            _ => return false,
        };
        // The villa has several floors in one shell. Only resume when the native interior
        // also matches the entrance below.
        let floors = if w.key == STAR_POINT { 6.0 } else { 3.0 };
        owned.get(*i) == Some(&true)
            && (pos[2] - w.interior[2]).abs() < floors
            && flat(pos, [w.inside()[0], w.inside()[1], w.inside()[2]]) < radius
            && w.approach(pos).1.is_none()
    })?;
    let s = inspect(w.inside());
    (s.valid && s.shell != 0 && s.here == s.shell).then(|| Where::Inside {
        i,
        interior: s.shell,
        from: w.door(),
        since: now,
    })
}
