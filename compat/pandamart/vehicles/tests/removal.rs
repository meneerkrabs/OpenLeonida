mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_vehicles::*;

fn clear(item: Record) -> Inspection<'static> {
    Inspection {
        item,
        contents: Contents::Empty,
        on_page: true,
        nearby: Some(&[]),
        siblings: &[],
    }
}
fn gone(remaining: &[Guid]) -> Readback<'_> {
    Readback {
        site: site(),
        remaining,
        item_gone: true,
        trunk_gone: true,
        outcome: Outcome::Done,
    }
}

#[test]
fn remove_one_copy_only_after_review_and_two_consistent_reads() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 1, 1);
    let b = buy(&mut g, &cfg, 2, 2);
    let trunk = Contents::EmptyTrunk(guid(90));
    let t = g.review(at(3), a, trunk).unwrap();
    let siblings = [b.guid];
    let scan = Inspection {
        siblings: &siblings,
        contents: trunk,
        ..clear(a)
    };
    assert_eq!(g.confirm(at(1502), t, scan), Err(Error::TooSoon));
    let request = g.confirm(at(1503), t, scan).unwrap();
    assert_eq!(request.guid, a.guid);
    assert_eq!(g.confirm(at(1504), t, scan), Err(Error::Stale));
    assert_eq!(g.review(at(1504), b, Contents::Empty), Err(Error::Busy));
    assert!(!g.poll(at(1504), t, gone(&siblings)).unwrap());
    assert!(!g.poll(at(1505), t, gone(&siblings)).unwrap());
    assert!(!g.poll(at(1654), t, gone(&[])).unwrap());
    assert!(
        !g.poll(
            at(1804),
            t,
            Readback {
                trunk_gone: false,
                ..gone(&siblings)
            }
        )
        .unwrap()
    );
    assert!(!g.poll(at(1954), t, gone(&siblings)).unwrap());
    assert_eq!(g.wallet().count("bmx"), 2);
    assert!(g.poll(at(2104), t, gone(&siblings)).unwrap());
    assert_eq!(g.poll(at(2300), t, gone(&siblings)), Err(Error::Stale));
    assert_eq!(g.cars().collect::<Vec<_>>(), [b]);
    assert_eq!(g.wallet().count("bmx"), 1);
    assert_eq!(g.wallet().funds().cash, 2500);
    assert_eq!(buy(&mut g, &cfg, 2301, 3).location, a.location);
}

#[test]
fn unsafe_or_stale_reviews_never_submit() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 1, 1);
    assert!(g.review(at(1), a, Contents::Unsafe).is_err());
    assert!(g.review(at(1), a, Contents::EmptyTrunk(a.guid)).is_err());
    let t = g.review(at(1), a, Contents::Empty).unwrap();
    g.cancel(at(2), t).unwrap();
    assert_eq!(g.confirm(at(1600), t, clear(a)), Err(Error::Stale));
    let t = g.review(at(1601), a, Contents::Empty).unwrap();
    assert_eq!(g.confirm(at(16601), t, clear(a)), Err(Error::Stale));
    let nearby = [Live {
        handle: [2, 1],
        inventory: OWNER.inventory,
        tie: a.guid,
        model: quote(&cfg, "bmx", &title).unwrap().model,
    }];
    for (i, bad) in [
        Inspection {
            on_page: false,
            ..clear(a)
        },
        Inspection {
            nearby: None,
            ..clear(a)
        },
        Inspection {
            nearby: Some(&nearby),
            ..clear(a)
        },
        Inspection {
            contents: Contents::Unsafe,
            ..clear(a)
        },
        clear(Record { serial: 9, ..a }),
        clear(a.personal()),
    ]
    .into_iter()
    .enumerate()
    {
        let now = 17000 + i as u64 * 2000;
        let t = g.review(at(now), a, Contents::Empty).unwrap();
        assert!(g.confirm(at(now + 1500), t, bad).is_err());
        assert_eq!(g.confirm(at(now + 1600), t, clear(a)), Err(Error::Stale));
    }
    let t = g.review(at(30000), a, Contents::Empty).unwrap();
    g.confirm(at(31500), t, clear(a)).unwrap();
    assert_eq!(
        g.poll(
            at(31501),
            t,
            Readback {
                outcome: Outcome::Refused,
                ..gone(&[])
            }
        ),
        Err(Error::Refused)
    );
    let t = g.review(at(32000), a, Contents::Empty).unwrap();
    g.confirm(at(33500), t, clear(a)).unwrap();
    assert_eq!(g.poll(at(43500), t, gone(&[])), Err(Error::Uncertain));
    assert_eq!(
        g.review(at(43501), a, Contents::Empty),
        Err(Error::Uncertain)
    );
    assert_eq!(g.wallet().count("bmx"), 1);
}

#[test]
fn a_vanished_request_needs_the_grace_and_distinct_samples_even_at_clock_limit() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 1, 1);
    let t = g.review(at(2), a, Contents::Empty).unwrap();
    g.confirm(at(1502), t, clear(a)).unwrap();
    let missing = Readback {
        outcome: Outcome::Missing,
        ..gone(&[])
    };
    assert!(!g.poll(at(2852), t, missing).unwrap());
    assert!(!g.poll(at(3002), t, missing).unwrap());
    assert!(g.poll(at(3152), t, missing).unwrap());
    let b = buy(&mut g, &cfg, 3200, 2);
    let t = g.review(at(u64::MAX - 1500), b, Contents::Empty).unwrap();
    g.confirm(at(u64::MAX), t, clear(b)).unwrap();
    assert!(!g.poll(at(u64::MAX), t, gone(&[])).unwrap());
    assert!(!g.poll(at(u64::MAX), t, gone(&[])).unwrap());
    assert_eq!(g.wallet().count("bmx"), 1);
}
