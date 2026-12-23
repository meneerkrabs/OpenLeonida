//! The stash's pile (shopstash.rs): props of the game's own cash models, bigger in clear
//! steps with the amount. Pure geometry: the same pile every visit (a fixed jitter per
//! piece, no randomness), fitted into a corner and the script entity table's room.
use crate::*;

/// A model's box about its origin (GET_MODEL_DIMENSIONS): min corner and size.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Size {
    pub lo: Point,
    pub s: Point,
}

/// One piece of a pile: footprint centre (metres right and back from the spot, seen from
/// the front), the height of its bottom above the floor, heading (degrees, counter-clockwise).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Piece {
    pub name: &'static str,
    pub at: Point,
    pub heading: f32,
    /// Tipped over about its own x axis (degrees).
    pub tilt: f32,
    /// Part of the heap (bundles and the stacks on its steps): kept whole when a pile is
    /// fitted into a room.
    pub core: bool,
}

pub const BUNDLE: &str = "prop_am_com_cash_bundle_01e";
pub const STACK: &str = "prop_am_cs_cash_stack_01a";
pub const ROLL: &str = "prop_am_cs_cash_stack_roll_01a";
pub const SCATTER: &str = "prop_am_cs_cash_scatter_01a";
pub const HOLDALL: &str = "prop_am_con_bag_player_duffle_01a";
/// The trolley loaded with cash (01a is an empty glass cage, run 175).
pub const TROLLEY: &str = "prop_am_ld_mission_air_cash_trolley_01b";
pub const BINBAG: &str = "prop_am_com_cash_binbag_01a";

/// Models the game offers the player as money or loot when he stands at them (runs 174 and
/// 188). A pile never uses them.
pub const LOOT: [&str; 7] = [
    "prop_am_com_cash_pile_used_01a",
    "prop_am_com_cash_pile_used_02a",
    "prop_am_com_cash_pile_used_03a",
    "prop_am_com_cash_pile_used_04a",
    "prop_am_excon_gold_bar_01a",
    "prop_am_com_cash_strap_bagged_04a",
    "prop_am_com_cash_strap_bagged_02a",
];

/// The sizes used when GET_MODEL_DIMENSIONS gives none (box and trolley from run 174; the
/// others guessed).
pub fn fallback(name: &str) -> Size {
    let s = match name {
        "prop_am_con_cash_box_carry_01a" => [0.36, 0.18, 0.58],
        n if n.contains("air_cash_trolley") => [1.13, 0.90, 1.20],
        "prop_am_com_cash_binbag_01a" => [0.29, 0.42, 0.27],
        "prop_am_com_cash_bundle_01e" => [0.09, 0.19, 0.12],
        "prop_am_cs_cash_scatter_01a" => [0.75, 0.61, 0.02],
        n if n.contains("duffle") => [0.49, 0.38, 0.74],
        "prop_am_cash_counter_01a" => [0.30, 0.30, 0.25],
        _ => [0.07, 0.17, 0.02],
    };
    Size {
        lo: [-s[0] / 2.0, -s[1] / 2.0, 0.0],
        s,
    }
}

/// The amounts at which the pile grows: tier k shows from TIER_FROM[k - 1].
pub const TIER_FROM: [i64; 10] = [
    1,
    25_000,
    100_000,
    250_000,
    500_000,
    1_000_000,
    5_000_000,
    10_000_000,
    50_000_000,
    100_000_000,
];

/// The tier of an amount (0: no pile).
pub fn tier_of(amount: i64) -> usize {
    TIER_FROM.iter().filter(|&&f| amount >= f).count()
}

/// The biggest tier a home's spot holds.
pub fn max_tier(_home: u32) -> usize {
    10
}

/// At most this many props in a pile: the title's table of entities registered with scripts
/// holds 400 and is shared with the game's own scripts (run 179: 250 props made, then its
/// assert; run 186: 151 in use with a 146-prop pile). Tier 10 is 150.
pub const MAX_PROPS: usize = 150;

/// A small fixed jitter per piece (no randomness: the same pile every visit).
fn jitter(k: usize, span: f32) -> f32 {
    let h = (k as u32).wrapping_mul(2_654_435_761) >> 16;
    (h % 1000) as f32 / 1000.0 * 2.0 * span - span
}

/// The heap's layers, bottom up: columns, rows, turned 90 degrees. Each is centred on the
/// spot and no bigger than the one below. 133 bundles, 1.2 x 0.8 m at the base, 0.72 m high.
const LAYERS: [(usize, usize, bool); 6] = [
    (12, 4, false),
    (5, 7, true),
    (8, 3, false),
    (3, 4, true),
    (5, 2, false),
    (2, 2, true),
];

/// One tier: (layers, bricks) on six steps, then the other pieces' counts.
type Tier = ([(usize, usize); 6], usize, usize, usize, usize, usize);

/// What each tier shows (index = tier): of each heap layer the columns and rows (0: none),
/// bricks on the steps and top, floor pieces, bin bags, trolleys, holdalls. Props on a deep
/// spot: 0, 2, 5, 10, 18, 30, 49, 77, 103, 130, 150.
const TIERS: [Tier; 11] = [
    ([(0, 0); 6], 0, 0, 0, 0, 0),
    ([(0, 0); 6], 0, 2, 0, 0, 0),
    ([(0, 0); 6], 0, 5, 0, 0, 0),
    (
        [(5, 1), (0, 0), (0, 0), (0, 0), (0, 0), (0, 0)],
        0,
        5,
        0,
        0,
        0,
    ),
    (
        [(6, 2), (0, 0), (0, 0), (0, 0), (0, 0), (0, 0)],
        0,
        5,
        1,
        0,
        0,
    ),
    (
        [(8, 3), (0, 0), (0, 0), (0, 0), (0, 0), (0, 0)],
        0,
        5,
        1,
        0,
        0,
    ),
    (
        [(9, 4), (2, 4), (0, 0), (0, 0), (0, 0), (0, 0)],
        0,
        3,
        1,
        1,
        0,
    ),
    (
        [(12, 4), (4, 6), (0, 0), (0, 0), (0, 0), (0, 0)],
        0,
        3,
        1,
        1,
        0,
    ),
    (
        [(12, 4), (5, 7), (4, 3), (0, 0), (0, 0), (0, 0)],
        0,
        3,
        2,
        2,
        1,
    ),
    (
        [(12, 4), (5, 7), (8, 3), (3, 4), (0, 0), (0, 0)],
        2,
        3,
        2,
        3,
        1,
    ),
    (
        [(12, 4), (5, 7), (8, 3), (3, 4), (5, 2), (2, 2)],
        4,
        4,
        3,
        4,
        2,
    ),
];

/// The pile of tier 1 to 10, front towards -y: a heap of banded bundles laid like masonry,
/// flat stacks and rolls on its top and side steps, loose notes with a bundle standing in
/// them at its foot, bin bags of cash (one tipped over), loaded cash trolleys and black
/// holdalls at its sides. `deep`: room behind the heap for the trolleys; else, with `wide`,
/// two stand at its sides; else none. Sizes from the models' own boxes.
pub fn tier_pile(
    tier: usize,
    wide: bool,
    deep: bool,
    size: &dyn Fn(&'static str) -> Size,
) -> Vec<Piece> {
    let mut v = Vec::new();
    let mut k = 0usize;
    let mut put = |name: &'static str,
                   x: f32,
                   y: f32,
                   z: f32,
                   heading: f32,
                   tilt: f32,
                   core: bool,
                   k: &mut usize| {
        *k += 1;
        v.push(Piece {
            name,
            at: [x, y, z],
            heading: heading.rem_euclid(360.0),
            tilt,
            core,
        });
    };
    let (heap, n_steps, n_floor, n_bags, n_trolleys, n_holdalls) = TIERS[tier.min(10)];
    let b = size(BUNDLE);
    let (bw, bd, bh) = (b.s[0] + 0.01, b.s[1] + 0.01, b.s[2]);
    let mut ext = [(0.0f32, 0.0f32); 6];
    let mut top_layer = None;
    for (l, &(cols, rows, turned)) in LAYERS.iter().enumerate() {
        let (px, py) = if turned { (bd, bw) } else { (bw, bd) };
        ext[l] = (cols as f32 * px / 2.0, rows as f32 * py / 2.0);
        let (n_cols, n_rows) = heap[l];
        if n_rows == 0 {
            continue;
        }
        top_layer = Some((l, n_cols as f32 * px / 2.0));
        for r in 0..n_rows {
            // The bottom layer fills from the front; the others are centred.
            let y = if l == 0 {
                -(rows as f32) * py / 2.0 + (r as f32 + 0.5) * py
            } else {
                (r as f32 - (n_rows as f32 - 1.0) / 2.0) * py
            };
            // Masonry: rows alternate a quarter bundle left and right.
            let shift = if r % 2 == 1 { px / 4.0 } else { -px / 4.0 };
            for c in 0..n_cols {
                let x = (c as f32 - (n_cols as f32 - 1.0) / 2.0) * px + shift;
                let id = l * 1000 + r * 40 + c;
                put(
                    BUNDLE,
                    x + jitter(id, 0.004),
                    y + jitter(id + 7, 0.004),
                    l as f32 * bh,
                    (if turned { 90.0 } else { 0.0 }) + jitter(id + 13, 2.5),
                    0.0,
                    true,
                    &mut k,
                );
            }
        }
    }
    // Stacks and rolls: two on the top, then one on each side step of the bottom layer.
    let (bx, by) = ext[0];
    if let Some((l, hx)) = top_layer {
        let top = (l as f32 + 1.0) * bh;
        let nx = ext[1].0;
        let steps: [(&'static str, f32, f32, f32, f32); 4] = [
            (STACK, -hx * 0.4, 0.0, top, 80.0),
            (ROLL, hx * 0.4, 0.02, top, 100.0),
            (STACK, -(bx + nx) / 2.0, 0.05, bh, 5.0),
            (ROLL, (bx + nx) / 2.0, -0.05, bh, 175.0),
        ];
        for (i, &(name, x, y, z, h)) in steps.iter().enumerate().take(n_steps) {
            put(name, x, y, z, h + jitter(i + 600, 10.0), 0.0, true, &mut k);
        }
    }
    // Around the foot: loose notes, a bundle standing in them, a stack and a roll lying on
    // them (2 cm up).
    let f = -by - 0.05;
    let floor: [(&'static str, f32, f32, f32, f32); 5] = [
        (SCATTER, -0.30, f - 0.32, 0.0, 25.0),
        (STACK, 0.15, f - 0.15, 0.0, 70.0),
        (BUNDLE, -0.15, f - 0.30, 0.02, 35.0),
        (ROLL, -0.40, f - 0.50, 0.02, 300.0),
        (SCATTER, 0.50, f - 0.40, 0.0, 200.0),
    ];
    for &(name, x, y, z, h) in floor.iter().take(n_floor) {
        put(name, x, y, z, h, 0.0, false, &mut k);
    }
    // Bin bags: the front corners, then one tipped over beside the left one.
    let bag = size(BINBAG);
    let fy = f - bag.s[1] / 2.0 - 0.02;
    let bags: [(f32, f32, f32, f32, f32); 3] = [
        (-(bx + 0.05), fy, 0.0, 15.0, 0.0),
        (bx + 0.05, fy, 0.0, 340.0, 0.0),
        (-(bx + 0.45), fy - 0.05, bag.s[1] / 2.0 - 0.06, 80.0, 82.0),
    ];
    for &(x, y, z, h, tilt) in bags.iter().take(n_bags) {
        put(BINBAG, x, y, z, h, tilt, false, &mut k);
    }
    // Loaded trolleys: a row of four behind the heap (deep spots), the inner two first; else
    // two at the heap's back corners (wide spots).
    let t = size(TROLLEY);
    let (tw, td) = (t.s[0] + 0.04, t.s[1]);
    let back = by + 0.15 + td / 2.0;
    let row: [(f32, f32); 4] = [
        (-tw / 2.0, back),
        (tw / 2.0, back),
        (-1.5 * tw, back),
        (1.5 * tw, back),
    ];
    let sides: [(f32, f32); 2] = [
        (-(bx + 0.15 + tw / 2.0), by - td / 2.0),
        (bx + 0.15 + tw / 2.0, by - td / 2.0),
    ];
    let slots: &[(f32, f32)] = if deep {
        &row
    } else if wide {
        &sides
    } else {
        &[]
    };
    for &(x, y) in slots.iter().take(n_trolleys) {
        put(TROLLEY, x, y, 0.0, 0.0, 0.0, false, &mut k);
    }
    // Black holdalls at the heap's sides, towards the front.
    let h = size(HOLDALL);
    let hx = if !deep && wide {
        bx + 0.15 + tw + 0.1 + h.s[0] / 2.0
    } else {
        bx + 0.35 + h.s[0] / 2.0
    };
    for &(x, hd) in [(-hx, 20.0f32), (hx, 340.0)].iter().take(n_holdalls) {
        put(HOLDALL, x, -by + 0.1, 0.0, hd, 0.0, false, &mut k);
    }
    v.truncate(MAX_PROPS);
    v
}

/// Pieces placed at a spot on the floor whose front faces `face` (degrees, counter-clockwise
/// from north): each model's origin put so that its box stands where the piece says.
pub fn place_pieces(
    pieces: &[Piece],
    size: &dyn Fn(&'static str) -> Size,
    spot: Point,
    face: f32,
) -> Vec<Prop> {
    // The pieces are drawn facing south (front = -y); turned to `face`.
    let turn = (face - 180.0).to_radians();
    let rot = |x: f32, y: f32, a: f32| (x * a.cos() - y * a.sin(), x * a.sin() + y * a.cos());
    pieces
        .iter()
        .map(|p| {
            let z = size(p.name);
            let heading = (p.heading + face - 180.0).rem_euclid(360.0);
            // The box's footprint centre about the origin, turned with the piece.
            let (cx, cy) = rot(
                z.lo[0] + z.s[0] / 2.0,
                z.lo[1] + z.s[1] / 2.0,
                heading.to_radians(),
            );
            let (wx, wy) = rot(p.at[0], p.at[1], turn);
            Prop {
                model: pandamart_vehicles::model_key(p.name),
                at: [
                    spot[0] + wx - cx,
                    spot[1] + wy - cy,
                    spot[2] + p.at[2] - z.lo[2],
                ],
                heading,
                nosnap: true,
                tilt: p.tilt,
            }
        })
        .collect()
}

/// A piece's footprint in the pile's frame (x right, y back): its box turned by its heading
/// (a piece tipped over lies on its side): x min, x max, y min, y max.
pub fn footprint(p: &Piece, size: &dyn Fn(&'static str) -> Size) -> [f32; 4] {
    let z = size(p.name);
    let (sx, sy) = if p.tilt.abs() > 45.0 {
        (z.s[0], z.s[2])
    } else {
        (z.s[0], z.s[1])
    };
    let h = p.heading.to_radians();
    let hx = (sx / 2.0 * h.cos()).abs() + (sy / 2.0 * h.sin()).abs();
    let hy = (sx / 2.0 * h.sin()).abs() + (sy / 2.0 * h.cos()).abs();
    [p.at[0] - hx, p.at[0] + hx, p.at[1] - hy, p.at[1] + hy]
}

/// The pile kept inside a corner (`Spot::room`: half width, front, back): its heap (or, for a
/// small tier without one, its first floor piece) moved back to 5 cm from the room's back and
/// inside its sides, then every other piece still outside the room left out. None when the
/// heap itself does not fit: the tier is too big for the corner.
pub fn fit_room(
    mut pieces: Vec<Piece>,
    size: &dyn Fn(&'static str) -> Size,
    room: [f32; 3],
) -> Option<Vec<Piece>> {
    const MARGIN: f32 = 0.05;
    let [half, front, back] = room;
    let core: Vec<[f32; 4]> = {
        let c: Vec<[f32; 4]> = pieces
            .iter()
            .filter(|p| p.core)
            .map(|p| footprint(p, size))
            .collect();
        if !c.is_empty() {
            c
        } else {
            pieces
                .first()
                .map(|p| vec![footprint(p, size)])
                .unwrap_or_default()
        }
    };
    if core.is_empty() {
        return Some(pieces);
    }
    let b = core
        .iter()
        .fold([f32::MAX, f32::MIN, f32::MAX, f32::MIN], |a, f| {
            [
                a[0].min(f[0]),
                a[1].max(f[1]),
                a[2].min(f[2]),
                a[3].max(f[3]),
            ]
        });
    if b[1] - b[0] > 2.0 * half || b[3] - b[2] > front + back - MARGIN {
        return None;
    }
    let dx = 0f32.clamp(-half - b[0], half - b[1]);
    let dy = back - MARGIN - b[3];
    for p in &mut pieces {
        p.at[0] += dx;
        p.at[1] += dy;
    }
    pieces.retain(|p| {
        let f = footprint(p, size);
        p.core || (f[0] >= -half && f[1] <= half && f[2] >= -front && f[3] <= back)
    });
    Some(pieces)
}
