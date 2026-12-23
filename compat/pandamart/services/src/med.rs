//! shopmed.rs: PandaMed Platinum. The policy belongs to the save, never to a building;
//! dispatch resolves the current main home when it needs one.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_core::Config;
use pandamart_homes::way::{WAYS, Way, is_home};
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

pub const PRICE_KEY: &str = "pandamed_platinum";
const RECORD: &str = "pandamed platinum";

/// The homes core's answers for this tick: the main home and what is owned.
#[derive(Clone, Copy)]
pub struct Homes<'a> {
    pub main: Option<u32>,
    pub owns: &'a dyn Fn(u32) -> bool,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Destination {
    pub key: u32,
    pub name: &'static str,
    /// The exterior door: x, y, z, heading.
    pub door: [f32; 4],
}

fn recovery_home(way: &Way, owns: &dyn Fn(u32) -> bool) -> Option<Destination> {
    if !is_home(way) || !owns(way.key) {
        return None;
    }
    // A missing dynamic door has z = -1000. Never send the crew there or to an interior.
    let door = way.door();
    (door[2] > -100.0 && door.iter().all(|v| v.is_finite()) && door != [0.0; 4]).then_some(
        Destination {
            key: way.key,
            name: way.name,
            door,
        },
    )
}

impl Homes<'_> {
    pub fn destination(&self) -> Option<Destination> {
        let key = self.main?;
        recovery_home(WAYS.iter().find(|w| w.key == key)?, self.owns)
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Cover {
    NotReady,
    Owned,
    NoMainHome,
    Payment(Money),
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Policy {
    covered: bool,
}

impl Policy {
    pub fn covered(&self) -> bool {
        self.covered
    }
    /// One wallet charge and the grant in the same step; nothing on any refusal.
    pub fn buy<A: MuutatieAdapter>(
        &mut self,
        ready: bool,
        homes: Homes<'_>,
        cfg: &Config<'_>,
        prices: Prices,
        wallet: &mut Wallet<A>,
    ) -> Result<u32, Cover> {
        if !ready {
            return Err(Cover::NotReady);
        }
        if self.covered {
            return Err(Cover::Owned);
        }
        if homes.destination().is_none() {
            return Err(Cover::NoMainHome);
        }
        let price = prices.quote(cfg, PRICE_KEY).map_err(Cover::Payment)?;
        if price > 0 {
            wallet.charge(cfg, PRICE_KEY).map_err(Cover::Payment)?;
        }
        self.covered = true;
        Ok(price)
    }
    pub fn save_line(&self) -> Option<&'static str> {
        self.covered.then_some(RECORD)
    }
    pub fn restore(&mut self, lines: &[String]) {
        self.covered = lines.iter().any(|l| l.trim() == RECORD);
    }
}
