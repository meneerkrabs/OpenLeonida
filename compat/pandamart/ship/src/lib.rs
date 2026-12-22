//! Offline captain and test inventory. No native dispatch, save or UI hooks.
// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod chart;
pub use chart::Planner;
pub mod native;
mod navigation;
pub use navigation::{Destination, Goal, Status, Water, WaypointJob};

use pandamart_core::{Config, K};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Item {
    Ship,
    Terrace,
    Gym,
    Crew,
}

impl Item {
    pub fn price(self, config: &Config<'_>) -> u32 {
        let key = match self {
            Self::Ship => K::CRUISE_SHIP,
            Self::Terrace => K::CRUISE_TERRACE,
            Self::Gym => K::CRUISE_GYM,
            Self::Crew => K::CRUISE_CREW,
        };
        config.get(key) as u32
    }

    /// Fixture groups, not model names or native keys. The captain is included.
    pub fn group(self) -> Option<&'static str> {
        match self {
            Self::Ship => None,
            Self::Terrace => Some("ship:suite"), // Bed, sofa, sunbeds, minibar and tub.
            Self::Gym => Some("ship:gym"),       // Sun deck treadmill, bench and kettlebells.
            Self::Crew => Some("ship:crew"), // Bartender, steward, receptionist and housekeeper.
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    Unavailable,
    NotOwned,
    AlreadyOwned,
    InsufficientFunds,
    WrongMode,
    PilotBusy,
    ShallowWater,
    NoWater,
    UnknownDepth,
    Waypoint(&'static str),
    PlannerCapacity,
    PlannerWorkLimit,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Passenger {
    Away,
    Deck,
    Below,
    Helm,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Action {
    Buy,
    GoAboard,
    GoAshore,
}

pub type Point = [f32; 2];

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pose {
    pub xy: Point,
    /// GTA degrees, north = 0, west = 90.
    pub heading: f32,
}

pub const HOME: Point = [1500., -2600.];

pub struct Ship {
    balance: u32,
    items: [bool; 4],
    gym_ready: bool,
    passenger: Passenger,
    pose: Pose,
    navigation: navigation::Navigation,
    marker_stops: [Point; chart::STOPS],
}

/// Entitlements, not spawned actors or physically usable equipment.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Amenity {
    Captain,
    TerraceSuite,
    WorkOut,
    Bartender,
    Steward,
    Receptionist,
    Housekeeper,
}

impl Ship {
    pub fn offers(&self, amenity: Amenity) -> bool {
        use Amenity::*;
        match amenity {
            Captain => self.has(Item::Ship),
            TerraceSuite => self.has(Item::Terrace),
            WorkOut => self.has(Item::Gym) && self.gym_ready,
            Bartender | Steward | Receptionist => self.has(Item::Crew),
            // v7 shopstaff::POSTS requires both groups for this post.
            Housekeeper => self.has(Item::Crew) && self.has(Item::Terrace),
        }
    }

    /// Simulate the v7 session equipment gate, independent of ownership.
    pub fn set_gym_ready(&mut self, ready: bool) {
        self.gym_ready = ready;
    }

    pub fn new(test_balance: u32) -> Self {
        Self {
            balance: test_balance,
            items: [false; 4],
            gym_ready: true,
            passenger: Passenger::Away,
            navigation: navigation::Navigation::Waiting,
            marker_stops: [[0.; 2]; chart::STOPS],
            pose: Pose {
                xy: HOME,
                heading: 0.,
            },
        }
    }

    pub fn balance(&self) -> u32 {
        self.balance
    }
    pub fn has(&self, item: Item) -> bool {
        self.items[item as usize]
    }
    pub fn pose(&self) -> Pose {
        self.pose
    }
    pub fn passenger(&self) -> Passenger {
        self.passenger
    }

    pub fn buy(&mut self, item: Item, config: &Config<'_>) -> Result<u32, Error> {
        if item != Item::Ship && !self.has(Item::Ship) {
            return Err(Error::NotOwned);
        }
        if item == Item::Gym && !self.gym_ready {
            return Err(Error::Unavailable);
        }
        if self.has(item) {
            return Err(Error::AlreadyOwned);
        }
        let price = item.price(config);
        self.balance = self
            .balance
            .checked_sub(price)
            .ok_or(Error::InsufficientFunds)?;
        self.items[item as usize] = true;
        Ok(price)
    }

    pub fn action(&self) -> Action {
        if !self.has(Item::Ship) {
            Action::Buy
        } else if self.passenger == Passenger::Away {
            Action::GoAboard
        } else {
            Action::GoAshore
        }
    }

    /// Passenger location is independent of the captain's voyage.
    pub fn move_to(&mut self, to: Passenger) -> Result<(), Error> {
        use Passenger::*;
        match (self.passenger, to) {
            (Deck, Below) | (Below | Helm, Deck) => (),
            (Deck, Helm) if self.eta().is_zero() => (),
            _ => return Err(Error::WrongMode),
        }
        self.passenger = to;
        Ok(())
    }

    /// Return the Dalton jetty [x,y,fallback z,heading]. The *ship* stays put.
    pub fn ashore(&mut self) -> Result<[f32; 4], Error> {
        if self.passenger == Passenger::Away {
            return Err(Error::WrongMode);
        }
        self.passenger = Passenger::Away;
        self.navigation = navigation::Navigation::Waiting;
        Ok([-1104.19, -2297.34, 2.4, 30.])
    }

    pub fn board(&mut self) -> Result<(), Error> {
        if !self.has(Item::Ship) {
            return Err(Error::NotOwned);
        }
        if self.passenger != Passenger::Away {
            return Err(Error::WrongMode);
        }
        self.passenger = Passenger::Deck;
        Ok(())
    }
}
