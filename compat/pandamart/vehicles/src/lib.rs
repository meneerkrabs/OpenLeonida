//! Offline personal vehicles. No title calls or unverified handles.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod identity;
mod price;
mod profile;
mod registration;
mod removal;
mod valet;

pub use identity::*;
pub use price::*;
pub use registration::*;
pub use removal::*;
pub use valet::*;

use pandamart_core::Config;
use pandamart_wallet::{Funds, Wallet};

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Error {
    Unknown,
    NoPrice,
    NotHome,
    Busy,
    TooSoon,
    Refused,
    Uncertain,
    Identity,
    Duplicate,
    Stale,
    Full,
    Aircraft,
    Payment(pandamart_wallet::Error),
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Ticket {
    owner: Owner,
    number: u64,
    selected: Record,
    opened: u64,
}

#[derive(Clone, Copy)]
enum Flow {
    Idle,
    Page(Ticket, Option<Entity>),
    Requested(Ticket, Option<Entity>, u64),
    Review(Ticket, Contents),
    Removing(Pending),
    Uncertain,
}

pub const MAX_SITES: usize = 32;

struct Car {
    name: &'static str,
    home: Bay,
    record: Record,
    paid: Funds,
    watch: Watch,
    attempted: bool,
}

/// One loaded profile. The wallet cannot be independently mutated while attached.
pub struct Garage {
    owner: Owner,
    wallet: Wallet,
    sites: Vec<Site>,
    cars: Vec<Car>,
    now: u64,
    sequence: u64,
    flow: Flow,
}

impl Garage {
    pub fn new(owner: Owner, wallet: Wallet, sites: &[Site]) -> Result<Self, Error> {
        if wallet.vehicle_orders().next().is_some() {
            return Err(Error::Identity);
        }
        Self::empty(owner, wallet, sites)
    }

    fn empty(owner: Owner, wallet: Wallet, sites: &[Site]) -> Result<Self, Error> {
        if owner.profile != wallet.profile()
            || owner.actor == [0; 2]
            || owner.inventory >> 28 != 0xc
            || sites.len() > MAX_SITES
        {
            return Err(Error::Identity);
        }
        for (i, s) in sites.iter().enumerate() {
            if s.property == 0
                || !valid(s.garage)
                || !valid(s.holder)
                || s.garage == s.holder
                || !(1..=3).contains(&s.capacity)
                || s.blocked >> s.capacity != 0
                || sites[..i].iter().any(|other| other.garage == s.garage)
            {
                return Err(Error::Identity);
            }
        }
        Ok(Self {
            owner,
            wallet,
            sites: sites.to_vec(),
            cars: Vec::with_capacity(sites.len() * 3),
            now: 0,
            sequence: 0,
            flow: Flow::Idle,
        })
    }

    pub fn wallet(&self) -> &Wallet {
        &self.wallet
    }
    pub fn cars(&self) -> impl ExactSizeIterator<Item = Record> + '_ {
        self.cars.iter().map(|c| c.record)
    }

    fn frame(&mut self, frame: Frame) -> Result<(), Error> {
        if self.owner != frame.owner || frame.ms < self.now {
            return Err(Error::Stale);
        }
        self.now = frame.ms;
        match self.flow {
            Flow::Review(t, _) if self.now - t.opened >= 15_000 => self.flow = Flow::Idle,
            Flow::Removing(p) if self.now - p.sent >= 10_000 => self.flow = Flow::Uncertain,
            Flow::Page(t, _) if self.now - t.opened > 120_000 => self.flow = Flow::Idle,
            Flow::Requested(t, _, closed)
                if self.now - t.opened > 120_000 || self.now - closed > 30_000 =>
            {
                self.flow = Flow::Uncertain
            }
            _ => {}
        }
        Ok(())
    }
    fn idle(&mut self, frame: Frame) -> Result<(), Error> {
        self.frame(frame)?;
        match self.flow {
            Flow::Idle => Ok(()),
            Flow::Uncertain => Err(Error::Uncertain),
            _ => Err(Error::Busy),
        }
    }

    fn car(&self, item: Record) -> Result<usize, Error> {
        self.cars().position(|c| c == item).ok_or(Error::Identity)
    }

    fn ticket(&mut self, selected: Record) -> Result<Ticket, Error> {
        self.car(selected)?;
        if selected.personal {
            return Err(Error::Identity);
        }
        self.sequence = self.sequence.checked_add(1).ok_or(Error::Full)?;
        Ok(Ticket {
            owner: self.owner,
            number: self.sequence,
            selected,
            opened: self.now,
        })
    }

    fn revision(&self) -> u64 {
        self.wallet.log().next_back().map_or(0, |t| t.number)
    }

    fn vacant(&self, bay: Bay) -> bool {
        let site = bay.site;
        self.sites.contains(&site)
            && SLOTS[..site.capacity as usize]
                .iter()
                .enumerate()
                .any(|(i, &s)| s == bay.slot && site.blocked & (1 << i) == 0)
            && self.cars.iter().all(|c| c.home != bay)
    }

    pub fn plan(
        &mut self,
        f: Frame,
        cfg: &Config<'_>,
        name: &str,
        title: &PriceReader<'_>,
    ) -> Result<Purchase, Error> {
        self.idle(f)?;
        let quote = quote(cfg, name, title)?;
        if quote.aircraft {
            return Err(Error::Aircraft);
        }
        let bay = self
            .sites
            .iter()
            .flat_map(|&site| SLOTS.map(|slot| Bay { site, slot }))
            .find(|&b| self.vacant(b))
            .ok_or(Error::Full)?;
        Ok(Purchase {
            owner: f.owner,
            revision: self.revision(),
            quote,
            bay,
        })
    }

    /// Offline commit, not a title grant: the adapter supplies a candidate post-move read.
    /// Check it and the fresh quote before the single ledger mutation.
    pub fn buy(
        &mut self,
        f: Frame,
        cfg: &Config<'_>,
        title: &PriceReader<'_>,
        grant: Grant,
        item: Record,
    ) -> Result<(), Error> {
        let plan = grant.plan;
        if plan.owner != f.owner
            || plan.revision != self.revision()
            || self.plan(f, cfg, plan.quote.name, title)? != plan
        {
            return Err(Error::Stale);
        }
        if grant.expected != item {
            return Err(Error::Identity);
        }
        let mut car = Car {
            name: plan.quote.name,
            home: plan.bay,
            record: item,
            paid: Funds::default(),
            watch: Watch::default(),
            attempted: false,
        };
        self.validate(&car)?;
        let tx = self
            .wallet
            .buy_vehicle(cfg, car.name, plan.quote.price)
            .map_err(Error::Payment)?;
        car.paid = Funds {
            cash: tx.before.cash - tx.after.cash,
            buckme: tx.before.buckme - tx.after.buckme,
        };
        self.cars.push(car);
        Ok(())
    }

    fn validate(&self, car: &Car) -> Result<(), Error> {
        let r = car.record;
        if !valid(r.guid)
            || r.serial == 0
            || r.serial != r.guid[3] ^ 0x5bd1_e995
            || r.count != 1
            || r.descriptor == 0
            || price::vehicle(car.name)?.id != r.spec
            || price::aircraft(car.name)
            || !self.vacant(car.home)
            || r.location != Location::Parked(car.home)
            || r.personal
            || r.flags != PARKED
            || self
                .sites
                .iter()
                .any(|s| s.holder == r.guid || s.garage == r.guid)
        {
            return Err(Error::Identity);
        }
        if self.cars.iter().any(|c| c.record.guid[2..] == r.guid[2..]) {
            return Err(Error::Duplicate);
        }
        Ok(())
    }
}
fn valid(guid: Guid) -> bool {
    guid[0] == 0x8000_0000 && guid[2..] != [0; 2]
}
