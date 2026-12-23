//! Idle, driving, flying and standing at the counter allocate nothing.
mod common;
use common::*;
use pandamart_services::*;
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

/// The fake host's maps may allocate, so only the core's own tick is counted.
fn counted(r: &mut Rig, ticks: usize) -> usize {
    r.record = false;
    r.out.reserve(64);
    let mut total = 0;
    for _ in 0..ticks {
        r.ms += STEP;
        let sight = r.sight();
        let homes = r.homes();
        r.out.clear();
        let before = ALLOCS.get();
        r.services.tick(
            &sight,
            Host {
                world: &mut r.scene,
                loadout: &mut r.bag,
                wallet: &mut r.wallet,
                homes,
                cfg: &r.cfg,
                prices: pandamart_wallet::Prices::Normal,
                key: None,
            },
            &mut r.out,
        );
        total += ALLOCS.get() - before;
    }
    total
}

#[test]
fn steady_ticks_do_not_allocate() {
    let mut idle = rig();
    idle.insure();
    idle.step();
    assert_eq!(counted(&mut idle, 2000), 0, "idle");

    let mut counter = rig();
    counter.open_counter();
    assert_eq!(counted(&mut counter, 1000), 0, "counter");

    let mut ride = rig();
    ride.services.ask(Ride::Chauffeur).unwrap();
    ride.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Waiting)
    });
    assert_eq!(counted(&mut ride, 1000), 0, "waiting car");

    let mut drive = rig();
    drive.services.ask(Ride::Chauffeur).unwrap();
    drive.until(60_000, |r| {
        r.services.ride_phase() == Some(RidePhase::Approach)
    });
    assert_eq!(counted(&mut drive, 100), 0, "approaching car");

    let mut cruise = rig();
    cruise.services.ask(Ride::Helicopter).unwrap();
    cruise.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    let p = cruise.thing("swift").unwrap().1.body.pos;
    cruise.scene.player = [p[0] + 10.0, p[1], 3.0];
    cruise.step();
    cruise.press = Some(Channel::Ride);
    cruise.step();
    cruise.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Cruise)
    });
    assert_eq!(counted(&mut cruise, 200), 0, "cruising helicopter");

    let mut air = rig();
    air.services.ask(Ride::Helicopter).unwrap();
    air.until(60_000, |r| {
        r.services.flight_phase() == Some(FlightPhase::Waiting)
    });
    assert_eq!(counted(&mut air, 500), 0, "waiting helicopter");
}
