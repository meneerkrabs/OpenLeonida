//! A kept road with traffic, a staffed fleet, the hold and the phone rows allocate nothing.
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
    {
        let mut w = r.world.borrow_mut();
        w.nodes = true;
        w.width = 100.0;
        w.patrols.push(Patrol {
            car: [900, 1],
            pos: [0.0, -200.0, 0.0],
            model: 7,
            law: true,
            mission: false,
            class: 18,
        });
        w.place([900, 1], Some([0.0, -200.0, 0.0]));
        w.ents.reserve(2048);
        w.gone.reserve(2048);
        w.effects.reserve(2048);
    }
    r.out.reserve(1024);
    // Staff the fleet, then drive north so posts roll forward and are recycled.
    r.ask(Action::Road);
    let ticks = r.until_staffed(600);
    assert!(ticks < 600, "staffed");
    r.sight.vehicle = Some([6, 1]);
    r.sight.heading = Some(0.0);
    let before = ALLOCS.get();
    for i in 0..4000 {
        if i % 50 == 0 {
            r.sight.pos[1] += 5.0;
        }
        r.after(16);
        for a in [Action::Clear, Action::Look, Action::Road] {
            r.bribes.row(a, &r.sight, &r.cfg);
        }
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert!(r.bribes.holding());
    assert!(!r.bribes.blocks().posts().is_empty());
    // The fleet rolled forward with him: posts now stand beyond the first survey's reach.
    assert!(
        r.bribes
            .blocks()
            .posts()
            .iter()
            .any(|p| p.spot.0[1] > 760.0),
        "{:?}",
        r.bribes
            .blocks()
            .posts()
            .iter()
            .map(|p| p.spot.0)
            .collect::<Vec<_>>()
    );
    // The end of the road allocates nothing either.
    let before = ALLOCS.get();
    r.sight.waypoint = None;
    r.after(16);
    for _ in 0..100 {
        r.after(16);
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert!(r.bribes.blocks().drained());
    assert!(!r.bribes.blocks().posts().iter().any(|p| p.complete()));
}
