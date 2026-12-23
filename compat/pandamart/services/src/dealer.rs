//! shopdealer.rs: the counter at the parked truck and one order at a time. Weapons, rounds
//! and clothes are fictional story-mode items, modelled as inventory counts. The stock and
//! prices are the shop core's copy of shopdealerstock.rs and shopdealerluxury.rs.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Intent, Loadout, Poll, Request, Sight};
use pandamart_core::{Config, Product, dealer};
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

pub const JASON: u32 = 0x072b_3ff4;
pub const LUCIA: u32 = 0xd058_819f;
/// The phone's key for the row (v7 `KEY`).
pub const DEALER_KEY: u32 = 0x504d_444c;
pub const DEALER_NAME: &str = "Arms & Atelier";
/// The row's page text (shopphone.rs).
pub const DEALER_ABOUT: &str = "The private collection comes to you. Firearms, ammunition, tailored separates and luxury watches. Meet the armored truck on foot. Hold Y by the cab to browse. Pay only for what you buy.";
const IDLE_MS: u64 = 90_000;
const VERIFY_MS: u64 = 3_500;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Item {
    Weapon,
    Ammo,
    Garment,
}

pub fn item(p: &Product) -> Item {
    if p.category == "Ammo" {
        Item::Ammo
    } else if p.customer == "Both" {
        Item::Weapon
    } else {
        Item::Garment
    }
}

pub fn available(p: &Product, character: u32) -> bool {
    match p.customer {
        "Jason" => character == JASON,
        "Lucia" => character == LUCIA,
        _ => true,
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Buyer {
    profile: u64,
    save: u64,
    actor: [u64; 2],
    character: u32,
    inventory: u32,
}

impl Buyer {
    fn current(s: &Sight) -> Option<Self> {
        let o = s.frame.owner;
        (s.ready
            && o.actor != [0; 2]
            && o.inventory != 0
            && o.inventory != u32::MAX
            && matches!(s.character, JASON | LUCIA))
        .then_some(Self {
            profile: o.profile,
            save: o.generation,
            actor: o.actor,
            character: s.character,
            inventory: o.inventory,
        })
    }
    /// A respawn replaces the ped; inventory and protagonist must still match.
    fn same_owner(self, other: Self) -> bool {
        Self {
            actor: [0; 2],
            ..self
        } == Self {
            actor: [0; 2],
            ..other
        }
    }
}

fn quantity(l: &mut impl Loadout, character: u32, p: &Product) -> Option<u32> {
    match item(p) {
        Item::Weapon => Some(u32::from(l.has_weapon(p.id))),
        Item::Garment => l.garment_owned(character, p.id).map(u32::from),
        Item::Ammo => l.ammo(p.id),
    }
}

/// The cap of a valid, carried firearm that takes these rounds.
fn ammo_cap(l: &mut impl Loadout, ammo: u32) -> Option<u32> {
    for gun in dealer().filter(|g| item(g) == Item::Weapon) {
        if !l.weapon_valid(gun.id) || !l.has_weapon(gun.id) || l.ammo_type(gun.id) != ammo {
            continue;
        }
        if let Some(cap) = l
            .max_ammo(gun.id)
            .filter(|c| (1..=i32::MAX as u32).contains(c))
        {
            return Some(cap);
        }
    }
    None
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Delivery {
    Ammo { after: u32 },
    Wardrobe,
    Item,
}

fn pack(before: u32, count: u32, cap: u32) -> Option<Delivery> {
    let after = before.checked_add(count)?;
    (after <= cap && after > before).then_some(Delivery::Ammo { after })
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Declined {
    Unavailable,
    InventoryNotReady,
    UnknownWeapon,
    CannotVerify,
    NoFirearm,
    NoRoom,
    Owned,
    Wardrobe,
    Payment(Money),
}

fn check(l: &mut impl Loadout, character: u32, p: &Product) -> Result<Delivery, Declined> {
    if !available(p, character) {
        return Err(Declined::Unavailable);
    }
    if !l.ready() {
        return Err(Declined::InventoryNotReady);
    }
    let kind = item(p);
    if kind == Item::Weapon && !l.weapon_valid(p.id) {
        return Err(Declined::UnknownWeapon);
    }
    let have = quantity(l, character, p).ok_or(Declined::CannotVerify)?;
    if kind == Item::Ammo {
        let cap = ammo_cap(l, p.id).ok_or(Declined::NoFirearm)?;
        return pack(have, p.count, cap).ok_or(Declined::NoRoom);
    }
    if have != 0 {
        return Err(Declined::Owned);
    }
    if kind == Item::Garment {
        return (p.count == 1 && l.garment_ready(p.id))
            .then_some(Delivery::Wardrobe)
            .ok_or(Declined::Wardrobe);
    }
    Ok(Delivery::Item)
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DealerNotice {
    Declined(Declined),
    Bought {
        id: u32,
        paid: u32,
    },
    /// Delivery failed and the whole payment is back.
    Returned {
        id: u32,
        amount: u32,
    },
    NoCharge {
        id: u32,
    },
    /// The money could not go back yet; it stays owed and is retried.
    Owed {
        id: u32,
        amount: u32,
    },
}

#[derive(Clone, Copy)]
enum Step {
    Submit,
    Verify {
        request: Option<Request>,
        since: u64,
        next: u64,
    },
    Refund {
        left: u32,
        next: u64,
        said: bool,
    },
}

#[derive(Clone, Copy)]
struct Order {
    buyer: Buyer,
    product: Product,
    price: u32,
    delivery: Delivery,
    step: Step,
}

impl Order {
    fn refund(&mut self, now: u64) -> Option<DealerNotice> {
        if self.price == 0 {
            return Some(DealerNotice::NoCharge {
                id: self.product.id,
            });
        }
        self.step = Step::Refund {
            left: self.price,
            next: now,
            said: false,
        };
        None
    }

    /// Walking away closes the controls but keeps a pending delivery or refund.
    fn advance<A: MuutatieAdapter>(
        &mut self,
        current: Option<Buyer>,
        at_counter: bool,
        l: &mut impl Loadout,
        wallet: &mut Wallet<A>,
        now: u64,
        out: &mut Vec<Intent>,
    ) -> Option<DealerNotice> {
        let (p, b) = (self.product, self.buyer);
        let bought = DealerNotice::Bought {
            id: p.id,
            paid: self.price,
        };
        let owner_here = current.is_some_and(|c| c.same_owner(b));
        match self.step {
            Step::Submit => {
                if !at_counter
                    || current != Some(b)
                    || check(l, b.character, &p) != Ok(self.delivery)
                {
                    return self.refund(now);
                }
                let request = match self.delivery {
                    Delivery::Item => l.give_weapon(p.id),
                    Delivery::Wardrobe => {
                        let request = l.add_garment(b.character, p.id);
                        if request.is_none() {
                            return self.refund(now);
                        }
                        request
                    }
                    Delivery::Ammo { after } => {
                        if l.set_ammo(p.id, after) && l.ammo(p.id) == Some(after) {
                            return Some(bought);
                        }
                        None
                    }
                };
                self.step = Step::Verify {
                    request,
                    since: now,
                    next: now + 100,
                };
                None
            }
            Step::Verify {
                mut request,
                since,
                next,
            } => {
                if now < next {
                    return None;
                }
                let elapsed = now.saturating_sub(since);
                let here = owner_here && l.ready();
                let wanted = match self.delivery {
                    Delivery::Ammo { after } => after,
                    Delivery::Item | Delivery::Wardrobe => 1,
                };
                if let Some(id) = request
                    && here
                {
                    match l.poll(id) {
                        Poll::Done | Poll::Refused => request = None,
                        Poll::Gone if elapsed >= VERIFY_MS => request = None,
                        Poll::Gone | Poll::Pending => {}
                    }
                }
                // Read after the poll: an answer that just arrived must be in this count,
                // or a delivered item would be refunded.
                let have = here.then(|| quantity(l, b.character, &p)).flatten();
                let delivered = have == Some(wanted);
                // A missing inventory or a request still in flight is not proof of failure.
                if !delivered && (request.is_some() || elapsed < VERIFY_MS || have.is_none()) {
                    self.step = Step::Verify {
                        request,
                        since,
                        next: now + if elapsed > 15_000 { 2000 } else { 250 },
                    };
                    return None;
                }
                if delivered {
                    Some(bought)
                } else {
                    self.refund(now)
                }
            }
            Step::Refund {
                mut left,
                next,
                mut said,
            } => {
                if now < next || !owner_here || !l.ready() {
                    return None;
                }
                // A frozen wallet dispatches nothing: the amount stays owed. An uncertain
                // write freezes it, so it is never paid twice.
                if !wallet.frozen()
                    && let Ok(t) = wallet.receive(left)
                {
                    let paid = (t.after.cash - t.before.cash) + (t.after.buckme - t.before.buckme);
                    left = left.saturating_sub(paid);
                }
                if left == 0 {
                    return Some(DealerNotice::Returned {
                        id: p.id,
                        amount: self.price,
                    });
                }
                if !said {
                    out.push(Intent::Dealer(DealerNotice::Owed {
                        id: p.id,
                        amount: left,
                    }));
                    said = true;
                }
                self.step = Step::Refund {
                    left,
                    next: now + 2500,
                    said,
                };
                None
            }
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Page {
    Categories,
    Items,
    Review,
}

/// Pad edges on the counter.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Key {
    Left,
    Right,
    Confirm,
    Back,
}

/// What the counter shows.
#[derive(Clone, Copy, Debug)]
pub struct View {
    pub page: Page,
    pub group: usize,
    pub groups: usize,
    pub item: usize,
    pub items: usize,
    pub product: Product,
    pub price: u32,
    /// An order is in progress.
    pub busy: bool,
}

fn catalog(character: u32) -> impl Iterator<Item = Product> {
    dealer().filter(move |p| available(p, character))
}

/// Categories in stock order. The stock table lists each category contiguously per source.
fn category(character: u32, group: usize) -> Option<&'static str> {
    let mut seen = 0;
    for (i, p) in catalog(character).enumerate() {
        if catalog(character).take(i).all(|q| q.category != p.category) {
            if seen == group {
                return Some(p.category);
            }
            seen += 1;
        }
    }
    None
}

struct Counter {
    buyer: Buyer,
    page: Page,
    group: usize,
    item: usize,
    groups: usize,
    items: usize,
    name: &'static str,
    confirm_after: u64,
    last: u64,
}

enum Action {
    Wait,
    Exit,
    Purchase,
}

impl Counter {
    fn new(buyer: Buyer, now: u64) -> Self {
        let c = buyer.character;
        let groups = (0..).take_while(|&g| category(c, g).is_some()).count();
        let mut counter = Self {
            buyer,
            page: Page::Categories,
            group: 0,
            item: 0,
            groups,
            items: 0,
            name: "",
            confirm_after: now + 250,
            last: now,
        };
        counter.select();
        counter
    }

    fn select(&mut self) {
        self.name = category(self.buyer.character, self.group).unwrap_or("");
        self.items = catalog(self.buyer.character)
            .filter(|p| p.category == self.name)
            .count();
    }

    fn focus(&self) -> Option<Product> {
        catalog(self.buyer.character)
            .filter(|p| p.category == self.name)
            .nth(self.item)
    }

    fn key(&mut self, key: Key, now: u64) -> Action {
        self.last = now;
        match key {
            Key::Back => {
                self.page = match self.page {
                    Page::Categories => return Action::Exit,
                    Page::Items => Page::Categories,
                    Page::Review => Page::Items,
                };
            }
            Key::Left | Key::Right => {
                if self.page == Page::Review {
                    self.page = Page::Items;
                }
                let categories = self.page == Page::Categories;
                let (index, n) = if categories {
                    self.item = 0;
                    (&mut self.group, self.groups)
                } else {
                    (&mut self.item, self.items)
                };
                *index = (*index + if key == Key::Left { n - 1 } else { 1 }) % n;
                if categories {
                    self.select();
                }
            }
            Key::Confirm if now >= self.confirm_after => {
                self.confirm_after = now + 300;
                match self.page {
                    Page::Categories => self.page = Page::Items,
                    Page::Items => self.page = Page::Review,
                    Page::Review => {
                        self.page = Page::Items;
                        return Action::Purchase;
                    }
                }
            }
            Key::Confirm => {}
        }
        Action::Wait
    }
}

fn quote(p: &Product, cfg: &Config<'_>, prices: Prices) -> u32 {
    if prices == Prices::Free {
        0
    } else {
        cfg.dealer_override(p.id).unwrap_or(p.price)
    }
}

#[derive(Default)]
pub(crate) struct Shop {
    counter: Option<Counter>,
    order: Option<Order>,
}

/// One tick's inputs.
pub(crate) struct Till<'a, 'c, L: Loadout, A: MuutatieAdapter> {
    pub(crate) sight: &'a Sight,
    pub(crate) loadout: &'a mut L,
    pub(crate) wallet: &'a mut Wallet<A>,
    pub(crate) cfg: &'a Config<'c>,
    pub(crate) prices: Prices,
    pub(crate) key: Option<Key>,
    /// The truck's counter was verified moments ago.
    pub(crate) near: bool,
    /// The window is clear on this tick.
    pub(crate) checkout: bool,
    pub(crate) out: &'a mut Vec<Intent>,
}

impl Shop {
    pub(crate) fn is_open(&self) -> bool {
        self.counter.is_some()
    }

    pub(crate) fn pending(&self) -> bool {
        self.order.is_some()
    }

    fn close(&mut self, out: &mut Vec<Intent>) {
        if self.counter.take().is_some() {
            out.push(Intent::Prompt(crate::Channel::Dealer, None));
        }
    }

    /// True when the counter was closed and the truck should forget the browsing session.
    pub(crate) fn tick<L: Loadout, A: MuutatieAdapter>(
        &mut self,
        open: bool,
        t: Till<'_, '_, L, A>,
    ) -> bool {
        if !open && self.counter.is_none() && self.order.is_none() {
            return false;
        }
        let now = t.sight.frame.ms;
        let buyer = Buyer::current(t.sight);
        let near = t.near && !t.sight.menu_open;
        let mut closed = false;
        if let Some(c) = &self.counter
            && (!near
                || Some(c.buyer) != buyer
                || (self.order.is_none() && now.saturating_sub(c.last) > IDLE_MS))
        {
            self.close(t.out);
            closed = true;
        }
        if open && self.counter.is_none() {
            match buyer.filter(|_| near) {
                Some(b) => self.counter = Some(Counter::new(b, now)),
                None => {
                    closed = true;
                    t.out.push(Intent::Status(
                        "Dealer unavailable. Finish other interactions first.",
                    ));
                }
            }
        }
        if let Some(mut o) = self.order.take() {
            let at_counter = self.counter.is_some() && t.checkout;
            match o.advance(buyer, at_counter, t.loadout, t.wallet, now, t.out) {
                Some(notice) => {
                    t.out.push(Intent::Dealer(notice));
                    if let Some(c) = &mut self.counter {
                        c.last = now;
                    }
                }
                None => self.order = Some(o),
            }
        }
        let Some(c) = &mut self.counter else {
            return closed;
        };
        if self.order.is_some() {
            if t.key == Some(Key::Back) {
                self.close(t.out);
                return true;
            }
        } else if let Some(key) = t.key {
            match c.key(key, now) {
                Action::Exit => {
                    self.close(t.out);
                    return true;
                }
                Action::Purchase if !t.checkout => {
                    c.page = Page::Review;
                    t.out
                        .push(Intent::Status("Move closer to the dealer's window."));
                }
                Action::Purchase => {
                    if let Some(p) = c.focus() {
                        let price = quote(&p, t.cfg, t.prices);
                        let started =
                            check(t.loadout, c.buyer.character, &p).and_then(|delivery| {
                                if price > 0 {
                                    t.wallet.withdraw(price).map_err(Declined::Payment)?;
                                }
                                Ok(delivery)
                            });
                        match started {
                            Ok(delivery) => {
                                self.order = Some(Order {
                                    buyer: c.buyer,
                                    product: p,
                                    price,
                                    delivery,
                                    step: Step::Submit,
                                });
                            }
                            Err(why) => t.out.push(Intent::Dealer(DealerNotice::Declined(why))),
                        }
                    }
                }
                Action::Wait => {}
            }
        }
        if let Some(product) = c.focus() {
            t.out.push(Intent::Prompt(
                crate::Channel::Dealer,
                Some(crate::Prompt::Counter(View {
                    page: c.page,
                    group: c.group,
                    groups: c.groups,
                    item: c.item,
                    items: c.items,
                    product,
                    price: quote(&product, t.cfg, t.prices),
                    busy: self.order.is_some(),
                })),
            ));
        }
        false
    }
}
