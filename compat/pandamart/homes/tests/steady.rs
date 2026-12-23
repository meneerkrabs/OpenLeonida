//! Four thousand steady ticks of every home core allocate nothing: at home with the room
//! furnished and the housekeeper at her post, at the stash and at a fridge, and on an owned
//! home's grounds with its guard already dealt with. The host's buffers are reserved once.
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
use pandamart_core::{Catalog, Config};
use pandamart_homes::life::{self, Life, Pressed};
use pandamart_homes::palmer::{self, Dock, Person};
use pandamart_homes::stash::{self, Stash};
use pandamart_homes::way::*;
use pandamart_homes::{Intent, Point};

fn no_status(
    _: &pandamart_homes::doors::Door,
    _: &[Intent],
) -> Option<pandamart_homes::doors::DoorStatus> {
    None
}

#[test]
fn four_thousand_steady_ticks_do_not_allocate() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut s = Sim::new(&[VICE_SEVEN_CONDO]);
    s.rooms.fixtures_mut().set(VICE_SEVEN_CONDO, "staff", true);
    assert!(s.enter(VICE_SEVEN_CONDO) < 600);
    s.run(120);
    assert!(s.staff.members().iter().all(|m| m.set_up));

    let mut wallet = funded(1_000_000);
    let mut stash = Stash::default();
    stash.set_main_home(VICE_SEVEN_CONDO);
    let mut life_core = Life::default();
    let mut dock = Dock::default();
    let deeds = Deeds::default();
    let watson = WAYS[way_of(WATSON).unwrap()].door();
    let grounds: Point = [watson[0], watson[1], watson[2]];
    let people = [Person {
        ped: [8, 1],
        model: 5,
        at: [grounds[0] + 90.0, grounds[1], grounds[2]],
    }];
    let fridge: Point = [1354.18, 1383.23, 11.31];
    let spot = stash::spot_of(VICE_SEVEN_CONDO).unwrap().at;

    // Belville's garage door at its hinge, and the Watson compound's guard (script thread).
    static LIVE: [pandamart_homes::doors::LiveDoor; 1] = [pandamart_homes::doors::LiveDoor {
        id: 2,
        handle: 0x02_0006,
        model: pandamart_homes::doors::PANELS[1].1,
        at: pandamart_homes::doors::PANELS[1].2,
    }];
    let mut access = pandamart_homes::doors::Access::default();
    let mut out: Vec<Intent> = Vec::with_capacity(256);
    let mut tick = |i: u64, s: &mut Sim, out: &mut Vec<Intent>| {
        let now = s.w.now + i * 100;
        out.clear();
        access.tick(
            now,
            Some(BELVILLE),
            [
                pandamart_homes::doors::PANELS[1].2[0],
                pandamart_homes::doors::PANELS[1].2[1] + 5.0,
                pandamart_homes::doors::PANELS[1].2[2],
            ],
            &LIVE,
            no_status,
            out,
        );
        with_entry_sight!(s.w, |sight| s.entry.tick(
            at(now),
            sight,
            &s.deeds,
            &mut s.rooms,
            out
        ));
        let inside = s.entry.inside_home();
        let arriving = s.entry.entering_home();
        with_room_sight!(s.w, inside, arriving, |sight| s.rooms.tick(now, sight, out));
        let room_home = s.room_home();
        let fixtures = s.rooms.fixtures();
        with_staff_sight!(s.w, room_home, inside, |sight| s
            .staff
            .tick(now, sight, fixtures, out));
        let pos = if i % 200 < 100 { fridge } else { spot };
        stash.tick(
            now,
            &stash::Sight {
                pos,
                inside,
                pressed: false,
                table: None,
            },
            &mut wallet,
            out,
        );
        let sight = life::Sight {
            me: s.w.me,
            pos,
            home: inside,
            fixtures,
            ..life::Sight::default()
        };
        life_core.tick(at(now), &cfg, &sight, Pressed::default(), &mut wallet, out);
        let count = |k: u32| k == WATSON;
        let guard = palmer::Sight {
            me: s.w.me,
            pos: grounds,
            generation: 1,
            ready: true,
            free: true,
            count: &count,
            people: &people,
            ..palmer::Sight::default()
        };
        dock.tick(now, &guard, &deeds, out);
    };
    // One warm-up lap reserves every buffer and reads every table.
    for i in 0..400 {
        tick(i, &mut s, &mut out);
    }
    let before = ALLOCS.get();
    for i in 400..4400 {
        tick(i, &mut s, &mut out);
    }
    assert_eq!(ALLOCS.get() - before, 0, "allocation in a steady tick");
}
