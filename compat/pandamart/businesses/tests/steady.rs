//! Standing at a storefront with all deeds owned allocates nothing.
use pandamart_businesses::*;
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Funds, Prices, Wallet};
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
fn four_thousand_ticks_with_paydays_and_collections_do_not_allocate() {
    let owner = Owner {
        profile: 77,
        generation: 1,
        actor: [7, 9],
        inventory: 1,
    };
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut wallet = Wallet::funded(77, Funds { cash: 0, buckme: 1 }).unwrap();
    for s in &STORES {
        wallet.buy(&cfg, setting(s.price), Prices::Free, 1).unwrap();
    }
    let mut books = Books::new(owner);
    let mut out = Vec::with_capacity(8);
    let spot = STORES[0].spot;
    let before = ALLOCS.get();
    let (mut paydays, mut collected) = (0, 0);
    for i in 0..4000u64 {
        let sight = Sight {
            frame: Frame { owner, ms: i * 100 },
            epoch: 2 + i as i64 * 3600,
            pos: [spot[0], spot[1], spot[2]],
            in_vehicle: false,
            in_world: true,
            ready: true,
            mission: false,
            cutscene: false,
            pressed: i % 97 == 0,
        };
        books.tick(&sight, &cfg, &mut wallet, &mut out);
        for o in &out {
            match o {
                Intent::Status(Notice::Paid { .. }) => paydays += 1,
                Intent::Offer(Some((_, Line::Collected { .. }))) => collected += 1,
                _ => {}
            }
        }
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert!(paydays > 100 && collected > 0, "{paydays} {collected}");
}
