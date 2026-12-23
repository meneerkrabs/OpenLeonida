//! A kept road with traffic, the hold and the phone rows allocate nothing.
mod common;
use common::*;
use pandamart_bribes::*;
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
    let mut r = rich();
    r.road.0 = (1..=8)
        .map(|n| car(n, [0.0, 5.0 * n as f32, 0.0]))
        .collect();
    r.out.reserve(16);
    r.ask(Action::Road);
    let before = ALLOCS.get();
    for _ in 0..4000 {
        r.after(16);
        for a in [Action::Clear, Action::Look, Action::Road] {
            r.bribes.row(a, &r.sight, &r.cfg);
        }
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert!(r.bribes.holding());
}
