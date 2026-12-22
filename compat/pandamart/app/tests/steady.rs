// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
//! One test process, one metered thread. Count allocations, not just net bytes.
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Prices, Wallet};
use std::alloc::{GlobalAlloc, Layout, System};
use std::cell::Cell;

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

use pandamart_app::{pad::*, *};
#[derive(Default)]
struct Sink {
    asks: usize,
    pins: usize,
}
impl WaypointAdapter for Sink {
    fn set(&mut self, _: [f32; 3]) -> bool {
        self.pins += 1;
        true
    }
    fn active_xy(&self) -> Option<[f32; 2]> {
        Some([-466.6, 1231.9])
    }
}
impl Adapter for Sink {
    fn request(&mut self, r: Request) {
        assert_eq!(r.page, 0x5041_14ff);
        self.asks += 1;
    }
    fn release(&mut self, _: Owner) {}
}
#[test]
fn four_thousand_ticks_include_navigation_checkout_intents_and_gps() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut wallet = Wallet::new(1);
    wallet
        .buy(&cfg, "bayside_apartment", Prices::Free, 1)
        .unwrap();
    let before = ALLOCS.get();
    let s = Shop::new(&cfg, &wallet, Live::default());
    assert!(ALLOCS.get() > before, "meter sees snapshot construction");
    let mut app = App::default();
    let mut sink = Sink::default();
    let owner = Owner {
        profile: 1,
        generation: 3,
        grid: 7,
        token: 5,
    };
    let before = ALLOCS.get();
    let mut tick = |n: u64, event: Event, held: u16| {
        app.tick(
            &s,
            Frame {
                ms: 300 * n,
                owner,
                event,
                held,
            },
            &mut sink,
        );
        std::hint::black_box(app.counter(&s));
        if let Page::Item(k) = app.page() {
            std::hint::black_box(s.detail(k, app.free()).unwrap());
        }
    };
    tick(0, Event::Launch, OK);
    tick(1, Event::Focused, 0);
    tick(2, Event::Focused, RIGHT);
    tick(3, Event::Focused, 0);
    tick(4, Event::Focused, DOWN);
    let cycle = [OK, OK, DOWN, OK, OK, BACK, DOWN, OK, BACK, BACK];
    for n in 5..4000 {
        tick(
            n,
            Event::Focused,
            if n % 2 == 1 {
                0
            } else {
                cycle[((n - 6) / 2) as usize % cycle.len()]
            },
        );
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert!(sink.asks > 190 && sink.pins > 190);
    println!(
        "4000 ticks, 0 allocations; {} asks, {} pins. App {} B, Detail {} B",
        sink.asks,
        sink.pins,
        size_of::<App>(),
        size_of::<Detail>()
    );
}
