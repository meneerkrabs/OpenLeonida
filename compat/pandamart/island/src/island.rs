//! The island as one state (shopisland.rs, shopempire.rs's island order, shopislandcollect.rs
//! `deposit`): the deeds, the order's ledger (cash in the safe and with the couriers, kept
//! across loads as `e island safe`, `e courier` and `e transfer` lines), the bulk sale, the
//! landing marker and the hold that collects the safe into BuckMe through a [`Bank`]. The
//! subsystems run from its maker tick and its frame.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::clear::{ClearSight, Clearing};
use crate::collect::{Visit, available, distance};
use crate::couriers::{self, CourierSight, Service};
use crate::deed::{self, Deeds, KEY};
use crate::guards::{GuardSight, Team};
use crate::gym::Gym;
use crate::pay::{Payment, Receipt};
use crate::piles::{self, Piles};
use crate::{Frame, Intent, Kept, Line, Made, Owner, PedMaker, Peds, Point, Sites, Status};
use pandamart_core::Config;
use pandamart_empire::{COUNT, Empire, IslandRefusal};
use pandamart_wallet::{Error as Money, MuutatieAdapter, Prices, Wallet};

/// A copy of the order for a courier or the phone (shopempire.rs `IslandView`): the quote,
/// what is with the couriers and what is in the safe, for one save generation.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct IslandView {
    pub generation: u64,
    pub quote: i64,
    pub pending: [i64; COUNT],
    pub safe: i64,
}

/// A bank transfer the safe is waiting on (shopempire.rs `Transfer`).
#[derive(Clone, Debug, Default, PartialEq)]
pub enum Transfer {
    #[default]
    Idle,
    Pending(Receipt),
    /// The last request was never confirmed: further collections are on hold.
    Held,
}

/// The order's ledger, as v7 keeps it in the empire's state.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Ledger {
    pub deeds: Deeds,
    /// Cash already earned on the island order. Each operation's share
    /// stays here until its courier reaches the safe, even across loads.
    pub pending: [i64; COUNT],
    pub safe: i64,
    pub transfer: Transfer,
}

impl Ledger {
    pub fn view(
        &self,
        empire: &Empire,
        cfg: &Config<'_>,
        generation: u64,
        ready: bool,
    ) -> Option<IslandView> {
        ready.then(|| IslandView {
            generation,
            quote: empire.island_quote(cfg),
            pending: self.pending,
            safe: self.safe,
        })
    }

    pub fn waiting(&self) -> bool {
        self.pending.iter().any(|&n| n > 0)
    }

    /// The phone's "Sell all stock (-20%)": the empire takes the stock and counts the sale
    /// once; each operation's share waits here for its courier.
    pub fn sell(
        &mut self,
        empire: &mut Empire,
        f: Frame,
        ready: bool,
        cfg: &Config<'_>,
    ) -> Result<i64, IslandRefusal> {
        let (amounts, total) = empire.sell_for_island(f, ready, cfg, self.safe, self.waiting())?;
        self.pending = amounts;
        Ok(total)
    }

    /// v7 `deliver_to_island`: a courier's bag is inside. Only the expected amount clears
    /// the order; new production cannot replace or enlarge an order in flight.
    pub fn deliver(&mut self, op: usize, expected: i64) -> bool {
        if expected <= 0 || self.pending.get(op) != Some(&expected) {
            return false;
        }
        let Some(balance) = self.safe.checked_add(expected) else {
            return false;
        };
        self.pending[op] = 0;
        self.safe = balance;
        true
    }

    fn withdraw<T>(
        &mut self,
        due: i64,
        credit: impl FnOnce() -> Option<(u32, T)>,
    ) -> Option<(u32, T)> {
        if due <= 0 || due > self.safe {
            return None;
        }
        let (paid, after) = credit()?;
        if paid == 0 || i64::from(paid) > due {
            return None;
        }
        self.safe -= i64::from(paid);
        Some((paid, after))
    }

    /// v7 `island_withdraw`: the balance and any outstanding request stay together. The
    /// credit runs once, through the bank; a sent receipt is kept until it settles.
    pub fn collect(
        &mut self,
        due: i64,
        ready: bool,
        bank: &mut impl Bank,
    ) -> Result<Payment, Line> {
        if !ready || due <= 0 || due > self.safe {
            return Err(Line::Kept(Kept::Busy));
        }
        match &self.transfer {
            Transfer::Pending(r) if r.held => return Err(Line::Held),
            Transfer::Pending(_) => return Err(Line::Kept(Kept::Busy)),
            Transfer::Held => return Err(Line::Held),
            Transfer::Idle => {}
        }
        let payment = bank.credit(u32::try_from(due).unwrap_or(u32::MAX));
        match &payment {
            Ok(Payment::Paid(paid)) => {
                if self.withdraw(due, || Some((*paid, ()))).is_none() {
                    return Err(Line::Held);
                }
            }
            Ok(Payment::Sent(r)) => self.transfer = Transfer::Pending(r.clone()),
            Err(Line::Held) => self.transfer = Transfer::Held,
            Err(_) => {}
        }
        payment
    }

    /// v7 `settle`: the answer to a sent receipt. The safe releases only a confirmed credit;
    /// a refusal keeps the cash; an uncertain answer holds further pickups.
    pub fn settle(&mut self, result: crate::pay::Outcome) -> Option<Line> {
        let Transfer::Pending(r) = &self.transfer else {
            return None;
        };
        let amount = r.amount;
        let buckme = r.bank == crate::pay::BUCKME;
        // A held receipt is only accepted in full (shopvaultpay.rs `observed`).
        let (held, receipt_amount) = (r.held, i64::from(r.amount));
        let text = match result {
            crate::pay::Outcome::Waiting => return None,
            crate::pay::Outcome::Credited(paid)
                if (!held || i64::from(paid) == receipt_amount)
                    && self
                        .withdraw(i64::from(amount), || Some((paid, ())))
                        .is_some() =>
            {
                self.transfer = Transfer::Idle;
                let (paid, rest) = (i64::from(paid), self.safe > 0);
                if buckme {
                    Line::Paid { paid, rest }
                } else {
                    Line::PaidBank { paid, rest }
                }
            }
            crate::pay::Outcome::Refused => {
                self.transfer = Transfer::Idle;
                Line::Kept(Kept::DepositRefused)
            }
            _ => {
                if let Transfer::Pending(r) = &mut self.transfer {
                    if r.held {
                        return None;
                    }
                    r.held = true;
                }
                Line::Held
            }
        };
        Some(text)
    }

    /// Lines of the mod's state file: the deeds (`h`), v7's `e island safe`, `e courier` and
    /// `e transfer`.
    pub fn save_lines(&self, empire_names: &[&'static str; COUNT]) -> Vec<String> {
        let mut v = self.deeds.lines();
        if self.safe > 0 {
            v.push(format!("e island safe {}", self.safe));
        }
        match &self.transfer {
            Transfer::Pending(r) => v.push(format!("e transfer {}", r.record())),
            Transfer::Held => v.push("e transfer held".into()),
            Transfer::Idle => {}
        }
        for (i, amount) in self.pending.iter().enumerate() {
            if *amount > 0 {
                v.push(format!(
                    "e courier op {} amount {amount} # {}",
                    i + 1,
                    empire_names[i]
                ));
            }
        }
        v
    }

    /// The state of the save loaded, and nothing else.
    pub fn restore(&mut self, lines: &[String]) {
        *self = Self::default();
        for line in lines {
            let w: Vec<&str> = line.split_whitespace().collect();
            let field = |name: &str| {
                w.iter()
                    .position(|x| *x == name)
                    .and_then(|i| w.get(i + 1))
                    .and_then(|v| v.parse::<i64>().ok())
            };
            match w.first() {
                Some(&"h") => {}
                Some(&"e") => match w.get(1) {
                    Some(&"island") => {
                        if let Some(safe) = field("safe").filter(|&v| v > 0) {
                            self.safe = safe;
                        }
                    }
                    Some(&"transfer") => {
                        self.transfer = match (&self.transfer, Receipt::parse(&w[2..])) {
                            (Transfer::Idle, Some(r)) => Transfer::Pending(r),
                            _ => Transfer::Held,
                        };
                    }
                    Some(&"courier") => {
                        let Some(i) = field("op")
                            .and_then(|n| usize::try_from(n.checked_sub(1)?).ok())
                            .filter(|&i| i < COUNT)
                        else {
                            continue;
                        };
                        // Even a damaged file must leave a summable batch.
                        if let Some(amount) =
                            field("amount").filter(|&v| v > 0 && v <= i64::MAX / COUNT as i64)
                        {
                            self.pending[i] = amount;
                        }
                    }
                    _ => {}
                },
                _ => {}
            }
        }
        if let Transfer::Pending(r) = &self.transfer
            && i64::from(r.amount) > self.safe
        {
            self.transfer = Transfer::Held;
        }
        self.deeds.restore(lines);
    }
}

/// What the host's bank does with a collection (shopvaultpay.rs `begin` and `poll`).
pub trait Bank {
    /// One native income request pinned to the account: `Paid` at once, or `Sent` with a
    /// receipt the host polls. Never a second destination after a refusal.
    fn credit(&mut self, amount: u32) -> Result<Payment, Line>;
    /// The receipt's answer from the save sampler's readings (shopvaultpay.rs `poll`).
    fn poll(&mut self, receipt: &Receipt) -> Option<crate::pay::Outcome>;
}

/// The ledger wallet as the bank: the BuckMe credit of the host's [Wallet] (`deposit`), which
/// needs an active stack and clamps to the account's room. Nothing is split over accounts.
impl<A: MuutatieAdapter> Bank for Wallet<A> {
    fn credit(&mut self, amount: u32) -> Result<Payment, Line> {
        if self.frozen() {
            return Err(Line::Held);
        }
        match self.deposit(u64::from(amount)) {
            Ok(tx) => Ok(Payment::Paid(tx.after.buckme - tx.before.buckme)),
            Err(Money::Full) => Err(Line::Kept(Kept::Full)),
            Err(Money::Inactive) => Err(Line::Kept(Kept::Unverified)),
            Err(Money::Uncertain) => Err(Line::Held),
            Err(_) => Err(Line::Kept(Kept::Unaccepted)),
        }
    }
    fn poll(&mut self, _receipt: &Receipt) -> Option<crate::pay::Outcome> {
        None
    }
}

/// The host's readings for one maker tick of the island.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub now: u64,
    pub me: crate::Entity,
    pub pos: Point,
    /// The save is restored.
    pub ready: bool,
    pub generation: u64,
    /// The gym's pieces are available this session.
    pub gym_ready: bool,
    /// A flight to the island is under way (shopair).
    pub air_active: bool,
    /// The script entity table, when it could be read.
    pub table: Option<(i32, u32)>,
    /// Other props still asked for.
    pub waiting: usize,
    /// The game offers a model as loot (shoprooms.rs `lootable`).
    pub lootable: &'a dyn Fn(u64) -> bool,
    pub peds: Peds<'a>,
    /// The maker's props, for the cash display's share of the table.
    pub props: &'a [Made],
    /// What the host reports made per site.
    pub made: &'a dyn Fn(u32) -> usize,
    /// The operations' spots, for the couriers' travel time.
    pub origins: &'a [Point; COUNT],
}

/// The host's readings for the collection prompt (the save sampler's thread).
#[derive(Clone, Copy)]
pub struct CollectSight<'a> {
    pub now: u64,
    pub me: crate::Entity,
    pub pos: Point,
    pub generation: u64,
    /// The save is restored and the inventory is the player's own.
    pub stable: bool,
    /// A business deposit is outstanding (business::daily_outstanding).
    pub business_busy: bool,
    /// A business clock runs (shopclock::standing), the phone is open, he is in a vehicle.
    pub clock_standing: bool,
    pub phone_open: bool,
    pub in_vehicle: bool,
    /// A held Y on the line offered last tick.
    pub y_down: bool,
    pub pressed: bool,
    /// His position, read on this thread (GET_ENTITY_COORDS).
    pub coords: &'a dyn Fn(crate::Entity) -> Point,
}

/// Panda Key: the deed, the order's ledger and everything that runs on the island.
#[derive(Clone, Debug, PartialEq)]
pub struct Island {
    /// The save this island is his in: a frame of another save is refused.
    pub owner: Owner,
    pub ledger: Ledger,
    pub clearing: Clearing,
    pub gym: Gym,
    pub guards: Team,
    pub piles: Piles,
    pub couriers: Service,
    pub visit: Visit,
    pub sites: Sites,
}

/// The keys whose made count the host reports each tick.
pub const SITED: [u32; 6] = [
    deed::MANSION,
    deed::HELIPAD,
    deed::DOCK,
    deed::GYM,
    couriers::SAFE_SITE,
    piles::SITE,
];

impl Default for Island {
    fn default() -> Self {
        Self::new(Owner {
            profile: 0,
            generation: 0,
            actor: [0; 2],
            inventory: 0,
        })
    }
}

impl Island {
    pub fn new(owner: Owner) -> Self {
        Self {
            owner,
            ..Self::empty()
        }
    }

    fn empty() -> Self {
        Self {
            owner: Owner {
                profile: 0,
                generation: 0,
                actor: [0; 2],
                inventory: 0,
            },
            ledger: Ledger::default(),
            clearing: Clearing::default(),
            gym: Gym::default(),
            guards: Team::default(),
            piles: Piles::default(),
            couriers: Service::default(),
            visit: Visit::default(),
            sites: Sites::default(),
        }
    }

    /// The state of the save loaded, and nothing else (the deeds, the safe and the order).
    pub fn restore(&mut self, owner: Owner, lines: &[String]) {
        self.ledger.restore(lines);
        self.owner = owner;
    }

    pub fn deeds(&self) -> Deeds {
        self.ledger.deeds
    }

    /// Whether the vault, the couriers and the bulk sale are unlocked.
    pub fn complete(&self, ready: bool) -> bool {
        deed::complete(ready, self.ledger.deeds)
    }

    /// A row of the phone, checked, charged once, then applied (shopentry.rs `buy_deed`
    /// for an island key). The deed is checked before payment and again before granting.
    #[allow(clippy::too_many_arguments)] // The phone row's own facts, none of them optional.
    pub fn buy<A: MuutatieAdapter>(
        &mut self,
        f: Frame,
        ready: bool,
        key: u32,
        prices: Prices,
        gym_ready: bool,
        cfg: &Config<'_>,
        wallet: &mut Wallet<A>,
    ) -> [Intent; 2] {
        let fail = |why| {
            [
                Intent::Status(Status::NotBought { key, why }),
                Intent::Offer(None),
            ]
        };
        if let Some(why) = deed::refusal(key, self.ledger.deeds, gym_ready) {
            return fail(why);
        }
        if f.owner != self.owner || f.owner.profile != wallet.profile() || !ready {
            return fail("Your save is not ready. Try again in a moment.");
        }
        let Some(price) = deed::price(self.ledger.deeds, key, cfg) else {
            return fail("Already yours.");
        };
        let price = if prices == Prices::Free {
            0
        } else {
            u32::try_from(price.max(0)).unwrap_or(u32::MAX)
        };
        if price > 0
            && let Err(why) = wallet.withdraw(price)
        {
            return fail(match why {
                Money::Short(_) => "Not enough money.",
                Money::Uncertain => "Check your cash before continuing. Reload your save.",
                _ => "Payment busy. Try again in a moment.",
            });
        }
        // The grant checks the deed again: nothing changed in between.
        if deed::refusal(key, self.ledger.deeds, gym_ready).is_some() || !self.ledger.deeds.buy(key)
        {
            return fail("Already yours.");
        }
        [
            Intent::Status(Status::Bought { key, paid: price }),
            Intent::RefreshMarkers,
        ]
    }

    /// The phone's "Sell all stock (-20%)" action (shopisland.rs `sell`).
    pub fn sell(&mut self, empire: &mut Empire, f: Frame, ready: bool, cfg: &Config<'_>) -> Intent {
        if !self.complete(ready) {
            return Intent::Status(Status::Incomplete);
        }
        match self.ledger.sell(empire, f, ready, cfg) {
            Ok(total) => Intent::Status(Status::Sold(total)),
            Err(why) => Intent::Status(Status::NotSold(why.text())),
        }
    }

    /// The owner's opt-in "Mark landing" / "Mark helipad" (shopisland.rs `mark`): a waypoint
    /// at the landing, never a move of the player. `None` (with the status pushed) when the
    /// land is not his; otherwise the target the host must read back.
    pub fn mark_request(&self, out: &mut Vec<Intent>) -> Option<Point> {
        if !self.ledger.deeds.owned(KEY) {
            out.push(Intent::Status(Status::BuyIslandFirst));
            return None;
        }
        let (target, _, _) = deed::landing(self.ledger.deeds.owned(deed::HELIPAD));
        out.push(Intent::Waypoint(target));
        Some(target)
    }

    /// The status once the host read the waypoint back (active, where); without the
    /// waypoint natives (`None`) the hint alone. v7 accepts a pin within 15 m of the target.
    pub fn mark_readback(&self, readback: Option<(bool, Point)>) -> Status {
        let pad = self.ledger.deeds.owned(deed::HELIPAD);
        let (target, _, _) = deed::landing(pad);
        deed::mark_status(
            pad,
            readback.is_some_and(|(active, at)| deed::marked(target, active, Some(at))),
        )
    }

    /// The phone's rows and the land row's lines (shopisland.rs `live`).
    pub fn rows(
        &self,
        ready: bool,
        gym_ready: bool,
        empire: &Empire,
        cfg: &Config<'_>,
    ) -> ([deed::Row; 8], Vec<deed::RowLine>) {
        let view = self.ledger.view(empire, cfg, 0, true);
        deed::rows(ready, gym_ready, self.ledger.deeds, view)
    }

    /// One maker tick: the clearing and its installations, the gym, the vault, the cash
    /// display, the couriers and the patrol. A deposit is applied to the ledger here.
    #[allow(clippy::too_many_arguments)]
    pub fn tick(
        &mut self,
        s: &Sight<'_>,
        empire: &Empire,
        cfg: &Config<'_>,
        maker: &mut dyn PedMaker,
        out: &mut Vec<Intent>,
    ) {
        for key in SITED {
            let made = (s.made)(key);
            self.sites.report(key, made);
        }
        let deeds = self.ledger.deeds;
        self.clearing.tick(
            &ClearSight {
                now: s.now,
                pos: s.pos,
                ready: s.ready,
                deeds,
                air_active: s.air_active,
            },
            &mut self.sites,
            out,
        );
        self.gym.tick(
            s.now,
            s.pos,
            self.clearing.interior,
            s.gym_ready && s.ready && deeds.owned(deed::GYM),
            s.generation,
            s.peds.ground,
            &mut self.sites,
        );
        let complete = self.complete(s.ready);
        let view = self.ledger.view(empire, cfg, s.generation, s.ready);
        let deposit = self.couriers.tick(
            &CourierSight {
                now: s.now,
                me: s.me,
                pos: s.pos,
                generation: s.generation,
                deeds,
                peds: s.peds,
                table: s.table,
                lootable: (s.lootable)(couriers::bag_key()),
                mansion_made: self.sites.made(deed::MANSION),
                origins: s.origins,
            },
            view,
            &self.piles,
            maker,
            &mut self.sites,
            out,
        );
        if let Some((op, amount, generation)) = deposit
            && generation == s.generation
        {
            self.ledger.deliver(op, amount);
            out.push(Intent::RefreshMarkers);
        }
        let safe_ready = self.couriers.safe_ready(s.generation);
        let active = safe_ready && complete && crate::dist(s.pos, couriers::SAFE) < piles::NEAR;
        let balance = view.map_or(0, |v| v.safe);
        let room = piles::space(s.table, s.props, s.now, self.couriers.occupied_slots());
        self.piles.tick(
            s.now,
            active,
            balance,
            self.clearing.interior,
            room,
            s.props,
            &mut self.sites,
            s.lootable,
        );
        self.guards.tick(
            &GuardSight {
                now: s.now,
                me: s.me,
                pos: s.pos,
                ready: s.ready,
                security: deeds.owned(deed::SECURITY),
                generation: s.generation,
                peds: s.peds,
            },
            maker,
            s.table,
            s.waiting,
            out,
        );
    }

    /// Every script frame: the carried duffel follows the porter's hand.
    pub fn frame(
        &mut self,
        frame: u32,
        now: u64,
        generation: u64,
        peds: &Peds<'_>,
        out: &mut Vec<Intent>,
    ) {
        self.couriers.frame(frame, now, generation, peds, out);
    }

    /// The collection prompt (shopislandcollect.rs `prompt`): true while counting.
    pub fn prompt(
        &mut self,
        s: &CollectSight<'_>,
        empire: &Empire,
        cfg: &Config<'_>,
        out: &mut Vec<Intent>,
    ) -> bool {
        let nearby = s
            .stable
            .then(|| {
                if !available(
                    self.couriers.safe_ready(s.generation),
                    self.complete(true),
                    s.clock_standing,
                    s.phone_open,
                ) || s.in_vehicle
                {
                    return None;
                }
                distance((s.coords)(s.me))
            })
            .flatten();
        let Some(d) = nearby else {
            // v7 drops the whole visit: every line it showed is withdrawn.
            if self.visit != Visit::default() {
                out.push(Intent::Offer(None));
                self.visit = Visit::default();
            }
            return false;
        };
        let Some(view) = self.ledger.view(empire, cfg, s.generation, s.stable) else {
            out.push(Intent::Offer(None));
            return false;
        };
        let line = self.visit.line(&view, s.now, s.y_down, s.pressed);
        out.push(Intent::Offer(Some((d, line))));
        self.visit.counting()
    }

    /// Under the save guard after the idle sample (shopislandcollect.rs `deposit`): the
    /// amount the hold took goes to the bank once; the line says what happened.
    pub fn deposit(
        &mut self,
        s: &CollectSight<'_>,
        bank: &mut impl Bank,
        out: &mut Vec<Intent>,
    ) -> bool {
        let Some(amount) = self.visit.take(s.generation, s.now) else {
            return false;
        };
        let mut show = |visit: &mut Visit, line: Line| {
            visit.notice(line, s.now, s.generation);
            out.push(Intent::Offer(Some((0.0, line))));
        };
        if !available(
            self.couriers.safe_ready(s.generation),
            self.complete(true),
            s.clock_standing,
            s.phone_open,
        ) {
            return false;
        }
        if s.business_busy {
            show(&mut self.visit, Line::BusinessBusy);
            return false;
        }
        let paid = self.ledger.collect(amount, s.stable, bank);
        let line = match paid {
            Ok(Payment::Paid(paid)) => {
                let paid = i64::from(paid);
                Line::Paid {
                    paid,
                    rest: paid < amount,
                }
            }
            Ok(Payment::Sent(_)) => {
                self.visit.wait_for_bank(s.now, s.generation);
                out.push(Intent::Offer(Some((0.0, Line::Waiting))));
                return false;
            }
            Err(line) => line,
        };
        show(&mut self.visit, line);
        matches!(line, Line::Paid { .. })
    }

    /// The answer to a sent receipt (shopempire.rs `island_settle`), whenever the sampler runs.
    pub fn settle(&mut self, bank: &mut impl Bank, now: u64, generation: u64) -> Option<Line> {
        let Transfer::Pending(r) = &self.ledger.transfer else {
            return None;
        };
        let receipt = r.clone();
        let result = bank.poll(&receipt)?;
        let line = self.ledger.settle(result)?;
        self.visit.notice(line, now, generation);
        Some(line)
    }
}
