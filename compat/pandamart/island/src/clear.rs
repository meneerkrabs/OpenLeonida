//! Reversible island scenery, the clearing (shopislandclear.rs): the island's own trees and
//! bushes are hidden by model in three surveyed zones while the owner is near, six hides or
//! unhides a tick, each removal matched to the exact centre, radius and key it was set with.
//! Do not move terrain, pickups, scripted entities, the camera or the player's attachments.
//! A circular hide on the entire island would reach the northern cay. The three
//! installations (the villa, the helipad and the pier) follow the deeds through the room
//! maker's sites; from the hall the trim that cannot be seen is left out.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::deed::{Deeds, HELIPAD, KEY};
use crate::scenery::VILLA;
use crate::scenery::{CENTRES, UPGRADES, pieces, selection};
use crate::{Intent, Point, Sites, dist};
use pandamart_vehicles::model_key;
use std::sync::OnceLock;

pub const ZONES: [([f32; 3], f32); 3] = [
    ([-7587.0, -5607.0, 2.0], 112.0),
    ([-7710.0, -5628.0, 2.0], 88.0),
    ([-7474.0, -5640.0, 2.0], 79.0),
];

// Scenery from the type-4 pool only. Include the shoreline models that
// stream in when walking to the far tips. Keep the local static clusters
// even when the name table has no display name for the model.
/// The 31 scenery keys: 24 named models of the survey and the local static clusters the name
/// table has no display name for.
pub const MODEL_COUNT: usize = 31;
static MODELS: OnceLock<[u64; MODEL_COUNT]> = OnceLock::new();

/// The keys, hashed once (MurmurHash3 of the lower-cased name, the title's model key).
pub fn models() -> &'static [u64; MODEL_COUNT] {
    MODELS.get_or_init(|| {
        [
            model_key("veg_bush_mangrove_lrg_01"),
            model_key("veg_bush_mangrove_lrg_02"),
            model_key("veg_bush_mangrove_med_dead_01"),
            model_key("veg_bush_mangrove_sml_01"),
            model_key("veg_grass_sea_oat_lrg_02"),
            model_key("veg_grass_sea_oat_lrg_02_pm"),
            model_key("veg_tree_black_mangrove_lrg_if_01"),
            model_key("veg_tree_black_mangrove_lrg_if_02"),
            model_key("veg_tree_black_mangrove_med_01"),
            model_key("veg_tree_black_mangrove_med_02"),
            model_key("veg_tree_black_mangrove_med_if_01"),
            model_key("veg_tree_black_mangrove_sap_01"),
            model_key("veg_tree_button_mangrove_lrg_01"),
            model_key("veg_tree_button_mangrove_med_01"),
            model_key("veg_tree_maple_sap_02"),
            model_key("veg_tree_maple_sap_04"),
            model_key("veg_tree_red_mangrove_sap_01"),
            model_key("veg_tree_red_mangrove_sml_01"),
            model_key("veg_tree_seagrape_sml_01"),
            model_key("veg_tree_red_mangrove_sml_02"),
            model_key("veg_tree_red_mangrove_med_01"),
            model_key("veg_tree_red_mangrove_lrg_if_01"),
            model_key("veg_tree_red_mangrove_lrg_01"),
            model_key("veg_bush_sea_lavander_med_01"),
            0xb3d4_3a06_b1dc_ba85,
            0x4041_22fb_c09e_1074,
            0x5fd8_dad6_360f_796a,
            0x81e4_e286_3f7b_6039,
            0xaf1c_201e_163a_e2f0,
            0x441b_27d5_568a_c28c,
            0x2b66_367e_8f9e_8832,
        ]
    })
}

pub const COUNT: usize = MODEL_COUNT * ZONES.len();
/// Hides or unhides per maker tick, including a reversal mid-stream.
pub const PER_TICK: usize = 6;
/// Within this of the island's middle (3D, from the approach when flying) the scenery goes.
pub const NEAR: f32 = 420.0;
/// Once applied, this far out it stays (hysteresis).
pub const KEEP: f32 = 500.0;
/// The sites of the three installations: their props are made within this of their middle.
pub const SITE_RADIUS: f32 = 275.0;
const CHECK_MS: u64 = 500;

#[derive(Clone, Copy)]
pub struct ClearSight {
    pub now: u64,
    pub pos: Point,
    /// The save is restored and the land is his.
    pub ready: bool,
    pub deeds: Deeds,
    /// A flight to the island is under way (shopair): the pilot checks the platform at the
    /// island's height before descending.
    pub air_active: bool,
}

/// The clearing's state: how many hides stand, which installations are enabled and whether
/// the player is in the villa.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Clearing {
    pub applied: usize,
    pub enabled: [bool; 3],
    pub interior: bool,
    expected: [usize; 3],
    counts: [usize; 3],
    next_check: u64,
    /// The test path of the isolated stretch script: scenery without a deed.
    pub trial: bool,
}

fn inside_villa(pos: Point, margin: f32) -> bool {
    (pos[0] - VILLA[0]).abs() < 8.5 + margin
        && (pos[1] - VILLA[1]).abs() < 7.0 + margin
        && (pos[2] - VILLA[2] - 1.0).abs() < 1.2
}

/// Whether a flat point lies within one of the three zones.
pub fn covered(x: f32, y: f32) -> bool {
    ZONES.iter().any(|&(p, r)| dist([x, y, 2.0], p) < r)
}

impl Clearing {
    /// One maker tick. The host's `sites` receive the installations' wanted props and carry
    /// its `made` counts (shoprooms.rs `site_made`); `out` the hides and unhides. Nothing is
    /// placed by the deed alone.
    pub fn tick(&mut self, s: &ClearSight, sites: &mut Sites, out: &mut Vec<Intent>) {
        let deed = s.ready && s.deeds.owned(KEY);
        let owned = self.trial || deed;
        // The pilot checks the platform before descending. A route that
        // climbed over an obstacle can still be above the 420 m sphere.
        let mut approach = s.pos;
        if deed && s.air_active && s.deeds.owned(HELIPAD) {
            approach[2] = ZONES[0].0[2];
        }
        let close = dist(approach, ZONES[0].0) < if self.applied == 0 { NEAR } else { KEEP };
        let target = if owned && close { COUNT } else { 0 };
        if deed || self.enabled.contains(&true) {
            self.sync_upgrades(
                s.now,
                deed && close && self.applied == COUNT,
                s.deeds,
                s.pos,
                sites,
            );
        }
        if self.applied == target {
            return;
        }
        // Bound work per frame, including reversal mid-stream. Match each
        // removal to the exact center, radius and key used to set that hide.
        for _ in 0..PER_TICK {
            let add = self.applied < target;
            let i = if add { self.applied } else { self.applied - 1 };
            let (center, radius) = ZONES[i % ZONES.len()];
            let model = models()[i / ZONES.len()];
            out.push(if add {
                self.applied += 1;
                Intent::HideModel {
                    at: center,
                    radius,
                    model,
                }
            } else {
                self.applied -= 1;
                Intent::UnhideModel {
                    at: center,
                    radius,
                    model,
                }
            });
            if self.applied == target {
                break;
            }
        }
    }

    /// The regular site manager retains each requested prop until the player
    /// leaves. It owns all creation limits, handle validation and cleanup.
    fn sync_upgrades(
        &mut self,
        now: u64,
        owned: bool,
        deeds: Deeds,
        pos: Point,
        sites: &mut Sites,
    ) {
        if now < self.next_check && owned {
            return;
        }
        self.next_check = now.saturating_add(CHECK_MS);
        let want = if owned { selection(deeds) } else { [false; 3] };
        // Hysteresis keeps trim from streaming in and out on the threshold.
        let margin = if self.interior { 0.8 } else { 0.0 };
        let interior = want == [true; 3] && inside_villa(pos, margin);
        for (i, key) in UPGRADES.into_iter().enumerate() {
            if want[i] != self.enabled[i] || self.interior != interior {
                let list = if want[i] {
                    pieces(i, interior)
                } else {
                    Vec::new()
                };
                self.expected[i] = list.len();
                self.counts[i] = 0;
                sites.set(
                    key,
                    CENTRES[i],
                    if want[i] { SITE_RADIUS } else { 0.0 },
                    list,
                );
            }
            if want[i] && self.counts[i] != sites.made(key) {
                self.counts[i] = sites.made(key);
            }
        }
        self.interior = interior;
        self.enabled = want;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sight(now: u64, pos: Point, deeds: Deeds) -> ClearSight {
        ClearSight {
            now,
            pos,
            ready: true,
            deeds,
            air_active: false,
        }
    }

    #[test]
    fn covers_shores_and_excludes_the_adjoining_cay() {
        for [x, y] in [
            [-7782.0, -5605.0],
            [-7772.0, -5646.0],
            [-7673.0, -5565.0],
            [-7614.0, -5527.0],
            [-7521.0, -5533.0],
            [-7420.0, -5659.0],
            [-7486.0, -5674.0],
            [-7654.0, -5670.0],
            [crate::deed::SITE[0], crate::deed::SITE[1]],
            [crate::deed::LANDING[0], crate::deed::LANDING[1]],
        ] {
            assert!(covered(x, y));
        }
        assert!(!covered(-7716.0, -5502.0));
        for (i, key) in models().iter().enumerate() {
            assert!(!models()[..i].contains(key));
        }
        for key in [
            0xb072_bc68_0cd1_05c7,
            0xf6cd_fa62_d56f_e9cb,
            0xc6fa_8aa8_5abc_6724,
            0xe6fa_3692_6486_7aa8,
        ] {
            assert!(!models().contains(&key));
        }
        // The first 24 keys are the survey's named models.
        assert_eq!(models()[0], 0x254d_e5ef_0cd2_f8bb);
        assert_eq!(models()[3], 0xe6a4_6e72_c563_6a3c);
        assert_eq!(models()[23], 0x0739_1cd2_8d06_e070);
        assert_eq!(COUNT, 93);
    }

    #[test]
    fn full_vault_and_courier_fit_the_room_budget() {
        use crate::{RESERVE_FOR_GAME, gym, piles};
        let buildings = |inside| crate::scenery::buildings(inside);
        let shared = crate::scenery::vault_layout().len() + crate::guards::COUNT + 2; // courier and bag
        let left = 400 - RESERVE_FOR_GAME as usize - shared;
        assert!(buildings(true) + piles::FULL <= left);
        assert!(buildings(false) + piles::OUTSIDE + gym::PIECES <= left);
        assert!(crate::scenery::installation(crate::deed::GYM));
    }

    #[test]
    fn scenery_follows_the_deed_six_a_tick_and_reverses_exactly() {
        let mut c = Clearing::default();
        let mut sites = Sites::default();
        let mut out = Vec::new();
        let on_island = crate::deed::SITE;
        // No deed: nothing at all, even on the island.
        c.tick(&sight(0, on_island, Deeds(0)), &mut sites, &mut out);
        assert_eq!((c.applied, out.len()), (0, 0));
        assert!(sites.all().is_empty());
        // His island: 93 hides in sixteen ticks of at most six, each matched to its zone.
        let deeds = Deeds(1);
        for _ in 0..16 {
            c.tick(&sight(0, on_island, deeds), &mut sites, &mut out);
        }
        assert_eq!(c.applied, COUNT);
        assert_eq!(out.len(), COUNT);
        for (i, intent) in out.iter().enumerate() {
            let Intent::HideModel { at, radius, model } = *intent else {
                panic!("{intent:?}")
            };
            let (center, r) = ZONES[i % ZONES.len()];
            assert_eq!((at, radius), (center, r));
            assert_eq!(model, models()[i / ZONES.len()]);
        }
        // At the count nothing more is asked.
        c.tick(&sight(1_000, on_island, deeds), &mut sites, &mut out);
        assert_eq!(out.len(), COUNT);
        // Leaving: within 500 m it stays; beyond, the same hides come off in reverse.
        let far = [on_island[0] + 470.0, on_island[1], on_island[2]];
        c.tick(&sight(2_000, far, deeds), &mut sites, &mut out);
        assert_eq!((c.applied, out.len()), (COUNT, COUNT));
        let away = [on_island[0] + 560.0, on_island[1], on_island[2]];
        c.tick(&sight(3_000, away, deeds), &mut sites, &mut out);
        assert_eq!((c.applied, out.len()), (COUNT - 6, COUNT + 6));
        let Intent::UnhideModel { at, model, .. } = out[COUNT] else {
            panic!("{:?}", out[COUNT])
        };
        let i = COUNT - 1;
        assert_eq!(at, ZONES[i % ZONES.len()].0);
        assert_eq!(model, models()[i / ZONES.len()]);
        for _ in 0..15 {
            c.tick(&sight(4_000, away, deeds), &mut sites, &mut out);
        }
        assert_eq!((c.applied, out.len()), (0, 2 * COUNT));
        c.tick(&sight(5_000, away, deeds), &mut sites, &mut out);
        assert_eq!(out.len(), 2 * COUNT);
        // Coming back from far: the 420 m sphere, not the 500 m one.
        c.tick(&sight(6_000, far, deeds), &mut sites, &mut out);
        assert_eq!(c.applied, 0);
        c.tick(&sight(7_000, on_island, deeds), &mut sites, &mut out);
        assert_eq!(c.applied, 6);
        // A reversal mid-stream takes the last hide off first.
        c.tick(&sight(8_000, away, deeds), &mut sites, &mut out);
        assert_eq!(c.applied, 0);
        assert!(matches!(out.last(), Some(Intent::UnhideModel { .. })));
        // The trial switch clears the scenery without a deed, never the installations.
        c.trial = true;
        c.tick(&sight(9_000, on_island, Deeds(0)), &mut sites, &mut out);
        assert_eq!(c.applied, 6);
        assert!(sites.all().is_empty());
        assert_eq!(c.enabled, [false; 3]);
    }

    #[test]
    fn flying_in_checks_the_platform_height_only_with_a_helipad() {
        let mut c = Clearing::default();
        let mut sites = Sites::default();
        let mut out = Vec::new();
        // 400 m above the island: out of the 420 m sphere in 3D, inside once the approach
        // is taken at the island's height.
        let high = [crate::deed::SITE[0], crate::deed::SITE[1], 430.0];
        let mut s = sight(0, high, Deeds(1));
        s.air_active = true;
        c.tick(&s, &mut sites, &mut out);
        assert_eq!(c.applied, 0);
        let all = Deeds(1 | (1 << 2));
        s.deeds = all;
        c.tick(&s, &mut sites, &mut out);
        assert_eq!(c.applied, 6);
        // Without a flight in progress the same height is simply far away.
        let mut c = Clearing::default();
        s.deeds = all;
        s.air_active = false;
        c.tick(&s, &mut sites, &mut out);
        assert_eq!(c.applied, 0);
    }

    #[test]
    fn installations_follow_the_deeds_and_trim_yields_inside_the_villa() {
        let mut c = Clearing::default();
        let mut sites = Sites::default();
        let mut out = Vec::new();
        let land = Deeds(1);
        c.tick(&sight(0, crate::deed::SITE, land), &mut sites, &mut out);
        assert!(sites.all().is_empty());
        assert_eq!(c.enabled, [false; 3]);
        // As in v7, the installations sync once the scenery hides are all applied.
        for i in 1..16 {
            c.tick(
                &sight(i * 100, crate::deed::SITE, land),
                &mut sites,
                &mut out,
            );
        }
        assert_eq!(c.applied, COUNT);
        c.tick(&sight(1_600, crate::deed::SITE, land), &mut sites, &mut out);
        assert_eq!(c.enabled, [false; 3]);
        // Each addition stands alone at its middle, within 275 m.
        let mansion = Deeds(1 | (1 << 1));
        c.tick(
            &sight(2_100, crate::deed::SITE, mansion),
            &mut sites,
            &mut out,
        );
        assert_eq!(c.enabled, [true, false, false]);
        let villa = sites.get(crate::deed::MANSION).expect("villa");
        assert_eq!((villa.at, villa.radius), (CENTRES[0], SITE_RADIUS));
        assert_eq!(villa.props.len(), 180);
        assert_eq!(c.expected, [180, 0, 0]);
        // Checked twice a second: a deed bought in between changes nothing until then.
        let all = Deeds(1 | (1 << 1) | (1 << 2) | (1 << 3));
        c.tick(&sight(2_400, crate::deed::SITE, all), &mut sites, &mut out);
        assert_eq!(c.enabled, [true, false, false]);
        c.tick(&sight(2_600, crate::deed::SITE, all), &mut sites, &mut out);
        assert_eq!(c.enabled, [true; 3]);
        assert_eq!(sites.all().len(), 3);
        assert_eq!(sites.expected(crate::deed::HELIPAD), 54);
        assert_eq!(sites.expected(crate::deed::DOCK), 13);
        // The host's made counts are followed (reported through the sites).
        sites.report(crate::deed::MANSION, 71);
        c.tick(&sight(3_100, crate::deed::SITE, all), &mut sites, &mut out);
        assert_eq!(c.counts, [71, 0, 0]);
        sites.report(crate::deed::MANSION, 0);
        // In the hall the trim goes: the skirt, the pier's cleats and the far pad lamps.
        let hall = [
            CENTRES[0][0] + 1.0,
            CENTRES[0][1] + 1.0,
            CENTRES[0][2] + 1.0,
        ];
        c.tick(&sight(3_600, hall, all), &mut sites, &mut out);
        assert!(c.interior);
        assert_eq!(sites.expected(crate::deed::MANSION), 160);
        assert_eq!(sites.expected(crate::deed::HELIPAD), 46);
        assert_eq!(sites.expected(crate::deed::DOCK), 9);
        // Hysteresis: a little outside the floor still counts as inside.
        let edge = [CENTRES[0][0] + 9.0, CENTRES[0][1], CENTRES[0][2] + 1.0];
        c.tick(&sight(4_100, edge, all), &mut sites, &mut out);
        assert!(c.interior);
        let outside = [CENTRES[0][0] + 9.5, CENTRES[0][1], CENTRES[0][2] + 1.0];
        c.tick(&sight(4_600, outside, all), &mut sites, &mut out);
        assert!(!c.interior);
        assert_eq!(sites.expected(crate::deed::MANSION), 180);
        assert_eq!(sites.expected(crate::deed::DOCK), 13);
        // Away from the island the sites are retired; back again they return.
        let away = [crate::deed::SITE[0] + 900.0, crate::deed::SITE[1], 3.0];
        c.tick(&sight(5_100, away, all), &mut sites, &mut out);
        assert!(sites.all().is_empty());
        assert_eq!(c.enabled, [false; 3]);
        // Back again the scenery is cleared first (six a tick), then the buildings return.
        for i in 0..16 {
            c.tick(&sight(5_600 + i * 100, outside, all), &mut sites, &mut out);
        }
        assert_eq!(c.applied, COUNT);
        c.tick(&sight(7_200, outside, all), &mut sites, &mut out);
        assert_eq!(sites.all().len(), 3);
        // Another save: nothing of his, nothing kept.
        c.tick(&sight(7_700, outside, Deeds(0)), &mut sites, &mut out);
        assert!(sites.all().is_empty());
        // Only hides and unhides ever leave the clearing; each at a surveyed zone.
        assert!(out.iter().all(|i| match i {
            Intent::HideModel { at, .. } | Intent::UnhideModel { at, .. } =>
                ZONES.iter().any(|z| z.0 == *at),
            _ => false,
        }));
        // Six unhides leaving, six when another save arrives.
        assert_eq!(
            out.iter()
                .filter(|i| matches!(i, Intent::UnhideModel { .. }))
                .count(),
            12
        );
    }
}
