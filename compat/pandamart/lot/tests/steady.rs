//! Two thousand park → stream in → item rounds → stream out → stream in → take out →
//! aircraft request cycles reuse their storage: no allocation requests after warm-up.
//! Record text and file I/O are outside the tick.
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
use pandamart_lot::*;

struct Flat;
impl Apron for Flat {
    fn ground(&mut self, _: f32, _: f32, _: f32) -> Option<f32> {
        Some(PAD[2])
    }
    fn water(&mut self, _: [f32; 3]) -> Option<f32> {
        None
    }
    fn occupied(&mut self, _: [f32; 3], _: f32) -> Option<bool> {
        Some(false)
    }
    fn clear(&mut self, _: [f32; 3], _: [f32; 3]) -> bool {
        true
    }
}

#[test]
fn two_thousand_cycles_do_not_allocate() {
    let mut lot = owned(5);
    let mut dispatch = Dispatch::new(OWNER);
    let hangar = Hangar::restore("a fac10001 1 cb7d618d\n").unwrap();
    let (rec, bare) = (look(), stock());
    let mut out = Vec::with_capacity(256);
    let far = [500.0, 500.0, 2.0];
    let field = Field {
        me: OWNER.actor,
        player: PICKUP,
        able: true,
        deliverable: true,
        in_image: true,
        loaded: true,
        size: Some(([-3.0, -8.0, -1.0], [4.0, 4.0, 1.0])),
        spawn_allowed: true,
    };
    let mut job = 0;
    let mut cycle = |t: u64, out: &mut Vec<Intent>| {
        out.clear();
        park(&mut lot, t, CAR, &rec, out);
        let mut tick = |ms: u64, s: &Sight<'_>, out: &mut Vec<Intent>| {
            out.clear();
            lot.tick(at(t + ms), s, out).unwrap();
        };
        // Out of range, back, made and dressed again.
        tick(
            2000,
            &Sight {
                player: far,
                ..sight()
            },
            out,
        );
        tick(2001, &sight(), out);
        tick(2002, &sight(), out);
        job += 1;
        let car = [2000, job];
        let made = Some(Spawned {
            job,
            car: Some(car),
        });
        tick(
            2003,
            &Sight {
                spawned: made,
                ..sight()
            },
            out,
        );
        for ms in [2600, 3200, 3800, 4400, 5000, 5600] {
            let read = if ms < 3200 { &bare } else { &rec };
            tick(
                ms,
                &Sight {
                    read: Some(read),
                    ..sight()
                },
                out,
            );
        }
        tick(
            6000,
            &Sight {
                seated: Some(car),
                ..sight()
            },
            out,
        );
        assert_eq!(lot.parked().len(), 0);

        dispatch.request(at(t + 6000), &hangar, MAMMATUS).unwrap();
        let plane = Aircraft {
            handle: [3000, job],
            model: model_key("mammatus"),
            at: PAD,
            empty: true,
        };
        let done = Some(Spawned {
            job,
            car: Some(plane.handle),
        });
        for (ms, seen, spawned) in [
            (6000, false, None),
            (6001, false, None),
            (6002, true, done),
            (6003, true, None),
            (70_000, true, None),
        ] {
            out.clear();
            let seen: &[Aircraft] = if seen {
                std::slice::from_ref(&plane)
            } else {
                &[]
            };
            dispatch
                .tick(at(t + ms), &hangar, &field, seen, spawned, &mut Flat, out)
                .unwrap();
        }
    };
    cycle(1, &mut out);
    cycle(100_000, &mut out);
    let before = ALLOCS.get();
    for i in 2..2002u64 {
        cycle(i * 100_000, &mut out);
    }
    assert_eq!(ALLOCS.get() - before, 0, "allocation after warm-up");
}
