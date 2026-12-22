//! Exact per-handle registration and factory repair intents, never a world scan or title call.
use crate::*;

pub const FURIA_PRESET: u32 = joaat(b"furia_base_spec_preset0");
#[derive(Clone, Copy, Debug)]
pub struct Parts {
    pub count: usize,
    pub digest: u64,
    pub preset: Option<u32>,
    pub speed: f32,
    pub empty: bool,
}
#[derive(Clone, Copy, Debug)]
pub struct Sample {
    pub live: Live,
    pub stolen: bool,
    pub tracker: u32,
    pub parts: Option<Parts>,
}
#[derive(Clone, Copy, Default, Debug, Eq, PartialEq)]
pub struct Actions {
    pub set_owned: bool,
    pub clear_stolen: bool,
    pub remove_tracker: Option<u32>,
    pub preset: Option<u32>,
    pub settle: bool,
}

// Basic, integrated, advanced, tier four, military and aircraft. Never remove the slot itself.
const TRACKERS: [u32; 6] = [
    joaat(b"basic_tracker"),
    joaat(b"integrated_tracker"),
    joaat(b"advanced_tracker"),
    0x2147_f71c,
    joaat(b"military_tracker"),
    joaat(b"aircraft_tracker"),
];

#[derive(Default)]
pub(crate) struct Watch {
    handle: Entity,
    stolen: bool,
    tracker: Tracker,
    wheels: Wheels,
}
#[derive(Default)]
struct Tracker {
    pending: u32,
    delay: u64,
    last: u64,
}
impl Tracker {
    fn check(&mut self, ms: u64, item: u32) -> Option<u32> {
        if item == 0 {
            *self = Self::default();
            return None;
        }
        if !TRACKERS.contains(&item) || (item == self.pending && ms - self.last < self.delay) {
            return None;
        }
        self.delay = if item == self.pending {
            (self.delay * 2).min(60_000)
        } else {
            3000
        };
        self.pending = item;
        self.last = ms;
        Some(item)
    }
}

impl Garage {
    /// A legacy equip intent changes only the flags, once per copy per load. No grant or move.
    pub fn legacy(&mut self, f: Frame, fresh: Record) -> Result<Option<u32>, Error> {
        self.idle(f)?;
        let flags = match (fresh.personal, fresh.flags) {
            (false, 0 | 0x20) => PARKED,
            (true, 0x800 | 0x820) => PERSONAL,
            _ => return Err(Error::Identity),
        };
        let i = self.car(Record { flags, ..fresh })?;
        Ok((!core::mem::replace(&mut self.cars[i].attempted, true)).then_some(flags))
    }

    /// Intent for a same-tick provider. Never infer identity from a model, plate or handle alone.
    pub fn register(&mut self, f: Frame, fresh: Record, s: Sample) -> Result<Actions, Error> {
        self.idle(f)?;
        let i = self.car(fresh)?;
        let car = &mut self.cars[i];
        if !car.matches(f.owner, s.live) {
            return Err(Error::Identity);
        }
        let w = &mut car.watch;
        let new = w.handle != s.live.handle;
        if new {
            *w = Watch {
                handle: s.live.handle,
                ..Watch::default()
            };
        }
        let clear_stolen = s.stolen && !w.stolen;
        w.stolen = s.stolen;
        let mut actions = Actions {
            set_owned: new || clear_stolen,
            clear_stolen,
            remove_tracker: w.tracker.check(f.ms, s.tracker),
            ..Actions::default()
        };
        if fresh.personal
            && let Some(parts) = s.parts
        {
            w.wheels.inspect(f.ms, fresh.spec, parts, &mut actions);
        }
        Ok(actions)
    }
}

// v7 shopdelivery: sorted u32 component IDs, not bytes or part count alone.
impl Parts {
    pub fn fingerprint(items: &mut [u32]) -> Option<(usize, u64)> {
        if items.len() > 256 || items.is_empty() {
            return None;
        }
        items.sort_unstable();
        Some((
            items.len(),
            items.iter().fold(0xcbf2_9ce4_8422_2325, |h, &id| {
                (h ^ u64::from(id)).wrapping_mul(0x100_0000_01b3)
            }),
        ))
    }
}

#[derive(Default)]
enum Wheels {
    #[default]
    Inspect,
    Confirm(u64),
    Readback(u64),
    Done,
}
impl Wheels {
    fn inspect(&mut self, ms: u64, spec: u32, parts: Parts, out: &mut Actions) {
        let build = (parts.count, parts.digest);
        let broken = match (spec, build) {
            (0xe7f2_4dfc, (126, 0x4e0f_ba66_b573_74f7) | (125, 0xb0d8_ea0c_9173_194c)) => {
                Some(0xfd43_4ea4)
            }
            (0x7a06_8821, (138, 0x6abc_6f07_fcad_1f7d) | (137, 0xc843_871f_e05a_1a34)) => {
                Some(FURIA_PRESET)
            }
            _ => None,
        };
        match *self {
            Self::Inspect if broken.is_some() => *self = Self::Confirm(ms),
            Self::Confirm(start) if ms - start >= 1500 => {
                out.preset = broken.filter(|&p| parts.preset == Some(p));
                *self = if out.preset == Some(FURIA_PRESET) {
                    Self::Readback(start)
                } else {
                    Self::Done
                };
            }
            Self::Readback(start) => {
                if ms - start > 12_000
                    || !matches!(
                        build,
                        (148, 0x59e8_141e_9488_7de2) | (147, 0x8187_c0fc_131c_63f7)
                    )
                {
                    *self = Self::Done;
                } else if parts.empty && (0.0..=0.1).contains(&parts.speed) {
                    out.settle = true;
                    *self = Self::Done;
                }
            }
            _ => {}
        }
    }
}
