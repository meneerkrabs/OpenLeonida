//! One test process, one metered thread. Count allocations, not just net bytes.
use pandamart_core::{Catalog, Config};
use pandamart_ship::{Destination, Item, Point, Ship, Water};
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
