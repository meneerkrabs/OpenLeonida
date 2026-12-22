// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Group, Row, Shop, TABS, Target, WaypointAdapter, detail::COMPANY};
/// Logical bits, not a platform controller ABI.
pub mod pad {
    pub const UP: u16 = 1;
    pub const DOWN: u16 = 2;
    pub const LEFT: u16 = 4;
    pub const RIGHT: u16 = 8;
    pub const PREV: u16 = 16;
    pub const NEXT: u16 = 32;
    pub const OK: u16 = 64;
    pub const BACK: u16 = 128;
}
use pad::*;
const MOVES: u16 = UP | DOWN | LEFT | RIGHT | PREV | NEXT;
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Owner {
    pub profile: u64,
    pub generation: u64,
    pub grid: u64,
    pub token: u32,
}
/// The provider has already verified the exact launch token and stable grid.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Event {
    Highlight,
    Launch,
    Focused,
    Call,
    LostFocus,
    Rebuilt,
    Pandakea,
}
#[derive(Clone, Copy, Debug)]
pub struct Frame {
    pub ms: u64,
    pub held: u16,
    pub event: Event,
    pub owner: Owner,
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Request {
    pub owner: Owner,
    pub page: u32,
    pub row: Row,
    pub free: bool,
}
pub trait Adapter: WaypointAdapter {
    /// An ask, never a receipt. Revalidate owner, price and prerequisites on consumption.
    fn request(&mut self, request: Request);
    fn release(&mut self, owner: Owner);
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Outcome {
    None,
    Requested,
    Waypoint(bool),
    Stale,
    FullList,
    Pandakea,
    ToggleBay(crate::Bay),
}
#[derive(Default, Clone, Copy, Debug, PartialEq, Eq)]
pub enum Page {
    #[default]
    Closed,
    Home,
    List(Group),
    Item(u32),
    Lot,
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Focus {
    Group(Group, usize),
    Price,
    FullList,
    Sort,
    Listing(u32),
    Button(Row),
    Search(Option<char>, usize),
    Order(crate::Order),
    Bay(crate::Bay),
}
#[derive(Default)]
pub struct App {
    lot: crate::lot::Browser,
    page: Page,
    tab: usize,
    at: usize,
    by_price: bool,
    free: bool,
    owner: Option<Owner>,
    clock: Option<u64>,
    held: u16,
    last_ok: Option<u64>,
    repeat: Option<(u16, u64, u64)>,
    stack: [(Page, usize); 6],
    depth: usize,
    shown: Option<Focus>,
    review: Option<u32>,
}
pub(crate) fn moved(at: usize, n: usize, act: u16) -> usize {
    if n == 0 {
        0
    } else if act & UP != 0 {
        (at + n - 1) % n
    } else if act & DOWN != 0 {
        (at + 1) % n
    } else if act & (LEFT | PREV) != 0 {
        at.saturating_sub(8)
    } else if act & (RIGHT | NEXT) != 0 {
        (at + 8).min(n - 1)
    } else {
        at
    }
}
impl App {
    pub fn page(&self) -> Page {
        self.page
    }
    pub fn tab(&self) -> usize {
        self.tab
    }
    pub fn query(&self) -> &str {
        self.lot.query()
    }
    pub fn cursor(&self) -> usize {
        self.at
    }
    pub fn by_price(&self) -> bool {
        self.by_price
    }
    pub fn free(&self) -> bool {
        self.free
    }
    pub fn selected(&self) -> Option<Focus> {
        self.shown
    }
    pub fn back_to(&self) -> Option<Page> {
        self.depth.checked_sub(1).map(|i| self.stack[i].0)
    }
    pub fn counter(&self, s: &Shop) -> Option<(usize, usize)> {
        match self.page {
            Page::List(g) if self.at > 0 => Some((self.at, s.list(g, false).len())),
            Page::Item(k) => {
                let g = s.item(k)?.group;
                let mut list = s.list(g, self.by_price);
                let n = list.len();
                Some((list.position(|i| i.key == k)? + 1, n))
            }
            _ => None,
        }
    }
    fn push(&mut self, page: Page, at: usize) {
        if self.depth == self.stack.len() {
            return;
        }
        self.stack[self.depth] = (self.page, self.at);
        self.depth += 1;
        self.page = page;
        self.at = at;
    }
    fn pop(&mut self) {
        self.review = None;
        if self.depth == 0 {
            self.page = Page::Closed;
        } else {
            self.depth -= 1;
            (self.page, self.at) = self.stack[self.depth];
        }
    }
    fn size(&self, s: &Shop) -> usize {
        match self.page {
            Page::Closed | Page::Lot => 0,
            Page::Home => s.groups(self.tab).count() + if self.tab == 0 { 2 } else { 0 },
            Page::List(g) => 1 + s.list(g, false).len(),
            Page::Item(k) => s.detail(k, self.free).map_or(0, |d| d.buttons().len()),
        }
    }
    fn focus(&mut self, s: &Shop) -> Option<Focus> {
        if self.page == Page::Lot {
            if let Some(cars) = s.cars() {
                return self.lot.focus(cars, &mut self.at);
            }
            self.pop();
        }
        while match self.page {
            Page::Item(k) => s.detail(k, self.free).is_none(),
            Page::List(g) => s.list(g, false).len() == 0,
            _ => false,
        } {
            self.pop();
        }
        self.at = self.at.min(self.size(s).saturating_sub(1));
        Some(match self.page {
            Page::Closed | Page::Lot => return None,
            Page::Home => {
                if let Some(g) = s.groups(self.tab).nth(self.at) {
                    Focus::Group(g, s.list(g, false).len())
                } else if self.tab != 0 {
                    return None;
                } else if self.at == s.groups(0).count() {
                    Focus::Price
                } else {
                    Focus::FullList
                }
            }
            Page::List(_) if self.at == 0 => Focus::Sort,
            Page::List(g) => Focus::Listing(s.list(g, self.by_price).nth(self.at - 1)?.key),
            Page::Item(k) => {
                let mut b = *s.detail(k, self.free)?.buttons().get(self.at)?;
                if k == COMPANY && self.review.is_some() && self.review == b.price {
                    b.label = "Confirm purchase";
                }
                Focus::Button(b)
            }
        })
    }
    fn edges(&mut self, held: u16, now: u64) -> u16 {
        let mut act = held & !core::mem::replace(&mut self.held, held);
        if act & OK != 0 {
            if self.last_ok.is_some_and(|t| now - t < 250) {
                act &= !OK;
            } else {
                self.last_ok = Some(now);
            }
        }
        if held & (OK | BACK) != 0 || !matches!(self.page, Page::List(_)) {
            self.repeat = None;
        } else if act & MOVES != 0 {
            self.repeat = match act & MOVES {
                d @ (UP | DOWN) => Some((d, now, now.saturating_add(480))),
                _ => None,
            };
        } else if let Some((d, since, at)) = self.repeat {
            if held & d == 0 {
                self.repeat = None;
            } else if now >= at {
                self.repeat = Some((
                    d,
                    since,
                    now.saturating_add(if now - since >= 1500 { 85 } else { 155 }),
                ));
                return d;
            }
        }
        act
    }
    fn close(&mut self) {
        self.owner = None;
        self.page = Page::Closed;
        self.depth = 0;
        self.review = None;
        self.repeat = None;
        self.shown = None;
    }
    /// One stable, verified observation per monotonically increasing millisecond.
    pub fn tick(&mut self, s: &Shop, f: Frame, a: &mut impl Adapter) -> Outcome {
        if self.clock.is_some_and(|t| f.ms <= t) {
            return Outcome::Stale;
        }
        self.clock = Some(f.ms);
        let Some(owner) = self.owner else {
            if f.owner.profile != s.profile || f.owner.token == 0 {
                return Outcome::Stale;
            }
            if f.event == Event::Pandakea {
                return Outcome::Pandakea;
            }
            if f.event == Event::Launch {
                self.owner = Some(f.owner);
                self.page = Page::Home;
                self.held = u16::MAX;
                self.shown = self.focus(s);
            }
            return Outcome::None;
        };
        if f.owner != owner || f.owner.profile != s.profile || f.event != Event::Focused {
            if f.owner == owner && !matches!(f.event, Event::LostFocus | Event::Rebuilt) {
                a.release(owner);
            }
            self.close();
            return Outcome::Stale;
        }
        let mut act = self.edges(f.held, f.ms);
        let current = self.focus(s);
        if current != self.shown {
            self.review = None;
            if act & OK != 0 {
                self.shown = self.focus(s);
                return Outcome::Stale;
            }
        }
        if self.page == Page::Item(COMPANY) && act != 0 && (act | f.held) & (MOVES | BACK) != 0 {
            self.review = None;
            act &= !OK;
        }
        let outcome = self.act(s, act, owner, a);
        if self.page == Page::Closed {
            if outcome != Outcome::FullList {
                a.release(owner);
            }
            self.close();
        } else {
            self.shown = self.focus(s);
        }
        outcome
    }
    fn act(&mut self, s: &Shop, act: u16, owner: Owner, a: &mut impl Adapter) -> Outcome {
        if act == 0 {
            return Outcome::None;
        }
        if self.page == Page::Lot {
            if let Some(out) = s
                .cars()
                .and_then(|cars| self.lot.act(cars, &mut self.at, act))
            {
                return out;
            }
            self.pop();
            return Outcome::None;
        }
        if self.page == Page::Home && act & (LEFT | PREV | RIGHT | NEXT) != 0 {
            let step = if act & (LEFT | PREV) != 0 {
                TABS.len() - 1
            } else {
                1
            };
            self.tab = (self.tab + step) % TABS.len();
            self.at = 0;
        }
        let mask = if matches!(self.page, Page::List(_)) {
            MOVES
        } else {
            UP | DOWN
        };
        if act & mask != 0 {
            self.at = moved(self.at, self.size(s), act & mask);
        } else if act & OK != 0 {
            match self.focus(s) {
                Some(Focus::Price) => self.free = !self.free,
                Some(Focus::FullList) => {
                    self.page = Page::Closed;
                    return Outcome::FullList;
                }
                Some(Focus::Group(g, _)) => self.push(Page::List(g), 1),
                Some(Focus::Sort) => self.by_price = !self.by_price,
                Some(Focus::Listing(k)) => self.push(Page::Item(k), 0),
                Some(Focus::Button(row)) => {
                    let Page::Item(page) = self.page else {
                        return Outcome::Stale;
                    };
                    if page == COMPANY && (self.review.take() != row.price || row.price.is_none()) {
                        self.review = row.price;
                        return Outcome::None;
                    }
                    match row.target {
                        Target::Lot => {
                            let Some(cars) = s.cars() else {
                                return Outcome::Stale;
                            };
                            self.lot = Default::default();
                            self.push(Page::Lot, if cars.is_empty() { 0 } else { 2 });
                        }
                        Target::Open => self.push(Page::Item(row.key), 0),
                        Target::Gps(pin) => return Outcome::Waypoint(pin.mark(a)),
                        Target::Disabled(_) => return Outcome::Stale,
                        _ => {
                            if row.target == Target::Furniture {
                                if act & BACK != 0 {
                                    return Outcome::None;
                                }
                                self.page = Page::Closed;
                            }
                            a.request(Request {
                                owner,
                                page,
                                row,
                                free: self.free,
                            });
                            return Outcome::Requested;
                        }
                    }
                }
                _ => {}
            }
        } else if act & BACK != 0 {
            self.pop();
        }
        Outcome::None
    }
}
