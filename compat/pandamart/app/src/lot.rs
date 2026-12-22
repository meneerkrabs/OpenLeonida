// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Focus, Outcome, Shop, navigation::moved, pad::*};
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Screen {
    Home,
    MyVehicles,
    Other,
}
/// Observe the pre-close stack. This is a signal, not proof of delivery.
#[derive(Default)]
pub struct VehicleClose(Option<(u64, u64)>);
impl VehicleClose {
    pub fn observe(&mut self, ms: u64, stack: &[(u64, Screen)], closing: Option<usize>) -> bool {
        let prev = self.0.take();
        let Some(i) = closing else {
            return false;
        };
        let Some(&(kind, screen)) = stack.get(i) else {
            return false;
        };
        if screen == Screen::Home && i + 2 == stack.len() && stack[i + 1].1 == Screen::MyVehicles {
            self.0 = Some((ms, stack[i + 1].0));
        }
        screen == Screen::MyVehicles
            && i + 1 == stack.len()
            && prev.is_some_and(|(t, k)| k == kind && ms.checked_sub(t).is_some_and(|dt| dt <= 100))
    }
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Parked<'a> {
    pub bay: u8,
    pub model: u64,
    pub name: &'a str,
    pub plate: &'a str,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Bay {
    pub bay: u8,
    pub model: u64,
    plate: [u8; 32],
}
impl Parked<'_> {
    pub fn id(self) -> Bay {
        let mut plate = [0; 32];
        let n = self.plate.len().min(32);
        plate[..n].copy_from_slice(&self.plate.as_bytes()[..n]);
        Bay {
            bay: self.bay,
            model: self.model,
            plate,
        }
    }
}

#[derive(Default, Clone, Copy, Debug, PartialEq, Eq)]
pub enum Order {
    #[default]
    Bay,
    Model,
    Plate,
}
#[derive(Default)]
pub(crate) struct Browser {
    text: [u8; 32],
    len: usize,
    letter: usize,
    order: Order,
}
struct Matches {
    indices: [usize; 100],
    n: usize,
    letters: u64,
}
const ALPHABET: &[u8] = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
fn plain(s: &str) -> impl Iterator<Item = u8> + '_ {
    s.bytes()
        .filter(u8::is_ascii_alphanumeric)
        .map(|b| b.to_ascii_uppercase())
}
impl Browser {
    pub fn query(&self) -> &str {
        std::str::from_utf8(&self.text[..self.len]).expect("ASCII search")
    }
    // Every offset is eligible, including overlapping plate matches.
    fn found(&self, cars: &[Parked<'_>]) -> Matches {
        let mut found = Matches {
            indices: [0; 100],
            n: 0,
            letters: 0,
        };
        for (i, c) in cars.iter().enumerate() {
            let n = c.bay + 1;
            let digits = [b'0' + n / 100, b'0' + (n / 10) % 10, b'0' + n % 10];
            let start = if n < 10 {
                2
            } else if n < 100 {
                1
            } else {
                0
            };
            let number = std::str::from_utf8(&digits[start..]).unwrap();
            let mut matched = false;
            for field in [number, c.name, c.plate] {
                let mut buf = [0; 32];
                let mut len = 0;
                for b in plain(field) {
                    buf[len] = b;
                    len += 1;
                }
                if len < self.len {
                    continue;
                }
                for at in 0..=len - self.len {
                    if buf[at..at + self.len] != self.text[..self.len] {
                        continue;
                    }
                    matched = true;
                    if at + self.len < len {
                        let b = buf[at + self.len];
                        found.letters |= 1 << ALPHABET.iter().position(|&x| x == b).unwrap();
                    }
                }
            }
            if matched {
                found.indices[found.n] = i;
                found.n += 1;
            }
        }
        found.indices[..found.n].sort_unstable_by(|&a, &b| {
            let (a, b) = (cars[a], cars[b]);
            let cmp = |x: &str, y: &str| {
                x.bytes()
                    .map(|b| b.to_ascii_uppercase())
                    .cmp(y.bytes().map(|b| b.to_ascii_uppercase()))
            };
            match self.order {
                Order::Bay => core::cmp::Ordering::Equal,
                Order::Model => cmp(a.name, b.name),
                Order::Plate => a
                    .plate
                    .is_empty()
                    .cmp(&b.plate.is_empty())
                    .then_with(|| cmp(a.plate, b.plate)),
            }
            .then(a.bay.cmp(&b.bay))
        });
        found
    }
    pub fn focus(&mut self, cars: &[Parked<'_>], at: &mut usize) -> Option<Focus> {
        if cars.is_empty() {
            *at = 0;
            self.len = 0;
            return None;
        }
        let m = self.found(cars);
        *at = (*at).min(m.n + 1);
        Some(match *at {
            0 => {
                let n = m.letters.count_ones() as usize;
                let ch = ALPHABET
                    .iter()
                    .enumerate()
                    .filter(|(i, _)| m.letters & (1 << i) != 0)
                    .nth(self.letter % n.max(1))
                    .map(|(_, b)| *b as char);
                Focus::Search(ch, m.n)
            }
            1 => Focus::Order(self.order),
            i => Focus::Bay(cars[m.indices[i - 2]].id()),
        })
    }
    pub fn act(&mut self, cars: &[Parked<'_>], at: &mut usize, act: u16) -> Option<Outcome> {
        let focus = self.focus(cars, at);
        if act & BACK != 0 {
            if *at == 0 && self.len > 0 {
                self.len -= 1;
                self.letter = 0;
            } else {
                return None;
            }
        } else if !cars.is_empty() {
            let m = self.found(cars);
            if act & (UP | DOWN | PREV | NEXT) != 0 {
                *at = moved(*at, m.n + 2, act);
            } else {
                match focus {
                    Some(Focus::Search(Some(ch), _)) => {
                        let n = m.letters.count_ones() as usize;
                        if act & LEFT != 0 {
                            self.letter = (self.letter + n - 1) % n;
                        } else if act & RIGHT != 0 {
                            self.letter = (self.letter + 1) % n;
                        } else if act & OK != 0 {
                            self.text[self.len] = ch as u8;
                            self.len += 1;
                            self.letter = 0;
                        }
                    }
                    Some(Focus::Order(_)) if act & (OK | LEFT | RIGHT) != 0 => {
                        let step = if act & LEFT != 0 { 2 } else { 1 };
                        self.order = [Order::Bay, Order::Model, Order::Plate]
                            [(self.order as usize + step) % 3];
                    }
                    Some(Focus::Bay(id)) if act & OK != 0 => return Some(Outcome::ToggleBay(id)),
                    Some(Focus::Bay(_)) => *at = moved(*at, m.n + 2, act),
                    _ => {}
                }
            }
        }
        Some(Outcome::None)
    }
}
impl Shop<'_> {
    pub(crate) fn cars(&self) -> Option<&[Parked<'_>]> {
        // The view may outlive its opening snapshot. Recheck the actual link.
        if !self
            .detail(crate::detail::LOT, false)?
            .buttons()
            .iter()
            .any(|b| b.target == crate::Target::Lot)
        {
            return None;
        }
        let n = if self.owns(pandamart_core::K::PARKING_LOT_EXPANSION) {
            100
        } else {
            50
        };
        let cars = self.live.cars;
        if cars.len() > n {
            return None;
        }
        let mut seen = [false; 100];
        for c in cars {
            let bay = c.bay as usize;
            if bay >= n || seen[bay] || c.plate.len() > 32 || c.name.len() > 32 {
                return None;
            }
            seen[bay] = true;
        }
        Some(cars)
    }
}
