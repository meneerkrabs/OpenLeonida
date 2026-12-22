// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See LICENSE-PandaMart-MIT.txt.
use crate::{SECTIONS, TABLE};
use core::fmt;

pub const VEHICLE_CAPACITY: usize = 147;

// v7 shoppacks.rs: free decor, not a configurable fixture.
pub(crate) const GARAGE_POSTER: &str = "garage_poster";

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Vehicle<'a> {
    pub id: u32,
    pub name: &'a str,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CatalogFault {
    InvalidRow,
    Duplicate,
    Full,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct CatalogError {
    pub line: usize,
    pub kind: CatalogFault,
}

/// Names borrow the TSV. The dealer and tunable tables are read-only v7 data.
pub struct Catalog<'a> {
    rows: [Vehicle<'a>; VEHICLE_CAPACITY],
    len: usize,
}

impl Catalog<'static> {
    /// Populate caller storage directly; no second TSV-sized return value.
    pub fn init_bundled(out: &mut core::mem::MaybeUninit<Self>) -> Result<&mut Self, CatalogError> {
        let catalog = out.write(const { Self::empty() });
        catalog.fill(include_str!("vehicles.tsv"))?;
        Ok(catalog)
    }

    pub fn bundled() -> Self {
        Self::parse(include_str!("vehicles.tsv")).expect("invalid bundled vehicles.tsv")
    }
}

impl<'a> Catalog<'a> {
    pub fn vehicles(&self) -> &[Vehicle<'a>] {
        &self.rows[..self.len]
    }

    /// Parse hex-spec<TAB>model rows. Reject ambiguous names, IDs and overflow
    /// rather than silently accepting a partial price list.
    pub fn parse(tsv: &'a str) -> Result<Self, CatalogError> {
        let mut catalog = Self::empty();
        catalog.fill(tsv)?;
        Ok(catalog)
    }

    const fn empty() -> Self {
        Self {
            rows: [Vehicle { id: 0, name: "" }; VEHICLE_CAPACITY],
            len: 0,
        }
    }

    fn fill(&mut self, tsv: &'a str) -> Result<(), CatalogError> {
        let catalog = self;
        for (i, row) in tsv.lines().enumerate() {
            let error = |kind| CatalogError { line: i + 1, kind };
            let invalid = error(CatalogFault::InvalidRow);
            let (raw, name) = row.split_once('\t').ok_or(invalid)?;
            let hex = raw.strip_prefix("0x").unwrap_or(raw);
            let id = u32::from_str_radix(hex, 16).map_err(|_| invalid)?;
            let name = name.trim_matches(' ');
            if hex.starts_with('+')
                || name.is_empty()
                || !name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'_')
                || name
                    .get(..7)
                    .is_some_and(|s| s.eq_ignore_ascii_case("dealer_"))
                || name.eq_ignore_ascii_case(GARAGE_POSTER)
                || crate::config::setting(name).is_some()
            {
                return Err(invalid);
            }
            if catalog
                .vehicles()
                .iter()
                .any(|v| v.id == id || v.name.eq_ignore_ascii_case(name))
            {
                return Err(error(CatalogFault::Duplicate));
            }
            *catalog
                .rows
                .get_mut(catalog.len)
                .ok_or(error(CatalogFault::Full))? = Vehicle { id, name };
            catalog.len += 1;
        }
        catalog.rows[..catalog.len].sort_unstable_by_key(|v| v.name);
        Ok(())
    }

    /// Regenerate the v7 INI from the tables, streaming into the caller's sink.
    pub fn write_defaults(&self, out: &mut dyn fmt::Write) -> fmt::Result {
        out.write_str(HELPTEXT)?;
        for (section, about) in SECTIONS {
            writeln!(out, "\n\n[{section}]")?;
            for line in about.lines() {
                writeln!(out, "# {line}")?;
            }
            for t in TABLE.iter().filter(|t| t.section == *section) {
                let prec = t.decimals as usize;
                writeln!(
                    out,
                    "\n# {} Unit: {}. Default {:.prec$}. From {:.prec$} to {:.prec$}.",
                    t.doc, t.unit, t.default, t.min, t.max
                )?;
                writeln!(out, "{} = {:.prec$}", t.key, t.default)?;
            }
            if *section == "vehicles" {
                writeln!(out)?;
                for model in self.vehicles() {
                    writeln!(out, "{} = default", model.name)?;
                }
            }
        }
        writeln!(
            out,
            "\n\n[dealer]\n# Each line sets the total price for one order. Use 0 for free or default to reset."
        )?;
        for p in dealer() {
            writeln!(
                out,
                "dealer_{:08x} = default  # {} | {} | {} x {} | ${}",
                p.id, p.customer, p.category, p.count, p.name, p.price
            )?;
        }
        Ok(())
    }
}

mod shopdealerluxury;
mod shopdealerstock;
use shopdealerluxury::LUXURY;
use shopdealerstock::STOCK;

pub const DEALER_COUNT: usize = STOCK.len() + LUXURY.len();

// Keep only order identifiers and prices in the freestanding lookup.
// Preserve dealer() order so override slots and saved inventory agree.
pub(crate) static ORDERS: [(u32, u32); DEALER_COUNT] = {
    let mut orders = [(0, 0); DEALER_COUNT];
    let mut i = 0;
    while i < STOCK.len() {
        orders[i] = (STOCK[i].0, STOCK[i].4);
        i += 1;
    }
    while i < DEALER_COUNT {
        let row = LUXURY[i - STOCK.len()];
        orders[i] = (row.0, row.4);
        i += 1;
    }
    orders
};

#[derive(Clone, Copy, Debug)]
pub struct Product {
    pub id: u32,
    pub category: &'static str,
    pub name: &'static str,
    pub count: u32,
    pub price: u32,
    pub customer: &'static str,
}

/// The v7 stock table is priced per order, not per unit.
pub fn dealer() -> impl Iterator<Item = Product> {
    STOCK
        .iter()
        .map(|&(id, category, name, count, price)| Product {
            id,
            category,
            name,
            count,
            price,
            customer: "Both",
        })
        .chain(
            LUXURY
                .iter()
                .map(|&(id, body, category, name, price)| Product {
                    id,
                    category,
                    name,
                    count: 1,
                    price,
                    customer: if body == 1 { "Jason" } else { "Lucia" },
                }),
        )
}

const HELPTEXT: &str = "# PandaMart's numbers.
#
# To change a number, edit it after the = sign. Save the file, then start the game again.
# Money is in whole dollars. Write 850000, not $850,000 (both are read). 0 makes a price free.
# A number outside its range is set to the nearest end of the range.
# If a line cannot be read, PandaMart uses its own number for that key. The game's log names the line.
# To go back to PandaMart's own numbers, delete this file.
# The numbers apply to the next start. Things you own stay yours.
";
