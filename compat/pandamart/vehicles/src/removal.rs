//! One unit, no world deletion or refund. Adapted from v7 shopgarageui and shopremoval.
use crate::*;

/// Adapter must validate child parent/slot, unit count and the entire trunk subtree.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Contents {
    Empty,
    EmptyTrunk(Guid),
    Unsafe,
}
#[derive(Clone, Copy)]
pub struct Inspection<'a> {
    pub item: Record,
    pub contents: Contents,
    pub on_page: bool,
    /// Complete 100 m scan, or None on uncertainty.
    pub nearby: Option<&'a [Live]>,
    pub siblings: &'a [Guid],
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct RemoveOne {
    pub guid: Guid,
    pub spec: u32,
    pub reason: u32,
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Outcome {
    Pending,
    Refused,
    Missing,
    Done,
}
#[derive(Clone, Copy)]
pub struct Readback<'a> {
    pub site: Site,
    pub remaining: &'a [Guid],
    pub item_gone: bool,
    pub trunk_gone: bool,
    pub outcome: Outcome,
}

#[derive(Clone, Copy)]
pub(crate) struct Pending {
    ticket: Ticket,
    contents: Contents,
    siblings: [Guid; 2],
    pub(crate) sent: u64,
    last: Option<u64>,
    verified: bool,
}

// A v7 player garage has at most three physical bays. Zero is not a GUID.
fn siblings(ids: &[Guid]) -> Option<[Guid; 2]> {
    if ids.len() > 2 || ids.iter().any(|&g| !valid(g)) || (ids.len() == 2 && ids[0] == ids[1]) {
        return None;
    }
    let mut keys = [[0; 4]; 2];
    keys[..ids.len()].copy_from_slice(ids);
    keys.sort_unstable();
    Some(keys)
}

impl Garage {
    pub fn review(&mut self, f: Frame, item: Record, contents: Contents) -> Result<Ticket, Error> {
        self.idle(f)?;
        match contents {
            Contents::Empty => {}
            Contents::EmptyTrunk(id)
                if valid(id)
                    && !self.cars().any(|r| r.guid == id)
                    && !self.sites.iter().any(|s| s.holder == id || s.garage == id) => {}
            _ => return Err(Error::Refused),
        }
        let t = self.ticket(item)?;
        self.flow = Flow::Review(t, contents);
        Ok(t)
    }

    pub fn confirm(
        &mut self,
        f: Frame,
        ticket: Ticket,
        scan: Inspection<'_>,
    ) -> Result<RemoveOne, Error> {
        self.frame(f)?;
        let Flow::Review(t, contents) = self.flow else {
            return Err(Error::Stale);
        };
        if t != ticket {
            return Err(Error::Stale);
        }
        if scan.on_page && f.ms - t.opened < 1500 {
            return Err(Error::TooSoon);
        }
        // Consume even a refused submission. A new review is required to try again.
        self.flow = Flow::Idle;
        if !scan.on_page || scan.item != t.selected || contents != scan.contents {
            return Err(Error::Stale);
        }
        let car = &self.cars[self.car(scan.item)?];
        let near = scan.nearby.ok_or(Error::Refused)?;
        if near.len() > 128
            || near.iter().any(|&v| {
                car.same_model(v)
                    && (v.handle == [0; 2]
                        || v.inventory >> 28 != 0xc
                        || v.tie[2..] == [0; 2]
                        || car.matches(self.owner, v))
            })
        {
            return Err(Error::Refused);
        }
        let site = car.home.site;
        let keys = siblings(scan.siblings).ok_or(Error::Identity)?;
        if scan.siblings.len() >= site.capacity as usize
            || keys.contains(&scan.item.guid)
            || self.cars.iter().any(|other| {
                other.home.site == site
                    && !other.record.personal
                    && other.record != scan.item
                    && !keys.contains(&other.record.guid)
            })
        {
            return Err(Error::Identity);
        }
        self.flow = Flow::Removing(Pending {
            ticket: t,
            contents,
            siblings: keys,
            sent: f.ms,
            last: None,
            verified: false,
        });
        Ok(RemoveOne {
            guid: t.selected.guid,
            spec: t.selected.spec,
            reason: 0x2580_f5bb,
        })
    }

    /// No redispatch. True means the second independent post-image committed.
    pub fn poll(&mut self, f: Frame, ticket: Ticket, read: Readback<'_>) -> Result<bool, Error> {
        self.frame(f)?;
        if matches!(self.flow, Flow::Uncertain) {
            return Err(Error::Uncertain);
        }
        let Flow::Removing(mut p) = self.flow else {
            return Err(Error::Stale);
        };
        if p.ticket != ticket {
            return Err(Error::Stale);
        }
        if p.last.is_some_and(|last| f.ms - last < 150) {
            return Ok(false);
        }
        if read.outcome == Outcome::Refused {
            self.flow = Flow::Idle;
            return Err(Error::Refused);
        }
        let i = self.car(ticket.selected)?;
        let car = &self.cars[i];
        let ended = read.outcome == Outcome::Done
            || (read.outcome == Outcome::Missing && f.ms - p.sent >= 1500);
        let gone = ended
            && read.site == car.home.site
            && read.item_gone
            && (p.contents == Contents::Empty || read.trunk_gone)
            && siblings(read.remaining) == Some(p.siblings);
        if !gone || !p.verified {
            p.last = Some(f.ms);
            p.verified = gone;
            self.flow = Flow::Removing(p);
            return Ok(false);
        }
        let copy = self.cars[..i].iter().filter(|c| c.name == car.name).count();
        self.flow = Flow::Uncertain;
        self.wallet
            .retire_vehicle(car.name, copy)
            .map_err(Error::Payment)?;
        self.cars.remove(i);
        self.flow = Flow::Idle;
        Ok(true)
    }
}
