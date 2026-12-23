#![allow(dead_code)]

use pandamart_bribes::*;
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Funds, MuutatieAdapter, Prices, TestFunds, Wallet};

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};
pub const RICH: u32 = 1_000_000;
/// A marker 1 km north of the start.
pub const MARKER: Point = [0.0, 1000.0, 0.0];

#[derive(Default)]
pub struct Road(pub Vec<Vehicle>);
impl TrafficAdapter for Road {
    fn vehicle(&mut self, index: usize) -> Option<Vehicle> {
        self.0.get(index).copied()
    }
}

pub fn car(n: u64, pos: Point) -> Vehicle {
    let driver = Occupant {
        ped: [100 + n, 1],
        player: false,
        mission: false,
    };
    Vehicle {
        car: [n, 1],
        pos,
        mission: false,
        seats: [Some(driver), None, None, None],
    }
}

/// A host that applies the ceiling intents unless `deaf`.
pub struct Rig<A: MuutatieAdapter = TestFunds> {
    pub bribes: Bribes,
    pub wallet: Wallet<A>,
    pub cfg: Config<'static>,
    pub road: Road,
    pub out: Vec<Intent>,
    pub sight: Sight,
    pub prices: Prices,
    pub deaf: bool,
}

pub fn config(text: &str) -> Config<'static> {
    let catalog: &'static Catalog<'static> = Box::leak(Box::new(Catalog::bundled()));
    let mut cfg = Config::new(catalog);
    cfg.parse(text, &mut |_| {});
    cfg
}

pub fn funded(cash: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme: 0 }).unwrap()
}

pub fn rig<A: MuutatieAdapter>(wallet: Wallet<A>) -> Rig<A> {
    Rig {
        bribes: Bribes::new(OWNER),
        wallet,
        cfg: config(""),
        road: Road::default(),
        out: Vec::new(),
        sight: Sight {
            frame: Frame {
                owner: OWNER,
                ms: 1_000,
            },
            ready: true,
            pos: [0.0; 3],
            vehicle: None,
            heading: None,
            stars: 0,
            max_wanted: Some(5),
            mission: false,
            waypoint: Some(MARKER),
            asked: None,
        },
        prices: Prices::Normal,
        deaf: false,
    }
}

pub fn rich() -> Rig {
    rig(funded(RICH))
}

impl<A: MuutatieAdapter> Rig<A> {
    pub fn tick(&mut self) -> &[Intent] {
        self.bribes.tick(
            &self.sight,
            self.prices,
            &self.cfg,
            &mut self.wallet,
            &mut self.road,
            &mut self.out,
        );
        self.sight.asked = None;
        for intent in &self.out {
            match *intent {
                Intent::Hold { .. } if !self.deaf => self.sight.max_wanted = Some(0),
                Intent::Release { ceiling } if !self.deaf => self.sight.max_wanted = Some(ceiling),
                Intent::ClearWanted => self.sight.stars = 0,
                _ => {}
            }
        }
        &self.out
    }
    pub fn after(&mut self, ms: u64) -> &[Intent] {
        self.sight.frame.ms += ms;
        self.tick()
    }
    pub fn ask(&mut self, action: Action) -> &[Intent] {
        self.sight.asked = Some(action);
        self.after(1)
    }
    pub fn refused(&mut self, action: Action) -> Refusal {
        let cash = self.wallet.funds().cash;
        let why = self.ask(action).iter().find_map(|i| match *i {
            Intent::Status(Notice::Refused { why, .. }) => Some(why),
            _ => None,
        });
        assert_eq!(self.wallet.funds().cash, cash, "a refusal costs nothing");
        why.expect("refused")
    }
    pub fn spent(&self) -> u32 {
        RICH - self.wallet.funds().cash
    }
}
