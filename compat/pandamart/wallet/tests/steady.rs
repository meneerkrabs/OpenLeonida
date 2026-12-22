//! One test process, one metered thread. Count allocations, not just net bytes.
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Error, LOG, ORDERS, Prices, Wallet};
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

#[test]
fn four_thousand_trades_do_not_grow_the_log_or_allocate() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let start = ALLOCS.get();
    let mut wallet = Wallet::new(1);
    assert!(
        ALLOCS.get() > start,
        "meter must see the initial reservation"
    );
    let before = ALLOCS.get();
    for _ in 0..2000 {
        wallet.buy(&cfg, "cat", Prices::Normal, 1).unwrap();
        wallet.sell("cat").unwrap();
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert_eq!(wallet.funds().cash, 3000);
    assert_eq!(wallet.count("cat"), 0);
    assert_eq!(wallet.log().len(), LOG);
    assert_eq!(wallet.log().next().unwrap().number, 4001 - LOG as u64);
    assert_eq!(wallet.log().next_back().unwrap().number, 4000);
}

#[test]
fn capacity_refused_before_payment_and_space_reused() {
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    cfg.parse("banshee=1", &mut |_| {});
    let mut w = Wallet::new(1);
    for _ in 0..ORDERS {
        w.buy(&cfg, "banshee", Prices::Normal, 1).unwrap();
    }
    let before = w.funds();
    assert_eq!(w.buy(&cfg, "banshee", Prices::Normal, 1), Err(Error::Full));
    assert_eq!(w.funds(), before);
    assert_eq!(w.count("banshee"), ORDERS);
    assert_eq!(w.log().next_back().unwrap().number, ORDERS as u64);
    w.sell("banshee").unwrap();
    w.buy(&cfg, "banshee", Prices::Normal, 1).unwrap();
    assert_eq!(w.funds(), before);
}
