//! The outdoor deed (shopisland.rs): the land, its five additions, the landing marker, the
//! gate for the vault and the bulk sale, and the phone's rows. The map pin and estate
//! boundary refer to the chosen site; the owner's flight waypoint follows the helipad.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::island::IslandView;
use crate::scenery::PAD;
use crate::{Point, Status};
use pandamart_core::{Config, K};

pub const KEY: u32 = 0x504d_4901;
pub const MARK: u32 = 0x504d_4902;
pub const MANSION: u32 = 0x504d_4903;
pub const HELIPAD: u32 = 0x504d_4904;
pub const DOCK: u32 = 0x504d_4905;
pub const SELL: u32 = 0x504d_4906;
pub const SECURITY: u32 = 0x504d_4907;
pub const GYM: u32 = 0x504d_4908;
pub const NAME: &str = "Panda Key Private Island";
pub const UPGRADES: [(u32, &str, K); 5] = [
    (MANSION, "Mansion", K::ISLAND_MANSION),
    (HELIPAD, "Helipad", K::ISLAND_HELIPAD),
    (DOCK, "Private dock", K::ISLAND_DOCK),
    (SECURITY, "Roving security", K::ISLAND_SECURITY),
    (GYM, "Workout area", K::ISLAND_GYM),
];
/// The keys in the phone's order under Homes: the land, its marker, the five additions and
/// the sale.
pub const ROWS: [u32; 8] = [KEY, MARK, MANSION, HELIPAD, DOCK, SECURITY, GYM, SELL];

pub fn upgrade(key: u32) -> Option<(&'static str, K)> {
    UPGRADES
        .iter()
        .find(|row| row.0 == key)
        .map(|&(_, label, price)| (label, price))
}

/// Dec 16 IslandScout manual survey. `SITE`'s z is a standing position, not a measured floor
/// height. `LANDING`'s z is the accepted pickup surface (the aircraft started its approach
/// 35 m above it). Normal flight checks apply.
pub const SITE: Point = [-7632.90, -5617.07, 3.12];
pub const LANDING: Point = [-7635.04, -5647.56, 1.668];
pub const RADIUS: f32 = 65.0;

/// Where the owner's landing marker goes: the helipad once bought, else the clearing.
pub fn landing(has_pad: bool) -> (Point, &'static str, &'static str) {
    if has_pad {
        (
            PAD,
            "Your helipad is southwest of the island marker.",
            "Helipad marked.",
        )
    } else {
        (
            LANDING,
            "The clearing is 31 m south of the island marker.",
            "Southern clearing marked.",
        )
    }
}

/// The island is always for sale.
pub const fn listed() -> bool {
    true
}

/// The island's deeds as the mod's save keeps them (`h <key hex>` lines, modsave tag `h`):
/// the land and each of the five additions, one line each so the v5 homes load unchanged.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct Deeds(pub u32);

fn bit(key: u32) -> Option<u32> {
    ROWS.iter()
        .filter(|k| **k != MARK && **k != SELL)
        .position(|&k| k == key)
        .map(|i| 1 << i)
}

impl Deeds {
    pub fn has(self, key: u32) -> bool {
        bit(key).is_some_and(|b| self.0 & b != 0)
    }
    /// v7 `has`: the land, or an addition that is bought while the land is.
    pub fn owned(self, key: u32) -> bool {
        listed() && self.has(KEY) && (key == KEY || (upgrade(key).is_some() && self.has(key)))
    }
    /// Sets the bit once; false when already his or not a deed.
    pub fn buy(&mut self, key: u32) -> bool {
        let Some(b) = bit(key) else {
            return false;
        };
        if self.0 & b == 0 {
            self.0 |= b;
            true
        } else {
            false
        }
    }
    pub fn lines(self) -> Vec<String> {
        ROWS.iter()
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
                bits |= bit(k).unwrap_or(0);
            }
        }
        let fresh = bits != self.0;
        self.0 = bits;
        fresh
    }
}

/// Check the deed both before starting payment and before granting the purchase. A stale
/// phone action must never start a charge for an unavailable upgrade.
pub fn refusal(key: u32, deeds: Deeds, gym_ready: bool) -> Option<&'static str> {
    if key != KEY && upgrade(key).is_none() {
        return None;
    }
    if !listed() {
        return Some("The island is not for sale.");
    }
    if key != KEY && !deeds.has(KEY) {
        return Some("Buy the island first.");
    }
    if key == GYM && !gym_ready {
        Some("Workout equipment is unavailable.")
    } else {
        None
    }
}

/// Land, mansion, helipad, dock and security unlock the vault. The gym does not.
pub fn vault_unlocked(deeds: Deeds) -> bool {
    [KEY, MANSION, HELIPAD, DOCK, SECURITY]
        .into_iter()
        .all(|k| deeds.owned(k))
}

/// The gate for the vault, the couriers and the bulk sale: the save is restored and every
/// unlocking deed is his.
pub fn complete(ready: bool, deeds: Deeds) -> bool {
    listed() && ready && vault_unlocked(deeds)
}

/// The "Sell all stock (-20%)" row and the deed row's extra lines (shopisland.rs `live`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Sale {
    Hidden,
    Loading,
    /// "In transit": {on_way} in {bags} bag(s); the row is disabled meanwhile.
    Transit {
        on_way: i64,
        bags: usize,
    },
    /// "+{quote}" or "No stock" (0): the row is disabled without stock.
    Quote(i64),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RowLine {
    /// "Walk-in vault    {safe}".
    Vault(i64),
    /// "In transit    {on_way} in {bags} bag(s)".
    Transit { on_way: i64, bags: usize },
    /// "Wait in the mansion hall for the couriers."
    WaitForCouriers,
    /// "Couriers bring 80% of stock value to your vault."
    CouriersBring,
}

/// What the land's own row shows once it is his.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Owned {
    /// The landing hint under the price ("Owned").
    pub hint: &'static str,
    /// Pandakea's edit row is offered once the mansion or the gym is bought.
    pub edit_furniture: bool,
    /// Whether the marker row says "Mark helipad" or "Mark landing".
    pub pad: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Row {
    Hidden,
    /// Not ready: disabled with "Loading".
    Loading,
    /// "Buy island", enabled.
    BuyIsland,
    Owned(Owned),
    /// An addition: its name, disabled once bought or (the gym) while unavailable.
    Upgrade {
        name: &'static str,
        bought: bool,
        unavailable: bool,
    },
    Sale(Sale),
}

/// The phone's eight rows in `ROWS` order and the deed row's lines. Until the land is his
/// the marker, the additions and the sale are hidden; until the vault is unlocked the sale is.
pub fn rows(
    ready: bool,
    gym_ready: bool,
    deeds: Deeds,
    view: Option<IslandView>,
) -> ([Row; 8], Vec<RowLine>) {
    let owned = |k| deeds.owned(k);
    let deed = if !ready {
        Row::Loading
    } else if !owned(KEY) {
        Row::BuyIsland
    } else {
        Row::Owned(Owned {
            hint: landing(owned(HELIPAD)).1,
            edit_furniture: ready && owned(KEY) && (owned(MANSION) || owned(GYM)),
            pad: owned(HELIPAD),
        })
    };
    let land = owned(KEY);
    let mut out = [Row::Hidden; 8];
    out[0] = deed;
    out[1] = match deed {
        Row::Owned(o) if ready => Row::Upgrade {
            name: if o.pad {
                "Mark helipad"
            } else {
                "Mark landing"
            },
            bought: false,
            unavailable: false,
        },
        _ => Row::Hidden,
    };
    let mut lines = Vec::new();
    for (i, &(key, name, _)) in UPGRADES.iter().enumerate() {
        let bought = owned(key);
        let unavailable = key == GYM && !bought && !gym_ready;
        out[2 + i] = if !ready || !land {
            Row::Hidden
        } else {
            Row::Upgrade {
                name,
                bought: bought || unavailable,
                unavailable,
            }
        };
    }
    out[7] = if !complete(ready, deeds) {
        Row::Hidden
    } else {
        match view {
            None => Row::Sale(Sale::Loading),
            Some(v) => {
                lines.push(RowLine::Vault(v.safe));
                let bags = v.pending.iter().filter(|&&n| n > 0).count();
                let on_way: i64 = v.pending.iter().copied().fold(0, i64::saturating_add);
                if bags != 0 {
                    lines.push(RowLine::Transit { on_way, bags });
                    lines.push(RowLine::WaitForCouriers);
                    Row::Sale(Sale::Transit { on_way, bags })
                } else {
                    lines.push(RowLine::CouriersBring);
                    Row::Sale(Sale::Quote(v.quote.max(0)))
                }
            }
        }
    };
    (out, lines)
}

/// v7 `mark`: the opt-in navigation action never moves the player. The waypoint is set at
/// the landing and read back: active, and within 15 m of the target.
pub fn marked(target: Point, active: bool, at: Option<Point>) -> bool {
    active && at.is_some_and(|p| (p[0] - target[0]).hypot(p[1] - target[1]) < 15.0)
}

/// The status for a mark: the success text when the waypoint read back, else the hint.
pub fn mark_status(has_pad: bool, verified: bool) -> Status {
    let (_, hint, success) = landing(has_pad);
    Status::Marked(if verified { success } else { hint })
}

/// v7's "The island is not for sale" / "Buy the island first" / "Workout equipment is
/// unavailable" as the phone's status.
pub fn refusal_status(why: &'static str) -> Status {
    Status::NotBought { key: KEY, why }
}

/// The asked price of a deed row: the land's or an addition's setting; `None` for rows that
/// are not for sale (the marker, the sale) or already his.
pub fn price(deeds: Deeds, key: u32, cfg: &Config<'_>) -> Option<i64> {
    if key == KEY {
        return (!deeds.has(KEY)).then(|| cfg.get(K::PRIVATE_ISLAND) as i64);
    }
    let (_, k) = upgrade(key)?;
    (!deeds.has(key)).then(|| cfg.get(k) as i64)
}

#[cfg(test)]
mod tests {
    use super::*;
    use pandamart_core::Catalog;

    fn cfg() -> Config<'static> {
        let catalog: &'static Catalog<'static> = Box::leak(Box::new(Catalog::bundled()));
        Config::new(catalog)
    }

    #[test]
    fn only_the_land_is_included_and_each_upgrade_has_its_own_price() {
        let (out, _) = rows(true, true, Deeds(0), None);
        assert_eq!(out.len(), 8);
        assert_eq!(ROWS[7], SELL);
        assert!(!vault_unlocked(Deeds(0b01111)));
        assert!(vault_unlocked(Deeds(0b11111)));
        assert!(!vault_unlocked(Deeds(0b101111)));
        let c = cfg();
        assert_eq!(price(Deeds(0), KEY, &c), Some(8_500_000));
        for (key, want) in [
            (MANSION, 3_500_000),
            (HELIPAD, 350_000),
            (DOCK, 250_000),
            (SECURITY, 450_000),
            (GYM, 150_000),
        ] {
            assert!(upgrade(key).is_some());
            assert_eq!(refusal(key, Deeds(0), true), Some("Buy the island first."));
            let mut d = Deeds(0);
            assert!(d.buy(KEY));
            assert_eq!(price(d, key, &c), Some(want));
            assert!(d.buy(key));
            assert_eq!(price(d, key, &c), None);
        }
        assert_eq!(price(Deeds(u32::MAX), MARK, &c), None);
        assert_eq!(price(Deeds(u32::MAX), SELL, &c), None);
        for (ready, owns) in [(false, true), (true, false)] {
            let d = if owns { Deeds(u32::MAX) } else { Deeds(0) };
            let (out, _) = rows(ready, true, d, None);
            assert!(out[1..].iter().all(|r| *r == Row::Hidden));
            assert!(matches!(out[0], Row::Loading | Row::BuyIsland));
        }
        let (out, _) = rows(true, false, Deeds(1), None);
        let Row::Upgrade {
            bought,
            unavailable,
            ..
        } = out[6]
        else {
            panic!("{:?}", out[6])
        };
        assert!(bought && unavailable);
        assert_eq!(
            out[5],
            Row::Upgrade {
                name: "Roving security",
                bought: false,
                unavailable: false
            }
        );
        for mask in 0..64u32 {
            let d = Deeds(mask);
            let unlocked = mask & 0b1_1111 == 0b1_1111;
            assert_eq!(vault_unlocked(d), unlocked);
            let (out, _) = rows(true, true, d, None);
            assert_eq!(
                out[7],
                if unlocked {
                    Row::Sale(Sale::Loading)
                } else {
                    Row::Hidden
                }
            );
            if mask & 1 == 0 {
                assert!(out[1..7].iter().all(|r| *r == Row::Hidden));
                continue;
            }
            for (i, &(_, name, _)) in UPGRADES.iter().enumerate() {
                assert_eq!(
                    out[2 + i],
                    Row::Upgrade {
                        name,
                        bought: mask & (1 << (i + 1)) != 0,
                        unavailable: false
                    }
                );
            }
        }
    }

    #[test]
    fn landing_follows_the_helipad_and_config_prices_are_independent() {
        assert_eq!(landing(false).0, LANDING);
        assert_eq!(landing(true).0, PAD);
        assert_ne!(landing(true).0, LANDING);
        let (out, _) = rows(true, true, Deeds(u32::MAX), None);
        assert_eq!(
            out[1],
            Row::Upgrade {
                name: "Mark helipad",
                bought: false,
                unavailable: false
            }
        );
        let (out, _) = rows(true, true, Deeds(1), None);
        assert_eq!(
            out[1],
            Row::Upgrade {
                name: "Mark landing",
                bought: false,
                unavailable: false
            }
        );
        let mut c = cfg();
        let _ = c.parse(
            "[homes]\nprivate_island = 111\nisland_mansion = 222\nisland_helipad = 0\nisland_dock = 333\n",
            &mut |_| {},
        );
        assert_eq!(c.get(K::PRIVATE_ISLAND), 111.0);
        for ((_, _, setting), expected) in UPGRADES
            .into_iter()
            .zip([222.0, 0.0, 333.0, 450_000.0, 150_000.0])
        {
            assert_eq!(c.get(setting), expected);
        }
        let mut d = Deeds(0);
        d.buy(KEY);
        assert_eq!(price(d, HELIPAD, &c), Some(0));
    }

    #[test]
    fn outdoor_deed_is_independent_and_only_owners_mark() {
        let distance = (SITE[0] - LANDING[0]).hypot(SITE[1] - LANDING[1]);
        assert_eq!(distance.round(), 31.0);
        assert!(LANDING[1] < SITE[1] && distance < RADIUS);
        for (ready, owns) in [(false, false), (false, true), (true, false), (true, true)] {
            let d = if owns { Deeds(1) } else { Deeds(0) };
            let (out, _) = rows(ready, true, d, None);
            let buy = matches!(out[0], Row::BuyIsland);
            let marker = matches!(out[1], Row::Upgrade { .. });
            assert_eq!(buy, ready && !owns);
            assert_eq!(marker, ready && owns);
        }
        // The marker is verified against the landing it asked for, within 15 m.
        assert!(marked(PAD, true, Some([PAD[0] + 10.0, PAD[1] - 10.0, 0.0])));
        assert!(!marked(
            PAD,
            true,
            Some([PAD[0] + 11.0, PAD[1] - 11.0, 0.0])
        ));
        assert!(!marked(PAD, false, Some(PAD)));
        assert_eq!(mark_status(true, true), Status::Marked("Helipad marked."));
        assert_eq!(
            mark_status(false, false),
            Status::Marked("The clearing is 31 m south of the island marker.")
        );
    }

    #[test]
    fn deeds_round_trip_one_line_each_and_refusals_follow_v7() {
        let mut d = Deeds(0);
        assert!(!d.buy(MARK));
        assert!(!d.buy(SELL));
        assert!(!d.buy(0x504d_48ff));
        assert!(d.buy(KEY) && !d.buy(KEY));
        assert_eq!(d.lines(), ["h 504d4901"]);
        assert!(d.buy(GYM));
        assert_eq!(d.lines(), ["h 504d4901", "h 504d4908"]);
        let mut r = Deeds(0);
        assert!(r.restore(&d.lines()));
        assert_eq!(r, d);
        assert!(!r.restore(&d.lines()));
        let mut r = Deeds(0);
        r.restore(&[
            "h 504d4908".into(),
            "h 504d4901 extra".into(),
            "h 504d48ff".into(),
            "f 504d4901 1".into(),
        ]);
        // An addition without the land confers nothing and is not listed.
        assert!(!r.owned(GYM));
        assert_eq!(r, Deeds(1 << 5));
        assert_eq!(
            refusal(GYM, Deeds(1), false),
            Some("Workout equipment is unavailable.")
        );
        assert_eq!(refusal(GYM, Deeds(1), true), None);
        assert_eq!(refusal(GYM, Deeds(0), true), Some("Buy the island first."));
        assert_eq!(refusal(KEY, Deeds(0), false), None);
        assert_eq!(refusal(0x504d_48ff, Deeds(0), false), None);
    }
}
