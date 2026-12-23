//! Crew hired and deck packs bought per yacht (modsave tag `y`), the ask/pay flow of
//! shopyacht.rs and the rows' live state. The wallet only charges; ownership is per hull.
use crate::*;
use pandamart_core::{Config, TABLE};
use pandamart_wallet::Wallet;

#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct Bits {
    pub crew: [u8; 2],
    pub decks: [u8; 2],
}

/// A purchase asked for and not yet paid, and one paid on a later tick (its receipt number).
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub enum Buying {
    #[default]
    Idle,
    Asked(u32),
    Paying {
        number: u64,
        key: u32,
        price: u32,
    },
}

/// A refusal or a page listing in place of a purchase.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Note {
    Crew { y: usize },
    Deck { y: usize },
    NotOwned(usize),
    Hired { y: usize, role: usize },
    InPlace { y: usize, pack: usize },
    Busy,
}

/// An accepted ask: what will be charged on the next tick.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Due {
    pub key: u32,
    pub y: usize,
    pub item: Item,
    pub price: u32,
}

/// A settled purchase.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Receipt {
    pub key: u32,
    pub y: usize,
    pub item: Item,
    pub price: u32,
    /// A pack that shared the bought one's spot and is now gone.
    pub gone: Option<usize>,
    pub number: u64,
}

/// The live state of one catalogue row.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum State {
    /// A Crew page (`hired of 3`) or a Deck page (`in place of N`).
    Page {
        done: usize,
        total: usize,
    },
    Hired(usize),
    InPlace(usize),
    Offer(u32),
    Paying,
}

/// The setting key of a purchasable row (`yacht_deckhand`, `yacht_sun_deck`, ...).
pub fn setting_key(item: Item) -> Option<&'static str> {
    setting(item).map(|k| TABLE[k as usize].key)
}

/// The v7 quote of a row: the setting's whole-dollar value.
pub fn price_of(cfg: &Config<'_>, item: Item) -> Option<u32> {
    cfg.price(setting_key(item)?)
}

pub struct Hired {
    owner: Owner,
    pub bits: Bits,
    owned: Vec<u32>,
    buying: Buying,
}

impl Hired {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            bits: Bits::default(),
            owned: Vec::new(),
            buying: Buying::Idle,
        }
    }

    pub fn owner(&self) -> Owner {
        self.owner
    }
    pub fn crew(&self, y: usize, r: usize) -> bool {
        self.bits.crew.get(y).is_some_and(|b| b & (1 << r) != 0)
    }
    pub fn deck(&self, y: usize, p: usize) -> bool {
        self.bits.decks.get(y).is_some_and(|b| b & (1 << p) != 0)
    }
    /// The phone's last count: the catalogue keys the player owns now.
    pub fn owned(&self, y: usize) -> bool {
        YACHTS
            .get(y)
            .is_some_and(|yacht| self.owned.contains(&yacht.key))
    }
    pub fn observe(&mut self, owned: &[u32]) {
        self.owned.clear();
        self.owned
            .extend(owned.iter().copied().filter(|k| yacht_of(*k).is_some()));
    }
    pub fn buying(&self) -> Buying {
        self.buying
    }

    /// Lines for the mod's state file: `y <yacht key> <role bits> <pack bits>`.
    pub fn save_lines(&self) -> Vec<String> {
        YACHTS
            .iter()
            .enumerate()
            .filter(|(i, _)| self.bits.crew[*i] != 0 || self.bits.decks[*i] != 0)
            .map(|(i, y)| {
                format!(
                    "y {:08x} {:x} {:x}",
                    y.key, self.bits.crew[i], self.bits.decks[i]
                )
            })
            .collect()
    }

    /// The crew and packs from a save's state lines; nothing without a line. An unfinished
    /// purchase belongs to the previous save and is dropped.
    pub fn restore(&mut self, lines: &[String]) {
        self.owned.clear();
        self.bits = Bits::default();
        self.buying = Buying::Idle;
        for l in lines {
            let mut it = l.split_whitespace();
            if it.next() != Some("y") {
                continue;
            }
            let (Some(k), Some(b)) = (
                it.next().and_then(|k| u32::from_str_radix(k, 16).ok()),
                it.next().and_then(|b| u8::from_str_radix(b, 16).ok()),
            ) else {
                continue;
            };
            let d = it
                .next()
                .and_then(|d| u8::from_str_radix(d, 16).ok())
                .unwrap_or(0);
            if let Some(i) = YACHTS.iter().position(|y| y.key == k) {
                self.bits.crew[i] = b & 0b111;
                self.bits.decks[i] = d & 0b111;
            }
        }
    }

    /// The shop's menu asked for row `key`: checked here, charged on the next tick.
    pub fn ask(&mut self, key: u32, cfg: &Config<'_>) -> Result<Due, Note> {
        let Some((y, item)) = parts(key) else {
            return Err(Note::NotOwned(0));
        };
        let note = match item {
            Item::CrewPage => Some(Note::Crew { y }),
            Item::DeckPage => Some(Note::Deck { y }),
            _ if !self.owned(y) => Some(Note::NotOwned(y)),
            Item::Role(r) if self.crew(y, r) => Some(Note::Hired { y, role: r }),
            Item::Pack(p) if self.deck(y, p) => Some(Note::InPlace { y, pack: p }),
            _ => None,
        };
        if let Some(note) = note {
            return Err(note);
        }
        if self.buying != Buying::Idle {
            return Err(Note::Busy);
        }
        let price = price_of(cfg, item).ok_or(Note::NotOwned(y))?;
        self.buying = Buying::Asked(key);
        Ok(Due {
            key,
            y,
            item,
            price,
        })
    }

    /// Starts an asked purchase: the wallet charges once and the receipt is settled on a later tick.
    pub fn pay(&mut self, f: Frame, cfg: &Config<'_>, wallet: &mut Wallet) -> Result<(), Error> {
        self.check(f)?;
        let Buying::Asked(key) = self.buying else {
            return Err(Error::Stale);
        };
        let (_, item) = parts(key).ok_or(Error::Unknown)?;
        let name = setting_key(item).ok_or(Error::Unknown)?;
        let price = price_of(cfg, item).ok_or(Error::Unknown)?;
        match wallet.charge(cfg, name) {
            Ok(tx) => {
                self.buying = Buying::Paying {
                    number: tx.number,
                    key,
                    price,
                };
                Ok(())
            }
            Err(e) => {
                self.buying = Buying::Idle;
                Err(Error::Payment(e))
            }
        }
    }

    /// Settles a paid purchase on a later tick of the same owner.
    pub fn settle(&mut self, f: Frame) -> Result<Option<Receipt>, Error> {
        self.check(f)?;
        let Buying::Paying { number, key, price } = self.buying else {
            return Ok(None);
        };
        let (y, item) = parts(key).ok_or(Error::Unknown)?;
        let mut gone = None;
        match item {
            Item::Role(r) => self.bits.crew[y] |= 1 << r,
            Item::Pack(p) => {
                if let Some(other) = shared(y, p).filter(|&q| self.bits.decks[y] & (1 << q) != 0) {
                    self.bits.decks[y] &= !(1 << other);
                    gone = Some(other);
                }
                self.bits.decks[y] |= 1 << p;
            }
            _ => {}
        }
        self.buying = Buying::Idle;
        Ok(Some(Receipt {
            key,
            y,
            item,
            price,
            gone,
            number,
        }))
    }

    fn check(&self, f: Frame) -> Result<(), Error> {
        if f.owner != self.owner {
            Err(Error::Stale)
        } else {
            Ok(())
        }
    }

    fn state(&self, y: usize, k: u32, item: Item, paying: Option<u32>, cfg: &Config<'_>) -> State {
        if paying == Some(k) {
            return State::Paying;
        }
        match item {
            Item::Role(r) if self.crew(y, r) => return State::Hired(r),
            Item::Pack(p) if self.deck(y, p) => return State::InPlace(p),
            _ => {}
        }
        State::Offer(price_of(cfg, item).unwrap_or(0))
    }

    /// The rows' live state and the keys to hide (yachts not owned). A crew or deck row being
    /// paid for shows so and takes no second press.
    pub fn live(&self, cfg: &Config<'_>) -> (Vec<(u32, State)>, Vec<u32>) {
        let mut live = Vec::new();
        let mut hidden = Vec::new();
        let paying = match self.buying {
            Buying::Asked(k) => Some(k),
            Buying::Paying { key, .. } => Some(key),
            Buying::Idle => None,
        };
        for (y, _) in YACHTS.iter().enumerate() {
            let packs: Vec<usize> = (0..PACKS.len()).filter(|&p| has_pack(y, p)).collect();
            if !self.owned(y) {
                hidden.push(key(y, CREW_PAGE));
                hidden.push(key(y, DECK_PAGE));
                hidden.extend((0..ROLES.len()).map(|r| key(y, r as u32)));
                hidden.extend(packs.iter().map(|p| key(y, PACK_BASE + *p as u32)));
                continue;
            }
            let have = (0..ROLES.len()).filter(|&r| self.crew(y, r)).count();
            live.push((
                key(y, CREW_PAGE),
                State::Page {
                    done: have,
                    total: ROLES.len(),
                },
            ));
            for r in 0..ROLES.len() {
                let k = key(y, r as u32);
                live.push((k, self.state(y, k, Item::Role(r), paying, cfg)));
            }
            let got = packs.iter().filter(|&&p| self.deck(y, p)).count();
            live.push((
                key(y, DECK_PAGE),
                State::Page {
                    done: got,
                    total: packs.len(),
                },
            ));
            for &p in &packs {
                let k = key(y, PACK_BASE + p as u32);
                live.push((k, self.state(y, k, Item::Pack(p), paying, cfg)));
            }
        }
        (live, hidden)
    }
}
