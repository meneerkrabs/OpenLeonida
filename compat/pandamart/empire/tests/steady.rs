//! Production, carrying and standing at a buyer allocate nothing.
mod common;
use common::*;
use pandamart_empire::*;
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
    let mut r = tycoon();
    for op in 0..COUNT {
        r.buy(op, Purchase::Site);
        r.buy(op, Purchase::Supplies);
    }
    r.pockets.bag = true;
    r.pockets.counts[0] = 4;
    r.go(AWAY);
    r.out.reserve(32);
    let before = ALLOCS.get();
    for i in 0..4000 {
        r.ms += 250;
        r.epoch += 60;
        let pos = if i % 2 == 0 {
            BUYERS[0].spot
        } else {
            op_spot(1)
        };
        let s = r.sight(pos);
        r.empire
            .tick(&s, &r.cfg, &mut r.wallet, &mut r.pockets, &mut r.out);
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert!(r.empire.site(1).unwrap().stock > 0);
}
