//! Scenery, gym, vault, patrol, couriers and the prompt allocate nothing in a steady tick.
mod common;
use common::*;
use pandamart_island::*;
use std::alloc::{GlobalAlloc, Layout, System};
use std::cell::Cell;
use std::rc::Rc;

struct Meter;
thread_local! {
    static ALLOCS: Cell<usize> = const { Cell::new(0) };
}

// SAFETY: transparent System forwarding; the const, non-dropping TLS counter cannot unwind.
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

#[test]
fn four_thousand_frames_of_a_loaded_island_do_not_allocate() {
    let mut r = tycoon();
    r.island();
    r.stock(1);
    r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg);
    // A full safe keeps the cash display as it is: a delivery then adds no bundles. (A new
    // tier of bundles is a new layout, which the core allocates once.)
    r.island.ledger.safe = 50_000_000;
    // Everything made, and a porter walking with his duffel while the patrol passes.
    r.run(deed::SITE, 8_000, 100);
    let start = r.ms;
    while r.ms < start + 20_000 && r.island.couriers.trip.is_none() {
        r.tick(HALL);
        r.frame(16);
    }
    for _ in 0..400 {
        r.tick(HALL);
        r.frame(16);
    }
    let trip = r.island.couriers.trip.clone().expect("a porter is out");
    assert!(
        trip.bag != [0; 2]
            && trip.ped != [0; 2]
            && trip.request.is_none()
            && trip.bag_request.is_none()
    );
    assert_eq!(r.island.guards.members.iter().flatten().count(), 3);
    // The host's own buffers: the intents out and the world's log.
    let mut out: Vec<Intent> = Vec::with_capacity(256);
    r.world.log.reserve(200_000);
    let mut prompts: Vec<Intent> = Vec::with_capacity(16);
    let origin = r.origin;
    let made: Vec<(u32, usize)> = r
        .island
        .sites
        .all()
        .iter()
        .map(|s| (s.key, s.made))
        .collect();
    let report = move |key: u32| made.iter().find(|x| x.0 == key).map_or(0, |x| x.1);
    let loot = |_: u64| false;
    // The player exists before counting: inserting him is the host's own allocation.
    let me = r.world.me();
    r.world.put_player(me, HALL);
    let before = ALLOCS.get();
    let mut frames = 0;
    for i in 0..4_000_u32 {
        let Rig {
            island,
            empire,
            cfg,
            world,
            ..
        } = &mut r;
        world.now += 16;
        let (made_rc, hand, ground) = (Rc::clone(&world.made), world.hand, world.ground);
        with_peds(made_rc, hand, ground, |peds| {
            let s = Sight {
                now: world.now,
                me: world.me(),
                pos: HALL,
                ready: true,
                generation: OWNER.generation,
                gym_ready: true,
                air_active: false,
                table: world.table,
                waiting: 0,
                lootable: &loot,
                peds,
                props: &[],
                made: &report,
                origins: &origin,
            };
            if i % 5 == 0 {
                // Every fifth frame a maker tick.
                island.tick(&s, empire, cfg, world, &mut out);
            }
            island.frame(i + 1, world.now, OWNER.generation, &peds, &mut out);
        });
        world.apply(&out);
        out.clear();
        if i % 25 == 0 {
            let me = world.me();
            world.put_player(me, HALL);
            let (made_rc, hand, ground) = (Rc::clone(&world.made), world.hand, world.ground);
            with_peds(made_rc, hand, ground, |peds| {
                let s = CollectSight {
                    now: world.now,
                    me,
                    pos: HALL,
                    generation: OWNER.generation,
                    stable: true,
                    business_busy: false,
                    clock_standing: false,
                    phone_open: false,
                    in_vehicle: false,
                    y_down: false,
                    pressed: false,
                    coords: peds.coords,
                };
                island.prompt(&s, empire, cfg, &mut prompts);
            });
            prompts.clear();
        }
        frames += 1;
    }
    let grown = ALLOCS.get() - before;
    assert_eq!(grown, 0, "{frames} frames allocated {grown} times");
    assert!(r.island.couriers.trip.is_some());
    assert!(r.world.log.len() < 200_000);
}
