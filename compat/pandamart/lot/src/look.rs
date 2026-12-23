// Adapted from PandaMart v7 shoplotcopy.rs.
use std::fmt::Write;

/// v7 keeps a list; the host core bounds it so that a parked car has a fixed size.
pub const MAX_ITEMS: usize = 128;
/// Item rounds before a reconstruction gives up.
pub const MAX_ROUNDS: u32 = 8;
/// Low beams, full beams, side lights, cabin, brake, left and right indicators, taxi sign.
pub const LIGHT_GROUPS: [u32; 8] = [
    0xc6a2_c4f2,
    0xe3a0_bac9,
    0x3edd_8f5c,
    0xbd3f_844b,
    0x6d5b_c0dc,
    0xe91d_4563,
    0xf9c8_d7fc,
    0x5d24_f2b3,
];

/// A bounded mod item list. Order belongs to the title and is not compared.
#[derive(Clone, Copy, Debug)]
pub struct Items {
    list: [u32; MAX_ITEMS],
    len: usize,
}

impl Default for Items {
    fn default() -> Self {
        Self {
            list: [0; MAX_ITEMS],
            len: 0,
        }
    }
}
impl std::ops::Deref for Items {
    type Target = [u32];
    fn deref(&self) -> &[u32] {
        &self.list[..self.len]
    }
}
impl PartialEq for Items {
    fn eq(&self, other: &Self) -> bool {
        **self == **other
    }
}
impl Items {
    /// `None` when the car holds more than the bound: such a car is not parked.
    pub fn new(items: &[u32]) -> Option<Self> {
        let mut out = Self::default();
        out.list.get_mut(..items.len())?.copy_from_slice(items);
        out.len = items.len();
        Some(out)
    }
}

/// A car's look, as v7 records it. Everything here persists. Only items, plate, dirt, mud,
/// inside dirt, fuel, lights and the seed are ever put back; `body` and `tyres` (damage) are
/// recorded and reported but never restored.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Look {
    pub model: u64,
    pub items: Items,
    pub paints: [i32; 4],
    pub plate: [u8; 8],
    pub mirror: [u8; 8],
    pub mflag: u8,
    pub kit: u32,
    pub v350: u32,
    pub vf8: u16,
    pub c16_80: u32,
    pub dirt: f32,
    pub mud: f32,
    pub idirt: f32,
    pub tint: i32,
    pub ptype: i32,
    pub extras: u32,
    pub roof: i32,
    pub fuel: f32,
    pub lights: u32,
    pub body: f32,
    pub tyres: u32,
}

/// Level over capacity, 0 when unknown.
pub fn fuel_fraction(capacity: f32, level: f32) -> f32 {
    if capacity > 0.0 && capacity.is_finite() && level.is_finite() {
        (level / capacity).clamp(0.0, 1.0)
    } else {
        0.0
    }
}

/// Fields that differ between a record and a car, one bit each (see [`LookField`]).
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct Differences(u32);

#[derive(Clone, Copy, Debug)]
pub enum LookField {
    Model,
    Items,
    Paints,
    Plate,
    PlateCopy,
    PlateFlag,
    Kit,
    V350,
    Seed,
    Shader,
    Dirt,
    Mud,
    InteriorDirt,
    Tint,
    PlateType,
    Extras,
    Roof,
    Fuel,
    Lights,
}

impl Differences {
    pub fn is_empty(self) -> bool {
        self.0 == 0
    }
    pub fn has(self, field: LookField) -> bool {
        self.0 & 1 << field as u32 != 0
    }
}

impl Look {
    /// v7 `differences`: damage is not part of the comparison.
    pub fn differences(&self, car: &Look) -> Differences {
        let near = |a: f32, b: f32, by: f32| (a - b).abs() < by;
        let items = self.items.len() == car.items.len()
            && self.items.iter().all(|x| car.items.contains(x))
            && car.items.iter().all(|x| self.items.contains(x));
        let same = [
            self.model == car.model,
            items,
            self.paints == car.paints,
            self.plate == car.plate,
            self.mirror == car.mirror,
            self.mflag == car.mflag,
            self.kit == car.kit,
            self.v350 == car.v350,
            self.vf8 == car.vf8,
            self.c16_80 == car.c16_80,
            near(self.dirt, car.dirt, 0.005),
            near(self.mud, car.mud, 0.005),
            near(self.idirt, car.idirt, 0.005),
            self.tint == car.tint,
            self.ptype == car.ptype,
            self.extras == car.extras,
            self.roof == car.roof,
            near(self.fuel, car.fuel, 0.001),
            self.lights == car.lights,
        ];
        Differences(
            same.iter()
                .enumerate()
                .fold(0, |d, (i, &s)| d | u32::from(!s) << i),
        )
    }

    /// The plate as text for the phone list: printable ASCII up to the first NUL, trimmed.
    pub fn plate_text(&self) -> ([u8; 8], usize) {
        let mut out = [0; 8];
        let mut n = 0;
        for &b in self.plate.iter().take_while(|&&b| b != 0) {
            if b.is_ascii_graphic() || b == b' ' && n > 0 {
                out[n] = b;
                n += 1;
            }
        }
        while n > 0 && out[n - 1] == b' ' {
            n -= 1;
            out[n] = 0;
        }
        (out, n)
    }

    pub(crate) fn finite(&self) -> bool {
        [self.dirt, self.mud, self.idirt, self.fuel, self.body]
            .iter()
            .all(|v| v.is_finite())
    }

    /// v7 `to_line` without the title's stored state (a test proof that is not ported).
    pub(crate) fn write_line(&self, bay: usize, out: &mut String) {
        let hex8 =
            |out: &mut String, b: &[u8; 8]| b.iter().for_each(|c| write!(out, "{c:02x}").unwrap());
        write!(
            out,
            "lot-rt bay{bay} model {:016x} items {} ",
            self.model,
            self.items.len()
        )
        .unwrap();
        for (i, item) in self.items.iter().enumerate() {
            write!(out, "{}{item:08x}", if i == 0 { "" } else { "," }).unwrap();
        }
        out.push_str(" paints ");
        for (i, p) in self.paints.iter().enumerate() {
            write!(out, "{}{:08x}", if i == 0 { "" } else { "," }, *p as u32).unwrap();
        }
        out.push_str(" plate ");
        hex8(out, &self.plate);
        out.push_str(" mirror ");
        hex8(out, &self.mirror);
        writeln!(
            out,
            " mflag {:02x} kit {:08x} v350 {:08x} vf8 {:04x} c16_80 {:08x} dirt {:08x} mud {:08x} idirt {:08x} tint {} ptype {} extras {:08x} roof {} fuel {:08x} lights {:02x} body {:08x} tyres {:02x}",
            self.mflag,
            self.kit,
            self.v350,
            self.vf8,
            self.c16_80,
            self.dirt.to_bits(),
            self.mud.to_bits(),
            self.idirt.to_bits(),
            self.tint,
            self.ptype,
            self.extras,
            self.roof,
            self.fuel.to_bits(),
            self.lights,
            self.body.to_bits(),
            self.tyres
        )
        .unwrap();
    }

    /// Lenient field read. The caller accepts it only if it writes back byte for byte.
    pub(crate) fn read_line(line: &str) -> Option<(usize, Look)> {
        let mut w = line.split_ascii_whitespace();
        if w.next()? != "lot-rt" {
            return None;
        }
        let bay = w.next()?.strip_prefix("bay")?.parse().ok()?;
        fn value<'a>(w: &mut impl Iterator<Item = &'a str>, key: &str) -> Option<&'a str> {
            (w.next()? == key).then_some(())?;
            w.next()
        }
        let hex = |s: &str| u64::from_str_radix(s, 16).ok();
        let hex32 = |s: &str| u32::from_str_radix(s, 16).ok();
        let bytes = |s: &str| {
            let mut out = [0; 8];
            for (i, o) in out.iter_mut().enumerate() {
                *o = u8::from_str_radix(s.get(i * 2..i * 2 + 2)?, 16).ok()?;
            }
            Some(out)
        };
        let mut r = Look {
            model: hex(value(&mut w, "model")?)?,
            ..Look::default()
        };
        let n: usize = value(&mut w, "items")?.parse().ok()?;
        if n > MAX_ITEMS {
            return None;
        }
        if n > 0 {
            let mut list = w.next()?.split(',');
            for slot in &mut r.items.list[..n] {
                *slot = hex32(list.next()?)?;
            }
            r.items.len = n;
        }
        let mut paints = value(&mut w, "paints")?.split(',');
        for p in &mut r.paints {
            *p = hex32(paints.next()?)? as i32;
        }
        r.plate = bytes(value(&mut w, "plate")?)?;
        r.mirror = bytes(value(&mut w, "mirror")?)?;
        r.mflag = hex32(value(&mut w, "mflag")?)? as u8;
        r.kit = hex32(value(&mut w, "kit")?)?;
        r.v350 = hex32(value(&mut w, "v350")?)?;
        r.vf8 = hex32(value(&mut w, "vf8")?)? as u16;
        r.c16_80 = hex32(value(&mut w, "c16_80")?)?;
        r.dirt = f32::from_bits(hex32(value(&mut w, "dirt")?)?);
        r.mud = f32::from_bits(hex32(value(&mut w, "mud")?)?);
        r.idirt = f32::from_bits(hex32(value(&mut w, "idirt")?)?);
        r.tint = value(&mut w, "tint")?.parse().ok()?;
        r.ptype = value(&mut w, "ptype")?.parse().ok()?;
        r.extras = hex32(value(&mut w, "extras")?)?;
        r.roof = value(&mut w, "roof")?.parse().ok()?;
        r.fuel = f32::from_bits(hex32(value(&mut w, "fuel")?)?);
        r.lights = hex32(value(&mut w, "lights")?)?;
        r.body = f32::from_bits(hex32(value(&mut w, "body")?)?);
        r.tyres = hex32(value(&mut w, "tyres")?)?;
        w.next().is_none().then_some((bay, r))
    }
}

/// Progress of putting a record's items on a made car.
#[derive(Clone, Copy, Debug, Default)]
pub(crate) struct Rounds {
    round: u32,
    last: (usize, usize),
    stuck: u32,
}

impl Rounds {
    /// v7 `restore_round`: extra items off, then missing ones on, never every item off.
    /// Returns true while another round is wanted.
    pub(crate) fn step(
        &mut self,
        car: crate::Entity,
        want: &[u32],
        on: &[u32],
        out: &mut Vec<crate::Intent>,
    ) -> bool {
        let missing = want.iter().filter(|x| !on.contains(x)).count();
        let extra = on.iter().filter(|x| !want.contains(x)).count();
        if missing == 0 && extra == 0 {
            return false;
        }
        self.stuck = if (missing, extra) == self.last && self.round >= 2 {
            self.stuck + 1
        } else {
            0
        };
        self.last = (missing, extra);
        if self.stuck >= 2 || self.round >= MAX_ROUNDS {
            return false;
        }
        self.round += 1;
        if extra > 0 && self.round % 2 == 1 {
            if extra >= on.len() {
                return false;
            }
            out.extend(
                on.iter()
                    .filter(|x| !want.contains(x))
                    .map(|&x| crate::Intent::RemoveItem(car, x)),
            );
        } else {
            out.extend(
                want.iter()
                    .filter(|x| !on.contains(x))
                    .map(|&x| crate::Intent::AddItem(car, x)),
            );
        }
        true
    }
}
