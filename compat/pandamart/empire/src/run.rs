//! shopempire.rs `step`, `act`, `finish`, `bag_done`, `prompt` and its saved lines.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::*;
use pandamart_core::{Config, K};
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

/// Flat radius and height band of a load spot or buyer.
pub const NEAR: f32 = 3.0;
pub const NEAR_Z: f32 = 4.0;
/// A rise in the count this near a pile is a pickup from it.
pub const PILE_PICK: f32 = 6.0;
/// No line this near a pile: the game's own pickups take the presses.
pub const PILE_QUIET: f32 = 2.2;
pub const PILE_MOST: u32 = 50;
const COUNT_MS: u64 = 1_000;
const WASTED_MS: u64 = 3_000;
const BUSTED_MS: u64 = 15_000;
/// How long after a load the game may still move the bag off the player.
const RESTORE_MS: u64 = 20_000;
const SAID_MS: u64 = 6_000;

/// One tick's readings. The host fills it; the core never asks the title.
#[derive(Clone, Copy, Debug)]
pub struct Sight {
    pub frame: Frame,
    /// VI_GET_CLOCK_EPOCH_SECONDS; 0 or less is unreadable.
    pub epoch: i64,
    pub pos: Point,
    pub in_vehicle: bool,
    pub in_world: bool,
    /// The save is restored and the inventory is the player's own.
    pub ready: bool,
    pub dead: bool,
    pub arrested: bool,
    /// A held Y on the line offered last tick.
    pub pressed: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Spot {
    Op(usize),
    Buyer(usize),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Line {
    ForSale {
        op: usize,
        price: i64,
    },
    /// Not for sale until he owns a business.
    Locked {
        op: usize,
    },
    Load {
        op: usize,
        stock: u32,
        best: i64,
    },
    TakeBag {
        op: usize,
    },
    PickUp {
        op: usize,
    },
    NoSupplies {
        op: usize,
    },
    Making {
        op: usize,
        supplies: u32,
    },
    /// Everything carried, back here or to this buyer.
    Sell {
        spot: Spot,
        units: u32,
        value: i64,
    },
    Loading {
        op: usize,
        units: u32,
    },
    Selling {
        value: i64,
    },
    Said(Notice),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Purchase {
    Site,
    Supplies,
    Equipment,
    Staff,
    Security,
    /// Bulk supplier, premium product, bigger stockroom (0, 1, 2).
    Upgrade(usize),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Refusal {
    Unknown,
    NotReady,
    Owned,
    BuyBusinessFirst,
    BuyFirst,
    Full,
    Payment(Money),
}

/// Why the island order (slice 9) left the stock alone (shopempire.rs `sell_for_island`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum IslandRefusal {
    /// "Wait for the last delivery to reach the island."
    Waiting,
    /// "An operation is busy. Try again in a moment."
    Busy,
    /// "No stock to sell at your operations."
    NoStock,
    /// "Step away from the stock pile before selling."
    AtPile,
    /// "Collect the cash in your island safe first."
    SafeFull,
    /// "Your operations are not ready. Try again in a moment."
    Unavailable,
}

impl IslandRefusal {
    pub fn text(self) -> &'static str {
        match self {
            Self::Waiting => "Wait for the last delivery to reach the island.",
            Self::Busy => "An operation is busy. Try again in a moment.",
            Self::NoStock => "No stock to sell at your operations.",
            Self::AtPile => "Step away from the stock pile before selling.",
            Self::SafeFull => "Collect the cash in your island safe first.",
            Self::Unavailable => "Your operations are not ready. Try again in a moment.",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Notice {
    Bought {
        op: usize,
        what: Purchase,
        paid: u32,
    },
    NotBought {
        op: usize,
        what: Purchase,
        why: Refusal,
    },
    Raid(Raid),
    /// `units` now in the bag from operation `op`; 0: the bag alone, or nothing fitted.
    Loaded {
        op: usize,
        units: u32,
        new_bag: bool,
    },
    Sold {
        spot: Spot,
        units: u32,
        value: u32,
        paid: u32,
    },
    NotSold,
    Lost {
        units: u32,
        dead: bool,
    },
    OwedPaid {
        paid: u32,
        left: i64,
    },
    OwedNotPaid {
        why: Money,
    },
    /// The game has not answered for ten seconds; the bag stays busy until it does.
    Unconfirmed,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Intent {
    /// The prompt at a spot; `None` withdraws it.
    Offer(Option<(f32, Line)>),
    Status(Notice),
    /// Objects to show at an operation's pile (the game's pickups once he has a bag).
    Pile {
        op: usize,
        units: u32,
        pickup: bool,
    },
    RaiseWanted(u32),
    RefreshMarkers,
}

#[derive(Clone, Copy, Debug)]
enum Task {
    Load {
        op: usize,
        asked: u32,
    },
    Sell {
        asked: [u32; COUNT],
        sold: [u32; COUNT],
        values: [i64; COUNT],
        spot: Spot,
        now: usize,
    },
    Lose {
        asked: [u32; COUNT],
        lost: u32,
        dead: bool,
        now: usize,
    },
    Fetch,
}

/// The carried operation and the count of its product.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Load {
    pub op: usize,
    pub units: u32,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Books {
    pub earned: i64,
    pub spent: i64,
    pub sales: i64,
    /// Sale money that did not come in: paid in later on request.
    pub owed: i64,
    /// Sale money whose deposit was never confirmed. Never paid again from here.
    pub unconfirmed: i64,
}

#[derive(Debug)]
pub struct Empire {
    owner: Owner,
    sites: [Site; COUNT],
    books: Books,
    load: Option<Load>,
    goods: [u32; COUNT],
    last_minute: i64,
    job: Option<(Job, Task)>,
    warned: bool,
    lost: Option<(u64, bool)>,
    /// The saved load, watched for 20 s in case the game moves the bag (0: not started).
    restored: Option<(Load, u64)>,
    pile_seen: [Option<u32>; COUNT],
    pile_shown: [(u32, bool); COUNT],
    next_count: u64,
    at: Option<Spot>,
    said: Option<(Spot, Notice, u64)>,
    seed: u32,
}

fn flat(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

fn spot_point(spot: Spot) -> Point {
    match spot {
        Spot::Op(i) => [OPS[i].spot[0], OPS[i].spot[1], OPS[i].spot[2]],
        Spot::Buyer(j) => BUYERS[j].spot,
    }
}

fn pile_point(i: usize) -> Point {
    let o = &OPS[i];
    [o.spot[0] + o.offset[0], o.spot[1] + o.offset[1], o.spot[2]]
}

fn total(goods: &[u32; COUNT]) -> u32 {
    goods.iter().sum()
}

impl Empire {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            sites: [Site::default(); COUNT],
            books: Books::default(),
            load: None,
            goods: [0; COUNT],
            last_minute: -1,
            job: None,
            warned: false,
            lost: None,
            restored: None,
            pile_seen: [None; COUNT],
            pile_shown: [(0, false); COUNT],
            next_count: 0,
            at: None,
            said: None,
            seed: 0x9e37_79b9,
        }
    }

    pub fn owner(&self) -> Owner {
        self.owner
    }
    pub fn site(&self, op: usize) -> Option<&Site> {
        self.sites.get(op)
    }
    pub fn books(&self) -> Books {
        self.books
    }
    pub fn load(&self) -> Option<Load> {
        self.load
    }
    pub fn goods(&self) -> [u32; COUNT] {
        self.goods
    }
    pub fn busy(&self) -> bool {
        self.job.is_some()
    }

    /// Whether the rows are listed: a business of his, or an operation already owned.
    pub fn listed<A: MuutatieAdapter>(&self, wallet: &Wallet<A>) -> bool {
        pandamart_businesses::owns_any(wallet) || self.sites.iter().any(|s| s.owned)
    }

    /// Lines of the mod's state file, v7's tags `e` and `u o`.
    pub fn save_lines(&self) -> Vec<String> {
        let mut v = Vec::new();
        for (i, s) in self.sites.iter().enumerate() {
            if *s != Site::default() {
                v.push(format!(
                    "e op {} owned {} supplies {} stock {} progress {} equipment {} staff {} security {} full_since {}",
                    i + 1,
                    u8::from(s.owned),
                    s.supplies,
                    s.stock,
                    s.progress,
                    u8::from(s.equipment),
                    u8::from(s.staff),
                    u8::from(s.security),
                    s.full_since
                ));
            }
            if s.upgrades != 0 {
                v.push(format!("u o {i} {}", s.upgrades));
            }
        }
        if let Some(l) = self.load {
            v.push(format!("e load op {} units {}", l.op + 1, l.units));
        }
        let b = self.books;
        if b != Books::default() || self.sites.iter().any(|s| s.owned) {
            v.push(format!("e clock last_minute {}", self.last_minute));
            v.push(format!(
                "e stats earned {} spent {} sales {} owed {}",
                b.earned, b.spent, b.sales, b.owed
            ));
        }
        if b.unconfirmed > 0 {
            v.push(format!("e unconfirmed {}", b.unconfirmed));
        }
        v
    }

    /// The state of the save loaded, and nothing else. A job of the previous save is dropped.
    pub fn restore(&mut self, owner: Owner, lines: &[String]) {
        *self = Self::new(owner);
        for line in lines {
            let w: Vec<&str> = line.split_whitespace().collect();
            let num = |name: &str| {
                w.iter()
                    .position(|x| *x == name)
                    .and_then(|i| w.get(i + 1))
                    .and_then(|v| v.parse::<i64>().ok())
            };
            let count = |name: &str| num(name).unwrap_or(0).clamp(0, 100_000) as u32;
            let op = |n: Option<i64>| {
                n.and_then(|n| usize::try_from(n - 1).ok())
                    .filter(|&i| i < COUNT)
            };
            match w.get(..2) {
                Some(["e", "op"]) => {
                    let Some(i) = op(num("op")) else { continue };
                    let flag = |name: &str| num(name).unwrap_or(0) != 0;
                    self.sites[i] = Site {
                        owned: flag("owned"),
                        supplies: count("supplies"),
                        stock: count("stock"),
                        progress: count("progress").min(999),
                        equipment: flag("equipment"),
                        staff: flag("staff"),
                        security: flag("security"),
                        full_since: num("full_since").unwrap_or(0).max(0),
                        upgrades: self.sites[i].upgrades,
                    };
                }
                Some(["u", "o"]) => {
                    let index = w.get(2).and_then(|v| v.parse::<usize>().ok());
                    let bits = w.get(3).and_then(|v| v.parse::<u8>().ok()).unwrap_or(0);
                    if let Some(s) = index.and_then(|i| self.sites.get_mut(i)) {
                        s.upgrades = bits & 7;
                    }
                }
                Some(["e", "load"]) => {
                    let units = count("units");
                    self.load = op(num("op"))
                        .filter(|_| units > 0)
                        .map(|op| Load { op, units });
                    self.restored = self.load.map(|l| (l, 0));
                }
                Some(["e", "clock"]) => self.last_minute = num("last_minute").unwrap_or(-1),
                Some(["e", "stats"]) => {
                    self.books.earned = num("earned").unwrap_or(0).max(0);
                    self.books.spent = num("spent").unwrap_or(0).max(0);
                    self.books.sales = num("sales").unwrap_or(0).max(0);
                    self.books.owed = num("owed").unwrap_or(0).max(0);
                }
                Some(["e", "unconfirmed"]) => {
                    self.books.unconfirmed = num("unconfirmed").unwrap_or(0).max(0);
                }
                _ => {}
            }
        }
    }

    /// Asked price of a row now (`None`: nothing to buy, or unknown).
    pub fn price(&self, op: usize, what: Purchase, cfg: &Config<'_>) -> Option<i64> {
        let s = self.sites.get(op)?;
        let addition = |have: bool, k: K| (!have).then(|| addition_price(op, k, cfg));
        match what {
            Purchase::Site => (!s.owned).then(|| cfg.get(OPS[op].price) as i64),
            Purchase::Supplies => {
                let need = supply_cap(op, s, cfg).saturating_sub(s.supplies);
                (need > 0).then(|| i64::from(need) * supply_cost(op, s, cfg))
            }
            Purchase::Equipment => addition(s.equipment, K::EQUIPMENT_PRICE_PERCENT),
            Purchase::Staff => addition(s.staff, K::STAFF_PRICE_PERCENT),
            Purchase::Security => addition(s.security, K::SECURITY_PRICE_PERCENT),
            Purchase::Upgrade(u) => {
                let k = *OPS[op].upgrades.get(u)?;
                (s.upgrades & (1 << u) == 0).then(|| cfg.get(k) as i64)
            }
        }
    }

    /// A row of the phone. Checked, charged once, then applied.
    #[allow(clippy::too_many_arguments)]
    pub fn buy<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        op: usize,
        what: Purchase,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
    ) -> [Intent; 2] {
        let done = self.try_buy(f, ready, op, what, prices, cfg, wallet);
        match done {
            Ok(paid) => [
                Intent::Status(Notice::Bought { op, what, paid }),
                Intent::RefreshMarkers,
            ],
            Err(why) => [
                Intent::Status(Notice::NotBought { op, what, why }),
                Intent::Offer(None),
            ],
        }
    }

    #[allow(clippy::too_many_arguments)]
    fn try_buy<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        op: usize,
        what: Purchase,
        prices: Prices,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
    ) -> Result<u32, Refusal> {
        if f.owner != self.owner || !ready || wallet.profile() != self.owner.profile {
            return Err(Refusal::NotReady);
        }
        let s = *self.sites.get(op).ok_or(Refusal::Unknown)?;
        match what {
            Purchase::Site if s.owned => return Err(Refusal::Owned),
            Purchase::Site if !pandamart_businesses::owns_any(wallet) => {
                return Err(Refusal::BuyBusinessFirst);
            }
            Purchase::Site => {}
            Purchase::Upgrade(u) if u >= 3 => return Err(Refusal::Unknown),
            _ if !s.owned => return Err(Refusal::BuyFirst),
            _ => {}
        }
        let none = if what == Purchase::Supplies {
            Refusal::Full
        } else {
            Refusal::Owned
        };
        let price = self.price(op, what, cfg).ok_or(none)?;
        let price = if prices == Prices::Free {
            0
        } else {
            u32::try_from(price.max(0)).map_err(|_| Refusal::Unknown)?
        };
        if price > 0 {
            wallet.withdraw(price).map_err(Refusal::Payment)?;
        }
        self.books.spent = self.books.spent.saturating_add(i64::from(price));
        let s = &mut self.sites[op];
        match what {
            Purchase::Site => {
                *s = Site {
                    owned: true,
                    ..Site::default()
                };
            }
            Purchase::Supplies => s.supplies = s.supplies.max(supply_cap(op, s, cfg)),
            Purchase::Equipment => s.equipment = true,
            Purchase::Staff => s.staff = true,
            Purchase::Security => s.security = true,
            Purchase::Upgrade(u) => s.upgrades |= 1 << u,
        }
        Ok(price)
    }

    /// v7 `island_prices`: 80 % of each owned site's stock at the phone's buyer price
    /// (Premium product included), each site rounded to the nearest dollar. A site with a
    /// zero price keeps its stock. Slice 9 sells everything but the bag.
    pub fn island_prices(&self, cfg: &Config<'_>) -> [i64; COUNT] {
        core::array::from_fn(|i| island_price(i, &self.sites[i], cfg))
    }

    /// The phone's "Sell all stock (-20%)" quote: every site's island price together.
    pub fn island_quote(&self, cfg: &Config<'_>) -> i64 {
        self.island_prices(cfg).iter().sum()
    }

    /// v7 `sell_for_island`: the order, its stock and the stats change together. Like a mixed
    /// bag sale this counts once, even with many sites. `safe` is the island safe now and
    /// `waiting` whether a courier of his is still out (the island core keeps both).
    pub fn sell_for_island(
        &mut self,
        f: Frame,
        ready: bool,
        cfg: &Config<'_>,
        safe: i64,
        waiting: bool,
    ) -> Result<([i64; COUNT], i64), IslandRefusal> {
        if f.owner != self.owner || !ready {
            return Err(IslandRefusal::Unavailable);
        }
        if waiting {
            return Err(IslandRefusal::Waiting);
        }
        // Only work in flight (v7's money and bag jobs): a carried load stays in the bag.
        if self.job.is_some() {
            return Err(IslandRefusal::Busy);
        }
        let amounts = self.island_prices(cfg);
        let total = amounts.iter().sum::<i64>();
        if total == 0 {
            return Err(IslandRefusal::NoStock);
        }
        // The game can still complete a pickup between two pile checks.
        if amounts
            .iter()
            .enumerate()
            .any(|(i, &n)| n > 0 && self.pile_seen[i].is_some())
        {
            return Err(IslandRefusal::AtPile);
        }
        if safe.checked_add(total).is_none() {
            return Err(IslandRefusal::SafeFull);
        }
        for (site, amount) in self.sites.iter_mut().zip(amounts) {
            if amount > 0 {
                site.stock = 0;
                site.full_since = 0;
            }
        }
        self.books.earned = self.books.earned.saturating_add(total);
        self.books.sales = self.books.sales.saturating_add(1);
        Ok((amounts, total))
    }

    /// Pays owed sale money in (the summary row). What does not fit stays owed.
    pub fn collect_owed<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        wallet: &mut Wallet<A>,
    ) -> Option<Intent> {
        if f.owner != self.owner || !ready || wallet.profile() != self.owner.profile {
            return None;
        }
        let asked = u32::try_from(self.books.owed).unwrap_or(u32::MAX);
        if asked == 0 {
            return None;
        }
        // A frozen wallet sends nothing, so the money stays owed, not unconfirmed.
        if wallet.frozen() {
            return Some(Intent::Status(Notice::OwedNotPaid {
                why: Money::Uncertain,
            }));
        }
        Some(Intent::Status(match wallet.receive(asked) {
            Ok(tx) => {
                let paid = (tx.after.cash - tx.before.cash) + (tx.after.buckme - tx.before.buckme);
                self.books.owed -= i64::from(paid);
                Notice::OwedPaid {
                    paid,
                    left: self.books.owed,
                }
            }
            Err(why) => {
                if why == Money::Uncertain {
                    self.books.owed -= i64::from(asked);
                    self.books.unconfirmed =
                        self.books.unconfirmed.saturating_add(i64::from(asked));
                }
                Notice::OwedNotPaid { why }
            }
        }))
    }

    pub fn tick<A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        bag: &mut impl BagAdapter,
        out: &mut Vec<Intent>,
    ) {
        out.clear();
        if s.frame.owner != self.owner || !s.ready || wallet.profile() != self.owner.profile {
            self.at = None;
            self.pile_seen = [None; COUNT];
            out.push(Intent::Offer(None));
            return;
        }
        let now = s.frame.ms;
        self.work(s, cfg, wallet, bag, out);
        self.piles(s, bag, out);
        if now >= self.next_count {
            self.next_count = now.saturating_add(COUNT_MS);
            self.count(s, cfg, bag, out);
        }
        self.prompt(s, cfg, wallet, bag, out);
    }

    /// Production, the loss of a carried load and the watch on the bag after a load.
    fn count(
        &mut self,
        s: &Sight,
        cfg: &Config<'_>,
        bag: &mut impl BagAdapter,
        out: &mut Vec<Intent>,
    ) {
        let now = s.frame.ms;
        self.produce(s.epoch, cfg, out);
        let caught = s.dead || s.arrested;
        if let Some((load, until)) = self.restored {
            if caught || (until != 0 && now >= until) {
                self.restored = None;
            } else {
                if until == 0 {
                    self.restored = Some((load, now.saturating_add(RESTORE_MS)));
                }
                let item = OPS[load.op].item;
                // Watched for the whole window: the game may move the bag off him seconds
                // after he is seen carrying it.
                if self.job.is_none()
                    && bag.carried(item) == 0
                    && !bag.has_bag()
                    && let Some(stray) = bag.stray_bag(Some(item))
                {
                    self.restored = None;
                    let job = Job::new(Kind::Fetch { bag: stray }, item, bag);
                    self.job = Some((job, Task::Fetch));
                    return;
                }
            }
        }
        // A saved load is not overwritten while the game may still bring the bag back.
        let seen = self
            .restored
            .is_none_or(|(l, _)| bag.carried(OPS[l.op].item) > 0);
        if self.job.is_none() && self.lost.is_none() && !s.dead && seen {
            self.read_goods(bag, out);
        }
        let selling = matches!(self.job, Some((_, Task::Sell { .. })));
        if caught && self.load.is_some() && !selling && self.lost.is_none() {
            self.lost = Some((now, s.dead));
        }
        let Some((at, dead)) = self.lost else { return };
        let over = if dead {
            !s.dead && now > at.saturating_add(WASTED_MS)
        } else {
            now > at.saturating_add(BUSTED_MS)
        };
        if !over || self.job.is_some() {
            return;
        }
        self.lost = None;
        let had = total(&self.goods).max(self.load.map_or(0, |l| l.units));
        let left: [u32; COUNT] = core::array::from_fn(|k| bag.carried(OPS[k].item));
        if let Some(first) = left.iter().position(|&n| n > 0) {
            let job = Job::new(Kind::Sell { units: left[first] }, OPS[first].item, bag);
            self.job = Some((
                job,
                Task::Lose {
                    asked: left,
                    lost: had.saturating_sub(total(&left)),
                    dead,
                    now: first,
                },
            ));
        } else {
            (self.load, self.goods) = (None, [0; COUNT]);
            out.push(Intent::Status(Notice::Lost { units: had, dead }));
            out.push(Intent::RefreshMarkers);
        }
    }

    fn produce(&mut self, epoch: i64, cfg: &Config<'_>, out: &mut Vec<Intent>) {
        if epoch <= 0 {
            return;
        }
        let minute = epoch / 60;
        // A first read or a clock turned back only sets the starting point.
        if self.last_minute < 0 || minute < self.last_minute {
            self.last_minute = minute;
            return;
        }
        let minutes = (minute - self.last_minute) as f64;
        if minutes == 0.0 {
            return;
        }
        self.last_minute = minute;
        for (i, site) in self.sites.iter_mut().enumerate() {
            if let Some(raid) = rules::produce(i, site, minute, minutes, cfg) {
                out.push(Intent::Status(Notice::Raid(raid)));
            }
        }
    }

    /// The carried stock from the game's own items; the saved line is only a cross-check.
    fn read_goods(&mut self, bag: &mut impl BagAdapter, out: &mut Vec<Intent>) {
        let goods: [u32; COUNT] = core::array::from_fn(|k| bag.carried(OPS[k].item));
        let op = self
            .load
            .map(|l| l.op)
            .filter(|&op| goods[op] > 0)
            .or_else(|| goods.iter().position(|&n| n > 0));
        let load = op.map(|op| Load {
            op,
            units: goods[op],
        });
        if load.is_some() != self.load.is_some() {
            out.push(Intent::RefreshMarkers);
        }
        (self.load, self.goods) = (load, goods);
    }

    /// Steps the bag job; a sale's payment follows the last removal.
    fn work<A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        bag: &mut impl BagAdapter,
        out: &mut Vec<Intent>,
    ) {
        let now = s.frame.ms;
        let Some((job, task)) = self.job.as_mut() else {
            self.warned = false;
            return;
        };
        let Some(done) = job.step(now, bag) else {
            if job.slow(now) && !self.warned {
                self.warned = true;
                out.push(Intent::Status(Notice::Unconfirmed));
            }
            return;
        };
        let task = *task;
        self.job = None;
        self.warned = false;
        match task {
            Task::Load { op, asked } => {
                let got = done.moved.min(asked).min(self.sites[op].stock);
                self.sites[op].stock -= got;
                if got > 0 {
                    self.sites[op].full_since = 0;
                }
                self.read_goods(bag, out);
                self.say(
                    Spot::Op(op),
                    Notice::Loaded {
                        op,
                        units: got,
                        new_bag: done.new_bag,
                    },
                    now,
                    out,
                );
            }
            Task::Sell {
                asked,
                mut sold,
                values,
                spot,
                now: k,
            } => {
                sold[k] = done.moved.min(asked[k]);
                if sold[k] > 0 && self.restored.is_some_and(|(l, _)| l.op == k) {
                    self.restored = None;
                }
                if let Some(next) = (k + 1..COUNT).find(|&j| asked[j] > 0) {
                    let job = Job::new(Kind::Sell { units: asked[next] }, OPS[next].item, bag);
                    self.job = Some((
                        job,
                        Task::Sell {
                            asked,
                            sold,
                            values,
                            spot,
                            now: next,
                        },
                    ));
                    return;
                }
                self.read_goods(bag, out);
                self.pay(spot, &asked, &sold, &values, now, cfg, wallet, out);
            }
            Task::Lose {
                asked,
                mut lost,
                dead,
                now: k,
            } => {
                lost = lost.saturating_add(done.moved.min(asked[k]));
                if let Some(next) = (k + 1..COUNT).find(|&j| asked[j] > 0) {
                    let job = Job::new(Kind::Sell { units: asked[next] }, OPS[next].item, bag);
                    self.job = Some((
                        job,
                        Task::Lose {
                            asked,
                            lost,
                            dead,
                            now: next,
                        },
                    ));
                    return;
                }
                self.read_goods(bag, out);
                out.push(Intent::Status(Notice::Lost { units: lost, dead }));
            }
            Task::Fetch => self.read_goods(bag, out),
        }
    }

    fn say(&mut self, spot: Spot, notice: Notice, now: u64, out: &mut Vec<Intent>) {
        self.said = Some((spot, notice, now.saturating_add(SAID_MS)));
        out.push(Intent::Status(notice));
    }

    /// The goods have left the bag: their value is paid, owed or quarantined, exactly once.
    #[allow(clippy::too_many_arguments)]
    fn pay<A: MuutatieAdapter>(
        &mut self,
        spot: Spot,
        asked: &[u32; COUNT],
        sold: &[u32; COUNT],
        values: &[i64; COUNT],
        now: u64,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
        out: &mut Vec<Intent>,
    ) {
        let value: i64 = (0..COUNT)
            .map(|k| values[k] * i64::from(sold[k]) / i64::from(asked[k].max(1)))
            .sum();
        let Some(first) = sold.iter().position(|&n| n > 0) else {
            self.say(spot, Notice::NotSold, now, out);
            return;
        };
        self.books.earned = self.books.earned.saturating_add(value);
        self.books.sales = self.books.sales.saturating_add(1);
        let asked_money = u32::try_from(value).unwrap_or(u32::MAX);
        let mut paid = 0;
        let mut rest = value;
        if asked_money > 0 && !wallet.frozen() {
            match wallet.receive(asked_money) {
                Ok(tx) => {
                    paid = (tx.after.cash - tx.before.cash) + (tx.after.buckme - tx.before.buckme);
                    rest -= i64::from(paid);
                }
                Err(Money::Uncertain) => {
                    self.books.unconfirmed = self.books.unconfirmed.saturating_add(value);
                    rest = 0;
                }
                Err(_) => {}
            }
        }
        self.books.owed = self.books.owed.saturating_add(rest);
        self.say(
            spot,
            Notice::Sold {
                spot,
                units: total(sold),
                value: asked_money,
                paid,
            },
            now,
            out,
        );
        out.push(Intent::RefreshMarkers);
        if matches!(spot, Spot::Buyer(_)) && self.heat(first, cfg) {
            out.push(Intent::RaiseWanted(cfg.get(K::HEAT_STARS) as u32));
        }
    }

    /// A wanted level now and then after a sale to a buyer; security halves the chance.
    fn heat(&mut self, op: usize, cfg: &Config<'_>) -> bool {
        self.seed ^= self.seed << 13;
        self.seed ^= self.seed >> 17;
        self.seed ^= self.seed << 5;
        let mut chance = cfg.get(K::HEAT_PERCENT) as u32;
        if self.sites[op].security {
            chance /= 2;
        }
        self.seed % 100 < chance
    }

    /// Piles follow the stock; a rise in the count at a pickup pile leaves the stock.
    fn piles(&mut self, s: &Sight, bag: &mut impl BagAdapter, out: &mut Vec<Intent>) {
        let has_bag = bag.has_bag();
        for i in 0..COUNT {
            let pickup = OPS[i].pickup && has_bag;
            let near = flat(s.pos, pile_point(i)) <= PILE_PICK;
            if !pickup || !near || !s.in_world || self.job.is_some() || !self.sites[i].owned {
                self.pile_seen[i] = None;
            } else {
                let have = bag.carried(OPS[i].item);
                if let Some(was) = self.pile_seen[i] {
                    let picked = have.saturating_sub(was).min(self.sites[i].stock);
                    self.sites[i].stock -= picked;
                }
                self.pile_seen[i] = Some(have);
            }
            let site = &self.sites[i];
            let units = if site.owned {
                site.stock.min(PILE_MOST)
            } else {
                0
            };
            let shown = (units, pickup && units > 0);
            if shown != self.pile_shown[i] {
                self.pile_shown[i] = shown;
                out.push(Intent::Pile {
                    op: i,
                    units,
                    pickup: shown.1,
                });
            }
        }
    }

    fn line<A: MuutatieAdapter>(
        &self,
        spot: Spot,
        cfg: &Config<'_>,
        wallet: &Wallet<A>,
        bag: &mut impl BagAdapter,
    ) -> Option<Line> {
        match self.job {
            Some((_, Task::Load { op, asked })) => {
                return Some(Line::Loading { op, units: asked });
            }
            Some((_, Task::Sell { values, .. })) => {
                return Some(Line::Selling {
                    value: values.iter().sum(),
                });
            }
            Some(_) => return None,
            None => {}
        }
        let carried = total(&self.goods);
        match spot {
            Spot::Buyer(j) => (carried > 0).then(|| Line::Sell {
                spot,
                units: carried,
                value: worth(&self.goods, Some(j), &self.sites, cfg),
            }),
            Spot::Op(op) => {
                let s = &self.sites[op];
                Some(if !s.owned && pandamart_businesses::owns_any(wallet) {
                    Line::ForSale {
                        op,
                        price: cfg.get(OPS[op].price) as i64,
                    }
                } else if !s.owned {
                    Line::Locked { op }
                } else if carried > 0 {
                    Line::Sell {
                        spot,
                        units: carried,
                        value: worth(&self.goods, None, &self.sites, cfg),
                    }
                } else if s.stock > 0 && OPS[op].pickup {
                    if bag.has_bag() {
                        Line::PickUp { op }
                    } else {
                        Line::TakeBag { op }
                    }
                } else if s.stock > 0 {
                    Line::Load {
                        op,
                        stock: s.stock,
                        best: (0..BUYERS.len())
                            .map(|j| value(op, s.stock, Some(j), s, cfg).0)
                            .max()
                            .unwrap_or(0),
                    }
                } else if s.supplies == 0 {
                    Line::NoSupplies { op }
                } else {
                    Line::Making {
                        op,
                        supplies: s.supplies,
                    }
                })
            }
        }
    }

    fn prompt<A: MuutatieAdapter>(
        &mut self,
        s: &Sight,
        cfg: &Config<'_>,
        wallet: &Wallet<A>,
        bag: &mut impl BagAdapter,
        out: &mut Vec<Intent>,
    ) {
        let near = |spot: Spot| {
            let p = spot_point(spot);
            flat(s.pos, p) < NEAR && (s.pos[2] - p[2]).abs() < NEAR_Z
        };
        let able = !s.in_vehicle && s.in_world && !s.dead && !s.arrested && self.lost.is_none();
        let spot = able
            .then(|| {
                (0..COUNT)
                    .map(Spot::Op)
                    .find(|&p| near(p))
                    .or_else(|| (0..BUYERS.len()).map(Spot::Buyer).find(|&p| near(p)))
            })
            .flatten();
        // A held Y from before this spot does not count here.
        let pressed = s.pressed && spot == self.at;
        self.at = spot;
        let Some(spot) = spot else {
            out.push(Intent::Offer(None));
            return;
        };
        let distance = flat(s.pos, spot_point(spot));
        let said = self.said.filter(|x| x.0 == spot && s.frame.ms < x.2);
        let mut line = match said {
            Some((_, notice, _)) => Some(Line::Said(notice)),
            None => self.line(spot, cfg, wallet, bag),
        };
        if let Spot::Op(i) = spot
            && OPS[i].pickup
            && self.sites[i].stock > 0
            && flat(s.pos, pile_point(i)) < PILE_QUIET
            && bag.has_bag()
        {
            line = None;
        }
        out.push(Intent::Offer(line.map(|l| (distance, l))));
        if !pressed || self.job.is_some() {
            return;
        }
        match (line, spot) {
            (Some(Line::Sell { .. }), _) => {
                let asked = self.goods;
                let Some(first) = asked.iter().position(|&n| n > 0) else {
                    return;
                };
                let buyer = match spot {
                    Spot::Buyer(j) => Some(j),
                    Spot::Op(_) => None,
                };
                let values =
                    core::array::from_fn(|k| value(k, asked[k], buyer, &self.sites[k], cfg).0);
                let job = Job::new(
                    Kind::Sell {
                        units: asked[first],
                    },
                    OPS[first].item,
                    bag,
                );
                self.job = Some((
                    job,
                    Task::Sell {
                        asked,
                        sold: [0; COUNT],
                        values,
                        spot,
                        now: first,
                    },
                ));
            }
            (Some(Line::Load { op, stock, .. }), _) => {
                self.start_load(op, stock.min(CARRY_MOST), bag)
            }
            (Some(Line::TakeBag { op }), _) => self.start_load(op, 0, bag),
            _ => {}
        }
    }

    fn start_load(&mut self, op: usize, asked: u32, bag: &mut impl BagAdapter) {
        let job = Job::new(Kind::Load { units: asked }, OPS[op].item, bag);
        self.job = Some((job, Task::Load { op, asked }));
    }
}
