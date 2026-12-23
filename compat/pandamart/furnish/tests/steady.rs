//! Four thousand steady ticks allocate nothing: the editor closed, browsing, the catalog,
//! and a preview being dragged in a house and in the mansion. Buffers warm up once.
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
use pandamart_furnish::{Input, Island, View, plan};
use pandamart_homes::way::VICE_SEVEN_CONDO;

/// Ticks a preview back and forth without growing the host's intent log.
fn run(w: &mut World, n: usize) {
    for i in 0..n {
        let push = if (i / 8) % 2 == 0 { 1.0 } else { -1.0 };
        w.log.clear();
        w.press(Input {
            movement: [push, 0.0],
            turn: push,
            ..Input::default()
        });
        assert!(w.furniture.view(&cfg()).is_some() || !w.furniture.active());
    }
}

fn idle(w: &mut World, n: usize) {
    for _ in 0..n {
        w.log.clear();
        w.step();
    }
}

fn measured(w: &mut World, n: usize, f: fn(&mut World, usize)) {
    f(w, 100);
    let before = ALLOCS.get();
    f(w, n);
    assert_eq!(ALLOCS.get() - before, 0, "allocation in a steady tick");
}

#[test]
fn four_thousand_steady_ticks_do_not_allocate() {
    let mut w = World::at(VICE_SEVEN_CONDO, 100_000);
    w.log.reserve(4096);
    idle(&mut w, 200);
    measured(&mut w, 800, idle);
    w.open();
    measured(&mut w, 800, idle);
    w.preview(11);
    measured(&mut w, 800, run);
    assert!(matches!(w.view(), View::Moving { .. }));
    w.press(back());
    measured(&mut w, 800, idle);
    assert!(matches!(w.view(), View::Catalog { .. }));

    let mut m = World::at(VICE_SEVEN_CONDO, 100_000);
    m.log.reserve(4096);
    m.island = Island {
        mansion_owned: true,
        mansion_loaded: true,
        ..Island::default()
    };
    m.home = pandamart_furnish::KEY;
    m.inside = None;
    m.room = None;
    m.player = [
        plan::ORIGIN[0] + 12.0,
        plan::ORIGIN[1],
        plan::ORIGIN[2] + 1.0,
    ];
    idle(&mut m, 200);
    assert_eq!(m.furniture.props().len(), plan::MAX_SLOTS);
    m.open();
    // Store the selected piece so there is room for one more.
    m.press(store());
    m.preview(11);
    measured(&mut m, 800, run);
}
