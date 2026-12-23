// Adapted from PandaMart v7 shoplot.rs.
use crate::*;
use pandamart_core::{Config, K};
use pandamart_wallet::{Prices, Wallet};

pub const LOT_PRICE: &str = "parking_lot";
pub const EXPANSION_PRICE: &str = "parking_lot_expansion";
/// v7's phone rows: the lot, and its button for 50 more bays.
pub const LOT_ROW: u32 = 0x504c_00ff;
pub const MORE_ROW: u32 = 0x504c_00fe;

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum RowState {
    Hidden,
    /// Not owned. A price of 0 reads as free.
    Buy {
        price: u32,
    },
    /// Owned: the button opens the parked list ([`Lot::parked`], [`Lot::marked`]).
    Owned {
        used: usize,
        bays: usize,
    },
    MoreBays {
        price: u32,
    },
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Row {
    pub key: u32,
    /// The save is still loading.
    pub disabled: bool,
    pub state: RowState,
}

#[derive(Clone, Copy)]
pub(crate) struct Car {
    pub bay: usize,
    pub look: Look,
    /// The made car, if streamed in. Never persisted.
    pub made: Option<Entity>,
    pub loose: bool,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Kind {
    Road,
    Boat,
    Aircraft,
}

/// The vehicle the player sits in when he holds Y.
#[derive(Clone, Copy)]
pub struct Seat<'a> {
    pub car: Entity,
    pub at: [f32; 3],
    pub driver: bool,
    pub speed: f32,
    pub kind: Kind,
    /// Inventory id and item GUID. `None` when the tie could not be read: not parked.
    pub tie: Option<(u32, Guid)>,
    /// `None` when the look could not be read, including more than [`MAX_ITEMS`] items.
    pub look: Option<&'a Look>,
}

#[derive(Clone, Copy)]
pub(crate) enum Step {
    Writing,
    Leave,
    Wait(u64),
    Settle(u64),
}

#[derive(Clone, Copy)]
pub(crate) struct Park {
    pub car: Entity,
    pub look: Look,
    pub bay: usize,
    pub step: Step,
}

/// One loaded story save's lot.
pub struct Lot {
    pub(crate) owner: Owner,
    pub(crate) now: u64,
    /// The save slot the two records belong to; 0 until the game was saved once.
    pub(crate) slot: u64,
    pub(crate) bays: usize,
    pub(crate) cars: Vec<Car>,
    /// Cars beyond the paid capacity: kept on disk, not shown or made.
    pub(crate) reserved: Vec<Car>,
    pub(crate) marked: Option<usize>,
    pub(crate) park: Option<Park>,
    pub(crate) make: Option<stream::Make>,
    pub(crate) jobs: u64,
    pub(crate) late: crate::late::Late,
}

pub(crate) fn registered(inventory: u32, guid: Guid) -> bool {
    inventory & 0xf000_0000 == 0xc000_0000 && guid != [0; 4]
}

pub(crate) fn aircraft_model(model: u64) -> bool {
    AIRCRAFT.iter().any(|name| model_key(name) == model)
}

impl Lot {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            now: 0,
            slot: 0,
            bays: 0,
            cars: Vec::with_capacity(MOST_BAYS),
            reserved: Vec::with_capacity(MOST_BAYS),
            marked: None,
            park: None,
            make: None,
            jobs: 0,
            late: Default::default(),
        }
    }

    pub(crate) fn frame(&mut self, f: Frame) -> Result<(), Error> {
        if f.owner != self.owner || f.ms < self.now {
            return Err(Error::Stale);
        }
        self.now = f.ms;
        Ok(())
    }

    /// The title committed a save into this slot.
    pub fn saved(&mut self, slot: u64) {
        self.slot = slot;
    }

    pub fn bays(&self) -> usize {
        self.bays
    }
    /// Parked cars: bay and record.
    pub fn parked(&self) -> impl ExactSizeIterator<Item = (usize, &Look)> {
        self.cars.iter().map(|c| (c.bay, &c.look))
    }
    /// Streamed cars: bay and handle.
    pub fn made(&self) -> impl Iterator<Item = (usize, Entity)> + '_ {
        self.cars.iter().filter_map(|c| Some((c.bay, c.made?)))
    }
    pub fn marked(&self) -> Option<usize> {
        self.marked
    }
    pub fn parking(&self) -> bool {
        self.park.is_some()
    }

    /// The phone's mark: it must still name the same car, so a reused bay is not marked.
    pub fn mark(&mut self, bay: usize, model: u64, plate: &[u8]) -> bool {
        let found = self.cars.iter().any(|c| {
            let (text, n) = c.look.plate_text();
            c.bay == bay && c.look.model == model && &text[..n] == plate
        });
        if found {
            self.marked = (self.marked != Some(bay)).then_some(bay);
        }
        found
    }

    /// The phone's two rows (v7 `live`): [`LOT_ROW`], then [`MORE_ROW`].
    pub fn rows(&self, ready: bool, cfg: &Config<'_>, prices: Prices) -> [Row; 2] {
        let price = |k| match prices {
            Prices::Free => 0,
            Prices::Normal => cfg.get(k) as u32,
        };
        let (lot, more) = match self.bays {
            0 => (
                RowState::Buy {
                    price: price(K::PARKING_LOT),
                },
                RowState::Hidden,
            ),
            bays => (
                RowState::Owned {
                    used: self.cars.len(),
                    bays,
                },
                if bays < MOST_BAYS {
                    RowState::MoreBays {
                        price: price(K::PARKING_LOT_EXPANSION),
                    }
                } else {
                    RowState::Hidden
                },
            ),
        };
        [(LOT_ROW, lot), (MORE_ROW, more)].map(|(key, state)| Row {
            key,
            disabled: !ready,
            state,
        })
    }

    /// The press of one row against the test wallet: [`LOT_ROW`] buys the first 50 bays,
    /// [`MORE_ROW`] the next 50, so a repeated press never buys the other half. Nothing is
    /// owned if the charge fails.
    pub fn buy(
        &mut self,
        f: Frame,
        row: u32,
        cfg: &Config<'_>,
        wallet: &mut Wallet,
        prices: Prices,
    ) -> Result<(), Error> {
        self.frame(f)?;
        if wallet.profile() != self.owner.profile {
            return Err(Error::Stale);
        }
        let (name, bays) = match (row, self.bays) {
            (LOT_ROW, 0) => (LOT_PRICE, FIRST_BAYS),
            (LOT_ROW, _) => return Err(Error::Owned),
            (MORE_ROW, 0) => return Err(Error::NotOwned),
            (MORE_ROW, FIRST_BAYS) => (EXPANSION_PRICE, MOST_BAYS),
            (MORE_ROW, _) => return Err(Error::Full),
            _ => return Err(Error::Unsupported),
        };
        if prices == Prices::Normal {
            wallet.charge(cfg, name).map_err(Error::Payment)?;
        }
        self.bays = bays;
        let (cars, reserved) = (&mut self.cars, &mut self.reserved);
        cars.append(reserved);
        Ok(())
    }

    fn free_bay(&self, near: [f32; 3]) -> Option<usize> {
        (0..self.bays)
            .filter(|&k| self.cars.iter().all(|c| c.bay != k))
            .min_by(|&a, &b| flat(xyz(bay(a)), near).total_cmp(&flat(xyz(bay(b)), near)))
    }

    /// Hold Y in a stopped car. A refusal changes nothing; `Persist` asks for the record to be
    /// written and verified before anybody gets out.
    pub fn park(
        &mut self,
        f: Frame,
        seat: Option<Seat<'_>>,
        out: &mut Vec<Intent>,
    ) -> Result<(), Error> {
        self.frame(f)?;
        if self.bays == 0 {
            return Err(Error::NotOwned);
        }
        if self.park.is_some() {
            return Err(Error::Busy);
        }
        match self.admit(seat) {
            Ok(Some(park)) => {
                self.park = Some(park);
                out.push(Intent::Persist);
            }
            Ok(None) => {}
            Err(why) => out.push(Intent::Notice(why)),
        }
        Ok(())
    }

    fn admit(&self, seat: Option<Seat<'_>>) -> Result<Option<Park>, Notice> {
        let s = seat.ok_or(Notice::NotInVehicle)?;
        // Hold Y is offered to the driver of a stopped car only.
        if !s.driver || !(0.0..1.0).contains(&s.speed) || s.car == [0; 2] {
            return Ok(None);
        }
        if !on_lot(s.at) {
            return Err(Notice::OffLot);
        }
        if s.kind != Kind::Road || s.look.is_some_and(|l| aircraft_model(l.model)) {
            return Err(Notice::BoatOrAircraft);
        }
        if self.cars.iter().any(|c| c.made == Some(s.car)) {
            return Ok(None);
        }
        let bay = self.free_bay(s.at).ok_or(Notice::LotFull)?;
        if self.slot == 0 {
            return Err(Notice::SaveFirst);
        }
        let look = *s
            .look
            .filter(|l| l.model != 0 && l.finite())
            .ok_or(Notice::Unreadable)?;
        let (inventory, guid) = s.tie.ok_or(Notice::Unreadable)?;
        if registered(inventory, guid) {
            return Err(Notice::Registered);
        }
        Ok(Some(Park {
            car: s.car,
            look,
            bay,
            step: Step::Writing,
        }))
    }

    /// Whether the file written for the waiting park read back equal.
    pub fn written(
        &mut self,
        f: Frame,
        verified: bool,
        out: &mut Vec<Intent>,
    ) -> Result<(), Error> {
        self.frame(f)?;
        let Some(p) = &mut self.park else {
            return Ok(());
        };
        if !matches!(p.step, Step::Writing) {
            return Ok(());
        }
        if verified {
            p.step = Step::Leave;
        } else {
            self.park = None;
            out.push(Intent::Notice(Notice::WriteFailed));
        }
        Ok(())
    }

    /// The park's next step. `seated`: he is still in it. `at`: where the car is, if it exists.
    pub(crate) fn park_step(&mut self, seated: bool, at: Option<[f32; 3]>, out: &mut Vec<Intent>) {
        let Some(mut p) = self.park else { return };
        let now = self.now;
        match p.step {
            Step::Writing => {}
            Step::Leave => {
                out.push(Intent::LeaveVehicle(p.car));
                p.step = Step::Wait(now);
            }
            Step::Wait(since) => {
                if seated && now < since + 8000 {
                    return;
                }
                if seated && let Some(q) = at {
                    let d = bays::dir(bay(p.bay)[3] - 90.0);
                    out.push(Intent::PutPlayer([
                        q[0] + d[0] * 2.5,
                        q[1] + d[1] * 2.5,
                        q[2] + 0.5,
                    ]));
                }
                p.step = Step::Settle(now + 1500);
            }
            Step::Settle(when) => {
                if now < when {
                    return;
                }
                if at.is_none() {
                    // The car is gone: take its record out of the file again.
                    self.park = None;
                    out.extend([Intent::Persist, Intent::Notice(Notice::Unreadable)]);
                    return;
                }
                out.extend([
                    Intent::ClearBay {
                        bay: p.bay,
                        keep: Some(p.car),
                    },
                    Intent::Settle {
                        car: p.car,
                        at: bay(p.bay),
                    },
                    Intent::Invincible(p.car, true),
                    Intent::Persist,
                    Intent::Notice(Notice::Parked { bay: p.bay }),
                ]);
                self.cars.push(Car {
                    bay: p.bay,
                    look: p.look,
                    made: Some(p.car),
                    loose: false,
                });
                self.park = None;
                return;
            }
        }
        self.park = Some(p);
    }
}
