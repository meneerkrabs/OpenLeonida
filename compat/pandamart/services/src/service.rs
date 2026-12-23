//! The maker-tick order of v7: PandaMed first, then the booked ride, then the dealer truck
//! and its counter. One save and one player own everything here.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::dealer::{Shop, Till};
use crate::flight::{self, Flight, FlightPhase};
use crate::rescue::Rescue;
use crate::road::{self, Ctx, Phase, Trip};
use crate::truck::{self, Visit, VisitPhase};
use crate::{
    Channel, Entity, Homes, Intent, Key, Loadout, NONE, Owner, Point, Policy, Sight, World, valid,
};
use pandamart_core::Config;
use pandamart_island::Deeds;
use pandamart_wallet::{MuutatieAdapter, Prices, Wallet};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Ride {
    Chauffeur,
    Helicopter,
}

impl Ride {
    /// The phone's key for this row (v7 `CAR` and `AIR`).
    pub fn key(self) -> u32 {
        match self {
            Self::Chauffeur => 0x5254_0001,
            Self::Helicopter => 0x5254_0002,
        }
    }
    /// The phone's name for this row (v7 `rows`).
    pub fn name(self) -> &'static str {
        match self {
            Self::Chauffeur => "Chauffeur",
            Self::Helicopter => "Helicopter pickup",
        }
    }
    /// The page's text and the model it pictures (v7 `detail`).
    pub fn detail(self) -> (&'static str, &'static str) {
        match self {
            Self::Chauffeur => (
                "The driver leaves the conversation to you. Set a waypoint, then call from the roadside. Hold Y by the car to get in.",
                crate::road::MODEL,
            ),
            Self::Helicopter => (
                "A shorter trip, weather permitting. Set a waypoint at least 100 m away. Call from open ground. Hold Y within 15 m after landing.",
                crate::flight::AIRCRAFT,
            ),
        }
    }
}

/// A phone row now (v7 `menu::Live`): data for the host, in v7's own words.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Live {
    /// The page's button in place of "Buy for <price>"; `None` keeps the price button.
    pub button: Option<&'static str>,
    /// The price shown in place of the cost table's.
    pub price: Option<&'static str>,
    /// The button does nothing (owned, bought, not yet possible).
    pub disabled: bool,
    /// Lines on the row's page.
    pub lines: Vec<Line>,
    /// Other listings to open from this page: a home's key and name, shown as "View {name}".
    pub links: Vec<(u32, &'static str)>,
}

/// A line of a row's page.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Line {
    /// "Recovery address: {name}".
    RecoveryAddress(&'static str),
    /// "Coverage paused. Set a main home to resume at no charge."
    CoveragePaused,
    /// "You need an eligible home. Open Homes to choose one."
    NeedHome,
    /// "Open a home below, select Make it your main home, then press Back."
    ChooseMainHome,
}

/// One tick's collaborators.
pub struct Host<'a, 'c, W: World, L: Loadout, A: MuutatieAdapter> {
    pub world: &'a mut W,
    pub loadout: &'a mut L,
    pub wallet: &'a mut Wallet<A>,
    pub homes: Homes<'a>,
    pub cfg: &'a Config<'c>,
    pub prices: Prices,
    /// A pad edge for the open counter.
    pub key: Option<Key>,
    /// The island core's deeds: the Panda Key helipad is a landing candidate only while
    /// `Deeds::owned(HELIPAD)`.
    pub deeds: Deeds,
}

pub struct Services {
    owner: Owner,
    pub policy: Policy,
    rescue: Rescue,
    trip: Option<Trip>,
    flight: Option<Flight>,
    visit: Option<Visit>,
    shop: Shop,
    /// A menu request for a ride: which, and whether it cancels.
    ride: Option<(Ride, bool)>,
    /// A menu request for the dealer: true dismisses.
    dealer: Option<bool>,
    ticket: u64,
}

impl Services {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            policy: Policy::default(),
            rescue: Rescue::default(),
            trip: None,
            flight: None,
            visit: None,
            shop: Shop::default(),
            ride: None,
            dealer: None,
            ticket: 0,
        }
    }

    pub fn current_ride(&self) -> Option<Ride> {
        if self.flight.is_some() {
            Some(Ride::Helicopter)
        } else {
            self.trip.as_ref().map(|_| Ride::Chauffeur)
        }
    }

    /// The menu button. Calling the current service again cancels it.
    pub fn ask(&mut self, ride: Ride) -> Result<(), &'static str> {
        let busy = self.current_ride();
        if busy.is_some_and(|b| b != ride) {
            return Err("Finish your current ride first.");
        }
        self.ride.get_or_insert((ride, busy.is_some()));
        Ok(())
    }

    pub fn ask_dealer(&mut self) -> Result<(), &'static str> {
        let active = self.visit.is_some();
        if !active && self.current_ride().is_some() {
            return Err("Finish your current ride first.");
        }
        if active && let Some(v) = &mut self.visit {
            v.close_shop();
        }
        self.dealer.get_or_insert(active);
        Ok(())
    }

    pub fn ride_phase(&self) -> Option<Phase> {
        self.trip.as_ref().map(|t| t.phase)
    }
    pub fn flight_phase(&self) -> Option<FlightPhase> {
        self.flight.as_ref().map(|f| f.phase)
    }
    pub fn visit_phase(&self) -> Option<VisitPhase> {
        self.visit.as_ref().map(|v| v.phase)
    }
    /// The booked ride is PandaMed's.
    pub fn rescuing(&self) -> bool {
        self.trip.as_ref().is_some_and(|t| t.rescue)
            || self.flight.as_ref().is_some_and(|f| f.rescue)
    }
    /// A PandaMed response is under way.
    pub fn responding(&self) -> bool {
        self.rescue.active.is_some()
    }
    pub fn counter_open(&self) -> bool {
        self.shop.is_open()
    }
    pub fn order_pending(&self) -> bool {
        self.shop.pending()
    }
    /// The map pin of the meeting point.
    pub fn pickup_marker(&self) -> Option<Point> {
        self.flight
            .as_ref()
            .and_then(Flight::marker)
            .or_else(|| self.trip.as_ref().and_then(Trip::marker))
            .or_else(|| self.visit.as_ref().and_then(|v| v.spot))
    }
    /// The second map pin, at the pad a helicopter is flying to when it chose one too far
    /// from the caller to find on foot (v7 `landing_marker`).
    pub fn landing_marker(&self) -> Option<Point> {
        self.flight
            .as_ref()
            .filter(|f| f.marker().is_some())
            .and_then(Flight::landing)
    }
    /// The phone's two transport rows in v7's order (shoprides.rs `live`).
    pub fn ride_rows(&self, ready: bool) -> [Live; 2] {
        let busy = self.current_ride();
        [Ride::Chauffeur, Ride::Helicopter].map(|ride| {
            let cancel = busy == Some(ride);
            Live {
                button: Some(if cancel {
                    "Cancel ride"
                } else if busy.is_some() {
                    "Ride in progress"
                } else if ride == Ride::Helicopter {
                    "Call helicopter"
                } else {
                    "Call chauffeur"
                }),
                price: Some("No charge"),
                disabled: !ready || (busy.is_some() && !cancel),
                ..Live::default()
            }
        })
    }
    /// The phone's dealer row (shopdealertruck.rs `live`).
    pub fn dealer_row(&self, ready: bool) -> Live {
        let active = self.visit.is_some();
        let busy = !active && self.current_ride().is_some();
        Live {
            button: Some(if active {
                "Dismiss dealer"
            } else if busy {
                "Ride in progress"
            } else {
                "Call dealer"
            }),
            price: Some("No charge"),
            disabled: busy || !ready,
            ..Live::default()
        }
    }
    /// Drivers, pilot, clerk and medics, so other features leave them alone.
    pub fn actors(&self) -> impl Iterator<Item = Entity> + '_ {
        [
            self.trip.as_ref().map(|t| t.driver),
            self.flight.as_ref().map(|f| f.pilot),
            self.visit.as_ref().map(|v| v.driver),
        ]
        .into_iter()
        .flatten()
        .filter(|e| *e != NONE)
        .chain(self.rescue.medics())
    }
    /// Our vehicles.
    pub fn vehicles(&self) -> impl Iterator<Item = Entity> + '_ {
        [
            self.trip.as_ref().map(|t| t.car),
            self.flight.as_ref().map(|f| f.heli),
            self.visit.as_ref().map(|v| v.truck),
        ]
        .into_iter()
        .flatten()
        .filter(|e| *e != NONE)
    }

    /// A loaded save: its own PandaMed record, and nothing carried over.
    pub fn restore(&mut self, owner: Owner, lines: &[String], out: &mut Vec<Intent>) {
        self.discard(owner, out);
        self.policy.restore(lines);
    }

    /// Another save or player: old handles and tasks must never be touched.
    fn discard(&mut self, owner: Owner, out: &mut Vec<Intent>) {
        let ticket = self.ticket;
        // The focus is global: release it only if our flight holds it (v7 `air::tick`).
        if self.flight.as_ref().is_some_and(Flight::streaming) {
            out.push(Intent::ClearFocus);
        }
        *self = Self::new(owner);
        // Tickets stay unique; the policy stays off until `restore` reads it.
        self.ticket = ticket;
        for channel in [Channel::Ride, Channel::Chauffeur, Channel::Dealer] {
            out.push(Intent::Prompt(channel, None));
        }
    }

    pub fn tick<W: World, L: Loadout, A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        h: Host<'_, '_, W, L, A>,
        out: &mut Vec<Intent>,
    ) {
        let owner = s.frame.owner;
        if (owner.profile, owner.generation) != (self.owner.profile, self.owner.generation) {
            self.discard(owner, out);
        }
        let request = self.ride.take();
        let dealer = self.dealer.take();
        let mut c = Ctx {
            s,
            w: h.world,
            rescue: &mut self.rescue,
            // Without the policy there is no recovery address.
            home: h.homes.destination().filter(|_| self.policy.covered()),
            deeds: h.deeds,
            ticket: &mut self.ticket,
            out,
        };
        let covered = self.policy.covered();
        let busy = self.trip.is_some() || self.flight.is_some();
        // Our own driver, pilot and dealer driver are never a medic's target.
        let crew = [
            self.trip.as_ref().map_or(NONE, |t| t.driver),
            self.flight.as_ref().map_or(NONE, |f| f.pilot),
            self.visit.as_ref().map_or(NONE, |v| v.driver),
        ];
        c.rescue
            .tick(s, c.w, covered, c.home, busy, crew, c.ticket, c.out);

        // v7 `rides::tick`: a PandaMed order first, else the menu request.
        let order = if busy { None } else { c.rescue.order() };
        let mut road_start = None;
        let mut air_start = None;
        let (mut road_cancel, mut air_cancel) = (false, false);
        if let Some((fly, to)) = order {
            if fly {
                air_start = Some((to, true));
            } else {
                road_start = Some((to, true));
            }
        } else if let Some((ride, cancel)) = request {
            let current = if self.flight.is_some() {
                Some(Ride::Helicopter)
            } else {
                self.trip.as_ref().map(|_| Ride::Chauffeur)
            };
            if cancel && current == Some(ride) {
                air_cancel = ride == Ride::Helicopter;
                road_cancel = ride == Ride::Chauffeur;
            } else if !cancel && current.is_none() {
                match s.waypoint {
                    None => c
                        .out
                        .push(Intent::Status("Set a waypoint on the map first.")),
                    Some(to) if !valid(to) => {
                        c.out.push(Intent::Status("Set a new waypoint on the map."));
                    }
                    Some(to) if ride == Ride::Helicopter => air_start = Some((to, false)),
                    Some(to) => road_start = Some((to, false)),
                }
            }
        }
        if let Some((to, rescue)) = air_start {
            match flight::begin(&mut c, to, rescue) {
                Ok(f) => {
                    self.flight = Some(f);
                    c.out.push(Intent::Status(if rescue {
                        "PandaMed Platinum   Emergency team inbound."
                    } else {
                        "Looking for a clear helicopter pickup point."
                    }));
                }
                Err(reason) => c.out.push(Intent::Status(reason)),
            }
        }
        flight::tick(&mut c, h.loadout, &mut self.flight, air_cancel);
        if let Some((to, rescue)) = road_start {
            match road::begin(&mut c, to, rescue) {
                Ok(t) => {
                    self.trip = Some(t);
                    c.out.push(Intent::Status(if rescue {
                        "PandaMed Platinum   Armored unit en route."
                    } else {
                        "Your driver is on the way."
                    }));
                }
                Err(reason) => c.out.push(Intent::Status(reason)),
            }
        }
        road::tick(&mut c, &mut self.trip, road_cancel);

        let busy = self.trip.is_some() || self.flight.is_some();
        let mut dismiss = false;
        match dealer {
            Some(false) if self.visit.is_none() => {
                if busy {
                    c.out
                        .push(Intent::Status("Finish your current ride first."));
                } else {
                    match truck::begin(&mut c) {
                        Ok(v) => {
                            self.visit = Some(v);
                            c.out.push(Intent::Status("Your dealer is on the way."));
                        }
                        Err(reason) => c.out.push(Intent::Status(reason)),
                    }
                }
            }
            Some(true) => dismiss = true,
            _ => {}
        }
        let open = truck::tick(&mut c, &mut self.visit, dismiss, busy);
        let now = s.frame.ms;
        let closed = self.shop.tick(
            open,
            Till {
                sight: s,
                loadout: h.loadout,
                wallet: h.wallet,
                cfg: h.cfg,
                prices: h.prices,
                key: h.key,
                near: !busy && self.visit.as_ref().is_some_and(|v| v.shopping(now)),
                checkout: !busy && self.visit.as_ref().is_some_and(|v| v.can_checkout(now)),
                out: c.out,
            },
        );
        if closed && let Some(v) = &mut self.visit {
            v.close_shop();
        }
    }
}
