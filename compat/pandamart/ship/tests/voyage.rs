use pandamart_core::{Catalog, Config};
use pandamart_ship::{
    Destination::*, Error, Goal, HOME, Item, Passenger, Point, Ship, Status, Water,
};
use std::time::Duration;

fn deep(_: Point) -> Water {
    Water::Depth(10.)
}

fn aboard() -> Ship {
    let mut s = Ship::new(15_000_000);
    s.buy(Item::Ship, &Config::new(&Catalog::bundled()))
        .unwrap();
    assert_eq!(s.sail(Keys, deep), Err(Error::WrongMode));
    s.board().unwrap();
    s
}

#[test]
fn six_captain_trips_end_at_v7_stops() {
    for (place, stop) in [
        (South, HOME),
        (OpenSea, [2600., -3300.]),
        (East, [2400., -1800.]),
        (Dalton, [-400., -3050.]),
        (Keys, [-2050., -5900.]),
        (Harbour, [150., -100.]),
    ] {
        let mut s = aboard();
        if place == South {
            s.sail(Keys, deep).unwrap();
            s.tick(Duration::MAX, deep).unwrap();
        }
        s.sail(place, deep).unwrap();
        let eta = s.eta();
        assert_eq!(s.status(), Status::UnderWay(Goal::Fixed(place)));
        assert!(eta > Duration::from_secs(1));
        assert_eq!(s.stop(), Some(stop));
        s.tick(Duration::from_secs(1), deep).unwrap();
        assert_eq!(s.eta(), eta - Duration::from_secs(1));
        assert_ne!(s.pose().xy, stop);
        s.tick(s.eta(), deep).unwrap();
        assert_eq!(s.status(), Status::Arrived(Goal::Fixed(place)));
        assert_eq!(s.pose().xy, stop);
        assert_eq!(s.eta(), Duration::ZERO);
        assert_eq!(s.passenger(), Passenger::Deck);
    }
}

#[test]
fn pilot_is_a_transfer_in_both_directions_not_a_straight_sailing_leg() {
    let mut s = aboard();
    let bank = [2390., -1650.];
    let basin = [150., -100.];
    // No water between bank and basin. Only the pilot may cross this gap.
    let coast = |[x, y]: Point| {
        if x < 2000. && y > -1600. && [x, y] != basin {
            Water::Land
        } else {
            deep([x, y])
        }
    };
    s.sail(Harbour, coast).unwrap();
    s.tick(s.eta() - Duration::from_millis(4100), coast)
        .unwrap();
    assert_eq!(s.status(), Status::HarbourPilot { inward: true });
    assert_eq!(s.sail(Keys, deep), Err(Error::PilotBusy));
    s.tick(Duration::from_millis(899), coast).unwrap();
    assert_eq!(s.pose().xy, bank);
    s.tick(Duration::from_millis(1), coast).unwrap();
    assert_eq!(s.pose().xy, basin);
    assert_eq!(s.pose().heading, 90.);
    s.tick(s.eta(), coast).unwrap();
    s.sail(South, coast).unwrap();
    assert_eq!(s.status(), Status::HarbourPilot { inward: false });
    s.tick(Duration::from_millis(4100), coast).unwrap();
    assert_eq!(s.pose().xy, bank);
    s.tick(s.eta(), coast).unwrap();
    assert_eq!(s.pose().xy, HOME);
}

#[test]
fn waypoint_uses_gta_heading_and_twelve_metres_per_second() {
    for (mark, direction) in [
        ([1620., -2600.], 270.),
        ([1380., -2600.], 90.),
        ([1500., -2480.], 0.),
        ([1500., -2720.], 180.),
    ] {
        let mut s = aboard();
        s.waypoint(Some(mark), |_| Water::Depth(3.)).unwrap();
        assert_eq!(s.stop(), Some(mark));
        assert_eq!(s.eta(), Duration::from_secs(10));
        s.tick(Duration::from_secs(5), deep).unwrap();
        assert_eq!(s.pose().heading, direction);
        assert_eq!(
            s.pose().xy,
            [(mark[0] + HOME[0]) / 2., (mark[1] + HOME[1]) / 2.]
        );
        s.tick(Duration::MAX, deep).unwrap();
        assert_eq!(s.pose().xy, mark);
        assert_eq!(s.status(), Status::Arrived(Goal::Waypoint));
    }
}

#[test]
fn rejected_orders_preserve_the_active_route_and_its_clock() {
    let mut s = aboard();
    s.sail(Keys, deep).unwrap();
    s.tick(Duration::from_secs(1), deep).unwrap();
    let before = (s.pose(), s.stop(), s.eta(), s.status());
    for bad in [
        None,
        Some([f32::NAN, 0.]),
        Some([0., 0.]),
        Some([150., -100.]),
        Some([-2750., 1500.]),
        Some([3501., 0.]),
    ] {
        assert!(matches!(s.waypoint(bad, deep), Err(Error::Waypoint(_))));
    }
    for (sample, reason) in [
        (Water::Land, Error::NoWater),
        (Water::Unknown, Error::UnknownDepth),
        (Water::Depth(f32::NAN), Error::UnknownDepth),
        (Water::Depth(2.99), Error::ShallowWater),
    ] {
        let water = |p: Point| {
            if p[0] > 1560. && p[0] < 1610. {
                sample
            } else {
                deep(p)
            }
        };
        assert_eq!(s.waypoint(Some([1690., -2650.]), water), Err(reason));
        assert_eq!(s.sail(East, water), Err(reason));
        assert_eq!((s.pose(), s.stop(), s.eta(), s.status()), before);
    }
    s.waypoint(Some([-400., -3050.]), deep).unwrap();
    assert_ne!(s.stop(), Some([-400., -3050.]));
    assert_eq!(s.status(), Status::UnderWay(Goal::Waypoint));
}

#[test]
fn fresh_depth_stops_even_a_large_tick_before_crossing_a_bank() {
    for dt in [Duration::from_millis(1), Duration::MAX] {
        let mut s = aboard();
        s.waypoint(Some([1620., -2600.]), deep).unwrap();
        let shoal = |p: Point| {
            if p[0] == 1560. {
                Water::Depth(1.)
            } else {
                deep(p)
            }
        };
        assert_eq!(s.tick(dt, shoal), Err(Error::ShallowWater));
        assert_eq!(s.pose().xy, HOME);
        assert_eq!(s.status(), Status::Waiting);
        assert_eq!(s.eta(), Duration::ZERO);
    }
}

#[test]
fn ashore_stops_the_captain_and_reboarding_keeps_the_last_pose() {
    use Passenger::*;
    use pandamart_ship::Action;
    assert_eq!(Ship::new(0).action(), Action::Buy);
    let mut s = aboard();
    assert_eq!(s.action(), Action::GoAshore);
    assert_eq!(s.board(), Err(Error::WrongMode));
    s.move_to(Helm).unwrap();
    assert_eq!(s.sail(Keys, deep), Err(Error::WrongMode));
    assert_eq!(s.move_to(Below), Err(Error::WrongMode));
    s.move_to(Deck).unwrap();
    s.sail(Keys, deep).unwrap();
    assert_eq!(s.move_to(Helm), Err(Error::WrongMode));
    s.move_to(Below).unwrap();
    s.tick(Duration::from_secs(60), deep).unwrap();
    assert_eq!(s.passenger(), Below);
    let at = s.pose();
    assert_ne!(at.xy, HOME);
    assert_eq!(s.ashore(), Ok([-1104.19, -2297.34, 2.4, 30.]));
    assert_eq!(s.passenger(), Away);
    assert_eq!(s.status(), Status::Waiting);
    assert_eq!(s.action(), Action::GoAboard);
    assert_eq!(s.ashore(), Err(Error::WrongMode));
    s.tick(Duration::MAX, deep).unwrap();
    s.board().unwrap();
    assert_eq!(s.pose(), at);
    assert_eq!(s.balance(), 0);
}

#[test]
fn repeat_fixed_skips_but_waypoint_replans() {
    let mut s = aboard();
    s.sail(East, deep).unwrap();
    s.tick(Duration::from_secs(10), deep).unwrap();
    assert_eq!(s.sail(East, |_| Water::Land), Err(Error::NoWater));
    assert_eq!(s.status(), Status::UnderWay(Goal::Fixed(East)));
    s.sail(East, deep).unwrap();
    assert_eq!(s.pose().xy, [2400., -1800.]);
    assert_eq!(s.status(), Status::Arrived(Goal::Fixed(East)));
    // East already lies on the harbour route. No return to HOME.
    s.sail(Harbour, deep).unwrap();
    assert!(s.eta() < Duration::from_secs(20));
    let mut s = aboard();
    for _ in 0..2 {
        s.waypoint(Some([1620., -2600.]), deep).unwrap();
        assert_eq!(s.pose().xy, HOME);
        assert_eq!(s.eta(), Duration::from_secs(10));
    }
}
#[test]
fn a_nearby_mark_still_needs_a_safe_landing() {
    let mut s = aboard();
    let near = [1517., -2600.];
    let land = |p| if p == near { Water::Land } else { deep(p) };
    assert_eq!(s.waypoint(Some(near), land), Err(Error::NoWater));
    assert_eq!(s.status(), Status::Waiting);
    s.waypoint(Some(near), deep).unwrap();
    assert_eq!(s.status(), Status::Arrived(Goal::Waypoint));
    assert_eq!(s.pose().xy, HOME);
    s.waypoint(Some([1518., -2600.]), deep).unwrap();
    assert_eq!(s.status(), Status::UnderWay(Goal::Waypoint));
}

#[test]
fn chunked_orders_yield_cancel_and_commit_only_a_complete_route() {
    use pandamart_ship::Planner;
    let mut s = aboard();
    s.sail(East, deep).unwrap();
    let before = (s.pose(), s.stop(), s.status(), s.eta());
    let mut planner = Planner::default();
    let keys = Some([-2050., -5900.]);
    {
        let mut job = s.plan_waypoint(&mut planner, keys).unwrap();
        assert!(!job.step(0, deep).unwrap());
        assert_eq!(job.work(), 0);
        assert!(!job.step(usize::MAX, deep).unwrap());
        assert_eq!(job.work(), 64);
    } // cancellation
    assert_eq!((s.pose(), s.stop(), s.status(), s.eta()), before);
    for (mark, reason) in [
        ([-2800., -5950.], Error::PlannerCapacity),
        ([-2050., -5900.], Error::UnknownDepth),
    ] {
        let mut job = s.plan_waypoint(&mut planner, Some(mark)).unwrap();
        let water = |p: Point| {
            if p == [-1950., -5950.] {
                Water::Unknown
            } else {
                deep(p)
            }
        };
        let result = loop {
            match job.step(13, water) {
                Ok(false) => continue,
                result => break result,
            }
        };
        assert_eq!(result, Err(reason));
        if reason == Error::PlannerCapacity {
            assert_eq!(job.tiles(), 32);
        }
        assert_eq!(job.step(64, deep), Err(reason));
        assert_eq!((s.pose(), s.stop(), s.status(), s.eta()), before);
    }
    let mut counts = None;
    for quota in [1, 7, 64, usize::MAX] {
        let mut job = s.plan_waypoint(&mut planner, keys).unwrap();
        loop {
            let start = job.work();
            let done = job.step(quota, deep).unwrap();
            let delta = job.work() - start;
            assert!((1..=quota.min(64)).contains(&delta));
            if done {
                break;
            }
            assert_eq!(delta, quota.min(64));
        }
        assert_eq!(job.tiles(), 27);
        assert!(job.step(1, |_| panic!()).unwrap());
        let work = job.work();
        assert_eq!(s.stop(), Some([-1950., -5950.]));
        let state = (work, s.eta());
        assert_eq!(*counts.get_or_insert(state), state);
    }
    s.tick(s.eta(), deep).unwrap();
    assert_eq!(s.pose().xy, [-1950., -5950.]);
    assert_eq!(s.status(), Status::Arrived(Goal::Waypoint));
}
