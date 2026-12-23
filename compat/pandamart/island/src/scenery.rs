//! Reversible island scenery, the buildings (shopislandvilla.rs, shopislandport.rs,
//! shopislandvault.rs): the villa on its raised floor, the south pier and the landing
//! lights, and the walk-in vault on the mansion's north side. The villa's coordinates are
//! metres from the finished floor, X east, Y north; the pier's and the vault's are model
//! origins in world space. Every piece goes through the room maker unsnapped: keep collision
//! on the pier and do not ground-snap it. Measurements are the mod author's IslandScout
//! survey of 2026-12-16 (in metres), not this port's.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::couriers::SAFE;
use crate::deed::{DOCK as DOCK_KEY, Deeds, HELIPAD, MANSION};
use crate::{Prop, couriers, piles};

/// A piece of a layout: model name, origin and heading in degrees.
pub type Piece = (&'static str, [f32; 3], f32);

// shopislandport.rs -------------------------------------------------------------

/// Dry end of the pier, on the sand. This is not a boat spawn point.
pub const DOCK: [f32; 3] = [-7665.0, -5660.0, 1.20];
/// Landing surface above the scrub. The surveyed soil is at 2.2 to 2.4 m.
pub const PAD: [f32; 3] = [-7656.7, -5644.2, 3.10];

const GANGWAY: &str = "prop_am_gangway_01a";
const FLOAT: &str = "prop_am_pontoon_floats_01a";
const CLEAT: &str = "prop_am_dock_mooring_01a";

// The gangway's long axis is local +X. At 270 degrees that runs due south.
// Its origin is at the hinge, 67 cm from the shore end, not at mid-span.
const HINGE: f32 = 0.673_34;
const LENGTH: f32 = HINGE + 11.231;
const STEP: f32 = LENGTH - 0.09;
const WIDTH: f32 = 4.4375;
const ROW: f32 = 1.850_586;
const TOP: f32 = 1.03;
const FLOAT_TOP: f32 = 0.395_508;

/// Seaward edge of the three spans and three pontoon rows.
pub const PIER_END: [f32; 3] = [DOCK[0], DOCK[1] - 3.0 * STEP - 3.0 * ROW, TOP];

/// Restrict owner cleanup at sea to the actual gangway and pontoon decks.
/// NPC positions are near waist height. Swimmers and boats passing beside
/// the pier are outside this volume.
pub fn on_dock([x, y, z]: [f32; 3]) -> bool {
    let dx = (x - DOCK[0]).abs();
    let dy = DOCK[1] - y;
    let head = 3.0 * STEP;
    (TOP..=TOP + 2.0).contains(&z)
        && ((dx <= 0.90 && (0.0..=head).contains(&dy))
            || (dx <= WIDTH && (head..=head + 3.0 * ROW).contains(&dy)))
}

pub fn dock() -> Vec<Piece> {
    let [x, y, _] = DOCK;
    let mut pieces = Vec::new();
    // The handrails set the upper model bound. Start with the lower plate
    // embedded in the bank and step down 4 cm between consecutive spans.
    for i in 0..3 {
        let dy = HINGE + i as f32 * STEP;
        pieces.push((GANGWAY, [x, y - dy, 0.91 - i as f32 * 0.04], 270.0));
    }

    // The two pontoons in each row form a broad T. Leave the centre clear
    // for people coming down the gangway and place cleats on the outer edge.
    let head = y - 3.0 * STEP;
    for side in [-1.0, 1.0] {
        for row in 0..3 {
            let px = x + side * WIDTH * 0.5;
            let py = head - (row as f32 + 0.5) * ROW;
            pieces.push((FLOAT, [px, py, TOP - FLOAT_TOP], 0.0));
        }
        let edge = x + side * (WIDTH - 0.28);
        for dy in [0.65, ROW * 3.0 - 0.65] {
            pieces.push((CLEAT, [edge, head - dy, TOP], 90.0));
        }
    }
    pieces
}

pub fn pad() -> Vec<Piece> {
    let [x, y, z] = PAD;
    let mut pieces = Vec::new();
    // Keep the skid samples off panel seams. Nine rows span 16.65 m.
    for col in 0..4 {
        let px = x + (col as f32 - 1.5) * WIDTH + 0.18;
        for row in -4..=4 {
            pieces.push((FLOAT, [px, y + row as f32 * ROW, z - FLOAT_TOP], 0.0));
        }
    }
    // The approaches face the house and pier. Overlap each lower slab
    // under the previous one so there is no seam across the route.
    for (side, steps) in [(1.0, 4), (-1.0, 5)] {
        for i in 1..=steps {
            let edge = 4.5 * ROW + 0.54 * i as f32;
            let py = y + side * (edge - 0.5 * ROW);
            pieces.push((FLOAT, [x, py, z - 0.15 * i as f32 - FLOAT_TOP], 0.0));
        }
    }
    pieces.push(("prop_am_light_helipad_rig_01a", PAD, 0.0));
    for i in 0..8 {
        let angle = i as f32 * 45.0;
        let (s, c) = angle.to_radians().sin_cos();
        pieces.push((
            "prop_am_light_helipad_01a",
            [x + 7.9 * s, y + 7.9 * c, z - 0.02],
            180.0 - angle,
        ));
    }
    pieces
}

// shopislandvilla.rs -----------------------------------------------------------

const ROOF: &str = "prop_am_mission_pergola_bk04_01a";
const GLASS: &str = "prop_am_glass_frag_bk04_apt_1m2_2m95";
const PANE: f32 = 1.232_91;
const THICKNESS: f32 = 0.075_195;

// IslandScout measured this panel's bounds. IslandBuy pier rays 36 to 40
// confirmed the top surface across consecutive panels at this offset.
const DECK: &str = "prop_am_pontoon_floats_01a";
const SOUTH: f32 = -4.5 * ROW;
const RISE: f32 = 0.155;
const RUN: f32 = 0.56;
const STEPS: usize = 8;

/// The villa's middle in world space: the terrace floor is 3.45 m above sea level.
pub const VILLA: [f32; 3] = [-7632.7, -5602.2, 3.45];

// A panel is 0.932 m thick. Recess the lower rim behind the fascia,
// from just inside the floor underside down to 1.61 to 1.63 m in the sand.
// Turn the short sides lengthwise so only three panels are needed per end.
fn foundation(out: &mut Vec<Piece>) {
    for side in [-1.0, 1.0] {
        for col in -3_i32..=3 {
            let x = col as f32 * WIDTH;
            // Offset the two corner joints on all axes so overlapping
            // faces never share the same plane at the ends of the run.
            let (x, inset, drop) = if col.abs() == 3 {
                (x - x.signum() * 0.12, 0.12, 0.92)
            } else {
                (x, 0.08, 0.90)
            };
            out.push((
                DECK,
                [x, side * (4.0 * ROW - inset), -FLOAT_TOP - drop],
                0.0,
            ));
        }
        let x = side * (3.5 * WIDTH - 0.5 * ROW - 0.08);
        for y in [-WIDTH, 0.0, WIDTH] {
            out.push((DECK, [x, y, -FLOAT_TOP - 0.91], 90.0));
        }
    }
}

// Fixed BK04 glass measured at 1.233 x 0.075 x 3.017 m. The lower left
// corner is the origin. The quarter turn sends local +Y toward -X.
fn glazing(out: &mut Vec<Piece>, fixed: f32, along_y: bool, bays: core::ops::Range<i32>) {
    for i in bays {
        let edge = i as f32 * PANE;
        if along_y {
            out.push((GLASS, [fixed + THICKNESS * 0.5, edge, 0.0], 90.0));
        } else {
            out.push((GLASS, [edge, fixed - THICKNESS * 0.5, 0.0], 0.0));
        }
    }
}

/// The villa: 180 pieces with the below-floor skirt, 160 from the hall (the skirt cannot be
/// seen from inside, so its slots are free for cash).
pub fn villa_layout(interior: bool) -> Vec<Piece> {
    // Build the center aisle first. Each end of the hall sits on one
    // panel, with no longitudinal seam in the approach or the hall.
    let mut out = Vec::with_capacity(180);
    for column in [0, -1, 1, -2, 2, -3, 3] {
        for row in -4..=4 {
            let x = column as f32 * WIDTH;
            let y = row as f32 * ROW;
            out.push((DECK, [x, y, -FLOAT_TOP], 0.0));
        }
    }
    // Raise the terrace to 3.45 m above sea level. Expose only the south
    // 56 cm of each panel, tucking the rest under the previous tread.
    // The final rise from surveyed sand at 2.07 m is 14 cm.
    for step in 1..=STEPS {
        // A 5 mm reveal between side faces keeps them from flickering.
        let x = (step as f32 - 4.5) * 0.005;
        let y = SOUTH - step as f32 * RUN + ROW * 0.5;
        let z = -FLOAT_TOP - step as f32 * RISE;
        out.push((DECK, [x, y, z], 0.0));
    }
    // The submerged skirt cannot be seen from the hall. Free up its
    // slots for cash while keeping the complete floor and stairs live.
    if !interior {
        foundation(&mut out);
    }

    // Five double bays. The middle bay leaves a sightline across the
    // villa from the entry stairs to the north terrace.
    for column in -2..=2 {
        for y in [-3.78, 3.78] {
            out.push((ROOF, [column as f32 * 4.052, y, 0.0], 0.0));
        }
    }
    for side in [-1.0, 1.0] {
        // Open center doors and lateral terrace exits. The openings at
        // y = -4.932 to -2.466 line up with the two furnished wings.
        glazing(
            &mut out,
            side * (6.0 * PANE + THICKNESS * 0.5),
            false,
            -8..-1,
        );
        glazing(&mut out, side * (6.0 * PANE + THICKNESS * 0.5), false, 1..8);
        glazing(
            &mut out,
            side * (8.0 * PANE - THICKNESS * 0.5),
            true,
            -6..-4,
        );
        glazing(&mut out, side * (8.0 * PANE - THICKNESS * 0.5), true, -2..6);
    }
    // Northwest bedroom. Leave a 2.47 m opening from the center hall.
    glazing(&mut out, 0.0, false, -8..-2);
    glazing(&mut out, -2.0 * PANE, true, 2..6);

    // The villa as it was furnished, from the furniture core of slice 6b; its saved
    // edits are that core's and replace these pieces in the host.
    out.extend(pandamart_furnish::plan::pieces(
        pandamart_furnish::plan::DEFAULTS,
    ));
    out
}

// shopislandvault.rs -----------------------------------------------------------

const PORTAL: &str = "mint_door_vault_02a_2m5_r";
const LEAF: &str = "mint_door_vault_02b_2m5_r";
const SIDE_WALL: &str = "prefab_am_wall_partition_04a";
const REAR_WALL: &str = "prefab_am_wall_partition_02a";
const RETURN: &str = "prop_am_wall_partition_01a";
const BOXES: &str = "prop_am_safety_deposit_boxes_01a";

/// The walk-in vault: thirteen pieces relative to the cash drop. The south wall has a real
/// circular opening.
pub fn vault_layout() -> Vec<Piece> {
    let mut out = Vec::with_capacity(13);
    let mut piece = |name: &'static str, x: f32, y: f32, z: f32, heading: f32| {
        out.push((name, [SAFE[0] + x, SAFE[1] + y, SAFE[2] + z], heading));
    };
    // The opening is at the model origin, not the centre of the
    // asymmetric 7.54 m plate. Park its separate leaf against the right
    // wing so both traffic directions can use the threshold.
    // Keep the whole 0.707 m deep bolt assembly north of the wooden
    // post at Y -5602.2. Even a 12 degree swing intersects that post.
    piece(PORTAL, 0.0, -5.0, -0.025, 0.0);
    piece(LEAF, 1.21, -5.57, 0.394, 0.0);
    // The portal wings disappear from inside the vault. IslandBuy 105133
    // measured a 1.50 m return that spans each jamb to the
    // side wall. Recess the panel between the two faces of the frame.
    // One 6 m backing covers both banks of boxes on each side, keeping
    // the two returns within the original 13 slots.
    for side in [-1.0, 1.0] {
        let inward = if side < 0.0 { 90.0 } else { 270.0 };
        piece(RETURN, side * 2.03, -4.98, -0.54, 180.0);
        piece(SIDE_WALL, side * 2.62, -2.33, -0.56, inward);
        for y in [-3.83, -0.83] {
            piece(BOXES, side * 2.56, y, 0.0, inward);
        }
        piece(REAR_WALL, side * 1.5, 0.69, -0.56, 0.0);
    }
    piece(BOXES, 0.0, 0.63, 0.0, 0.0);
    out
}

// shopislandclear.rs `installation`, `CENTRES`, `selection`, `pieces` -----------------

pub const MODEL_NAMES: [&str; 8] = [ROOF, GLASS, DECK, GANGWAY, FLOAT, CLEAT, PORTAL, LEAF];

/// The three installations in `CENTRES` order: the mansion (the villa), the helipad and
/// the private dock.
pub const UPGRADES: [u32; 3] = [MANSION, HELIPAD, DOCK_KEY];
pub const CENTRES: [[f32; 3]; 3] = [VILLA, PAD, DOCK];

/// Whether a deed key installs scenery at a place of its own: the three buildings, the
/// gym, the vault and the cash display.
pub fn installation(key: u32) -> bool {
    UPGRADES.contains(&key)
        || key == crate::deed::GYM
        || key == couriers::SAFE_SITE
        || key == piles::SITE
}

/// Which installations the owner has bought: the land alone places nothing.
pub fn selection(deeds: Deeds) -> [bool; 3] {
    UPGRADES.map(|key| deeds.owned(key))
}

/// The props of installation `index` (0 villa, 1 helipad, 2 pier), the villa's moved to its
/// middle. From the hall the pier's cleats and far pad lamps are out of view: in the
/// interior set every walking and landing surface stays, those do not.
pub fn pieces(index: usize, interior: bool) -> Vec<Prop> {
    let list = match index {
        0 => villa_layout(interior),
        1 => pad(),
        2 => dock(),
        _ => return Vec::new(),
    };
    list.into_iter()
        .filter(|(name, _, _)| {
            !interior
                || !matches!(
                    *name,
                    "prop_am_dock_mooring_01a" | "prop_am_light_helipad_01a"
                )
        })
        .map(|(name, mut at, heading)| {
            if index == 0 {
                for i in 0..3 {
                    at[i] += VILLA[i];
                }
            }
            Prop {
                model: crate::model_key(name),
                at,
                heading,
                nosnap: true,
                tilt: 0.0,
            }
        })
        .collect()
}

/// All the pieces of the three installations with the skirt (`false`) or from the hall.
pub fn buildings(interior: bool) -> usize {
    (0..3).map(|i| pieces(i, interior).len()).sum()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn key(name: &str) -> u64 {
        crate::model_key(name)
    }

    #[test]
    fn interior_only_sheds_the_below_floor_skirt() {
        let full = villa_layout(false);
        let inside = villa_layout(true);
        assert_eq!(full.len() - inside.len(), 20);
        let mut skirt = Vec::new();
        foundation(&mut skirt);
        assert!(full.iter().all(|p| inside.contains(p) || skirt.contains(p)));
    }

    #[test]
    fn floor_supports_the_villa_and_both_terraces() {
        let parts = villa_layout(false);
        assert_eq!(parts.len(), 180);
        let floor: Vec<_> = parts
            .iter()
            .filter(|p| p.0 == DECK && p.1[2] == -FLOAT_TOP)
            .collect();
        assert_eq!(floor.len(), 63);
        for col in -3..=3 {
            for row in -4..=4 {
                let expected = [col as f32 * WIDTH, row as f32 * ROW, -FLOAT_TOP];
                assert!(floor.iter().any(|p| p.1 == expected && p.2 == 0.0));
            }
        }
        // The first 71 pieces are the continuous entrance, aisle and steps the courier
        // waits for (shopislandcouriers.rs `site_made(MANSION) >= 71`).
        assert!(parts[..71].iter().all(|p| p.0 == DECK));
        assert!(parts[71..91].iter().all(|p| p.0 == DECK));
    }

    #[test]
    fn recessed_foundation_reaches_the_sand_around_the_perimeter() {
        let mut rim = Vec::new();
        foundation(&mut rim);
        assert_eq!(rim.len(), 20);
        let edge_x = 3.5 * WIDTH - 0.15;
        let edge_y = 4.5 * ROW - 0.15;
        for side in [-1.0, 1.0] {
            for i in -160..=160 {
                let t = i as f32 / 160.0;
                for (x, y) in [(side * edge_x, t * edge_y), (t * edge_x, side * edge_y)] {
                    assert!(rim.iter().any(|&(_, [px, py, pz], heading)| {
                        let (w, d) = if heading == 0.0 {
                            (WIDTH, ROW)
                        } else {
                            (ROW, WIDTH)
                        };
                        (x - px).abs() <= 0.5 * w
                            && (y - py).abs() <= 0.5 * d
                            && pz + FLOAT_TOP >= -0.932
                            && 3.45 + pz - 0.536_621 <= 2.0
                    }));
                }
            }
        }
    }

    #[test]
    fn entrance_has_continuous_walkable_treads_from_the_sand() {
        let parts = villa_layout(false);
        // Sweep three paths up the stairs, across the threshold and
        // through the hall, taking the highest exposed panel at each sample.
        for x in [-1.0_f32, 0.0, 1.0] {
            let mut height = 2.07;
            let mut rises = 0;
            for sample in -265..=155 {
                let y = sample as f32 * 0.05;
                let mut top = 2.07_f32;
                for &(model, [px, py, pz], _) in &parts {
                    if model == DECK && (x - px).abs() <= WIDTH * 0.5 && (y - py).abs() <= ROW * 0.5
                    {
                        top = top.max(3.45 + pz + FLOAT_TOP);
                    }
                }
                if top > height {
                    rises += 1;
                }
                assert!((0.0..=0.16).contains(&(top - height)));
                height = top;
            }
            assert_eq!(rises, STEPS + 1);
            assert!((height - 3.45).abs() < 0.001);
        }
    }

    #[test]
    fn glazing_and_furniture_leave_the_hall_and_terrace_exits_open() {
        let parts = villa_layout(false);
        assert!(!parts.iter().any(|p| p.0.contains("door")));
        assert_eq!(parts.iter().filter(|p| p.0 == GLASS).count(), 58);
        for (model, [x, y, _], heading) in parts {
            if model == GLASS {
                if heading == 0.0 {
                    assert!(x + PANE <= -1.22 || x >= 1.22);
                } else {
                    assert!(x.abs() > 2.4);
                    assert!(y + PANE <= -4.92 || y >= -2.47);
                }
            } else if !matches!(model, ROOF | DECK) {
                assert!(x.abs() >= 3.0);
            }
        }
    }

    #[test]
    fn gangway_bounds_join_the_surveyed_bank_to_the_pontoon() {
        let pieces = dock();
        let mut edge = DOCK[1];
        for &(model, [x, y, _], heading) in &pieces[..3] {
            assert_eq!((model, x, heading), (GANGWAY, DOCK[0], 270.0));
            let overlap = y + HINGE - edge;
            assert!((-0.001..=0.10).contains(&overlap));
            edge = y - 11.231;
        }
        let floats: Vec<_> = pieces.iter().filter(|p| p.0 == FLOAT).collect();
        assert_eq!(floats.len(), 6);
        for side in floats.as_chunks::<3>().0 {
            let mut end = edge;
            for &&(_, [x, y, z], _) in side {
                assert!((x - DOCK[0]).abs() <= WIDTH * 0.5 + 0.001);
                assert!((-0.001..=0.10).contains(&(y + ROW * 0.5 - end)));
                assert!((z + FLOAT_TOP - TOP).abs() < 0.001);
                end = y - ROW * 0.5;
            }
            assert!((-5702.0..-5700.0).contains(&end));
        }
        for (_, at, _) in pieces.iter().filter(|p| p.0 == CLEAT) {
            assert!((at[0] - DOCK[0]).abs() > 3.5);
        }
        assert_eq!(PIER_END[1], DOCK[1] - 3.0 * STEP - 3.0 * ROW);
    }

    #[test]
    fn pier_coverage_ends_at_the_deck_edges() {
        for i in 0..=40 {
            assert!(on_dock([DOCK[0], DOCK[1] - i as f32, 2.0]));
        }
        for side in [-1.0, 1.0] {
            assert!(!on_dock([DOCK[0] + side, -5690., 2.0]));
            assert!(on_dock([DOCK[0] + 4.0 * side, -5698., 2.0]));
            assert!(!on_dock([DOCK[0] + 4.5 * side, -5698., 2.0]));
        }
        assert!(!on_dock([DOCK[0], -5702., 2.0]));
        assert!(!on_dock([DOCK[0], -5699., 0.2]));
        assert!(!on_dock([DOCK[0], -5699., 6.0]));
    }

    #[test]
    fn landing_lights_stay_low_and_away_from_the_pier() {
        let lights = pad();
        assert_eq!(lights[45].1, PAD);
        assert_eq!(lights.len(), 54);
        for i in 0..=8 {
            let (s, c) = (i as f32 * core::f32::consts::FRAC_PI_4).sin_cos();
            let r = if i == 8 { 0.0 } else { 2.6 };
            assert!(lights[..36].iter().any(|&(model, [x, y, z], _)| {
                model == FLOAT
                    && (z + FLOAT_TOP - PAD[2]).abs() < 0.001
                    && (x - PAD[0] - r * c).abs() < WIDTH * 0.5
                    && (y - PAD[1] - r * s).abs() < ROW * 0.5
            }));
        }
        for (_, [x, y, z], _) in &lights[46..] {
            assert!((x - PAD[0]).hypot(y - PAD[1]) > 7.8);
            assert!(z + 0.295 < PAD[2] + 0.5);
        }
        for (_, [x, y, _], _) in dock() {
            assert!((x - PAD[0]).hypot(y - PAD[1]) > 16.0);
        }
    }

    #[test]
    fn walk_through_the_portal_to_the_cash() {
        let parts = vault_layout();
        assert_eq!(parts.len(), 13);
        assert_eq!(parts.iter().filter(|p| p.0 == BOXES).count(), 5);
        for p in parts {
            let x = p.1[0] - SAFE[0];
            let y = p.1[1] - SAFE[1];
            if p.0 == PORTAL {
                assert_eq!((x, y), (0.0, -5.0));
            } else if p.0 == LEAF {
                assert!(x > 1.1 && p.2 == 0.0);
                // South edge of the bolts must clear the post's north face.
                assert!(p.1[1] - 0.707 > -5602.2 + 0.20);
            } else if p.0 != RETURN {
                assert!(x.abs() > 2.4 || y > 0.48);
            }
        }
    }

    #[test]
    fn returns_seal_both_jambs_without_clipping_the_opening_door_or_cash() {
        // Loaded model bounds from IslandBuy 105133, in metres.
        let parts = vault_layout();
        let leaf = parts.iter().find(|p| p.0 == LEAF).unwrap();
        for side in [-1.0, 1.0] {
            let on_side = |model: &str| {
                parts
                    .iter()
                    .find(|p| p.0 == model && side * (p.1[0] - SAFE[0]) > 0.0)
                    .unwrap()
            };
            let panel = on_side(RETURN);
            let wall = on_side(SIDE_WALL);
            let x = side * (panel.1[0] - SAFE[0]);
            let y = panel.1[1] - SAFE[1];
            assert_eq!(panel.2, 180.0);
            // Leave the full 2.50 m bore and lap the inside of the jamb.
            assert!((1.25..1.40).contains(&(x - 0.75)));
            assert!(x + 0.75 > side * (wall.1[0] - SAFE[0]) + 0.11);
            assert!(panel.1[1] - 0.11 > wall.1[1] - 3.0);
            assert!(panel.1[1] - 0.11 > leaf.1[1] + 0.26);
            assert!(y - 0.11 > -5.42 && y + 0.11 < -4.85);
            assert!(panel.1[2] < SAFE[2] && panel.1[2] + 3.59 > SAFE[2] + 3.0);
        }
    }

    #[test]
    fn deed_alone_places_nothing_and_each_addition_stands_alone() {
        assert_eq!(selection(Deeds(u32::MAX)), [true; 3]);
        assert_eq!(selection(Deeds(0)), [false; 3]);
        assert_eq!(selection(Deeds(1)), [false; 3]);
        for mask in 0u8..8 {
            let expect = [mask & 1 != 0, mask & 2 != 0, mask & 4 != 0];
            let mut d = Deeds(1);
            if expect[0] {
                d.buy(MANSION);
            }
            if expect[1] {
                d.buy(HELIPAD);
            }
            if expect[2] {
                d.buy(DOCK_KEY);
            }
            assert_eq!(selection(d), expect);
        }
        for (i, center) in CENTRES.into_iter().enumerate() {
            for interior in [false, true] {
                let kit = pieces(i, interior);
                assert!(!kit.is_empty());
                for (j, part) in kit.iter().enumerate() {
                    assert!(part.nosnap && part.tilt == 0.0);
                    assert!(crate::dist(part.at, center) < 60.0);
                    assert!(
                        !kit[..j]
                            .iter()
                            .any(|p| p.model == part.model && p.at == part.at)
                    );
                }
            }
        }
        // The interior keeps every walking and landing surface and sheds the trim.
        assert_eq!(buildings(false) - buildings(true), 20 + 4 + 8);
        assert_eq!(buildings(true), 180 - 20 + 54 - 8 + 13 - 4);
        assert_eq!(buildings(false) - buildings(true), 32);
        assert_eq!(key("prop_am_tv_04a"), 0x5e89_2915_7760_868e);
        assert!(installation(MANSION) && installation(HELIPAD) && installation(DOCK_KEY));
        assert!(installation(crate::deed::GYM));
        assert!(installation(couriers::SAFE_SITE));
        assert!(installation(piles::SITE));
        assert!(!installation(crate::deed::KEY));
        assert!(!installation(crate::deed::SECURITY));
        assert_eq!(CENTRES, [VILLA, PAD, DOCK]);
        assert_eq!(PIER_END[2], TOP);
        let _ = MODEL_NAMES;
    }
}
