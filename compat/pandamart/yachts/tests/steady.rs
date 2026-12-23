//! Four thousand complete hire → Request → correction → crew → decor → drink cycles reuse their
//! storage: zero allocation requests after setup, like the garage fixture. Checkpoint text and
//! file I/O are outside the tick.
use std::alloc::{GlobalAlloc, Layout, System};
use std::cell::Cell;

struct Meter;
thread_local! {
    static ALLOCS: Cell<usize> = const { Cell::new(0) };
}

// SAFETY: transparent System forwarding. No allocation, logging or unwinding in the counter.
unsafe impl GlobalAlloc for Meter {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        ALLOCS.set(ALLOCS.get().wrapping_add(1));
        unsafe { System.alloc(layout) }
    }
    unsafe fn dealloc(&self, p: *mut u8, layout: Layout) {
        unsafe { System.dealloc(p, layout) }
    }
}
#[global_allocator]
static ALLOCATOR: Meter = Meter;

mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_vehicles::model_key;
use pandamart_wallet::LIMIT;
use pandamart_yachts::*;

const KEY: u32 = YACHTS[0].key;
const HULL: Entity = [1, 2];

#[test]
fn four_thousand_cycles_do_not_allocate() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let berth = [BERTHS[0].boat[0], BERTHS[0].boat[1], 0.5];
    let aboard = YACHTS[0].on(berth, 0.0, YACHTS[0].board);
    let mates: [Entity; 3] = [[0x101, 1], [0x102, 2], [0x103, 3]];
    let made: Vec<(usize, Entity)> = (0..3).map(|r| (r, mates[r])).collect();
    let props: Vec<(usize, u64, Point, Entity)> = DECKS[0]
        .iter()
        .filter(|p| p.pack == 0)
        .map(|p| {
            (
                p.pack,
                model_key(p.model),
                YACHTS[0].on(berth, 0.0, [p.place[1], p.place[0], p.place[2]]),
                [0x200 + u64::from(p.place[1] as u8), 1],
            )
        })
        .collect();
    let near = [Sighted {
        handle: HULL,
        pose: Pose {
            at: berth,
            heading: 0.0,
        },
        entry: 1,
        model: YACHTS[0].model_key(),
        driver: Some(OWNER.actor),
    }];
    let far = [aboard[0] + 170.0, aboard[1], aboard[2]];
    let facts = Facts {
        wet: true,
        seats: 2,
        attached: false,
        occupied: false,
        speed: 0.0,
        solid: false,
        mission: true,
        population: DELIVERY_POPULATION,
    };
    let mut hired = Hired::new(OWNER);
    hired.observe(&[YACHTS[0].key]);
    let mut wallet = funded(LIMIT);
    let mut watch = Watch::default();
    let mut world = World::default();
    let mut out = Vec::with_capacity(64);
    let mut clear = |_: Point, _: f32| Some(1.2);

    // One warm-up cycle reserves every buffer.
    let mut cycle = |now: u64, role: usize, out: &mut Vec<Intent>| {
        hired.restore(&[]);
        hired.observe(&[YACHTS[0].key]);
        let k = key(0, role as u32);
        hired.ask(k, &cfg).unwrap();
        hired.pay(at(now), &cfg, &mut wallet).unwrap();
        hired.settle(at(now + 1)).unwrap().unwrap();
        hired.bits.crew[0] = 0b111;
        hired.bits.decks[0] = 0b001;
        watch.refresh(at(now + 2), [(ID, KEY, false)]);
        watch.refresh(at(now + 3), [(ID, KEY, true)]);
        watch.phone(at(now + 4), aboard, Screen::MyVehicles, &[(ID, KEY)], 0);
        watch.phone(at(now + 5), aboard, Screen::MyVehicles, &[(ID, KEY)], 0);
        watch.phone(at(now + 6), aboard, Screen::Away, &[], now + 5);
        for (i, ms) in [7u64, 8, 9].into_iter().enumerate() {
            let c = watch.poll(&mut Polling {
                f: at(now + ms),
                ready: true,
                order: (ID, KEY),
                hull: HULL,
                player: aboard,
                pos: berth,
                facts,
                near: &[],
                clear: &mut clear,
            });
            if i == 1 {
                assert_eq!(
                    c,
                    Correction::Left {
                        yacht: Some(0),
                        collect: true
                    }
                );
            }
        }
        let poses = [
            (HULL, near[0].pose),
            (mates[0], near[0].pose),
            (mates[1], near[0].pose),
            (mates[2], near[0].pose),
        ];
        let sight = Sight {
            ready: true,
            maker: 1,
            me: OWNER.actor,
            player: aboard,
            near: &near,
            poses: &poses,
            made: &made,
            props: &props,
            spawn_allowed: true,
            pressed: true,
        };
        world.tick(at(now + 10), &hired, &sight, out);
        world.tick(at(now + 20), &hired, &sight, out);
        let away = Sight {
            player: far,
            ..sight
        };
        world.tick(at(now + 30), &hired, &away, out);
        world.tick(at(now + 40), &hired, &away, out);
    };
    cycle(0, 0, &mut out);
    cycle(100, 1, &mut out);
    let before = ALLOCS.get();
    for i in 0..4000u32 {
        out.clear();
        cycle(u64::from(i) * 100_000 + 1000, (i % 3) as usize, &mut out);
    }
    assert_eq!(ALLOCS.get() - before, 0, "allocation after setup");
    assert_eq!(wallet.log().len(), 64);
    assert_eq!(wallet.log().next_back().unwrap().number, 4002);
    assert!(hired.crew(0, 2) && hired.deck(0, 0));
}
