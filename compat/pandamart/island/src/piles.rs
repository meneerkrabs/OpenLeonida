//! A display of the delivered, uncollected balance (shopislandpiles.rs): the cash in the
//! walk-in vault, in tiers from one bundle to three courses of banknotes and six full carts.
//! All pieces go through the room maker. Only the vault's collection prompt can move money.
//! The display only decreases for a smaller balance or when leaving the villa: the script
//! table charges tasks before the creation callback, and resizing every frame from that
//! transient count caused repeated delete and create loops.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::couriers::SAFE;
use crate::{Made, Point, Prop, PropState, RESERVE_FOR_GAME, Sites, model_key};

pub const SITE: u32 = 0x504d_4943;

// The non-pickup models from the home stash. Run 178 measured these
// origins after loading, including the small negative Z on the wheels.
pub const BUNDLE: &str = "prop_am_com_cash_bundle_01e";
pub const NOTES: &str = "prop_am_cs_cash_scatter_01a";
pub const BAG: &str = "prop_am_com_cash_binbag_01a";
pub const CART: &str = "prop_am_ld_mission_air_cash_trolley_01b";
/// A bundle is 86 x 186 x 118 mm.
pub const HEIGHT: f32 = 0.118_15;
pub const FULL: usize = 46;
/// Leave room for the outdoor gym, the full patrol and one active delivery.
pub const OUTSIDE: usize = 8;
/// The display's props are made while he is within this of the safe.
pub const SITE_RADIUS: f32 = 80.0;
/// Active this near the safe (3D).
pub const NEAR: f32 = 75.0;

// Twenty pieces give the vault three courses of banknotes and six full
// carts. Reserve the upper courses for larger balances with room to grow.
pub const TIERS: &[(i64, usize)] = &[
    (1, 1),
    (5_000, 2),
    (10_000, 4),
    (15_000, 6),
    (25_000, 8),
    (50_000, 12),
    (75_000, 14),
    (100_000, 18),
    (150_000, 20),
    (200_000, 22),
    (300_000, 26),
    (350_000, 28),
    (375_000, 30),
    (400_000, 32),
    (425_000, 34),
    (440_000, 36),
    (455_000, 38),
    (470_000, 40),
    (480_000, 42),
    (490_000, 44),
    (500_000, FULL),
];

/// How many pieces a balance shows, within `slots`.
pub fn count(balance: i64, slots: usize) -> usize {
    TIERS
        .iter()
        .rev()
        .find(|&&(amount, n)| amount <= balance && n <= slots)
        .map_or(0, |&(_, n)| n)
}

fn piece(name: &str, x: f32, y: f32, z: f32, heading: f32) -> Prop {
    Prop {
        model: model_key(name),
        at: [SAFE[0] + x, SAFE[1] + y, SAFE[2] + z],
        heading: heading.rem_euclid(360.0),
        nosnap: true,
        tilt: 0.0,
    }
}

/// The first `n` pieces of the full display, so every tier extends the one below it.
pub fn layout(n: usize) -> Vec<Prop> {
    if n == 0 {
        return Vec::new();
    }
    let mut out = Vec::with_capacity(FULL);
    for (level, pairs) in [3, 2, 2, 2, 1, 1].into_iter().enumerate() {
        // A bundle is 86 x 186 x 118 mm. Cross the seams on alternate
        // courses, tapering towards the courier's landing point at the top.
        for i in 0..pairs {
            for side in [-1.0, 1.0] {
                let (x, y, yaw) = if level % 2 == 0 {
                    (side * (0.049 + i as f32 * 0.098), 0.0, 0.0)
                } else {
                    (
                        0.196 * (i as f32 - (pairs - 1) as f32 * 0.5),
                        side * 0.049,
                        90.0,
                    )
                };
                out.push(piece(BUNDLE, x, y, level as f32 * HEIGHT, yaw + side * 1.2));
            }
        }
        if level < 4 {
            // The rear pair face the door. The other glass fronts face
            // the centre aisle, leaving over two metres between the carts.
            for side in [-1.0, 1.0] {
                if level == 0 {
                    out.push(piece(CART, side * 1.45, -0.29, 0.024, 0.0));
                } else {
                    out.push(piece(
                        CART,
                        side * 1.675,
                        -0.25 - level as f32 * 1.25,
                        0.024,
                        -side * 90.0,
                    ));
                }
            }
        }
        if level == 2 {
            for side in [-1.0, 1.0] {
                out.push(piece(BAG, side * 0.62, -0.04, 0.007, side * 4.0));
            }
        }
        if level == 3 {
            for side in [-1.0, 1.0] {
                out.push(piece(NOTES, side * 0.44, -0.61, 0.010, 180.0));
            }
        }
    }
    // Banknotes on the floor between the carts and the aisle. Keep the
    // central footpath clear. The last four spills sit on loaded carts.
    for (x, y, z, heading) in [
        (-0.77, -1.32, 0.011, 175.0),
        (0.79, -1.48, 0.013, 9.0),
        (-0.76, -2.12, 0.012, 6.0),
        (0.68, -2.31, 0.014, 170.0),
        (-0.72, -2.96, 0.013, 190.0),
        (0.74, -3.28, 0.012, 6.0),
        (-0.78, -3.96, 0.012, 355.0),
        (0.76, -4.16, 0.013, 187.0),
        (-1.45, -0.29, 1.236, 4.0),
        (1.45, -0.29, 1.236, 176.0),
        (-1.675, -2.75, 1.236, 87.0),
        (1.675, -4.0, 1.236, 269.0),
    ] {
        out.push(piece(NOTES, x, y, z, heading));
    }
    out.truncate(n.min(out.len()));
    out
}

/// Free slots for the display: the pool's room less the game's reserve, less the two the
/// porter and his bag reserve once (so a new trip cannot shrink a pile the player is
/// watching), less what other sites have taken and less their requests still out.
pub fn budget(
    table: Option<(i32, u32)>,
    displayed: usize,
    waiting: usize,
    courier: usize,
) -> usize {
    let Some((used, capacity)) = table else {
        return 0;
    };
    if used < 0 || used as u32 > capacity || displayed > used as usize {
        return 0;
    }
    (capacity as usize)
        .saturating_sub(RESERVE_FOR_GAME as usize + 2usize.saturating_sub(courier))
        .saturating_sub(used as usize - displayed)
        .saturating_sub(waiting)
}

/// The display's share of the script table right now (shopislandpiles.rs `space`): its own
/// made, making and late pieces count as displayed; other sites' requests still out as waiting.
pub fn space(table: Option<(i32, u32)>, props: &[Made], now: u64, courier: usize) -> usize {
    let mut displayed = 0;
    let mut waiting = 0;
    for p in props.iter().filter(|p| p.until > now) {
        if p.site == Some(SITE) {
            if matches!(
                p.state,
                PropState::Making | PropState::Late | PropState::Made
            ) {
                displayed += 1;
            }
        } else if p.state == PropState::Asked {
            waiting += 1;
        }
    }
    budget(table, displayed, waiting, courier)
}

/// Only decrease a display for a smaller balance or when leaving the villa.
pub fn target(balance: i64, inside: bool, previous: usize, available: usize) -> usize {
    let ceiling = if inside { FULL } else { OUTSIDE };
    let wanted = count(balance, ceiling);
    previous
        .min(wanted)
        .max(count(balance, available.min(ceiling)))
}

/// The display's state (shopislandpiles.rs `Display`).
#[derive(Clone, Debug, PartialEq)]
pub struct Piles {
    pub requested: usize,
    pub made: usize,
    pub top: f32,
}

impl Default for Piles {
    fn default() -> Self {
        Self {
            requested: 0,
            made: 0,
            top: SAFE[2],
        }
    }
}

impl Piles {
    /// Follow the top of the bundles actually standing in the vault, including
    /// while a partial collection removes the upper courses.
    pub fn drop_point(&self) -> Point {
        [SAFE[0], SAFE[1], self.top]
    }

    /// One maker tick. `active` is v7's: the safe ready, the vault unlocked and the player
    /// within 75 m of the safe; `balance` the safe's cash (0 when not active); `room` the
    /// display's share of the table (`space`); `lootable` the game's loot check.
    #[allow(clippy::too_many_arguments)] // One maker tick's readings.
    pub fn tick(
        &mut self,
        now: u64,
        active: bool,
        balance: i64,
        interior: bool,
        room: usize,
        props: &[Made],
        sites: &mut Sites,
        lootable: &dyn Fn(u64) -> bool,
    ) {
        let balance = if active { balance } else { 0 };
        let capacity = if balance > 0 && self.requested < FULL {
            room
        } else {
            0
        };
        let n = target(balance, interior, self.requested, capacity);
        if n != self.requested {
            let mut pieces = layout(n);
            pieces.retain(|p| !lootable(p.model));
            sites.set(
                SITE,
                SAFE,
                if pieces.is_empty() { 0.0 } else { SITE_RADIUS },
                pieces,
            );
            self.requested = n;
            self.made = 0;
        }
        self.top = SAFE[2];
        if n > 0 {
            let bundle = model_key(BUNDLE);
            for p in props.iter().filter(|p| {
                p.site == Some(SITE)
                    && p.state == PropState::Made
                    && p.model == bundle
                    && p.until > now
            }) {
                self.top = self.top.max(p.at[2] + HEIGHT);
            }
            let made = sites.made(SITE);
            if made != self.made {
                self.made = made;
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn key(name: &str) -> u64 {
        model_key(name)
    }

    #[test]
    fn tiers_add_only_new_pieces_and_empty_with_the_vault() {
        let mut last = layout(count(0, 100));
        assert!(last.is_empty());
        for &(amount, n) in TIERS {
            assert_eq!(count(amount - 1, 100), last.len());
            let pile = layout(count(amount, 100));
            assert_eq!(pile.len(), n);
            assert!(pile.starts_with(&last));
            assert!(pile.iter().all(|p| p.nosnap));
            last = pile;
        }
        assert_eq!(count(i64::MAX, 100), FULL);
        assert_eq!(last.iter().filter(|p| p.model == key(NOTES)).count(), 14);
        assert_eq!(last.iter().filter(|p| p.model == key(CART)).count(), 8);
        let first = layout(count(25_000, 20));
        assert_eq!(first.iter().filter(|p| p.model == key(BUNDLE)).count(), 6);
        assert_eq!(first.iter().filter(|p| p.model == key(CART)).count(), 2);
        assert_eq!(
            layout(20).iter().filter(|p| p.model == key(CART)).count(),
            6
        );
        // The full display's last piece is the last banknote on a loaded cart.
        assert_eq!(layout(FULL).len(), FULL);
        assert_eq!(layout(FULL + 10).len(), FULL);
        // Only the four non-pickup models are ever shown.
        let all = [key(BUNDLE), key(NOTES), key(BAG), key(CART)];
        assert!(layout(FULL).iter().all(|p| all.contains(&p.model)));
    }

    #[test]
    fn display_does_not_flicker_as_tasks_stream_in() {
        let mut n = 0;
        for free in [18, 20, 22, 16, 38, 6, 46, 18, 0] {
            let next = target(500_000, true, n, free);
            assert!(next >= n);
            n = next;
        }
        assert_eq!(n, FULL);
        assert_eq!(target(500_000, false, n, 0), OUTSIDE);
        assert_eq!(target(25_000, true, n, 0), 8);
        assert_eq!(target(0, true, n, 46), 0);
    }

    #[test]
    fn cash_yields_to_buildings_and_preserves_courier_space() {
        assert_eq!(count(i64::MAX, budget(Some((244, 400)), 0, 0, 0)), 34);
        for courier in 0..=2 {
            assert_eq!(
                count(
                    i64::MAX,
                    budget(Some((278 + courier as i32, 400)), 20, 0, courier)
                ),
                20
            );
        }
        assert_eq!(count(i64::MAX, budget(Some((250, 400)), 0, 5, 0)), 22);
        assert_eq!(count(i64::MAX, budget(Some((278, 400)), 0, 0, 0)), 0);
        assert_eq!(budget(None, 0, 0, 0), 0);
        assert_eq!(budget(Some((-1, 400)), 0, 0, 0), 0);
        assert_eq!(budget(Some((401, 400)), 0, 0, 0), 0);
        assert_eq!(budget(Some((10, 400)), 11, 0, 0), 0);
        // Making and late pieces count as displayed; other sites' Asked as waiting.
        let now = 1_000;
        let props = [
            Made {
                model: key(BUNDLE),
                at: SAFE,
                entity: [1, 1],
                state: PropState::Making,
                site: Some(SITE),
                until: u64::MAX,
            },
            Made {
                model: key(BUNDLE),
                at: SAFE,
                entity: [0; 2],
                state: PropState::Asked,
                site: Some(SITE),
                until: u64::MAX,
            },
            Made {
                model: key(CART),
                at: SAFE,
                entity: [2, 2],
                state: PropState::Late,
                site: Some(SITE),
                until: u64::MAX,
            },
            Made {
                model: key(CART),
                at: SAFE,
                entity: [3, 3],
                state: PropState::Asked,
                site: Some(0x504d_4903),
                until: u64::MAX,
            },
            Made {
                model: key(CART),
                at: SAFE,
                entity: [4, 4],
                state: PropState::Asked,
                site: None,
                until: 500,
            },
        ];
        // 400 - 120 - 2 = 278; less (275 used - 2 displayed) and 1 waiting.
        assert_eq!(space(Some((275, 400)), &props, now, 0), 4);
        assert_eq!(space(Some((275, 400)), &props, now, 2), 6);
        assert_eq!(space(Some((280, 400)), &props, now, 0), 0);
    }

    #[test]
    fn bundle_courses_support_the_duffel_at_the_centre() {
        for (n, layers) in [(8, 1), (12, 2), (20, 3), (26, 4), (32, 5), (34, 6)] {
            let pile = layout(n);
            for layer in 0..layers {
                let z = SAFE[2] + layer as f32 * HEIGHT;
                let course: Vec<_> = pile
                    .iter()
                    .filter(|p| p.model == key(BUNDLE) && p.at[2] == z)
                    .collect();
                assert!(course.iter().any(|p| p.at[0] <= SAFE[0]));
                assert!(course.iter().any(|p| p.at[0] >= SAFE[0]));
                assert!(course.iter().all(|p| (p.at[1] - SAFE[1]).abs() <= 0.05));
            }
        }
    }

    #[test]
    fn cash_stays_clear_of_the_vault_walls_courier_and_walkway() {
        for p in layout(FULL) {
            // Conservative extents from the loaded model boxes, including yaw.
            let (rx, ry) = if p.model == key(CART) && p.heading == 0.0 {
                (0.579, 0.478)
            } else if p.model == key(CART) {
                (0.478, 0.579)
            } else if p.model == key(NOTES) {
                let dx = (p.at[0] - SAFE[0]).abs();
                // Flat scatter can lie beside the path or on a trolley.
                assert!(dx <= 1.7 && (p.at[2] <= SAFE[2] + 0.015 || dx > 1.4));
                continue;
            } else if p.model == key(BAG) {
                (0.173, 0.225)
            } else {
                let (s, c) = p.heading.to_radians().sin_cos();
                (
                    0.044 * c.abs() + 0.094 * s.abs(),
                    0.044 * s.abs() + 0.094 * c.abs(),
                )
            };
            let x = p.at[0] - SAFE[0];
            let y = p.at[1] - SAFE[1];
            assert!(y - ry > -0.95 || x.abs() - rx > 1.15);
            assert!(x.abs() + rx < 2.17);
            assert!(y - ry > -4.85 && y + ry < 0.20);
        }
    }

    #[test]
    fn the_display_grows_with_the_balance_shrinks_on_collection_and_follows_the_top() {
        let mut d = Piles::default();
        let mut sites = Sites::default();
        let none = |_: u64| false;
        // Inactive: nothing is shown whatever the balance.
        d.tick(0, false, 500_000, false, 300, &[], &mut sites, &none);
        assert!(sites.all().is_empty());
        // A first delivery: one bundle, and the drop point sits on its top.
        d.tick(0, true, 1, false, 300, &[], &mut sites, &none);
        assert_eq!(sites.expected(SITE), 1);
        assert_eq!(sites.get(SITE).unwrap().radius, 80.0);
        assert_eq!(d.drop_point(), SAFE);
        sites.report(SITE, 1);
        let bundle = Made {
            model: key(BUNDLE),
            at: SAFE,
            entity: [1, 1],
            state: PropState::Made,
            site: Some(SITE),
            until: u64::MAX,
        };
        d.tick(0, true, 1, false, 300, &[bundle], &mut sites, &none);
        assert_eq!(d.made, 1);
        let want = SAFE[2] + HEIGHT;
        assert!((d.drop_point()[2] - want).abs() < 0.001);
        // More cash: the tier grows and extends what stands. From the hall the cap is 46.
        d.tick(0, true, 25_000, true, 300, &[bundle], &mut sites, &none);
        assert_eq!(sites.expected(SITE), 8);
        assert!(sites.get(SITE).unwrap().props.starts_with(&layout(1)));
        // A tight table keeps the previous size; it never shrinks from a transient count.
        d.tick(0, true, 500_000, true, 0, &[bundle], &mut sites, &none);
        assert_eq!(sites.expected(SITE), 8);
        d.tick(0, true, 500_000, true, 18, &[bundle], &mut sites, &none);
        assert_eq!(sites.expected(SITE), 18);
        d.tick(0, true, 500_000, true, 300, &[bundle], &mut sites, &none);
        assert_eq!(sites.expected(SITE), FULL);
        // Collecting most of it: the display follows the balance down.
        d.tick(0, true, 5_000, true, 300, &[bundle], &mut sites, &none);
        assert_eq!(sites.expected(SITE), 2);
        // Leaving the villa shows at most eight; emptying it retires the site.
        d.tick(0, true, 500_000, false, 300, &[bundle], &mut sites, &none);
        assert_eq!(sites.expected(SITE), OUTSIDE);
        d.tick(0, true, 0, false, 300, &[bundle], &mut sites, &none);
        assert!(sites.all().is_empty());
        assert_eq!(d.requested, 0);
        assert_eq!(d.drop_point(), SAFE);
        // A model the game offers as loot is never shown: the top course's two notes.
        d.tick(0, true, 400_000, true, 300, &[], &mut sites, &|m| {
            m == key(NOTES)
        });
        assert_eq!(sites.expected(SITE), 32 - 2);
        assert!(
            sites
                .get(SITE)
                .unwrap()
                .props
                .iter()
                .all(|p| p.model != key(NOTES))
        );
    }

    #[test]
    fn an_expired_bundle_no_longer_holds_the_drop_point_up() {
        let bundle = Made {
            model: model_key(BUNDLE),
            at: [SAFE[0], SAFE[1], SAFE[2] + 1.0],
            entity: [1, 1],
            state: PropState::Made,
            site: Some(SITE),
            until: 100,
        };
        let mut piles = Piles::default();
        let mut sites = Sites::default();
        let none = |_| false;
        piles.tick(99, true, 500_000, true, 300, &[bundle], &mut sites, &none);
        assert!(piles.top > SAFE[2] + 1.0);
        piles.tick(100, true, 500_000, true, 300, &[bundle], &mut sites, &none);
        assert_eq!(piles.top, SAFE[2]);
    }
}
