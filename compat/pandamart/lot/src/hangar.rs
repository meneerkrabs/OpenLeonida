// Adapted from PandaMart v7 shophangar.rs.
use crate::*;
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Prices, Wallet};

pub const AIRFIELD: u32 = 0xfac1_0001;
pub const AIRFIELD_PRICE: &str = "northern_airfield";
pub const PAD: [f32; 3] = [-4220.5, 5564.0, 108.15];
/// Off the pad, north of the wings of the parked planes.
pub const PICKUP: [f32; 3] = [PAD[0] - 26.0, PAD[1] - 15.0, PAD[2]];
pub const HEADING: f32 = 270.0;
/// The 72 m airliner exceeds the apron.
pub const AIRLINER: u32 = 0x69e4_eb10;

/// v7 shopphone HELIS and PLANES.
pub(crate) const AIRCRAFT: [&str; 16] = [
    "buzzard",
    "cargobob",
    "maverick",
    "polmav",
    "seasparrow",
    "supervolito",
    "swift",
    "valkyrie",
    "volatus",
    "dodo",
    "duster",
    "jet",
    "lazer",
    "mammatus",
    "nimbus",
    "shamal",
];

/// Catalogue name and model key of an aircraft spec the hangar takes.
pub fn aircraft(spec: u32) -> Option<(&'static str, u64)> {
    static CATALOG: std::sync::LazyLock<Catalog<'static>> =
        std::sync::LazyLock::new(Catalog::bundled);
    let row = CATALOG.vehicles().iter().find(|v| v.id == spec)?;
    (spec != AIRLINER && AIRCRAFT.contains(&row.name)).then(|| (row.name, model_key(row.name)))
}

/// The airfield's phone row (v7 `airfield_live`). A price of 0 reads as free.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum AirfieldRow {
    Buy {
        price: u32,
    },
    /// The page links each of [`Hangar::aircraft`]; the host sorts them by shown name.
    Owned {
        aircraft: usize,
    },
}

/// An aircraft's phone row (v7 `aircraft_live`).
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum AircraftRow {
    /// The airliner.
    Unavailable,
    /// The airfield is not owned: the row links to it.
    HangarRequired,
    Buy {
        price: u32,
    },
    /// Owned, with the "request aircraft" button at no charge.
    Stored,
}

/// One airfield deed and one example of each purchased aircraft per story save. Only
/// catalogue specs persist; inventory, garages and the lot are independent of it.
#[derive(Clone, Debug, PartialEq)]
pub struct Hangar {
    owned: bool,
    aircraft: Vec<u32>,
}

impl Default for Hangar {
    fn default() -> Self {
        Self {
            owned: false,
            aircraft: Vec::with_capacity(AIRCRAFT.len()),
        }
    }
}

impl Hangar {
    pub fn owned(&self) -> bool {
        self.owned
    }
    pub fn contains(&self, spec: u32) -> bool {
        self.aircraft.contains(&spec)
    }
    pub fn aircraft(&self) -> &[u32] {
        &self.aircraft
    }

    pub fn airfield_row(&self, cfg: &Config<'_>, prices: Prices) -> AirfieldRow {
        if self.owned {
            AirfieldRow::Owned {
                aircraft: self.aircraft.len(),
            }
        } else {
            AirfieldRow::Buy {
                price: prices.quote(cfg, AIRFIELD_PRICE).unwrap_or_default(),
            }
        }
    }

    /// `None` when `spec` is not an aircraft: it has no hangar row.
    pub fn aircraft_row(&self, spec: u32, cfg: &Config<'_>, prices: Prices) -> Option<AircraftRow> {
        if spec == AIRLINER {
            return Some(AircraftRow::Unavailable);
        }
        let (name, _) = aircraft(spec)?;
        Some(if !self.owned {
            AircraftRow::HangarRequired
        } else if self.contains(spec) {
            AircraftRow::Stored
        } else {
            AircraftRow::Buy {
                price: prices.quote(cfg, name).ok()?,
            }
        })
    }

    pub fn check(&self, key: u32) -> Result<(), Error> {
        if key == AIRFIELD {
            return if self.owned {
                Err(Error::Owned)
            } else {
                Ok(())
            };
        }
        if aircraft(key).is_none() {
            Err(Error::Unsupported)
        } else if !self.owned {
            Err(Error::NotOwned)
        } else if self.contains(key) {
            Err(Error::Owned)
        } else {
            Ok(())
        }
    }

    fn add(&mut self, key: u32) -> Result<(), Error> {
        self.check(key)?;
        if key == AIRFIELD {
            self.owned = true;
        } else {
            self.aircraft.push(key);
        }
        Ok(())
    }

    /// Buys the deed or one aircraft against the test wallet. `deliverable` is the host's word
    /// that it can make the pickup: without it nothing is charged.
    pub fn buy(
        &mut self,
        key: u32,
        cfg: &Config<'_>,
        wallet: &mut Wallet,
        prices: Prices,
        deliverable: bool,
    ) -> Result<(), Error> {
        self.check(key)?;
        if !deliverable {
            return Err(Error::Unavailable);
        }
        let name = match aircraft(key) {
            Some((name, _)) => name,
            None => AIRFIELD_PRICE,
        };
        if prices == Prices::Normal {
            wallet.charge(cfg, name).map_err(Error::Payment)?;
        }
        self.add(key)
    }

    /// One counted record keeps the deed and its aircraft together in every cash snapshot.
    pub fn state_line(&self) -> String {
        if !self.owned {
            return String::new();
        }
        let mut line = format!("a {AIRFIELD:08x} {}", self.aircraft.len());
        for spec in &self.aircraft {
            line.push_str(&format!(" {spec:08x}"));
        }
        line.push('\n');
        line
    }

    /// A missing record means an unowned airfield; an invalid one blocks an overwrite.
    pub fn restore(state: &str) -> Result<Self, Error> {
        let mut rows = state.lines().filter(|l| l.split(' ').next() == Some("a"));
        let mut out = Self::default();
        let Some(row) = rows.next() else {
            return Ok(out);
        };
        let mut words = row.split_ascii_whitespace().skip(1);
        let id = |word: Option<&str>| {
            word.filter(|w| w.len() == 8 && w.bytes().all(|b| b.is_ascii_hexdigit()))
                .and_then(|w| u32::from_str_radix(w, 16).ok())
                .ok_or(Error::Damaged)
        };
        if rows.next().is_some() || id(words.next())? != AIRFIELD {
            return Err(Error::Damaged);
        }
        let count: usize = words
            .next()
            .and_then(|w| w.parse().ok())
            .ok_or(Error::Damaged)?;
        out.owned = true;
        for word in words {
            out.add(id(Some(word))?).map_err(|_| Error::Damaged)?;
        }
        if out.aircraft.len() != count {
            return Err(Error::Damaged);
        }
        Ok(out)
    }
}
