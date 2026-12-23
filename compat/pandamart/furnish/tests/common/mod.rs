#![allow(dead_code)]

use pandamart_core::{Catalog, Config};
use pandamart_furnish::props::Pool;
use pandamart_furnish::{
    Entity, Furniture, Input, Intent, Island, Point, Prop, Request, Sight, View,
};
use pandamart_homes::room::{Extra, table};
use pandamart_homes::way::{STAR_POINT, WAYS, way_of};
use pandamart_wallet::{Funds, Wallet};

/// The home the scripted tests furnish.
pub const HOME: u32 = STAR_POINT;

pub fn cfg() -> Config<'static> {
    static CATALOG: std::sync::OnceLock<Catalog<'static>> = std::sync::OnceLock::new();
    Config::new(CATALOG.get_or_init(Catalog::bundled))
}

pub fn room_of(home: u32) -> usize {
    table()
        .rooms
        .iter()
        .position(|r| r.home == Some(home))
        .unwrap()
}

#[derive(Clone, Copy)]
pub struct Entry {
    pub entity: Entity,
    pub prop: Prop,
    pub collision: bool,
}

/// A fake host: applies every intent and reports effects on the next step.
pub struct World {
    pub now: u64,
    pub home: u32,
    pub player: Point,
    pub inside: Option<u32>,
    pub room: Option<usize>,
    pub ready: bool,
    pub generation: u64,
    pub owned: bool,
    pub gym_busy: bool,
    pub gym_ready: bool,
    pub can_hide: bool,
    pub island: Island,
    pub extras: Vec<Extra>,
    pub floor: f32,
    pub blocked: bool,
    pub table: Option<(i32, u32)>,
    pub fail_models: bool,
    pub world: Vec<Entry>,
    pub made: Vec<(u32, Entity)>,
    pub next: u64,
    pub furniture: Furniture,
    pub wallet: Wallet,
    pub out: Vec<Intent>,
    pub log: Vec<Intent>,
}

impl World {
    pub fn new(cash: u32) -> Self {
        Self::at(HOME, cash)
    }

    /// Inside `home`, in the middle of its room.
    pub fn at(home: u32, cash: u32) -> Self {
        let i = way_of(home).unwrap();
        let inside = WAYS[i].inside();
        let room = &table().rooms[room_of(home)];
        // In the middle of the room, standing on its floor.
        let floor = inside[2] - 1.0;
        Self {
            now: 1000,
            home,
            player: [room.at[0], room.at[1], floor + 1.0],
            inside: Some(home),
            room: Some(room_of(home)),
            ready: true,
            generation: 1,
            owned: true,
            gym_busy: false,
            gym_ready: true,
            can_hide: true,
            island: Island::default(),
            extras: Vec::new(),
            floor,
            blocked: false,
            table: None,
            fail_models: false,
            world: Vec::new(),
            made: Vec::new(),
            next: 1,
            furniture: Furniture::default(),
            wallet: Wallet::funded(77, Funds { cash, buckme: 0 }).unwrap(),
            out: Vec::with_capacity(512),
            log: Vec::new(),
        }
    }

    pub fn cash(&self) -> u32 {
        self.wallet.funds().cash
    }

    pub fn entity(&self, e: Entity) -> Option<&Entry> {
        self.world.iter().find(|w| w.entity == e)
    }

    /// The world's props of one editor piece.
    pub fn piece(&self, id: u32) -> Vec<Entry> {
        self.furniture
            .props()
            .iter()
            .filter(|p| p.key.0 == id)
            .filter_map(|p| self.entity(p.entity).copied())
            .collect()
    }

    pub fn step_with(&mut self, input: Input, request: Option<Request>, ms: u64) {
        self.now += ms;
        self.out.clear();
        let config = cfg();
        let world = &self.world;
        let floor = self.floor;
        let blocked = self.blocked;
        let owned = self.owned;
        let exists = |e: Entity, m: u64| world.iter().any(|w| w.entity == e && w.prop.model == m);
        let ray = move |a: Point, _: Point| Some([a[0], a[1], floor]);
        let clear = move |_: Point, _: Point| !blocked;
        let ground = move |_: f32, _: f32| Some(floor);
        let owns = move |_: u32| owned;
        let sight = Sight {
            player: self.player,
            camera: 0.0,
            ready: self.ready,
            generation: self.generation,
            inside: self.inside,
            room: self.room,
            owned: &owns,
            extras: &self.extras,
            island: self.island,
            gym_ready: self.gym_ready,
            gym_busy: self.gym_busy,
            can_hide: self.can_hide,
            ray: &ray,
            clear: &clear,
            ground: &ground,
            pool: Pool {
                exists: &exists,
                made: &self.made,
                faulted: &[],
                refused: &[],
                table: self.table,
            },
        };
        self.furniture.tick(
            self.now,
            &sight,
            input,
            request,
            &config,
            &mut self.wallet,
            &mut self.out,
        );
        self.made.clear();
        let out = std::mem::take(&mut self.out);
        for &intent in &out {
            match intent {
                Intent::AskProp { id, prop } => {
                    let entity = if self.fail_models {
                        [0; 2]
                    } else {
                        self.next += 1;
                        let entity = [self.next, 1];
                        self.world.push(Entry {
                            entity,
                            prop,
                            collision: true,
                        });
                        entity
                    };
                    self.made.push((id, entity));
                }
                Intent::DeleteProp(e) => self.world.retain(|w| w.entity != e),
                Intent::PropCollision(e, on) => self.edit(e, |w| w.collision = on),
                Intent::MoveProp(e, at) => self.edit(e, |w| w.prop.at = at),
                Intent::TurnProp {
                    entity,
                    tilt,
                    heading,
                } => self.edit(entity, |w| {
                    w.prop.tilt = tilt;
                    w.prop.heading = heading;
                }),
                _ => {}
            }
        }
        self.log.extend_from_slice(&out);
        self.out = out;
    }

    fn edit(&mut self, e: Entity, f: impl FnOnce(&mut Entry)) {
        if let Some(w) = self.world.iter_mut().find(|w| w.entity == e) {
            f(w);
        }
    }

    pub fn step(&mut self) {
        self.step_with(Input::default(), None, 100);
    }

    pub fn press(&mut self, input: Input) {
        self.step_with(input, None, 100);
    }

    pub fn run(&mut self, n: usize) {
        for _ in 0..n {
            self.step();
        }
    }

    pub fn open(&mut self) {
        let request = Request {
            home: self.home,
            product: None,
        };
        self.step_with(Input::default(), Some(request), 100);
        assert!(self.furniture.active());
    }

    pub fn view(&self) -> View {
        self.furniture.view(&cfg()).unwrap()
    }

    /// Open the catalog on `kind` and preview it until ready.
    pub fn preview(&mut self, kind: u16) {
        self.press(Input {
            catalog: true,
            ..Input::default()
        });
        loop {
            match self.view() {
                View::Catalog { kind: k, .. } if k == kind => break,
                View::Catalog { kind: k, .. } => self.press(Input {
                    select: i32::from(kind) - i32::from(k),
                    ..Input::default()
                }),
                other => panic!("{other:?}"),
            }
        }
        self.press(accept());
        self.settle();
    }

    /// Wait until the preview reports ready.
    pub fn settle(&mut self) {
        for _ in 0..200 {
            if matches!(self.view(), View::Moving { ready: true, .. }) {
                return;
            }
            self.step();
        }
        panic!("never ready: {:?}", self.view());
    }

    pub fn moving(&self) -> (u32, Point, f32, Option<u32>, Option<&'static str>) {
        match self.view() {
            View::Moving {
                id,
                at,
                heading,
                price,
                error,
                ..
            } => (id, at, heading, price, error),
            other => panic!("not moving: {other:?}"),
        }
    }
}

pub fn accept() -> Input {
    Input {
        accept: true,
        ..Input::default()
    }
}
pub fn back() -> Input {
    Input {
        back: true,
        ..Input::default()
    }
}
pub fn store() -> Input {
    Input {
        store: true,
        ..Input::default()
    }
}
pub fn reset() -> Input {
    Input {
        reset: true,
        ..Input::default()
    }
}
