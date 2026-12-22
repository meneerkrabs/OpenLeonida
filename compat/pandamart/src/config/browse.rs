//! Dense index into the existing price sheet. Do not link the INI writer's
//! descriptions, dealer metadata or per-tunable string pointers into the menu.
use super::{Config, Key, ORDERS, RULES, TABLE};
use crate::{K, SECTIONS};

#[derive(Clone, Copy)]
struct Section {
    name: &'static str,
    start: usize,
    len: usize,
}

struct Index {
    sections: [Section; SECTIONS.len()],
    len: usize,
    keys: [K; TABLE.len()],
}

// str::eq isn't const. Walk the two tables in INI order at compile time.
const fn same(a: &str, b: &str) -> bool {
    if a.len() != b.len() {
        return false;
    }
    let mut i = 0;
    while i < a.len() {
        if a.as_bytes()[i] != b.as_bytes()[i] {
            return false;
        }
        i += 1;
    }
    true
}

static INDEX: Index = {
    let mut index = Index {
        sections: [Section {
            name: "",
            start: 0,
            len: 0,
        }; SECTIONS.len()],
        len: 0,
        keys: [TABLE[0].id; TABLE.len()],
    };
    let (mut section, mut i, mut used) = (0, 0, 0);
    while section < SECTIONS.len() {
        let name = SECTIONS[section].0;
        let start = used;
        while i < TABLE.len() && same(TABLE[i].section, name) {
            if RULES[i].dollars {
                index.keys[used] = TABLE[i].id;
                used += 1;
            }
            i += 1;
        }
        if used > start {
            index.sections[index.len] = Section {
                name,
                start,
                len: used - start,
            };
            index.len += 1;
        }
        section += 1;
    }
    assert!(i == TABLE.len() && same(index.sections[0].name, "vehicles"));
    index
};

/// Quoted INI key, zero terminated. Dealer IDs use the same canonical spelling
/// as write_defaults, without pulling a formatting engine into the tick.
pub struct Listing {
    pub section: &'static str,
    pub rows: usize,
    pub name: [u8; 36],
    pub price: u32,
}

/// All whole-dollar sections, then the dealer orders. Models follow the
/// fallback price in [vehicles], as in the v7 defaults.
pub const CATEGORIES: usize = INDEX.len + 1;

impl Config<'_> {
    pub fn listing(&self, category: usize, row: usize) -> Option<Listing> {
        let mut name = [0; 36];
        let (section, rows, key) = if category == INDEX.len {
            let &(id, default) = ORDERS.get(row)?;
            name[..7].copy_from_slice(b"dealer_");
            for i in 0..8 {
                name[14 - i] = b"0123456789abcdef"[((id >> (4 * i)) & 15) as usize];
            }
            ("dealer", ORDERS.len(), Key::Dealer(row, default))
        } else {
            let s = INDEX.sections[..INDEX.len].get(category)?;
            let models = if category == 0 {
                self.catalog.vehicles()
            } else {
                &[]
            };
            let (bytes, key) = if row < s.len {
                let k = INDEX.keys[s.start + row];
                let rule = &RULES[k as usize];
                (&rule.key[..rule.len as usize], Key::Setting(k))
            } else {
                let i = row - s.len;
                (models.get(i)?.name.as_bytes(), Key::Vehicle(i))
            };
            name[..35].get_mut(..bytes.len())?.copy_from_slice(bytes);
            (s.name, s.len + models.len(), key)
        };
        Some(Listing {
            section,
            rows,
            name,
            price: self.price_for(key)?,
        })
    }
}
