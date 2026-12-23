//! Owner access to the few streamed doors at owned homes (shopdoors.rs): the penthouse's
//! sliders by the pool, Belville's two panels and Star Point's landing door. Match the
//! registry to a live object first; never call a door getter over a list of hashes. The
//! host lists the registry's live doors and reads their status; the core decides.
use crate::way::*;
use crate::*;

pub const BELVILLE_PANELS: usize = 2;

/// The pool side of the penthouse's living floor (run 236). Do not extend the entire
/// spherical room: that would include the lift, storage and other floors.
pub fn terrace([x, y, z]: Point) -> bool {
    (-23.0..=10.0).contains(&x) && (-919.0..=-902.0).contains(&y) && (182.8..=185.9).contains(&z)
}

/// The property whose streamed doors are near a place (shopdoors.rs `nearby`).
pub fn nearby([x, y, z]: Point) -> Option<u32> {
    if (-31.0..=18.0).contains(&x) && (-974.0..=-895.0).contains(&y) && (182.0..=190.0).contains(&z)
    {
        Some(PENTHOUSE)
    } else if (-1458.0..=-1415.0).contains(&x)
        && (2970.0..=3015.0).contains(&y)
        && (11.0..=20.0).contains(&z)
    {
        Some(BELVILLE)
    } else if (-7447.0..=-7432.0).contains(&x)
        && (661.0..=676.0).contains(&y)
        && (9.0..=13.5).contains(&z)
    {
        Some(STAR_POINT)
    } else {
        None
    }
}

// bk04 penthouse sliding_door_01..04 and the corresponding prop. The same model occurs at
// z 193.55 in the storage area. Never unlock that one.
const SLIDERS: [u64; 5] = [
    0x16b3_13cd_6f64_1afe,
    0xc1b1_7267_43ff_2a6c,
    0x57e1_6daf_ce88_1f59,
    0x7389_2fa1_afa3_e3e0,
    0xb605_d1ba_8418_86db,
];

/// Measured hinges, run trimbends-142845. Site, model, closed hinge and opening distance. A
/// repeated model elsewhere (in particular, the front door at Star Point) is not an owner
/// entrance here.
pub const PANELS: [(u32, u64, Point, f32); 3] = [
    (
        BELVILLE,
        0x70b7_4a41_ea47_b688,
        [-1436.45, 2997.01, 14.24],
        2.5,
    ),
    (
        BELVILLE,
        0x3ec0_4287_db34_4401,
        [-1435.24, 2988.12, 14.23],
        5.0,
    ),
    (
        STAR_POINT,
        0x97ad_e274_d15a_e599,
        [-7439.77, 668.77, 10.67],
        3.0,
    ),
];

/// Whether a live object is one of `key`'s owner entrances.
pub fn matches_panel(key: u32, model: u64, at: Point) -> bool {
    match key {
        PENTHOUSE => {
            SLIDERS.contains(&model)
                && (-26.0..=13.0).contains(&at[0])
                && (-926.0..=-901.0).contains(&at[1])
                && (182.5..=186.5).contains(&at[2])
        }
        BELVILLE | STAR_POINT => PANELS.iter().any(|&(k, m, p, _)| {
            key == k && model == m && (0..3).all(|i| (at[i] - p[i]).abs() <= 0.20)
        }),
        _ => false,
    }
}

/// An object pool slot that holds the live object of `handle` (shop.rs `valid_slot`).
pub fn valid_slot(handle: u32, flags: u32, mask: u32) -> bool {
    handle & 0x1_ffff != 0x1_ffff
        && flags & mask == mask
        && flags & 0x07fe_0000 == handle & 0xfffe_0000
}

/// A hard lock gets one ordinary native request only at an exact, measured panel. Never
/// drive through a refused lock.
pub fn unlockable(flags: u32, in_range: bool) -> bool {
    flags & 1 != 0 && (flags != 0x0100_0001 || in_range) && flags & 0x28_0000 != 0x08_0000
}

/// Physics stores half floats in the registry. Read the current and target independently: a
/// target of 1 does not prove the panel has moved yet.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct DoorStatus {
    pub flags: u32,
    pub current: u16,
    pub target: u16,
    pub mode: u8,
}

impl DoorStatus {
    /// Magnitude at most 1/32, including signed zero.
    pub fn closed(self) -> bool {
        self.current & 0x7fff <= 0x2800 && self.target & 0x7fff <= 0x2800
    }
    /// Our target: mode 2 and +1.0.
    pub fn our_target(self) -> bool {
        self.mode == 2 && self.target == 0x3c00
    }
    pub fn broken(self) -> bool {
        self.flags & 0x28_0000 == 0x08_0000
    }
    pub fn can_drive(self, in_range: bool) -> bool {
        in_range && self.flags & 1 == 0 && !self.broken() && self.closed()
    }
}

/// A live door of the registry as the host reads it: the registry's id, the object's handle,
/// the object's model and its place.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct LiveDoor {
    pub id: u64,
    pub handle: u32,
    pub model: u64,
    pub at: Point,
}

/// A door of the registry matched to a live owner entrance: its id, the object handle and, for
/// a measured panel, its place in [`PANELS`].
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Door {
    pub id: u64,
    pub handle: u32,
    pub panel: Option<usize>,
}

impl Door {
    pub fn in_range(self, pos: Point, held: bool) -> bool {
        let Some(i) = self.panel else {
            return false;
        };
        let (site, _, p, r) = PANELS[i];
        let height = if site == STAR_POINT { 1.8 } else { 3.0 };
        let reach = if held { r + 2.0 } else { r };
        (pos[2] - p[2]).abs() < height
            && (pos[0] - p[0]).powi(2) + (pos[1] - p[1]).powi(2) <= reach * reach
    }
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
struct Approach {
    door: Door,
    recheck: Option<u64>,
    accepted: bool,
}

/// How often the registry of the property near the player is listed again.
fn period(key: u32) -> u64 {
    if matches!(key, BELVILLE | STAR_POINT) {
        500
    } else {
        1000
    }
}

/// Owner access to one property's streamed doors (shopdoors.rs `Access`).
#[derive(Default)]
pub struct Access {
    key: Option<u32>,
    next: u64,
    changed: Vec<Door>,
    refused: Vec<Door>,
    seen: Vec<Door>,
    opening: Vec<Approach>,
}

impl Access {
    /// Forget decisions for the old character. Keep only outstanding restores until the next
    /// owner check in the same world.
    pub fn reset_player(&mut self) {
        self.next = 0;
        self.seen.clear();
        self.refused.clear();
        self.opening.retain(|o| o.accepted);
    }

    pub fn key(&self) -> Option<u32> {
        self.key
    }

    /// Only while near an owned property. Restore only a lock we changed on this exact
    /// object. A new save discards this state with the old world. `live` are the registry's
    /// live doors; the core matches each to an owner entrance itself (shopdoors.rs `listed`):
    /// a rising overhead panel (Belville's [`PANELS[1]`]) stays listed after it leaves the
    /// closed-position tolerance, but only the exact instance first verified while shut.
    /// `status` reads one again with the intents emitted so far applied, as a script tick's
    /// own native effect is. At most one request a tick.
    pub fn tick(
        &mut self,
        now: u64,
        near_owned: Option<u32>,
        pos: Point,
        live: &[LiveDoor],
        mut status: impl FnMut(&Door, &[Intent]) -> Option<DoorStatus>,
        out: &mut Vec<Intent>,
    ) {
        let leaving = self.key != near_owned;
        if !leaving && now < self.next {
            return;
        }
        if leaving && self.changed.is_empty() && self.opening.is_empty() {
            *self = Self {
                key: near_owned,
                ..Self::default()
            };
        }
        let Some(key) = self.key else {
            return;
        };
        let restore = Some(key) != near_owned;
        self.next = now + period(key);
        let drive = matches!(key, BELVILLE | STAR_POINT);
        // A rising overhead panel can leave the closed-position tolerance. Track only the exact
        // instance first verified while shut.
        let rising = self
            .opening
            .iter()
            .find(|o| o.door.panel == Some(1))
            .map(|o| o.door);
        let listed = |l: &LiveDoor| {
            let tracked = rising.is_some_and(|d| d.id == l.id && d.handle == l.handle);
            (matches_panel(key, l.model, l.at) || tracked).then(|| Door {
                id: l.id,
                handle: l.handle,
                panel: PANELS
                    .iter()
                    .position(|&(k, m, _, _)| k == key && m == l.model),
            })
        };
        let keeps = |d: &Door| live.iter().any(|l| listed(l) == Some(*d));
        self.changed.retain(keeps);
        self.refused.retain(keeps);
        self.seen.retain(keeps);
        self.opening.retain(|o| keeps(&o.door));
        for l in live {
            let Some(d) = listed(l) else {
                continue;
            };
            let door = &d;
            let first = !self.seen.contains(door);
            if first {
                self.seen.push(*door);
            }
            let Some(s) = status(door, out) else {
                continue;
            };
            let flags = s.flags;
            let in_range = !restore && door.in_range(pos, false);
            if let Some(i) = self.opening.iter().position(|o| o.door == *door) {
                let o = &mut self.opening[i];
                let away = restore || !door.in_range(pos, true);
                if o.recheck.is_some_and(|t| now >= t || away) {
                    o.recheck = None;
                    o.accepted |= s.our_target();
                }
                if !away {
                    continue;
                }
                // Restore only the closed target we changed. A subsequent script-controlled
                // movement takes priority.
                let accepted = self.opening.swap_remove(i).accepted;
                if accepted && s.our_target() && !s.broken() && flags & 1 == 0 && drive {
                    out.push(Intent::DoorRatio {
                        door: door.id,
                        open: 0.0,
                    });
                    return;
                }
            }
            if s.can_drive(in_range) && drive {
                // Only measured panels, after unlock was observed.
                out.push(Intent::DoorRatio {
                    door: door.id,
                    open: 1.0,
                });
                let after = status(door, out);
                self.opening.push(Approach {
                    door: *door,
                    recheck: Some(now + 3000),
                    accepted: after.is_some_and(DoorStatus::our_target),
                });
                return;
            }
            if restore {
                if !self.changed.contains(door) || flags & 1 != 0 || s.broken() {
                    continue;
                }
            } else if (door.panel.is_some() && !in_range)
                || !unlockable(flags, in_range)
                || self.refused.contains(door)
            {
                continue;
            }
            // Native 395269f19e3f424e accepts (u64 id, request, mask, value, 0): bit 0 only.
            out.push(Intent::DoorFlags {
                door: door.id,
                locked: restore,
            });
            let after = status(door, out).map(|s| s.flags);
            if restore {
                self.changed.retain(|d| *d != *door);
            } else if after.is_none_or(|f| f & 1 != 0) {
                self.refused.push(*door);
            } else if !self.changed.contains(door) {
                self.changed.push(*door);
            }
            // At most one request on a tick.
            self.next = now + 150;
            return;
        }
        if restore {
            *self = Self::default();
        }
    }
}
