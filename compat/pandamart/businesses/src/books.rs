//! business.rs `deposit_due`, `buy`, `spot_line` and shopupgrades.rs `ask`, over the wallet.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::*;
use pandamart_core::Config;
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

/// Flat radius and height band of a storefront.
pub const RADIUS: f32 = 2.5;
pub const HEIGHT: f32 = 3.0;
/// The clock counts as standing (pause menu) after this long without moving.
pub const STANDING_MS: u64 = 1_500;
pub const MISSION_HOLD_MS: u64 = 300_000;
pub const CUTSCENE_HOLD_MS: u64 = 3_000;
const HOLD_STEP_MS: u64 = 30_000;
const RETRY_MS: u64 = 60_000;
const SAID_MS: u64 = 5_000;
/// The saved line that keeps automatic payouts paused after an unconfirmed deposit.
pub const HELD_LINE: &str = "b held";

/// One tick's readings. The host fills it; the core never asks the title.
#[derive(Clone, Copy, Debug)]
pub struct Sight {
    pub frame: Frame,
    /// VI_GET_CLOCK_EPOCH_SECONDS; 0 or less is unreadable.
    pub epoch: i64,
    pub pos: Point,
    pub in_vehicle: bool,
    /// In the world, not on a loading screen.
    pub in_world: bool,
    /// The save's state has been restored.
    pub ready: bool,
    /// The title's own objective line shows (not one of the mod's).
    pub mission: bool,
    pub cutscene: bool,
    /// A held Y on the line offered last tick.
    pub pressed: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Line {
    ForSale {
        store: usize,
        price: u32,
    },
    Collect {
        store: usize,
        amount: u32,
    },
    Empty {
        store: usize,
        per_day: u64,
    },
    Collected {
        store: usize,
        amount: u32,
        left: u32,
    },
    NotCollected {
        store: usize,
        why: Money,
    },
    /// An unconfirmed deposit: nothing is collected or paid until it is reconciled.
    Paused,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Notice {
    Paid {
        amount: u32,
    },
    Bought {
        account: usize,
        amount: u32,
    },
    Upgraded {
        store: usize,
        upgrade: usize,
        amount: u32,
    },
    NotBought {
        account: usize,
        why: Refusal,
    },
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Refusal {
    Unknown,
    NotReady,
    Owned,
    /// An upgrade of a store that is not his.
    BuyFirst,
    Installed,
    /// Tier 2 before tier 1.
    NeedsTier1,
    Payment(Money),
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// The storefront prompt; `None` withdraws it. The distance picks the nearest source.
    Offer(Option<(f32, Line)>),
    Status(Notice),
    /// Ownership changed: the map markers need redrawing.
    RefreshMarkers,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Marker {
    pub key: u32,
    pub at: Point,
    pub label: u32,
    pub owned: bool,
}

/// Map markers of all storefronts (business.rs `business_markers`); sprite 0x8a7166bc.
pub const SPRITE: u32 = 0x8a71_66bc;

/// Run-time state only. Ownership and money are the wallet's.
#[derive(Debug)]
pub struct Books {
    owner: Owner,
    retry_at: u64,
    hold_until: u64,
    held: bool,
    seen: Option<(i64, u64)>,
    /// The store, amount and epoch of the last Collect line.
    shown: Option<(usize, u32, u64)>,
    said: Option<(usize, Line, u64)>,
}

fn name_of(account: usize) -> Option<(&'static str, u32)> {
    if account == COMPANY {
        return Some(("pandamart_price", COMPANY_KEY));
    }
    STORES.get(account).map(|s| (setting(s.price), s.key))
}

/// The account (store index, or [`COMPANY`]) of a catalogue key.
pub fn account_of(key: u32) -> Option<usize> {
    if key == COMPANY_KEY {
        return Some(COMPANY);
    }
    STORES.iter().position(|s| s.key == key)
}

pub fn owns<A: MuutatieAdapter>(wallet: &Wallet<A>, account: usize) -> bool {
    name_of(account).is_some_and(|(name, _)| wallet.count(name) != 0)
}

/// Whether he owns at least one account: the drug empire's gate (business.rs `owns_any`).
pub fn owns_any<A: MuutatieAdapter>(wallet: &Wallet<A>) -> bool {
    (0..=COMPANY).any(|i| owns(wallet, i))
}

fn flat(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

fn near(pos: Point, spot: [f32; 4]) -> bool {
    flat(pos, [spot[0], spot[1], spot[2]]) < RADIUS && (pos[2] - spot[2]).abs() < HEIGHT
}

pub fn markers<A: MuutatieAdapter>(wallet: &Wallet<A>) -> impl Iterator<Item = Marker> {
    STORES.iter().enumerate().map(|(i, s)| Marker {
        key: s.key,
        at: s.blip.unwrap_or([s.spot[0], s.spot[1], s.spot[2]]),
        label: s.label,
        owned: owns(wallet, i),
    })
}

impl Books {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            retry_at: 0,
            hold_until: 0,
            held: false,
            seen: None,
            shown: None,
            said: None,
        }
    }

    pub fn owner(&self) -> Owner {
        self.owner
    }
    pub fn held(&self) -> bool {
        self.held
    }

    /// A load: holds and quotes of the previous save are dropped, a saved quarantine is kept.
    pub fn restore(&mut self, owner: Owner, lines: &[String]) {
        *self = Self::new(owner);
        self.held = lines.iter().any(|l| l.split_whitespace().eq(["b", "held"]));
    }

    pub fn save_lines(&self) -> Vec<String> {
        if self.held {
            vec![HELD_LINE.into()]
        } else {
            Vec::new()
        }
    }

    /// Pays what is due, then offers the storefront line and takes a held Y there.
    pub fn tick<A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        out: &mut Vec<Intent>,
    ) {
        out.clear();
        if s.frame.owner != self.owner || !s.ready || wallet.profile() != self.owner.profile {
            (self.shown, self.said) = (None, None);
            out.push(Intent::Offer(None));
            return;
        }
        let now = s.frame.ms;
        // Only a mission or cutscene moves the hold; a plain sleep does not.
        let delay = match (s.mission, s.cutscene) {
            (true, _) => MISSION_HOLD_MS,
            (false, true) => CUTSCENE_HOLD_MS,
            _ => 0,
        };
        if delay != 0 {
            self.hold_until = self.hold_until.max(now.saturating_add(delay));
        }
        if self.seen.is_none_or(|seen| seen.0 != s.epoch) {
            self.seen = Some((s.epoch, now));
        }
        let standing = self
            .seen
            .is_some_and(|(_, since)| now.saturating_sub(since) > STANDING_MS);
        let clock = u64::try_from(s.epoch).unwrap_or(0);
        if clock == 0 || standing || !s.in_world {
            self.shown = None;
            out.push(Intent::Offer(None));
            return;
        }
        wallet.start_dates(clock);
        self.payday(now, clock, cfg, wallet, out);
        self.spot(s, clock, cfg, wallet, out);
    }

    fn payday<A: MuutatieAdapter>(
        &mut self,
        now: u64,
        clock: u64,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        out: &mut Vec<Intent>,
    ) {
        if self.held || wallet.frozen() || now < self.retry_at || wallet.due(cfg, clock) == 0 {
            return;
        }
        if now < self.hold_until {
            self.retry_at = self.hold_until.min(now.saturating_add(HOLD_STEP_MS));
            return;
        }
        let due = wallet.due(cfg, clock);
        match wallet.payday(cfg, clock) {
            Ok(tx) => {
                let paid = tx.after.buckme - tx.before.buckme;
                if u64::from(paid) < due {
                    self.retry_at = now.saturating_add(RETRY_MS);
                }
                self.shown = None;
                out.push(Intent::Status(Notice::Paid { amount: paid }));
            }
            Err(Money::Uncertain) => self.held = true,
            // No active stack, a full account, a refusal or a stale pre-image: keep the days.
            Err(_) => self.retry_at = now.saturating_add(RETRY_MS),
        }
    }

    fn spot<A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        clock: u64,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        out: &mut Vec<Intent>,
    ) {
        // An owned store wins over a neighbouring one that is for sale.
        let found = (!s.in_vehicle)
            .then(|| {
                (0..STORES.len())
                    .find(|&i| owns(wallet, i) && near(s.pos, STORES[i].spot))
                    .or_else(|| (0..STORES.len()).find(|&i| near(s.pos, STORES[i].spot)))
            })
            .flatten();
        let Some(i) = found else {
            self.shown = None;
            out.push(Intent::Offer(None));
            return;
        };
        let store = &STORES[i];
        let distance = flat(s.pos, [store.spot[0], store.spot[1], store.spot[2]]);
        let name = setting(store.price);
        let line = if !owns(wallet, i) {
            self.shown = None;
            Line::ForSale {
                store: i,
                price: cfg.get(store.price) as u32,
            }
        } else if let Some((_, line, _)) = self.said.filter(|x| x.0 == i && s.frame.ms < x.2) {
            line
        } else if self.held || wallet.frozen() {
            Line::Paused
        } else {
            match self.shown {
                // The press collects exactly what the line said, as of when it said it.
                Some((j, amount, at)) if s.pressed && j == i && amount > 0 && at <= clock => {
                    let line = match wallet.collect(cfg, name, amount, at) {
                        Ok(tx) => {
                            let got = (tx.after.cash - tx.before.cash)
                                + (tx.after.buckme - tx.before.buckme);
                            Line::Collected {
                                store: i,
                                amount: got,
                                left: amount - got,
                            }
                        }
                        Err(why) => {
                            self.held |= why == Money::Uncertain;
                            Line::NotCollected { store: i, why }
                        }
                    };
                    self.shown = None;
                    self.said = Some((i, line, s.frame.ms.saturating_add(SAID_MS)));
                    line
                }
                _ => {
                    let amount = wallet.takings(cfg, name, clock).map_or(0, |t| t.waiting);
                    self.shown = Some((i, amount, clock));
                    if amount > 0 {
                        Line::Collect { store: i, amount }
                    } else {
                        Line::Empty {
                            store: i,
                            per_day: wallet.business_terms(cfg, name).map_or(0, |t| t.0),
                        }
                    }
                }
            }
        };
        out.push(Intent::Offer(Some((distance, line))));
    }

    fn check(&self, f: Frame, ready: bool) -> Result<(), Refusal> {
        if f.owner != self.owner || !ready {
            Err(Refusal::NotReady)
        } else {
            Ok(())
        }
    }

    /// A deed from the phone. `epoch` dates the first day; 0 dates it at the first readable tick.
    #[allow(clippy::too_many_arguments)]
    pub fn buy<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        key: u32,
        epoch: i64,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
    ) -> [Intent; 2] {
        let account = account_of(key).unwrap_or(usize::MAX);
        let done = self.check(f, ready).and_then(|()| {
            let (name, _) = name_of(account).ok_or(Refusal::Unknown)?;
            if owns(wallet, account) {
                return Err(Refusal::Owned);
            }
            let clock = u64::try_from(epoch).unwrap_or(0);
            wallet
                .buy(cfg, name, prices, clock)
                .map_err(Refusal::Payment)
        });
        self.outcome(
            account,
            done.map(|tx| Notice::Bought {
                account,
                amount: (tx.before.cash - tx.after.cash) + (tx.before.buckme - tx.after.buckme),
            }),
        )
    }

    /// Upgrade 0 (tier 1), 1 (tier 2) or 2 (night safe) of an owned store.
    #[allow(clippy::too_many_arguments)]
    pub fn upgrade<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        key: u32,
        upgrade: usize,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
    ) -> [Intent; 2] {
        let account = account_of(key).unwrap_or(usize::MAX);
        let done = self.check(f, ready).and_then(|()| {
            let store = STORES.get(account).ok_or(Refusal::Unknown)?;
            let up = store.upgrades.get(upgrade).ok_or(Refusal::Unknown)?;
            if !owns(wallet, account) {
                return Err(Refusal::BuyFirst);
            }
            if wallet.count(setting(up.price)) != 0 {
                return Err(Refusal::Installed);
            }
            if upgrade == 1 && wallet.count(setting(store.upgrades[0].price)) == 0 {
                return Err(Refusal::NeedsTier1);
            }
            wallet
                .buy(cfg, setting(up.price), prices, 0)
                .map_err(Refusal::Payment)
        });
        self.outcome(
            account,
            done.map(|tx| Notice::Upgraded {
                store: account,
                upgrade,
                amount: (tx.before.cash - tx.after.cash) + (tx.before.buckme - tx.after.buckme),
            }),
        )
    }

    fn outcome(&mut self, account: usize, done: Result<Notice, Refusal>) -> [Intent; 2] {
        match done {
            Ok(notice) => {
                self.shown = None;
                [Intent::Status(notice), Intent::RefreshMarkers]
            }
            // An unconfirmed purchase freezes the wallet; it is not an unconfirmed deposit.
            Err(why) => {
                let notice = Intent::Status(Notice::NotBought { account, why });
                [notice, Intent::Offer(None)]
            }
        }
    }
}
