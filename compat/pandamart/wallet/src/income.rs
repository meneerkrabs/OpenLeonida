//! Accrual and settlement adapted from PandaMart v7 business.rs and
//! shopupgrades.rs (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Config, Error, Kind, MuutatieAdapter, Order, Transaction, Wallet};
use pandamart_core::{K, K::*, TABLE};

const DAY: u64 = 86_400;
// v7 settlement order, independent of order of purchase. No company upgrades.
type Business = (K, K, Option<[K; 3]>);
const BUSINESSES: &[Business] = &[
    (
        BIZ_BUMP_PRICE,
        BIZ_BUMP_DAY,
        Some([UP_BUMP_1, UP_BUMP_2, UP_BUMP_SAFE]),
    ),
    (
        BIZ_WASH_PRICE,
        BIZ_WASH_DAY,
        Some([UP_WASH_1, UP_WASH_2, UP_WASH_SAFE]),
    ),
    (
        BIZ_RIVERBANK_PRICE,
        BIZ_RIVERBANK_DAY,
        Some([UP_RIVERBANK_1, UP_RIVERBANK_2, UP_RIVERBANK_SAFE]),
    ),
    (
        BIZ_ANCHOR_PRICE,
        BIZ_ANCHOR_DAY,
        Some([UP_ANCHOR_1, UP_ANCHOR_2, UP_ANCHOR_SAFE]),
    ),
    (
        BIZ_CUSTOMS_PRICE,
        BIZ_CUSTOMS_DAY,
        Some([UP_CUSTOMS_1, UP_CUSTOMS_2, UP_CUSTOMS_SAFE]),
    ),
    (
        BIZ_VAULT_PRICE,
        BIZ_VAULT_DAY,
        Some([UP_VAULT_1, UP_VAULT_2, UP_VAULT_SAFE]),
    ),
    (
        BIZ_CABARET_PRICE,
        BIZ_CABARET_DAY,
        Some([UP_CABARET_1, UP_CABARET_2, UP_CABARET_SAFE]),
    ),
    (
        BIZ_DYNAMIX_PRICE,
        BIZ_DYNAMIX_DAY,
        Some([UP_DYNAMIX_1, UP_DYNAMIX_2, UP_DYNAMIX_SAFE]),
    ),
    (
        BIZ_BAYSIDE_PRICE,
        BIZ_BAYSIDE_DAY,
        Some([UP_BAYSIDE_1, UP_BAYSIDE_2, UP_BAYSIDE_SAFE]),
    ),
    (
        BIZ_ELECTRIC_PRICE,
        BIZ_ELECTRIC_DAY,
        Some([UP_ELECTRIC_1, UP_ELECTRIC_2, UP_ELECTRIC_SAFE]),
    ),
    (
        BIZ_EMPOWERED_PRICE,
        BIZ_EMPOWERED_DAY,
        Some([UP_EMPOWERED_1, UP_EMPOWERED_2, UP_EMPOWERED_SAFE]),
    ),
    (
        BIZ_LIQUOR_PRICE,
        BIZ_LIQUOR_DAY,
        Some([UP_LIQUOR_1, UP_LIQUOR_2, UP_LIQUOR_SAFE]),
    ),
    (
        BIZ_PEEWEES_PRICE,
        BIZ_PEEWEES_DAY,
        Some([UP_PEEWEES_1, UP_PEEWEES_2, UP_PEEWEES_SAFE]),
    ),
    (
        BIZ_SALON_PRICE,
        BIZ_SALON_DAY,
        Some([UP_SALON_1, UP_SALON_2, UP_SALON_SAFE]),
    ),
    (BIZ_PANDAMART_PRICE, BIZ_PANDAMART_DAY, None),
];

fn key(id: K) -> &'static str {
    TABLE[id as usize].key
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Takings {
    /// Includes part of today; not necessarily due for automatic credit.
    pub waiting: u32,
    pub due: u32,
    pub through: u64,
}

fn accrued(order: &Order, now: u64, rate: u64, days: u64) -> Takings {
    let last = order.last;
    if last == 0 || now < last {
        return Takings::default();
    }
    let unpaid = u64::from(order.unpaid);
    // Config bounds: at most 90 million/day after tiers and 30 days.
    // A rate cut cannot erase already booked arrears.
    let cap = (rate * days).clamp(unpaid, u64::from(u32::MAX));
    let elapsed = (now - last).min(days * DAY);
    let waiting = (unpaid + rate * elapsed / DAY).min(cap);
    let (due, through) = if waiting != cap {
        (
            (unpaid + rate * (elapsed / DAY)).min(cap),
            now - elapsed % DAY,
        )
    } else if elapsed < DAY && waiting > unpaid {
        // A partially settled safe filled again before the next payday.
        (0, last)
    } else {
        // Discard overflow time rather than reopening the same full safe.
        (waiting, now)
    };
    Takings {
        waiting: waiting as u32,
        due: due as u32,
        through,
    }
}

impl<A: MuutatieAdapter> Wallet<A> {
    fn owns(&self, id: K) -> bool {
        self.count(key(id)) != 0
    }

    pub(super) fn can_upgrade(&self, id: K) -> bool {
        BUSINESSES.iter().any(|&(deed, _, upgrades)| {
            upgrades.is_some_and(|ids| {
                ids.contains(&id) && self.owns(deed) && (id != ids[1] || self.owns(ids[0]))
            })
        })
    }

    /// Dollars a day and days kept, with the owned upgrades.
    fn terms(&self, cfg: &Config<'_>, (_, base, upgrades): Business) -> (u64, u64) {
        let mut rate = cfg.get(base) as u64;
        let mut days = cfg.get(TAKINGS_WAIT_DAYS) as u64;
        if let Some([first, second, safe]) = upgrades {
            let tiers = u64::from(self.owns(first)) + u64::from(self.owns(second));
            rate = rate * (100 + tiers * cfg.get(TAKINGS_RISE_PERCENT) as u64) / 100;
            if self.owns(safe) {
                days = days.max(cfg.get(SAFE_WAIT_DAYS) as u64);
            }
        }
        (rate, days)
    }

    fn account(&self, cfg: &Config<'_>, business: Business, now: u64) -> Option<(usize, Takings)> {
        let i = self
            .orders
            .iter()
            .position(|o| o.key.name() == key(business.0))?;
        let (rate, days) = self.terms(cfg, business);
        Some((i, accrued(&self.orders[i], now, rate, days)))
    }

    fn business(name: &str) -> Result<Business, Error> {
        BUSINESSES
            .iter()
            .find(|b| key(b.0).eq_ignore_ascii_case(name))
            .copied()
            .ok_or(Error::Unknown)
    }

    pub fn takings(&self, cfg: &Config<'_>, name: &str, now: u64) -> Result<Takings, Error> {
        self.account(cfg, Self::business(name)?, now)
            .map(|(_, t)| t)
            .ok_or(Error::NotOwned)
    }

    /// Dollars a day and days kept now, owned or not (upgrades count only when owned).
    pub fn business_terms(&self, cfg: &Config<'_>, name: &str) -> Result<(u64, u64), Error> {
        Ok(self.terms(cfg, Self::business(name)?))
    }

    /// Everything the next payday would ask for.
    pub fn due(&self, cfg: &Config<'_>, now: u64) -> u64 {
        BUSINESSES
            .iter()
            .filter_map(|&b| self.account(cfg, b, now))
            .map(|(_, t)| u64::from(t.due))
            .sum()
    }

    /// A deed bought while the clock could not be read starts earning now. Dates already set
    /// never move, so a clock turned back cannot make a paid day eligible again.
    pub fn start_dates(&mut self, now: u64) {
        for o in &mut self.orders {
            if o.last == 0 && o.key.setting().is_some_and(|s| s.section == "businesses") {
                o.last = now;
            }
        }
    }

    /// Collects the takings shown at a storefront, part day included. `shown` and `at` are
    /// the quote the player saw: a different figure now is stale. What does not fit stays as
    /// arrears. PandaMart's dividend has no collection point.
    pub fn collect(
        &mut self,
        cfg: &Config<'_>,
        name: &str,
        shown: u32,
        at: u64,
    ) -> Result<Transaction, Error> {
        let business = Self::business(name)?;
        if business.2.is_none() {
            return Err(Error::Unknown);
        }
        let (i, t) = self.account(cfg, business, at).ok_or(Error::NotOwned)?;
        if t.waiting != shown {
            return Err(Error::Stale);
        }
        let tx = self.receive(shown)?;
        let got = (tx.after.cash - tx.before.cash) + (tx.after.buckme - tx.before.buckme);
        self.orders[i].last = at;
        self.orders[i].unpaid = shown - got;
        Ok(tx)
    }

    /// Caller supplies an eligible, unpaused in-game epoch in seconds.
    pub fn payday(&mut self, cfg: &Config<'_>, now: u64) -> Result<Transaction, Error> {
        let batch: [_; BUSINESSES.len()] =
            std::array::from_fn(|i| self.account(cfg, BUSINESSES[i], now));
        let due = batch.iter().flatten().map(|(_, t)| u64::from(t.due)).sum();
        let tx = self.commit(Kind::Payday, self.funds.credit(due))?;
        let mut left = tx.after.buckme - tx.before.buckme;
        for (i, t) in batch.into_iter().flatten() {
            let paid = left.min(t.due);
            if paid > 0 {
                self.orders[i].last = t.through;
                self.orders[i].unpaid = t.due - paid;
                left -= paid;
            }
        }
        Ok(tx)
    }
}
