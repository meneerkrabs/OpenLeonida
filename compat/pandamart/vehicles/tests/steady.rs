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

mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_vehicles::*;
use pandamart_wallet::LOG;

#[test]
fn four_thousand_complete_cycles_reuse_one_bay_and_do_not_allocate() {
    let cat = Catalog::bundled();
    let mut cfg = Config::new(&cat);
    cfg.parse("bmx=0", &mut |_| {});
    let model = quote(&cfg, "bmx", &title).unwrap().model;
    let start = ALLOCS.get();
    let mut g = fleet();
    assert!(
        ALLOCS.get() > start,
        "meter must see the initial reservation"
    );
    let before = ALLOCS.get();
    for i in 0..4000u32 {
        let now = u64::from(i) * 2000;
        let a = buy(&mut g, &cfg, now, 1000 + i);
        let page = g.valet(at(now + 1), a, true, None).unwrap();
        g.request(at(now + 2), page.ticket, a).unwrap();
        let live = Live {
            handle: [2, 4],
            inventory: OWNER.inventory,
            model,
            tie: a.guid,
        };
        g.delivered(at(now + 3), page.ticket, a.personal(), live)
            .unwrap();
        let obs = Sample {
            live,
            stolen: false,
            tracker: 0,
            parts: None,
        };
        assert!(
            g.register(at(now + 4), a.personal(), obs)
                .unwrap()
                .set_owned
        );
        assert_eq!(
            g.register(at(now + 5), a.personal(), obs).unwrap(),
            Actions::default()
        );
        assert!(
            g.review(at(now + 6), a.personal(), Contents::Empty)
                .is_err()
        );
        g.park(at(now + 7), a).unwrap();
        let t = g.review(at(now + 8), a, Contents::Empty).unwrap();
        let scan = Inspection {
            item: a,
            contents: Contents::Empty,
            on_page: true,
            nearby: Some(&[]),
            siblings: &[],
        };
        let cmd = g.confirm(at(now + 1508), t, scan).unwrap();
        assert_eq!(cmd.guid, a.guid);
        let gone = Readback {
            site: site(),
            remaining: &[],
            item_gone: true,
            trunk_gone: true,
            outcome: Outcome::Done,
        };
        assert!(!g.poll(at(now + 1509), t, gone).unwrap());
        assert!(g.poll(at(now + 1659), t, gone).unwrap());
        assert_eq!(g.wallet().count("bmx"), 0);
        assert_eq!(g.cars().len(), 0);
    }
    assert_eq!(ALLOCS.get() - before, 0);
    assert_eq!(g.wallet().log().len(), LOG);
    assert_eq!(g.wallet().log().next_back().unwrap().number, 8000);
}
