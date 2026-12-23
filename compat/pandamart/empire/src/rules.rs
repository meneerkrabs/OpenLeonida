//! Prices, rooms, rates, distance bonus and production (shopempire.rs, shopupgrades.rs).
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{BUYERS, COUNT, OPS, Point};
use pandamart_core::{Config, K};

pub const BULK: u8 = 1;
pub const PREMIUM: u8 = 2;
pub const STOCKROOM: u8 = 4;

/// What a site is and holds; the saved part of one operation.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Site {
    pub owned: bool,
    pub supplies: u32,
    pub stock: u32,
    /// Production toward the next unit, thousandths.
    pub progress: u32,
    pub equipment: bool,
    pub staff: bool,
    pub security: bool,
    /// In-game minute since which the stock has been full (0: not full).
    pub full_since: i64,
    /// [`BULK`], [`PREMIUM`], [`STOCKROOM`].
    pub upgrades: u8,
}

fn share(cfg: &Config<'_>, k: K) -> f64 {
    cfg.get(k) / 100.0
}

fn room(site: &Site, cfg: &Config<'_>, base: K) -> u32 {
    let base = cfg.get(base) as u32 as f32;
    let staffed = if site.staff {
        base * share(cfg, K::STAFF_ROOM_PERCENT) as f32
    } else {
        base
    };
    let scale = if site.upgrades & STOCKROOM != 0 {
        (100.0 + cfg.get(K::STOCKROOM_PERCENT) as f32) / 100.0
    } else {
        1.0
    };
    (staffed * scale) as u32
}

pub fn cap(op: usize, site: &Site, cfg: &Config<'_>) -> u32 {
    room(site, cfg, OPS[op].cap)
}

pub fn supply_cap(op: usize, site: &Site, cfg: &Config<'_>) -> u32 {
    room(site, cfg, OPS[op].supply_cap)
}

/// Units an in-game hour.
pub fn rate(op: usize, site: &Site, cfg: &Config<'_>) -> f32 {
    let base = cfg.get(OPS[op].rate) as f32;
    if site.equipment {
        base * share(cfg, K::EQUIPMENT_RATE_PERCENT) as f32
    } else {
        base
    }
}

pub fn supply_cost(op: usize, site: &Site, cfg: &Config<'_>) -> i64 {
    let base = cfg.get(OPS[op].supply_cost) as i64;
    if site.upgrades & BULK != 0 {
        base * (100 - cfg.get(K::BULK_DISCOUNT_PERCENT) as i64) / 100
    } else {
        base
    }
}

/// A buyer's price for one unit, before the distance bonus.
pub fn unit(op: usize, site: &Site, cfg: &Config<'_>) -> i64 {
    let base = cfg.get(OPS[op].unit) as i64;
    if site.upgrades & PREMIUM != 0 {
        base * (100 + cfg.get(K::PREMIUM_PERCENT) as i64) / 100
    } else {
        base
    }
}

/// v7 `island_prices` for one site (shopempire.rs): 80 % of the stock at the phone's buyer
/// price, rounded to the nearest dollar. Unowned sites and sites without stock fetch nothing.
pub fn island_price(op: usize, site: &Site, cfg: &Config<'_>) -> i64 {
    if site.owned && site.stock > 0 {
        (i64::from(site.stock) * unit(op, site, cfg) * 4 + 2) / 5
    } else {
        0
    }
}

/// Equipment (`k` = `EQUIPMENT_PRICE_PERCENT`), staff or security: a share of the site's price.
pub fn addition_price(op: usize, k: K, cfg: &Config<'_>) -> i64 {
    (cfg.get(OPS[op].price) * share(cfg, k)).round() as i64
}

/// Flat distance in km.
pub fn km(a: Point, b: Point) -> f64 {
    (f64::from(a[0] - b[0]).powi(2) + f64::from(a[1] - b[1]).powi(2)).sqrt() / 1000.0
}

fn origin(op: usize) -> Point {
    let s = OPS[op].spot;
    [s[0], s[1], s[2]]
}

/// What `units` of operation `op` fetch at buyer `buyer`, or back at an operation (`None`),
/// with the km carried. The bonus is by the straight line from where it was made.
pub fn value(
    op: usize,
    units: u32,
    buyer: Option<usize>,
    site: &Site,
    cfg: &Config<'_>,
) -> (i64, f64) {
    let gross = f64::from(units) * unit(op, site, cfg) as f64;
    match buyer {
        Some(j) => {
            let d = km(origin(op), BUYERS[j].spot);
            let bonus =
                (d * share(cfg, K::BONUS_PER_KM_PERCENT)).min(share(cfg, K::BONUS_MOST_PERCENT));
            ((gross * (1.0 + bonus)).round() as i64, d)
        }
        None => ((gross * share(cfg, K::AT_SITE_PERCENT)).round() as i64, 0.0),
    }
}

/// The best all of `goods` fetches at any one buyer.
pub fn best(goods: &[u32; COUNT], sites: &[Site; COUNT], cfg: &Config<'_>) -> i64 {
    (0..BUYERS.len())
        .map(|j| worth(goods, Some(j), sites, cfg))
        .max()
        .unwrap_or(0)
}

pub fn worth(
    goods: &[u32; COUNT],
    buyer: Option<usize>,
    sites: &[Site; COUNT],
    cfg: &Config<'_>,
) -> i64 {
    (0..COUNT)
        .filter(|&k| goods[k] > 0)
        .map(|k| value(k, goods[k], buyer, &sites[k], cfg).0)
        .sum()
}

/// A raid took `lost` of operation `op`'s stock.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Raid {
    pub op: usize,
    pub lost: u32,
}

/// `minutes` of in-game production at one site; `minute` is the clock now.
pub fn produce(
    op: usize,
    s: &mut Site,
    minute: i64,
    minutes: f64,
    cfg: &Config<'_>,
) -> Option<Raid> {
    if !s.owned {
        return None;
    }
    let cap = cap(op, s, cfg);
    if s.supplies > 0 && s.stock < cap {
        let made = f64::from(s.progress) + f64::from(rate(op, s, cfg)) * minutes / 60.0 * 1000.0;
        let units = (made / 1000.0).floor().min(f64::from(u32::MAX)) as u32;
        let can = units.min(s.supplies).min(cap - s.stock);
        s.supplies -= can;
        s.stock += can;
        s.progress = if can == units {
            (made - f64::from(units) * 1000.0) as u32
        } else {
            0
        };
    } else {
        s.progress = 0;
    }
    if s.stock < cap {
        s.full_since = 0;
    } else if s.full_since == 0 {
        s.full_since = minute.max(1);
    } else if !s.security
        && minute.saturating_sub(s.full_since) >= cfg.get(K::RAID_AFTER_HOURS) as i64 * 60
    {
        let lost = (f64::from(s.stock) * share(cfg, K::RAID_PERCENT)).round() as u32;
        s.stock -= lost.min(s.stock);
        s.full_since = 0;
        return Some(Raid { op, lost });
    }
    None
}
