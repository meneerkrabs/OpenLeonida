//! Stock page observation and delivery. The host never charges a fee or spawns a car.
use crate::*;

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct MyVehicles {
    pub ticket: Ticket,
    pub model_hint: u32,
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Live {
    pub handle: Entity,
    pub inventory: u32,
    pub model: u64,
    pub tie: Guid,
}
impl Record {
    pub fn personal(self) -> Self {
        Self {
            location: Location::Personal,
            flags: PERSONAL,
            personal: true,
            ..self
        }
    }
}

impl Car {
    pub(crate) fn same_model(&self, live: Live) -> bool {
        let model = price::model_key(self.name);
        let pumper = self.record.spec == 0xf6e3_5ff6 && live.model == 0x9f17_4535_f077_6a5b;
        live.model == model || pumper
    }
    pub(crate) fn matches(&self, owner: Owner, live: Live) -> bool {
        live.inventory == owner.inventory
            && live.handle != [0; 2]
            && live.tie[2..] == self.record.guid[2..]
            && self.same_model(live)
    }
}
impl Garage {
    /// Return a navigation intent only. The low model word is never authority to claim a car.
    pub fn valet(
        &mut self,
        f: Frame,
        item: Record,
        phone_home: bool,
        already_here: Option<Entity>,
    ) -> Result<MyVehicles, Error> {
        self.idle(f)?;
        if !phone_home {
            return Err(Error::NotHome);
        }
        let car = &self.cars[self.car(item)?];
        let model_hint = price::model_key(car.name) as u32;
        let ticket = self.ticket(item)?;
        self.flow = Flow::Page(ticket, already_here);
        Ok(MyVehicles { ticket, model_hint })
    }
    /// A stock Request confirmation observed after opening. Only the game charges a delivery fee.
    pub fn request(&mut self, f: Frame, ticket: Ticket, fresh: Record) -> Result<(), Error> {
        self.frame(f)?;
        let Flow::Page(t, here) = self.flow else {
            return Err(Error::Stale);
        };
        if t != ticket || f.ms <= t.opened || t.selected != fresh {
            return Err(Error::Stale);
        }
        self.flow = Flow::Requested(t, here, f.ms);
        Ok(())
    }
    pub fn delivered(
        &mut self,
        f: Frame,
        ticket: Ticket,
        active: Record,
        live: Live,
    ) -> Result<(), Error> {
        self.frame(f)?;
        let Flow::Requested(t, here, _) = self.flow else {
            return Err(Error::Stale);
        };
        if t != ticket {
            return Err(Error::Stale);
        }
        let i = self.car(t.selected)?;
        if active != t.selected.personal()
            || here == Some(live.handle)
            || !self.cars[i].matches(f.owner, live)
        {
            return Err(Error::Identity);
        }
        self.cars[i].record = active;
        self.cars[i].watch = Watch::default();
        self.flow = Flow::Idle;
        Ok(())
    }
    pub fn cancel(&mut self, f: Frame, ticket: Ticket) -> Result<(), Error> {
        self.frame(f)?;
        match self.flow {
            Flow::Page(t, _) | Flow::Review(t, _) if t == ticket => self.flow = Flow::Idle,
            _ => return Err(Error::Stale),
        }
        Ok(())
    }
    /// Store the same registered copy in the reserved bay. No second grant.
    pub fn park(&mut self, f: Frame, fresh: Record) -> Result<(), Error> {
        self.idle(f)?;
        let i = self.car(fresh.personal())?;
        let car = &mut self.cars[i];
        if fresh.location != Location::Parked(car.home) || fresh.flags != PARKED || fresh.personal {
            return Err(Error::Identity);
        }
        car.record = fresh;
        car.watch = Watch::default();
        Ok(())
    }
}
