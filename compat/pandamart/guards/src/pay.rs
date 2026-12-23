//! shopguards.rs `ask`, `money_step`, `unpaid`, `save_lines`, `restore` and the lines.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::*;
use pandamart_core::Config;
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

const WAGE_RETRY_MS: u64 = 10_000;
const LINE_MS: u64 = 6_000;
/// Lines waiting their turn; the oldest is dropped beyond this.
const LINES: usize = 8;
const DAY: i64 = 86_400;

/// The days of wages owed at `today` when paid to `paid`.
pub fn days_owed(paid: i64, today: i64) -> i64 {
    today.saturating_sub(paid).clamp(0, MOST_DAYS)
}

/// The day number of an in-game second.
pub fn day_of(epoch: i64) -> i64 {
    epoch.div_euclid(DAY)
}

pub fn wage(tier: usize, cfg: &Config<'_>) -> u32 {
    cfg.get(TIERS[tier].wage) as u32
}

pub fn fee(tier: usize, cfg: &Config<'_>) -> u32 {
    cfg.get(TIERS[tier].fee) as u32
}

/// One day's wages of the guards hired (the summary page's "Wages" line).
pub fn daily(hired: &[Option<usize>; CAP], cfg: &Config<'_>) -> u32 {
    hired.iter().flatten().map(|&t| wage(t, cfg)).sum()
}

/// Who leaves when wages cannot be paid: the highest wage, the last slot of those.
pub fn leaver(hired: &[Option<usize>; CAP], cfg: &Config<'_>) -> Option<usize> {
    (0..CAP)
        .filter(|&i| hired[i].is_some())
        .max_by_key(|&i| (hired[i].map_or(0, |t| wage(t, cfg)), i))
}

/// A line for the player (the prompt source `Guards`, six seconds each).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Notice {
    Hired {
        tier: usize,
        paid: u32,
        /// Why he does not come yet.
        delay: Option<Delay>,
    },
    Dismissed {
        slot: usize,
        tier: usize,
    },
    Waiting,
    Following,
    WagesPaid(u32),
    /// The write was never confirmed: those days are not asked again.
    WagesUnconfirmed(u32),
    Unpaid {
        tier: usize,
        wage: u32,
    },
    Killed {
        tier: usize,
    },
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Delay {
    AfterMission,
    Ashore,
    Outside,
}

impl Delay {
    pub fn line(self) -> &'static str {
        match self {
            Self::AfterMission => "Guards return after the mission.",
            Self::Ashore => "Guards wait ashore.",
            Self::Outside => "Guards wait outside.",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Refusal {
    Unknown,
    NotReady,
    Full,
    NoGuards,
    NotHired,
    Payment(Money),
}

impl Guards {
    pub(crate) fn say(&mut self, n: Notice) {
        if self.lines.len() == LINES {
            self.lines.pop_front();
        }
        self.lines.push_back(n);
    }

    fn mine(&self, f: Frame) -> bool {
        f.owner.profile == self.owner.profile && f.owner.generation == self.owner.generation
    }

    pub fn count(&self) -> usize {
        self.hired.iter().flatten().count()
    }

    pub fn delay(&self) -> Option<Delay> {
        if self.mission.is_some() {
            return Some(Delay::AfterMission);
        }
        match self.place {
            Some(Place::Yacht | Place::CruiseShip) => Some(Delay::Ashore),
            Some(Place::Home | Place::BusinessRoom) => Some(Delay::Outside),
            None => None,
        }
    }

    /// The hire row. Charged once, then on the payroll, wherever he waits.
    #[allow(clippy::too_many_arguments)]
    pub fn hire<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        tier: usize,
        epoch: i64,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        prices: Prices,
    ) -> Result<usize, Refusal> {
        if tier >= TIERS.len() {
            return Err(Refusal::Unknown);
        }
        if !ready || !self.mine(f) || wallet.profile() != self.owner.profile {
            return Err(Refusal::NotReady);
        }
        let slot = self
            .hired
            .iter()
            .position(Option::is_none)
            .ok_or(Refusal::Full)?;
        let paid = if prices == Prices::Free {
            0
        } else {
            fee(tier, cfg)
        };
        if paid > 0 {
            wallet.withdraw(paid).map_err(Refusal::Payment)?;
        }
        if self.count() == 0 {
            self.paid_day = day_of(epoch);
        }
        self.hired[slot] = Some(tier);
        let delay = self.delay();
        self.say(Notice::Hired { tier, paid, delay });
        Ok(slot)
    }

    /// The dismiss row. The body goes at the next step; the slot forgets his waiting place.
    pub fn dismiss(&mut self, f: Frame, ready: bool, slot: usize) -> Result<(), Refusal> {
        if !ready || !self.mine(f) {
            return Err(Refusal::NotReady);
        }
        let tier = self
            .hired
            .get_mut(slot)
            .and_then(Option::take)
            .ok_or(Refusal::NotHired)?;
        self.vacate(slot);
        self.say(Notice::Dismissed { slot, tier });
        Ok(())
    }

    /// The summary's button: wait here or follow.
    pub fn toggle_wait(&mut self, f: Frame, ready: bool) -> Result<bool, Refusal> {
        if !ready || !self.mine(f) {
            return Err(Refusal::NotReady);
        }
        if self.count() == 0 {
            return Err(Refusal::NoGuards);
        }
        self.wait = !self.wait;
        for b in &mut self.bodies {
            b.told_wait = false;
        }
        self.say(if self.wait {
            Notice::Waiting
        } else {
            Notice::Following
        });
        Ok(self.wait)
    }

    /// The hook's side, about every 100 ms: the line and the wages.
    pub fn money_tick<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        epoch: i64,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        out: &mut Vec<Intent>,
    ) {
        out.clear();
        if !self.mine(f) || wallet.profile() != self.owner.profile {
            out.push(Intent::Offer(None));
            return;
        }
        let now = f.ms;
        if self
            .shown
            .is_some_and(|(_, at)| now.saturating_sub(at) >= LINE_MS)
        {
            self.shown = None;
        }
        if self.shown.is_none() {
            self.shown = self.lines.pop_front().map(|n| (n, now));
        }
        out.push(Intent::Offer(self.shown.map(|s| s.0)));
        if !ready || epoch <= 0 || self.count() == 0 {
            return;
        }
        let today = day_of(epoch);
        if self.paid_day == 0 || self.paid_day > today {
            // Not known yet, or a save older than the state: from today.
            self.paid_day = today;
            return;
        }
        let days = days_owed(self.paid_day, today);
        // A frozen wallet dispatches nothing: the days stay owed.
        if days == 0 || now < self.wage_retry || wallet.frozen() {
            return;
        }
        if today.saturating_sub(self.paid_day) > MOST_DAYS {
            self.paid_day = today - MOST_DAYS;
        }
        let amount = daily(&self.hired, cfg).saturating_mul(days as u32);
        if amount == 0 {
            self.paid_day = today;
            return;
        }
        match wallet.withdraw(amount) {
            Ok(_) => {
                self.paid_day += days;
                self.say(Notice::WagesPaid(amount));
            }
            Err(Money::Short(_)) => {
                let Some(i) = leaver(&self.hired, cfg) else {
                    return;
                };
                if let Some(tier) = self.hired[i].take() {
                    let wage = wage(tier, cfg);
                    self.vacate(i);
                    self.say(Notice::Unpaid { tier, wage });
                }
            }
            Err(Money::Uncertain) => {
                self.paid_day += days;
                self.say(Notice::WagesUnconfirmed(amount));
            }
            Err(_) => self.wage_retry = now + WAGE_RETRY_MS,
        }
    }

    /// v7's lines of the save: `g <slot> <tier>` and `g paid <day> <wait>`.
    pub fn save_lines(&self) -> Vec<String> {
        let mut v: Vec<String> = (0..CAP)
            .filter_map(|i| {
                self.hired[i].map(|t| format!("g {} {} # {}", i + 1, t + 1, TIERS[t].name))
            })
            .collect();
        if !v.is_empty() {
            v.push(format!("g paid {} {}", self.paid_day, u8::from(self.wait)));
        }
        v
    }

    /// The state of the save loaded. Bodies of the state before it go at the next step, and
    /// every group is new: the groups set up so far are forgotten.
    pub fn restore(&mut self, owner: Owner, lines: &[String]) {
        self.owner = owner;
        self.hired = [None; CAP];
        (self.paid_day, self.wait, self.wage_retry) = (0, false, 0);
        self.group = None;
        self.ranged.clear();
        self.reload = true;
        for line in lines {
            let mut w = line.split('#').next().unwrap_or("").split_whitespace();
            if w.next() != Some("g") {
                continue;
            }
            match w.next() {
                Some("paid") => {
                    self.paid_day = w.next().and_then(|d| d.parse().ok()).unwrap_or(0);
                    self.wait = w.next() == Some("1");
                }
                Some(slot) => {
                    let one =
                        |v: &str, most| v.parse::<usize>().ok().filter(|n| (1..=most).contains(n));
                    if let (Some(s), Some(t)) =
                        (one(slot, CAP), w.next().and_then(|t| one(t, TIERS.len())))
                    {
                        self.hired[s - 1] = Some(t - 1);
                    }
                }
                None => {}
            }
        }
    }
}
