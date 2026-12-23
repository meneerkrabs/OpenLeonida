//! Where each piece stands and what was bought, per home (shoplayout.rs). The current story
//! save owns it, shared by its protagonists. Moving a fixture changes its placement; buying
//! also records ownership, so resetting a room returns purchases to storage. The host writes
//! [`Layout::lines`] into its save and hands them back to [`Layout::restore`].
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.

use std::collections::{BTreeMap, BTreeSet};

pub const MAX_HOMES: usize = 32;
pub const MAX_PLACEMENTS: usize = 512;
pub const MAX_PURCHASES: usize = 256;

/// Absolute metres and degrees.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Placement {
    pub at: [f32; 3],
    pub heading: f32,
    pub stored: bool,
}

impl Placement {
    // Room walls and clearance are checked by the editor, where the room is known.
    pub fn valid(self) -> bool {
        let [x, y, z] = self.at;
        x.abs() <= 32_768.0
            && y.abs() <= 32_768.0
            && z.abs() <= 4096.0
            && self.heading.abs() <= 36_000.0
    }
}

#[derive(Default)]
struct Home {
    placements: BTreeMap<u32, Placement>,
    owned: BTreeSet<u32>,
}

#[derive(Default)]
pub struct Layout {
    homes: BTreeMap<u32, Home>,
    revision: u64,
}

impl Layout {
    /// Changes whenever a placement or a purchase does.
    pub fn revision(&self) -> u64 {
        self.revision
    }

    pub fn get(&self, home: u32, id: u32) -> Option<Placement> {
        self.homes.get(&home)?.placements.get(&id).copied()
    }

    pub fn owned(&self, home: u32, id: u32) -> bool {
        self.homes.get(&home).is_some_and(|h| h.owned.contains(&id))
    }

    pub fn owned_ids(&self, home: u32) -> impl Iterator<Item = u32> + '_ {
        self.homes
            .get(&home)
            .into_iter()
            .flat_map(|h| h.owned.iter().copied())
    }

    fn accepts(&self, home: u32) -> bool {
        home != 0 && (self.homes.len() < MAX_HOMES || self.homes.contains_key(&home))
    }

    /// `None` drops the record: the piece is back at its default. False when refused.
    pub fn set(&mut self, home: u32, id: u32, value: Option<Placement>) -> bool {
        if !self.accepts(home) || value.is_some_and(|p| !p.valid()) {
            return false;
        }
        if self.get(home, id) == value {
            return true;
        }
        if let Some(p) = value {
            let items = &mut self.homes.entry(home).or_default().placements;
            if items.len() >= MAX_PLACEMENTS && !items.contains_key(&id) {
                return false;
            }
            items.insert(id, p);
        } else if let Some(room) = self.homes.get_mut(&home) {
            room.placements.remove(&id);
            if room.placements.is_empty() && room.owned.is_empty() {
                self.homes.remove(&home);
            }
        }
        self.revision += 1;
        true
    }

    /// Every placement of the home goes; purchases stay, in storage.
    pub fn reset(&mut self, home: u32) {
        if let Some(room) = self.homes.get_mut(&home) {
            if room.owned.is_empty() {
                self.homes.remove(&home);
            } else {
                room.placements.clear();
            }
        }
        self.revision += 1;
    }

    pub fn can_grant(&self, home: u32, id: u32) -> bool {
        self.accepts(home)
            && self
                .homes
                .get(&home)
                .is_none_or(|room| room.owned.len() < MAX_PURCHASES && !room.owned.contains(&id))
    }

    /// Records ownership. A paid piece goes through the editor's confirm, which charges first.
    pub fn grant(&mut self, home: u32, id: u32) -> bool {
        let done = self.can_grant(home, id) && self.homes.entry(home).or_default().owned.insert(id);
        self.revision += u64::from(done);
        done
    }

    /// Checked before a debit: buy-and-place promises ownership and a saved position.
    pub fn has_placement_slot(&self, home: u32, id: u32) -> bool {
        self.homes.get(&home).is_none_or(|room| {
            room.placements.len() < MAX_PLACEMENTS || room.placements.contains_key(&id)
        })
    }

    /// The save's `furniture` and `layout` lines. Allocates: not for a tick.
    pub fn lines(&self) -> Vec<String> {
        let mut lines = Vec::new();
        for (home, room) in &self.homes {
            for id in &room.owned {
                lines.push(format!("furniture {home:08x} {id:08x}"));
            }
            for (id, p) in &room.placements {
                let [x, y, z] = p.at;
                lines.push(format!(
                    "layout {home:08x} {id:08x} {x} {y} {z} {} {}",
                    p.heading,
                    u8::from(p.stored)
                ));
            }
        }
        lines
    }

    /// Replaces everything with a save's lines; other tags and malformed lines are skipped.
    pub fn restore(&mut self, lines: &[String]) {
        let revision = self.revision;
        self.homes.clear();
        let key = |s: &str| u32::from_str_radix(s, 16);
        // Purchases first, so a bad position can never cost the player an item. An absent
        // placement means the piece is stored.
        for line in lines {
            let mut w = line.split_whitespace();
            if w.next() == Some("furniture")
                && let (Some(h), Some(i), None) = (w.next(), w.next(), w.next())
                && let (Ok(home), Ok(id)) = (key(h), key(i))
            {
                self.grant(home, id);
            }
        }
        for line in lines {
            let w: Vec<&str> = line.split_whitespace().collect();
            let ["layout", h, i, x, y, z, angle, stored] = w.as_slice() else {
                continue;
            };
            let stored = match *stored {
                "0" => false,
                "1" => true,
                _ => continue,
            };
            if let (Ok(home), Ok(id), Ok(x), Ok(y), Ok(z), Ok(heading)) = (
                key(h),
                key(i),
                x.parse(),
                y.parse(),
                z.parse(),
                angle.parse(),
            ) {
                let pose = Placement {
                    at: [x, y, z],
                    heading,
                    stored,
                };
                self.set(home, id, Some(pose));
            }
        }
        self.revision = revision + 1;
    }
}
