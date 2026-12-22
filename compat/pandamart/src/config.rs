// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See LICENSE-PandaMart-MIT.txt.
use crate::{Catalog, DEALER_COUNT, K, MONEY, TABLE, VEHICLE_CAPACITY, catalog::ORDERS};
use core::fmt;

mod browse;
pub use browse::*;

const OVERRIDES: usize = VEHICLE_CAPACITY + DEALER_COUNT;
pub const SLOTS: usize = TABLE.len() + OVERRIDES;
// Append the poster after all configurable slots. The parser never sees it.
pub(crate) const SHOP_SLOTS: usize = SLOTS + 1;

// Keep the INI writer's descriptions, units and thousands of ELF pointer
// relocations out of the menu. Derive the parser table at compile time from
// the same v7 data on host and target, with no truncation of longer keys.
#[derive(Clone, Copy)]
struct Rule {
    id: K,
    key: [u8; 35],
    len: u8,
    dollars: bool,
    decimals: u8,
    default: f64,
    min: f64,
    max: f64,
}

impl Rule {
    const fn new(t: &crate::Tunable) -> Self {
        let mut key = [0; 35];
        key.split_at_mut(t.key.len())
            .0
            .copy_from_slice(t.key.as_bytes());
        Self {
            id: t.id,
            key,
            len: t.key.len() as u8,
            dollars: matches!(t.unit.as_bytes(), b"dollars"),
            decimals: t.decimals,
            default: t.default,
            min: t.min,
            max: t.max,
        }
    }
}

static RULES: &[Rule] = &{
    let mut rules = [Rule::new(&TABLE[0]); TABLE.len()];
    let mut i = 1;
    while i < rules.len() {
        rules[i] = Rule::new(&TABLE[i]);
        i += 1;
    }
    rules
};

pub(crate) fn setting(key: &str) -> Option<K> {
    RULES
        .iter()
        .find(|t| t.key[..t.len as usize].eq_ignore_ascii_case(key.as_bytes()))
        .map(|t| t.id)
}

/// One caller-owned price sheet. Vehicle/dealer overrides distinguish free from unset.
pub struct Config<'a> {
    catalog: &'a Catalog<'a>,
    values: [f64; TABLE.len()],
    overrides: [Option<u32>; OVERRIDES],
}

#[derive(Default, Debug)]
pub struct Report {
    /// Number of distinct valid keys, including explicit resets.
    pub set: usize,
    pub faults: usize,
}

#[derive(Copy, Clone)]
enum Key {
    Setting(K),
    Vehicle(usize),
    Dealer(usize, u32),
}

impl Key {
    // One collision-free index space for duplicate detection and ownership.
    fn slot(self) -> usize {
        match self {
            Self::Setting(k) => k as usize,
            Self::Vehicle(i) => TABLE.len() + i,
            Self::Dealer(i, _) => TABLE.len() + VEHICLE_CAPACITY + i,
        }
    }
}

impl<'a> Config<'a> {
    /// Initialize defaults in caller storage rather than on the tick stack.
    pub fn init_in<'b>(
        out: &'b mut core::mem::MaybeUninit<Self>,
        catalog: &'a Catalog<'a>,
    ) -> &'b mut Self {
        let prices = out.write(Self {
            catalog,
            values: [0.; TABLE.len()],
            overrides: const { [None; OVERRIDES] },
        });
        prices.reset();
        prices
    }

    pub fn new(catalog: &'a Catalog<'a>) -> Self {
        Self {
            catalog,
            values: core::array::from_fn(|i| RULES[i].default),
            overrides: [None; OVERRIDES],
        }
    }

    pub fn get(&self, key: K) -> f64 {
        self.values[key as usize]
    }

    /// A per-spec override only. `None` leaves the choice of fallback to the caller.
    pub fn vehicle_price(&self, id: u32) -> Option<u32> {
        let i = self.catalog.vehicles().iter().position(|v| v.id == id)?;
        self.overrides[i]
    }

    pub fn dealer_override(&self, id: u32) -> Option<u32> {
        let i = ORDERS.iter().position(|d| d.0 == id)?;
        self.overrides[VEHICLE_CAPACITY + i]
    }

    /// Whole-dollar quote. Without an override, use the yacht settings or a
    /// known title price, falling back to `unsold_vehicle` when unavailable.
    pub fn price(&self, name: &str) -> Option<u32> {
        self.quote(name).map(|(_, price)| price)
    }

    pub(crate) fn quote(&self, name: &str) -> Option<(usize, u32)> {
        if name.eq_ignore_ascii_case(crate::catalog::GARAGE_POSTER) {
            return Some((SLOTS, 0));
        }
        let key = self.resolve(name)?;
        Some((key.slot(), self.price_for(key)?))
    }

    fn price_for(&self, key: Key) -> Option<u32> {
        Some(match key {
            Key::Setting(k) if RULES[k as usize].dollars => self.get(k) as u32,
            Key::Setting(_) => return None,
            Key::Vehicle(i) => self.overrides[i].unwrap_or_else(|| {
                let model = self.catalog.vehicles()[i].name;
                let fallback = if model.eq_ignore_ascii_case("yakuruna") {
                    K::YACHT_YAKURUNA
                } else if model.eq_ignore_ascii_case("dibnah") {
                    K::YACHT_DIBNAH
                } else if model.eq_ignore_ascii_case("submersible") {
                    // v7 shopyacht.rs records this title price, not an INI override.
                    return 5_250_000;
                } else {
                    K::UNSOLD_VEHICLE
                };
                self.get(fallback) as u32
            }),
            Key::Dealer(i, default) => self.overrides[VEHICLE_CAPACITY + i].unwrap_or(default),
        })
    }

    fn resolve(&self, key: &str) -> Option<Key> {
        if key
            .get(..7)
            .is_some_and(|s| s.eq_ignore_ascii_case("dealer_"))
        {
            let hex = &key[7..];
            if hex.len() != 8 || !hex.bytes().all(|b| b.is_ascii_hexdigit()) {
                return None;
            }
            let id = u32::from_str_radix(hex, 16).ok()?;
            let i = ORDERS.iter().position(|d| d.0 == id)?;
            return Some(Key::Dealer(i, ORDERS[i].1));
        }
        if let Some(k) = setting(key) {
            return Some(Key::Setting(k));
        }
        self.catalog
            .vehicles()
            .iter()
            .position(|v| v.name.eq_ignore_ascii_case(key))
            .map(Key::Vehicle)
    }

    fn setting_value(
        &self,
        k: K,
        value: &str,
        body: &str,
        mut fault: impl FnMut(fmt::Arguments<'_>),
    ) -> Option<f64> {
        let t = &RULES[k as usize];
        let Some(mut v) = number(value) else {
            fault(format_args!(
                "'{}' is not a number; using {}",
                Quoted(body),
                self.get(k)
            ));
            return None;
        };
        if t.decimals == 0 && !whole(v) {
            fault(format_args!(
                "'{}' is not a whole number; using {}",
                Quoted(body),
                self.get(k)
            ));
            return None;
        }
        if t.decimals == 1 {
            // The seven fractional v7 settings use tenths. Round before clamping.
            let scaled = v * 10.0;
            let integral = scaled as i64 as f64;
            v = (integral + if scaled - integral >= 0.5 { 1.0 } else { 0.0 }) / 10.0;
        }
        if v < t.min {
            fault(format_args!(
                "'{}' is below {min}, the lowest allowed; using {min}",
                Quoted(body),
                min = t.min
            ));
            v = t.min;
        } else if v > t.max {
            fault(format_args!(
                "'{}' is above {max}, the highest allowed; using {max}",
                Quoted(body),
                max = t.max
            ));
            v = t.max;
        }
        Some(v)
    }

    /// Replace all settings, starting from the v7 defaults. Diagnostics are
    /// streamed to the caller and never collected in the library.
    pub fn parse(&mut self, text: &str, emit: &mut dyn FnMut(fmt::Arguments<'_>)) -> Report {
        self.parse_with_scratch(text, emit, &mut [0; SLOTS])
    }

    fn reset(&mut self) {
        for (t, value) in RULES.iter().zip(&mut self.values) {
            *value = t.default;
        }
        self.overrides.fill(None);
    }

    /// As `parse`, with caller-provided duplicate-line storage.
    pub fn parse_with_scratch(
        &mut self,
        text: &str,
        emit: &mut dyn FnMut(fmt::Arguments<'_>),
        seen: &mut [usize; SLOTS],
    ) -> Report {
        self.reset();
        let mut report = Report::default();
        seen.fill(0);
        let text = text.strip_prefix('\u{feff}').unwrap_or(text);
        for (i, raw) in text.lines().enumerate() {
            let n = i + 1;
            let mut fault = |message: fmt::Arguments<'_>| {
                report.faults += 1;
                emit(format_args!("line {n}: {message}"));
            };
            let body = raw.split('#').next().unwrap_or("").trim();
            if body.is_empty() || body.starts_with(';') {
                continue;
            }
            if body.starts_with('[') {
                if !body.ends_with(']') {
                    fault(format_args!(
                        "'{}' is not a section like [homes]; skipped",
                        Quoted(body)
                    ));
                }
                continue;
            }
            let Some((name, value)) = body.split_once('=') else {
                fault(format_args!(
                    "'{}' is not a 'key = number' line; skipped",
                    Quoted(body)
                ));
                continue;
            };
            let name = name.trim();
            let Some(key) = self.resolve(name) else {
                fault(format_args!(
                    "'{}' is not a key PandaMart knows; skipped",
                    Quoted(name)
                ));
                continue;
            };
            let value = value.trim();
            let slot = key.slot();
            if let Key::Setting(k) = key {
                let Some(v) = self.setting_value(k, value, body, &mut fault) else {
                    continue;
                };
                self.values[slot] = v;
            } else {
                self.overrides[slot - TABLE.len()] = if value.eq_ignore_ascii_case("default") {
                    None
                } else if let Some(v) = number(value).filter(|v| whole(*v)) {
                    let price = v.clamp(0.0, MONEY as f64) as u32;
                    if v != f64::from(price) {
                        fault(format_args!(
                            "'{name}' outside the price range, using {price}"
                        ));
                    }
                    Some(price)
                } else {
                    fault(format_args!(
                        "expected whole dollars or default for '{name}', skipped"
                    ));
                    continue;
                };
            }
            let previous = core::mem::replace(&mut seen[slot], n);
            if previous == 0 {
                report.set += 1;
            } else {
                fault(format_args!(
                    "'{name}' was set on line {previous} too; using line {n}"
                ));
            }
        }
        report
    }
}

// Past the signed integer range all finite f64s already have integral values.
fn whole(v: f64) -> bool {
    v.abs() >= i64::MAX as f64 || v as i64 as f64 == v
}

fn number(text: &str) -> Option<f64> {
    // Bounded scratch for removing v7's optional digit separators.
    let mut buffer = [0u8; 512];
    let mut len = 0;
    for b in text.trim_start_matches('$').bytes() {
        match b {
            b',' | b'_' => continue,
            b'+' | b'-' if len == 0 => (),
            b'0'..=b'9' | b'.' => (),
            _ => return None,
        }
        *buffer.get_mut(len)? = b;
        len += 1;
    }
    core::str::from_utf8(&buffer[..len])
        .ok()?
        .parse::<f64>()
        .ok()
        .filter(|v| v.is_finite())
}

struct Quoted<'a>(&'a str);

impl fmt::Display for Quoted<'_> {
    fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
        use fmt::Write;
        let cut = self.0.chars().nth(60).is_some();
        for ch in self.0.chars().take(if cut { 57 } else { 60 }) {
            out.write_char(if ch.is_control() { '?' } else { ch })?;
        }
        if cut {
            out.write_str("...")?;
        }
        Ok(())
    }
}
