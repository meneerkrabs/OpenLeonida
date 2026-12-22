// Derived from shop.rs and shopregistration.rs, PandaMart v7 (Leering, MIT).
use crate::Quote;

pub type Guid = [u32; 4];
pub type Entity = [u64; 2];
pub const PARKED: u32 = 0x60;
pub const PERSONAL: u32 = 0x860;
pub const SLOTS: [u32; 3] = [0x2255_fa35, 0x1142_580e, joaat(b"slotid_vehicle_2")];

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Owner {
    pub profile: u64,
    pub generation: u64,
    pub actor: Entity,
    pub inventory: u32,
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Frame {
    pub owner: Owner,
    pub ms: u64,
}

/// Player garages only. Blocked bits include existing title occupants and remote reservations.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Site {
    pub property: u32,
    pub holder: Guid,
    pub garage: Guid,
    pub capacity: u8,
    pub blocked: u8,
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Bay {
    pub site: Site,
    pub slot: u32,
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Location {
    Parked(Bay),
    Personal,
}

/// Normalized inventory read, not a C layout. `personal` is an independent observation.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Record {
    pub guid: Guid,
    pub spec: u32,
    pub serial: u32,
    pub count: u32,
    pub descriptor: u64,
    pub location: Location,
    pub flags: u32,
    pub personal: bool,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Purchase {
    pub(crate) owner: Owner,
    pub(crate) revision: u64,
    pub(crate) quote: Quote,
    pub(crate) bay: Bay,
}
/// Bind the new GUID from Add and the fresh descriptor from Equip before the move readback.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Grant {
    pub(crate) plan: Purchase,
    pub(crate) expected: Record,
}
impl Purchase {
    pub fn added(self, guid: Guid, descriptor: u64) -> Grant {
        Grant {
            plan: self,
            expected: self.parked(guid, descriptor),
        }
    }
    pub fn bay(self) -> Bay {
        self.bay
    }
    pub fn quote(self) -> Quote {
        self.quote
    }
    pub fn parked(self, guid: Guid, descriptor: u64) -> Record {
        Record {
            guid,
            spec: self.quote.spec,
            count: 1,
            serial: guid[3] ^ 0x5bd1_e995,
            descriptor,
            location: Location::Parked(self.bay),
            flags: PARKED,
            personal: false,
        }
    }
}
pub(crate) const fn joaat(name: &[u8]) -> u32 {
    let mut h = 0u32;
    let mut i = 0;
    while i < name.len() {
        h = h.wrapping_add(name[i].to_ascii_lowercase() as u32);
        h = h.wrapping_add(h << 10);
        h ^= h >> 6;
        i += 1;
    }
    h = h.wrapping_add(h << 3);
    h ^= h >> 11;
    h.wrapping_add(h << 15)
}

#[derive(Clone, Copy)]
pub struct Container {
    pub property: u32,
    pub holder: Guid,
    pub holder_slot: u32,
    pub garage: Guid,
    pub garage_slot: u32,
    pub kind: u32,
}
impl Container {
    /// External occupants only: the PMV1 purchases are counted independently.
    pub fn player(self, used: &[u32]) -> Option<Site> {
        if self.holder_slot != joaat(b"slotid_garage_container")
            || self.garage_slot != joaat(b"slotid_garage")
        {
            return None;
        }
        let capacity = match self.kind {
            0xb614_395b => 1,
            0x87d5_5cde => 2,
            0xfb90_4456 => 3,
            _ => return None,
        };
        let mut blocked: u8 = 0;
        let slots = &SLOTS[..capacity as usize];
        if used.len() >= slots.len() {
            blocked = (1 << capacity) - 1;
        } else {
            for (i, key) in slots.iter().enumerate() {
                if used.contains(key) {
                    blocked |= 1 << i;
                }
            }
            // Duplicate or out-of-range slot IDs still consume physical capacity.
            for i in (0..capacity).rev() {
                if (blocked.count_ones() as usize) < used.len() {
                    blocked |= 1 << i;
                }
            }
        }
        Some(Site {
            property: self.property,
            holder: self.holder,
            garage: self.garage,
            capacity,
            blocked,
        })
    }
}

/// One confirmed remote parking claim per (property, slot), not one per container.
pub fn reserve(sites: &mut [Site], property: u32, slot: u32) {
    let Some(i) = SLOTS.iter().position(|&s| s == slot) else {
        return;
    };
    if sites
        .iter()
        .any(|s| s.property == property && s.blocked & (1 << i) != 0)
    {
        return;
    }
    if let Some(s) = sites
        .iter_mut()
        .find(|s| s.property == property && i < usize::from(s.capacity))
    {
        s.blocked |= 1 << i;
    }
}
