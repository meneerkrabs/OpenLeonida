//! Host-only test ledger. No game calls, grant effects or menu integration.
// Rules adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod profile;
pub use profile::Loaded;
mod income;
pub use income::Takings;
mod adapter;
pub use adapter::*;

use pandamart_core::{Config, TABLE, Tunable};
use std::collections::VecDeque;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    Unknown,
    Short(u32),
    Owned,
    Full,
    Inactive,
    InvalidFunds,
    NothingDue,
    NotOwned,
    Permanent,
    Prerequisite,
    Stale,
    Refused,
    Uncertain,
    Unavailable,
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        let Self::Short(amount) = self else {
            return write!(f, "{self:?}");
        };
        write!(f, "Not enough money. You are $")?;
        let mut scale = 1;
        while amount / scale >= 1000 {
            scale *= 1000;
        }
        write!(f, "{}", amount / scale)?;
        while scale > 1 {
            scale /= 1000;
            write!(f, ",{:03}", amount / scale % 1000)?;
        }
        write!(f, " short.")
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Prices {
    Normal,
    Free,
}

impl Prices {
    pub fn quote(self, cfg: &Config<'_>, name: &str) -> Result<u32, Error> {
        let price = cfg.price(name).ok_or(Error::Unknown)?;
        Ok(if self == Self::Free { 0 } else { price })
    }
}

pub const ORDERS: usize = 256;
pub const LOG: usize = 64;
pub const LIMIT: u32 = 1_000_000_000;
pub const NATIVE: u32 = 400_000;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Funds {
    /// Already spendable, not the phone's displayed total.
    pub cash: u32,
    /// Zero means no active stack, not an empty account we can create.
    pub buckme: u32,
}

impl Funds {
    fn checked(self) -> Result<Self, Error> {
        if self.buckme > LIMIT {
            return Err(Error::InvalidFunds);
        }
        Ok(self)
    }

    fn credit(self, due: u64) -> Result<Self, Error> {
        if due == 0 {
            return Err(Error::NothingDue);
        }
        if self.buckme == 0 {
            return Err(Error::Inactive);
        }
        let room = LIMIT - self.buckme;
        if room == 0 {
            return Err(Error::Full);
        }
        Ok(Self {
            buckme: self.buckme + due.min(u64::from(room)) as u32,
            ..self
        })
    }

    /// The ordinary income path: one destination, clamped to its room. Nothing is split.
    fn earn(self, amount: u32) -> Result<Self, Error> {
        if amount == 0 {
            return Err(Error::NothingDue);
        }
        let after = if self.buckme > 0 {
            Self {
                buckme: self.buckme + amount.min(LIMIT - self.buckme),
                ..self
            }
        } else {
            Self {
                cash: self.cash.saturating_add(amount),
                ..self
            }
        };
        if after == self {
            return Err(Error::Full);
        }
        Ok(after)
    }

    fn debit(self, price: u32) -> Result<Self, Error> {
        // Direct extended debit reserves $1. Ordinary requests reserve $2.
        let reserve = if self.buckme >= NATIVE { 1 } else { 2 };
        let buckme = price.min(self.buckme.saturating_sub(reserve));
        let cash = price - buckme;
        if cash > self.cash {
            return Err(Error::Short(cash - self.cash));
        }
        Ok(Self {
            cash: self.cash - cash,
            buckme: self.buckme - buckme,
        })
    }

    fn refund(self, paid: Self) -> Result<Self, Error> {
        let cash = self.cash.checked_add(paid.cash).ok_or(Error::Full)?;
        let buckme = self
            .buckme
            .checked_add(paid.buckme)
            .filter(|b| *b <= LIMIT)
            .ok_or(Error::Full)?;
        Ok(Self { cash, buckme })
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Key([u8; 35]);

impl Key {
    fn parse(name: &str) -> Result<Self, Error> {
        let mut bytes = [0; 35];
        if name.is_empty() || !name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'_') {
            return Err(Error::Unknown);
        }
        bytes
            .get_mut(..name.len())
            .ok_or(Error::Unknown)?
            .copy_from_slice(name.as_bytes());
        bytes.make_ascii_lowercase();
        Ok(Self(bytes))
    }

    fn setting(&self) -> Option<&'static Tunable> {
        let name = self.name();
        TABLE.iter().find(|row| row.key == name)
    }

    fn permanent(&self) -> bool {
        self.setting().is_some_and(|s| {
            matches!(
                s.section,
                "cruise_ship" | "businesses" | "business_upgrades"
            )
        })
    }

    fn repeatable(&self) -> bool {
        // A priced non-setting that is not a dealer order or poster is a vehicle model.
        self.setting().is_none()
            && !self.name().starts_with("dealer_")
            && self.name() != "garage_poster"
    }

    pub fn name(&self) -> &str {
        let end = self.0.iter().position(|b| *b == 0).unwrap_or(self.0.len());
        std::str::from_utf8(&self.0[..end]).expect("ASCII key")
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Buy(Key),
    Sell(Key),
    /// No refund. Retain the per-model ordinal and split to validate the log backwards.
    Retire(Key, usize, Funds),
    /// No order, no refund and no ownership: a service such as a yacht's crew or deck pack,
    /// whose ownership lives with the yacht, not with the ledger.
    Charge(Key),
    /// No order and no setting: a stated amount out of the accounts, as the home stash takes
    /// (v7's `Ask::Charge(n)`) or the $1 that asks a save after sleeping. The stash, not the
    /// ledger, keeps what was taken.
    Withdraw(u32),
    Deposit,
    Payday,
    /// Money earned: a storefront's takings or a sale. BuckMe when the stack is active, else
    /// spendable cash (v7's ordinary `Ask::Income`). Older wallet readers cannot parse it.
    Income,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Offer {
    Buy,
    BuyAnother,
    Owned,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Transaction {
    pub number: u64,
    pub kind: Kind,
    pub before: Funds,
    pub after: Funds,
}

struct Order {
    key: Key,
    paid: Funds,
    last: u64,
    unpaid: u32,
}

pub struct Wallet<A = TestFunds> {
    session: Session,
    adapter: A,
    uncertain: bool,
    funds: Funds,
    orders: Vec<Order>,
    log: VecDeque<Transaction>,
    samples: VecDeque<profile::Point>,
}

impl Wallet {
    /// Test funds only: the garage resolves title prices that are absent from the INI.
    pub fn buy_vehicle(
        &mut self,
        cfg: &Config<'_>,
        name: &str,
        price: u32,
    ) -> Result<Transaction, Error> {
        let key = Key::parse(name)?;
        if !key.repeatable() || cfg.price(name).is_none() || price > LIMIT {
            return Err(Error::Unknown);
        }
        self.buy_at(key, price, 0)
    }

    pub fn vehicle_orders(&self) -> impl Iterator<Item = (&str, Funds)> {
        self.orders
            .iter()
            .filter(|o| o.key.repeatable())
            .map(|o| (o.key.name(), o.paid))
    }

    /// Confirmed disposal, not buyback. Copy zero is the oldest remaining copy of this model.
    pub fn retire_vehicle(&mut self, name: &str, copy: usize) -> Result<Transaction, Error> {
        let key = Key::parse(name)?;
        if !key.repeatable() {
            return Err(Error::Unknown);
        }
        let (i, order) = self
            .orders
            .iter()
            .enumerate()
            .filter(|(_, o)| o.key == key)
            .nth(copy)
            .ok_or(Error::NotOwned)?;
        let receipt = self.commit(Kind::Retire(key, copy, order.paid), Ok(self.funds))?;
        self.orders.remove(i);
        Ok(receipt)
    }

    pub fn new(profile: u64) -> Self {
        Self::funded(
            profile,
            Funds {
                cash: 3000,
                buckme: 0,
            },
        )
        .expect("valid fixture")
    }

    pub fn funded(profile: u64, funds: Funds) -> Result<Self, Error> {
        let session = Session {
            profile,
            generation: 0,
        };
        Self::connect(session, TestFunds(Snapshot { session, funds }))
    }
}

impl<A: MuutatieAdapter> Wallet<A> {
    pub fn connect(session: Session, mut adapter: A) -> Result<Self, Error> {
        let observed = adapter.read()?;
        if session != observed.session {
            return Err(Error::Stale);
        }
        Ok(Self {
            session,
            funds: observed.funds.checked()?,
            adapter,
            uncertain: false,
            orders: Vec::with_capacity(ORDERS),
            log: VecDeque::with_capacity(LOG),
            samples: VecDeque::new(),
        })
    }

    pub fn deposit(&mut self, due: u64) -> Result<Transaction, Error> {
        self.commit(Kind::Deposit, self.funds.credit(due))
    }

    /// Pays `amount` in. The receipt says what came in, which may be less than asked.
    pub fn receive(&mut self, amount: u32) -> Result<Transaction, Error> {
        self.commit(Kind::Income, self.funds.earn(amount))
    }

    /// An earlier write was never confirmed: every further write is refused undispatched.
    pub fn frozen(&self) -> bool {
        self.uncertain
    }

    pub fn profile(&self) -> u64 {
        self.session.profile
    }
    pub fn funds(&self) -> Funds {
        self.funds
    }
    pub fn count(&self, name: &str) -> usize {
        self.orders
            .iter()
            .filter(|o| o.key.name().eq_ignore_ascii_case(name))
            .count()
    }
    pub fn log(&self) -> impl ExactSizeIterator<Item = &Transaction> + DoubleEndedIterator {
        self.log.iter()
    }

    pub fn offer(&self, cfg: &Config<'_>, name: &str) -> Result<Offer, Error> {
        cfg.price(name).ok_or(Error::Unknown)?;
        self.availability(Key::parse(name)?)
    }

    fn availability(&self, key: Key) -> Result<Offer, Error> {
        if self.count(key.name()) != 0 {
            return Ok(if key.repeatable() {
                Offer::BuyAnother
            } else {
                Offer::Owned
            });
        }
        if key
            .setting()
            .is_some_and(|s| s.section == "cruise_ship" && s.key != "cruise_ship")
            && self.count("cruise_ship") == 0
        {
            return Err(Error::Prerequisite);
        }
        if key
            .setting()
            .is_some_and(|s| s.section == "business_upgrades" && !self.can_upgrade(s.id))
        {
            return Err(Error::Prerequisite);
        }
        Ok(Offer::Buy)
    }

    /// Reverse the most recent remaining order, not today's quote.
    pub fn sell(&mut self, name: &str) -> Result<Transaction, Error> {
        let key = Key::parse(name)?;
        let i = self
            .orders
            .iter()
            .rposition(|o| o.key == key)
            .ok_or(Error::NotOwned)?;
        if key.permanent() {
            return Err(Error::Permanent);
        }
        let paid = self.orders[i].paid;
        let receipt = self.commit(Kind::Sell(key), self.funds.refund(paid))?;
        self.orders.remove(i);
        Ok(receipt)
    }

    pub fn buy(
        &mut self,
        cfg: &Config<'_>,
        name: &str,
        prices: Prices,
        epoch: u64,
    ) -> Result<Transaction, Error> {
        let price = prices.quote(cfg, name)?;
        self.buy_at(Key::parse(name)?, price, epoch)
    }

    /// A charge without an order: the quoted setting is paid once per call and is never owned,
    /// sold or refunded through the ledger. v7's `Ask::Charge` for a yacht's crew or deck pack,
    /// whose ownership the yacht keeps per hull. Older wallet readers cannot parse the new action.
    pub fn charge(&mut self, cfg: &Config<'_>, name: &str) -> Result<Transaction, Error> {
        let key = Key::parse(name)?;
        let price = cfg.price(name).ok_or(Error::Unknown)?;
        self.commit(Kind::Charge(key), self.funds.debit(price))
    }

    /// A stated amount out of the accounts through the one money route, never an order: the
    /// home stash's deposit (shopstash.rs `Ask::Charge(n)`) or the $1 that asks a save after
    /// sleeping. Nothing is owned; the caller keeps what moved. The log line carries the
    /// amount, so older wallet readers cannot parse it.
    pub fn withdraw(&mut self, amount: u32) -> Result<Transaction, Error> {
        if amount == 0 {
            return Err(Error::NothingDue);
        }
        self.commit(Kind::Withdraw(amount), self.funds.debit(amount))
    }

    fn buy_at(&mut self, key: Key, price: u32, epoch: u64) -> Result<Transaction, Error> {
        if self.availability(key)? == Offer::Owned {
            return Err(Error::Owned);
        }
        if self.orders.len() == ORDERS {
            return Err(Error::Full);
        }
        let receipt = self.commit(Kind::Buy(key), self.funds.debit(price))?;
        let paid = Funds {
            cash: receipt.before.cash - receipt.after.cash,
            buckme: receipt.before.buckme - receipt.after.buckme,
        };
        let last = if key.setting().is_some_and(|s| s.section == "businesses") {
            epoch
        } else {
            0
        };
        self.orders.push(Order {
            key,
            paid,
            last,
            unpaid: 0,
        });
        Ok(receipt)
    }

    fn commit(&mut self, kind: Kind, plan: Result<Funds, Error>) -> Result<Transaction, Error> {
        let number = self
            .log
            .back()
            .map_or(0, |t| t.number)
            .checked_add(1)
            .ok_or(Error::Full)?;
        if self.uncertain {
            return Err(Error::Uncertain);
        }
        let expected = Snapshot {
            session: self.session,
            funds: self.funds,
        };
        if self.adapter.read()? != expected {
            return Err(Error::Stale);
        }
        // The plan (even a shortfall) only applies to this exact pre-image.
        let after = plan?;
        let tx = Transaction {
            number,
            kind,
            before: self.funds,
            after,
        };
        if after != self.funds {
            match self.adapter.compare_write(expected, after) {
                Ok(actual) if actual.session == self.session && actual.funds == after => {}
                Err(WriteError::Refused) => return Err(Error::Refused),
                _ => {
                    self.uncertain = true;
                    return Err(Error::Uncertain);
                }
            }
        }
        // From here on only infallible operations on pre-reserved storage.
        self.funds = after;
        if self.log.len() == LOG {
            self.log.pop_front();
        }
        self.log.push_back(tx);
        Ok(tx)
    }
}
