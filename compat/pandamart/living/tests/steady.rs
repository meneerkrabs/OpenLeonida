//! Four thousand steady ticks of every living core allocate nothing: at home with five
//! animals standing, a weight held, the wardrobe's chooser open and a gain already taken
//! today. The host's buffers are reserved once.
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
use pandamart_homes::fixture::Fixtures;
use pandamart_homes::way::{STAR_POINT, VICE_SEVEN_CONDO};
use pandamart_living::fitness::{self, Fitness, Outcome};
use pandamart_living::gym::{self, Gym, Made, Motion, Piece};
use pandamart_living::wardrobe::{self, Wardrobe};
use pandamart_living::{Intent, pets};
use pandamart_vehicles::model_key;
use pandamart_wallet::Wallet;

#[test]
fn four_thousand_steady_ticks_do_not_allocate() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut h = Home::new(STAR_POINT, &[0, 1, 2, 3, 4]);
    h.run(100);
    assert_eq!(h.standing().len(), 5);

    let mut fit = Fitness::default();
    let train = fitness::Sight {
        player: 0x072B_3FF4,
        epoch: 86_400,
        rank: 10,
        paired: 10,
    };
    fit.train(&cfg, train, &mut Vec::new());

    let bell = Piece {
        model: model_key(gym::PIECES[0]),
        at: [0.0; 3],
        entity: [5, 5],
    };
    let props = [Made {
        piece: bell,
        room: 1,
    }];
    let mut gym_core = Gym::default();
    gym_core.refresh(ME, bell.at, &[bell], 0);
    gym_core.request(1, bell.model, bell.at, 1);
    gym_core.offer(1, false, 2);
    gym_core.take(1, [0; 2], 3);
    let mut motion = Motion::default();
    let hands = gym::Sight {
        exists: true,
        attached: false,
        player_exists: true,
        at: bell.at,
        degrees: [0.0; 3],
        collision: false,
        hands: Some([[-0.1, 0.0, 0.24], [0.1, 0.0, 0.24]]),
    };

    let mut fixtures = Fixtures::default();
    fixtures.set(VICE_SEVEN_CONDO, "wardrobe", true);
    let (back, heading) = fixtures.wardrobe_at(VICE_SEVEN_CONDO).unwrap();
    let (s, c) = heading.to_radians().sin_cos();
    let closet = [0x8000_0000, 0, 0, 1];
    let items = [wardrobe::JASON_BODY, 0x6042_df35].map(|id| wardrobe::Item {
        id,
        guid: [0x8000_0000, 0, 1, id],
        parent: closet,
        count: 1,
        slot: 1,
        category: wardrobe::WEARABLE,
        worn: Some(false),
    });
    let closets = [wardrobe::Closet {
        guid: closet,
        items: &items,
    }];
    let mut closet_core = Wardrobe::default();

    let mut shop = pets::Pets::default();
    let mut shop_fixtures = Fixtures::default();
    let mut wallet = Wallet::new(1);
    let owned = |_: u32| true;
    let order = pets::Sight {
        ready: true,
        generation: 1,
        owned: &owned,
        care_ready: true,
        free: false,
    };

    let mut out: Vec<Intent> = Vec::with_capacity(256);
    let mut tick = |i: u64, h: &mut Home, out: &mut Vec<Intent>| {
        out.clear();
        h.tick(out);
        let now = 100 + i * 100;
        gym_core.refresh(ME, bell.at, &[bell], now);
        let _ = motion.wants(&gym_core, &props);
        motion.frame(now, &gym_core, &props, &hands, out);
        assert_eq!(fit.train(&cfg, train, out), Some(Outcome::AlreadyToday));
        let sight = wardrobe::Sight {
            ped: ME,
            pos: [back[0] + s, back[1] - c, back[2] + 1.0],
            home: Some(VICE_SEVEN_CONDO),
            owned: true,
            fixtures: &fixtures,
            on_foot: true,
            prop_there: true,
            targeted: false,
            notice_up: false,
            pressed: i == 0,
            // Keep browsing so the chooser stays open.
            chooser: [false, i.is_multiple_of(100), false, false],
            inventory: 1,
            character: 0x072b_3ff4,
            model: 0,
            generation: 1,
            closets: &closets,
            equip_ready: true,
            helpers_ready: true,
            component: false,
        };
        closet_core.tick(now, &sight, out);
        assert!(closet_core.is_open());
        let served = shop.tick(&cfg, &order, &mut wallet, &mut shop_fixtures);
        assert_eq!(served, None);
    };
    // One warm-up lap reserves every buffer.
    for i in 0..400 {
        tick(i, &mut h, &mut out);
    }
    let before = ALLOCS.get();
    for i in 400..4400 {
        tick(i, &mut h, &mut out);
    }
    assert_eq!(ALLOCS.get() - before, 0, "allocation in a steady tick");
    assert!(out.iter().any(|i| matches!(i, Intent::PutWeight { .. })));
    assert_eq!(h.standing().len(), 5);
}
