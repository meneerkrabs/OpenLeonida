//! Following, riding, fighting and the wage check allocate nothing.
mod common;
use common::*;
use std::alloc::{GlobalAlloc, Layout, System};
use std::cell::Cell;

struct Meter;
thread_local! { static ALLOCS: Cell<usize> = const { Cell::new(0) }; }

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
fn four_thousand_ticks_do_not_allocate() {
    let mut r = rig(200_000);
    for t in 0..3 {
        r.hire(t).unwrap();
    }
    r.run(5_000);
    let foe = r.world.ped([200, 1], [20.0, 10.0, 5.0]);
    r.world.people = vec![foe];
    r.world.fights.insert((foe, Some(ME)));
    r.log.reserve(100_000);
    let before = ALLOCS.get();
    for i in 0..4000 {
        if i % 200 == 0 {
            let car = (i % 400 == 0).then_some(CAR);
            r.world.me().car = car;
        }
        r.epoch += 60;
        r.step();
        r.wages();
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert_eq!(r.peds().len(), 3);
    assert!(r.guards.paid_day() > 100);
}
