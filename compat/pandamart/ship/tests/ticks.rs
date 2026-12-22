//! Count allocation requests on each metered thread, not just net bytes.
use pandamart_core::{Catalog, Config};
use pandamart_ship::{Destination, Item, Planner, Point, Ship, Water, WaypointJob};
use std::alloc::{GlobalAlloc, Layout, System};
use std::cell::Cell;
use std::time::Duration;

struct Meter;
thread_local! { static ALLOCS: Cell<usize> = const { Cell::new(0) }; }

// SAFETY: transparent System forwarding. No allocation, logging or unwinding
// in the counter; the const, non-dropping TLS also works during teardown.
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
fn four_thousand_moving_ticks_do_not_allocate_or_accumulate_drift() {
    let catalog = Catalog::bundled();
    let prices = Config::new(&catalog);
    let deep = |_: Point| Water::Depth(10.);
    let launch = || {
        let mut s = Ship::new(15_000_000);
        s.buy(Item::Ship, &prices).unwrap();
        s.board().unwrap();
        let before = ALLOCS.get();
        s.sail(Destination::Keys, deep).unwrap();
        assert!(
            ALLOCS.get() > before,
            "planning is the meter's positive control"
        );
        s
    };
    let mut slow = launch();
    let mut fast = launch();
    let step = Duration::from_millis(100);
    let before = ALLOCS.get();
    for _ in 0..4000 {
        slow.tick(step, deep).unwrap();
    }
    let requests = ALLOCS.get() - before;
    assert_eq!(requests, 0);
    fast.tick(step * 4000, deep).unwrap();
    assert!(!slow.eta().is_zero());
    assert_eq!((slow.pose(), slow.eta()), (fast.pose(), fast.eta()));
}

// Model a single contiguous reservation after the rounded, header-inclusive
// footprint of the old search arrays. Canaries on both sides, no raw casts.
const ARENA: usize = 576 * 1024;
const OCCUPIED: usize = 289_376;
const PAYLOAD: usize = size_of::<Planner>() + size_of::<Ship>();
const HEADER: usize = 16;
const PADDING: usize = PAYLOAD.next_multiple_of(16) - PAYLOAD;
const FREE: usize = ARENA - OCCUPIED - HEADER - PAYLOAD - PADDING;

#[repr(C, align(16))]
struct Arena {
    occupied: [u8; OCCUPIED],
    header: [u8; HEADER],
    planner: Planner,
    ship: Ship,
    padding: [u8; PADDING],
    tail: [u8; FREE],
}

#[test]
fn four_thousand_planner_ticks_in_the_partly_occupied_arena() {
    // Leave room for debug/ASan copies of the 576 KiB *test fixture*.
    std::thread::Builder::new()
        .stack_size(8 * 1024 * 1024)
        .spawn(exercise_arena)
        .unwrap()
        .join()
        .unwrap();
}

fn exercise_arena() {
    assert_eq!(size_of::<Arena>(), ARENA);
    assert_eq!(std::mem::offset_of!(Arena, planner), OCCUPIED + HEADER);
    assert!(PAYLOAD + size_of::<WaypointJob>() < 32 * 1024);
    let mut arena = Arena {
        occupied: [0xa5; OCCUPIED],
        header: [0x33; HEADER],
        planner: Planner::default(),
        ship: Ship::new(15_000_000),
        padding: [0xcc; PADDING],
        tail: [0x5a; FREE],
    };
    let s = &mut arena.ship;
    s.buy(Item::Ship, &Config::new(&Catalog::bundled()))
        .unwrap();
    s.board().unwrap();
    let before = ALLOCS.get();
    drop(std::hint::black_box(Box::new(1)));
    assert!(ALLOCS.get() > before, "meter must see heap allocations");
    let mut ticks = 0;
    let mut completed = 0;
    let deep = |_: Point| Water::Depth(10.);
    let before = ALLOCS.get();
    while ticks < 4000 {
        let mut job = s
            .plan_waypoint(&mut arena.planner, Some([-2050., -5900.]))
            .unwrap();
        while ticks < 4000 {
            let prev = job.work();
            ticks += 1;
            let done = job.step(7, deep).unwrap();
            assert!(job.work() > prev);
            if done {
                assert_eq!(job.tiles(), 27);
                completed += 1;
                break;
            }
        }
    }
    assert!(completed > 1);
    assert_eq!(s.stop(), Some([-1950., -5950.]));
    s.tick(s.eta(), deep).unwrap();
    assert_eq!(s.pose().xy, [-1950., -5950.]);
    let requests = ALLOCS.get() - before;
    assert_eq!(requests, 0);
    assert!(arena.occupied.iter().all(|&b| b == 0xa5));
    assert!(arena.header.iter().all(|&b| b == 0x33));
    assert!(arena.padding.iter().all(|&b| b == 0xcc));
    assert!(arena.tail.iter().all(|&b| b == 0x5a));
    println!(
        "planner={} ship={} job={} arena={ARENA} occupied={OCCUPIED} tail={FREE} \
         ticks={ticks} completed={completed} allocations={requests}",
        size_of::<Planner>(),
        size_of::<Ship>(),
        size_of::<WaypointJob>()
    );
}
