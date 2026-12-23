//! shopmed.rs: PandaMed Platinum. The policy belongs to the save, never to a building;
//! dispatch resolves the current main home when it needs one.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_core::Config;
use pandamart_homes::way::{WAYS, Way, is_home};
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

use crate::service::{Line, Live};

pub const PRICE_KEY: &str = "pandamed_platinum";
/// The phone's key for the row (v7 `KEY`).
pub const POLICY_KEY: u32 = 0x504d_4d01;
pub const POLICY_NAME: &str = "PandaMed Platinum";
pub const POLICY_ABOUT: &str = "Pay once. At 35% health or less on foot, fresh damage calls six armed medics. Fly home or ride armored if landing is unsafe. Dispatch resets in 90 seconds.";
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
    /// v7 `eligibility`, in its order. A pending payment cannot exist here: the charge
    /// and the grant are one step.
    fn eligibility(&self, ready: bool, has_home: bool) -> Result<(), Cover> {
        if !ready {
            Err(Cover::NotReady)
        } else if self.covered {
            Err(Cover::Owned)
        } else if !has_home {
            Err(Cover::NoMainHome)
        } else {
            Ok(())
        }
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
        self.eligibility(ready, homes.destination().is_some())?;
        let price = prices.quote(cfg, PRICE_KEY).map_err(Cover::Payment)?;
        if price > 0 {
            wallet.charge(cfg, PRICE_KEY).map_err(Cover::Payment)?;
        }
        self.covered = true;
        Ok(price)
    }
    /// The phone's row (v7 `listing`): the price chip, the recovery address or the homes
    /// to make main, and whether the button does anything.
    pub fn live(&self, ready: bool, homes: Homes<'_>) -> Live {
        let address = homes.destination().map(|d| d.name);
        let mut row = Live {
            disabled: self.eligibility(ready, address.is_some()).is_err(),
            ..Live::default()
        };
        if !ready {
            row.price = Some("Loading");
            return row;
        }
        if self.covered {
            row.price = Some("Owned");
        }
        if let Some(name) = address {
            row.lines.push(Line::RecoveryAddress(name));
            return row;
        }
        // A link opens the existing property page. Only its explicit main-home action
        // can move the stash or change dispatch.
        row.links = WAYS
            .iter()
            .filter_map(|way| recovery_home(way, homes.owns))
            .map(|d| (d.key, d.name))
            .collect();
        if self.covered {
            row.lines.push(Line::CoveragePaused);
        }
        row.lines.push(if row.links.is_empty() {
            Line::NeedHome
        } else {
            Line::ChooseMainHome
        });
        row
    }
    pub fn save_line(&self) -> Option<&'static str> {
        self.covered.then_some(RECORD)
    }
    pub fn restore(&mut self, lines: &[String]) {
        self.covered = lines.iter().any(|l| l.trim() == RECORD);
    }
}
