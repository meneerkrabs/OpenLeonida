//! Idle host checkpoints. Bind to the caller's current player garages and exact wallet orders.
use crate::*;
use std::{
    fmt::Write,
    str::{FromStr, SplitAsciiWhitespace},
};

// Accidental corruption only, not authentication.
fn checksum(body: &str) -> u32 {
    body.bytes().fold(0x811c_9dc5, |h, b| {
        (h ^ u32::from(b)).wrapping_mul(0x0100_0193)
    })
}

impl Garage {
    fn binding(&self) -> String {
        let mut out = format!(
            "{} {} {}\n",
            self.wallet.profile(),
            self.revision(),
            self.sites.len()
        );
        for s in &self.sites {
            write!(out, "{} {} {}", s.property, s.capacity, s.blocked).unwrap();
            for id in s.holder.into_iter().chain(s.garage) {
                write!(out, " {id}").unwrap();
            }
            out.push('\n');
        }
        out
    }

    /// Pair this with Wallet::save at the same idle revision. Never persist tickets or live handles.
    pub fn encode(&self) -> Result<String, Error> {
        if !matches!(self.flow, Flow::Idle) {
            return Err(Error::Busy);
        }
        let mut body = self.binding();
        for c in &self.cars {
            let index = self
                .sites
                .iter()
                .position(|&s| s == c.home.site)
                .ok_or(Error::Identity)?;
            let r = c.record;
            write!(
                body,
                "{} {} {} {index} {} {} {} {} {}",
                c.name,
                c.paid.cash,
                c.paid.buckme,
                c.home.slot,
                r.spec,
                r.descriptor,
                r.serial,
                r.personal
            )
            .unwrap();
            for id in r.guid {
                write!(body, " {id}").unwrap();
            }
            body.push('\n');
        }
        Ok(format!("PMV1 {:08x}\n{body}", checksum(&body)))
    }

    /// The caller assigns a fresh generation for each load. No order is inferred from cash alone.
    pub fn restore(
        owner: Owner,
        wallet: Wallet,
        sites: &[Site],
        text: &str,
    ) -> Result<Self, Error> {
        if text.len() > 32 * 1024 {
            return Err(Error::Full);
        }
        let mut garage = Self::empty(owner, wallet, sites)?;
        let (header, body) = text.split_once('\n').ok_or(Error::Identity)?;
        if header != format!("PMV1 {:08x}", checksum(body)) {
            return Err(Error::Identity);
        }
        let rows = body
            .strip_prefix(&garage.binding())
            .ok_or(Error::Identity)?;
        let mut rows = rows.lines();
        for (name, paid) in garage.wallet.vehicle_orders() {
            let row = rows.next().ok_or(Error::Identity)?;
            let mut fields = row.split_ascii_whitespace();
            if fields.next() != Some(name)
                || number::<u32>(&mut fields)? != paid.cash
                || number::<u32>(&mut fields)? != paid.buckme
            {
                return Err(Error::Identity);
            }
            let site = *sites
                .get(number::<usize>(&mut fields)?)
                .ok_or(Error::Identity)?;
            let home = Bay {
                site,
                slot: number(&mut fields)?,
            };
            let spec = number(&mut fields)?;
            let descriptor = number(&mut fields)?;
            let serial = number(&mut fields)?;
            let active = number::<bool>(&mut fields)?;
            let mut guid = [0; 4];
            for word in &mut guid {
                *word = number(&mut fields)?;
            }
            if fields.next().is_some() {
                return Err(Error::Identity);
            }
            let record = Record {
                guid,
                spec,
                descriptor,
                serial,
                count: 1,
                location: Location::Parked(home),
                flags: PARKED,
                personal: false,
            };
            let mut car = Car {
                name: price::vehicle(name)?.name,
                home,
                record,
                paid,
                watch: Watch::default(),
                attempted: false,
            };
            garage.validate(&car)?;
            if active {
                car.record = record.personal();
            }
            garage.cars.push(car);
        }
        if rows.next().is_some() {
            return Err(Error::Identity);
        }
        Ok(garage)
    }
}
fn number<T: FromStr>(input: &mut SplitAsciiWhitespace<'_>) -> Result<T, Error> {
    input
        .next()
        .and_then(|v| v.parse().ok())
        .ok_or(Error::Identity)
}
