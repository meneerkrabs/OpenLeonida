#![allow(dead_code)]

use pandamart_core::{Catalog, Config};
use pandamart_empire::*;
use pandamart_wallet::{Funds, MuutatieAdapter, Prices, TestFunds, Wallet};

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};
pub const DAY: i64 = 86_400;
pub const T0: i64 = 100 * DAY;
pub const AWAY: Point = [0.0, 0.0, 0.0];
pub const BAG: Bag = [1, 2, 3, 4];

pub fn at(ms: u64) -> Frame {
    Frame { owner: OWNER, ms }
}
pub fn op_spot(i: usize) -> Point {
    let s = OPS[i].spot;
    [s[0], s[1], s[2]]
}
pub fn pile_spot(i: usize) -> Point {
    let o = &OPS[i];
    [o.spot[0] + o.offset[0], o.spot[1] + o.offset[1], o.spot[2]]
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Asked {
    Give,
    Move,
    Add(u32, u32),
    Remove(u32, u32),
}

/// The fake inventory: requests take effect when polled, unless told otherwise.
#[derive(Default)]
pub struct Pockets {
    pub bag: bool,
    pub stray: Option<[u32; COUNT]>,
    pub counts: [u32; COUNT],
    pub log: Vec<Asked>,
    pub pending: bool,
    pub refuse: bool,
    /// The most one add puts in, and the most one remove takes from a stack.
    pub room: Option<u32>,
    pub stack: Option<u32>,
    open: Option<(u64, Asked)>,
    next: u64,
}

fn index(item: u32) -> usize {
    OPS.iter().position(|o| o.item == item).unwrap()
}

impl Pockets {
    fn send(&mut self, asked: Asked) -> Option<Request> {
        assert!(self.open.is_none(), "one request at a time");
        self.next += 1;
        self.open = Some((self.next, asked));
        self.log.push(asked);
        Some(self.next)
    }
}

impl BagAdapter for Pockets {
    fn carried(&mut self, item: u32) -> u32 {
        if self.bag {
            self.counts[index(item)]
        } else {
            0
        }
    }
    fn has_bag(&mut self) -> bool {
        self.bag
    }
    fn stray_bag(&mut self, holding: Option<u32>) -> Option<Bag> {
        let held = self.stray?;
        holding
            .is_none_or(|item| held[index(item)] > 0)
            .then_some(BAG)
    }
    fn give_bag(&mut self) -> Option<Request> {
        self.send(Asked::Give)
    }
    fn move_bag(&mut self, bag: Bag) -> Option<Request> {
        assert_eq!(bag, BAG);
        self.send(Asked::Move)
    }
    fn add(&mut self, item: u32, units: u32) -> Option<Request> {
        self.send(Asked::Add(item, units))
    }
    fn remove(&mut self, item: u32, most: u32) -> Option<Request> {
        self.send(Asked::Remove(item, most))
    }
    fn poll(&mut self, request: Request) -> Poll {
        let (id, asked) = self.open.expect("a request is out");
        assert_eq!(id, request);
        if self.pending {
            return Poll::Pending;
        }
        self.open = None;
        if self.refuse {
            return Poll::Refused;
        }
        match asked {
            Asked::Give => self.bag = true,
            Asked::Move => {
                self.counts = self.stray.take().unwrap();
                self.bag = true;
            }
            Asked::Add(item, n) => {
                let i = index(item);
                let n = n.min(self.room.unwrap_or(n));
                self.counts[i] = (self.counts[i] + n).min(CARRY_MOST);
            }
            Asked::Remove(item, n) => {
                let i = index(item);
                let n = n.min(self.stack.unwrap_or(n)).min(self.counts[i]);
                self.counts[i] -= n;
            }
        }
        Poll::Done
    }
}

pub struct Rig<A: MuutatieAdapter = TestFunds> {
    pub empire: Empire,
    pub wallet: Wallet<A>,
    pub pockets: Pockets,
    pub catalog: &'static Catalog<'static>,
    pub cfg: Config<'static>,
    pub out: Vec<Intent>,
    pub seen: Vec<Intent>,
    pub ms: u64,
    pub epoch: i64,
}

pub fn rig<A: MuutatieAdapter>(wallet: Wallet<A>) -> Rig<A> {
    let catalog: &'static Catalog<'static> = Box::leak(Box::new(Catalog::bundled()));
    let mut cfg = Config::new(catalog);
    cfg.parse("heat_chance_percent=0", &mut |_| {});
    Rig {
        empire: Empire::new(OWNER),
        wallet,
        pockets: Pockets::default(),
        catalog,
        cfg,
        out: Vec::new(),
        seen: Vec::new(),
        ms: 0,
        epoch: T0,
    }
}

pub fn funded(cash: u32, buckme: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme }).unwrap()
}

/// A rich player who owns a business.
pub fn tycoon() -> Rig {
    let mut r = rig(funded(100_000_000, 0));
    r.business();
    r
}

impl<A: MuutatieAdapter> Rig<A> {
    pub fn business(&mut self) {
        self.wallet
            .buy(&self.cfg, "salon_belle_price", Prices::Free, 1)
            .unwrap();
    }
    pub fn buy(&mut self, op: usize, what: Purchase) -> Notice {
        let [first, _] = self.empire.buy(
            at(self.ms),
            true,
            op,
            what,
            Prices::Free,
            &self.cfg,
            &mut self.wallet,
        );
        let Intent::Status(n) = first else {
            panic!("{first:?}")
        };
        n
    }
    pub fn sight(&self, pos: Point) -> Sight {
        Sight {
            frame: at(self.ms),
            epoch: self.epoch,
            pos,
            in_vehicle: false,
            in_world: true,
            ready: true,
            dead: false,
            arrested: false,
            pressed: false,
        }
    }
    pub fn step(&mut self, s: Sight) -> &[Intent] {
        self.empire.tick(
            &s,
            &self.cfg,
            &mut self.wallet,
            &mut self.pockets,
            &mut self.out,
        );
        self.seen.extend_from_slice(&self.out);
        &self.out
    }
    /// One second on.
    pub fn go(&mut self, pos: Point) -> &[Intent] {
        self.ms += 1_000;
        self.step(self.sight(pos))
    }
    /// A held Y on the spot, after its line has shown, then the job's ticks.
    pub fn press(&mut self, pos: Point) {
        self.go(pos);
        self.ms += 100;
        let mut s = self.sight(pos);
        s.pressed = true;
        self.step(s);
        for _ in 0..40 {
            if !self.empire.busy() {
                break;
            }
            self.ms += 100;
            self.step(self.sight(pos));
        }
    }
    pub fn line(&self) -> Option<Line> {
        self.out.iter().rev().find_map(|i| match i {
            Intent::Offer(l) => Some(l.map(|x| x.1)),
            _ => None,
        })?
    }
    pub fn notices(&mut self) -> Vec<Notice> {
        self.seen
            .drain(..)
            .filter_map(|i| match i {
                Intent::Status(n) => Some(n),
                _ => None,
            })
            .collect()
    }
    /// Stock at `op` through supplies and in-game hours.
    pub fn stock(&mut self, op: usize, hours: i64) {
        if !self.empire.site(op).unwrap().owned {
            self.buy(op, Purchase::Site);
        }
        self.buy(op, Purchase::Supplies);
        self.go(AWAY);
        self.epoch += hours * 3600;
        self.go(AWAY);
    }
}
