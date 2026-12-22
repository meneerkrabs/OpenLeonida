mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_vehicles::*;

#[test]
fn page_is_not_confirmation_or_delivery() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 1, 1);
    assert_eq!(g.valet(at(2), a, false, None), Err(Error::NotHome));
    let page = g.valet(at(3), a, true, Some([2, 4])).unwrap();
    let active = a.personal();
    let car = live(a);
    assert_eq!(page.model_hint, car.model as u32);
    assert_eq!(
        g.delivered(at(4), page.ticket, active, car),
        Err(Error::Stale)
    );
    g.cancel(at(5), page.ticket).unwrap();
    let next = g.valet(at(6), a, true, Some([2, 4])).unwrap();
    assert_eq!(g.request(at(7), page.ticket, a), Err(Error::Stale));
    g.request(at(8), next.ticket, a).unwrap();
    assert_eq!(g.request(at(8), next.ticket, a), Err(Error::Stale));
    assert_eq!(
        g.delivered(
            at(9),
            next.ticket,
            active,
            Live {
                handle: [2, 4],
                ..car
            }
        ),
        Err(Error::Identity)
    );
    for wrong in [
        Live {
            inventory: 0xc000_0002,
            ..car
        },
        Live {
            model: car.model + 1,
            ..car
        },
        Live {
            tie: guid(99),
            ..car
        },
    ] {
        assert_eq!(
            g.delivered(at(9), next.ticket, active, wrong),
            Err(Error::Identity)
        );
    }
    let wrong = Record {
        flags: PARKED,
        ..active
    };
    assert_eq!(
        g.delivered(at(9), next.ticket, wrong, car),
        Err(Error::Identity)
    );
    g.delivered(at(10), next.ticket, active, car).unwrap();
    assert_eq!(
        g.delivered(at(11), next.ticket, active, car),
        Err(Error::Stale)
    );
    assert_eq!(g.cars().next(), Some(active));
    assert_eq!(g.valet(at(12), active, true, None), Err(Error::Identity));
    assert_eq!(g.wallet().funds().cash, 2750);
    assert_eq!(g.wallet().log().len(), 1);
    g.park(at(13), a).unwrap();
    assert_eq!(g.cars().next(), Some(a));
}

#[test]
fn expired_or_cross_owner_callbacks_cannot_claim_a_street_car() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 1, 1);
    let page = g.valet(at(2), a, true, None).unwrap();
    assert_eq!(g.request(at(2), page.ticket, a), Err(Error::Stale));
    assert_eq!(g.request(at(120003), page.ticket, a), Err(Error::Stale));
    let page = g.valet(at(120004), a, true, None).unwrap();
    g.request(at(120005), page.ticket, a).unwrap();
    let changed = Frame {
        owner: Owner {
            actor: [8, 9],
            ..OWNER
        },
        ms: 120006,
    };
    assert_eq!(
        g.delivered(changed, page.ticket, a.personal(), live(a)),
        Err(Error::Stale)
    );
    assert_eq!(
        g.delivered(at(150006), page.ticket, a.personal(), live(a)),
        Err(Error::Stale)
    );
    assert_eq!(g.cars().next(), Some(a));
}
fn live(a: Record) -> Live {
    Live {
        inventory: OWNER.inventory,
        handle: [33, 44],
        model: quote(&Config::new(&Catalog::bundled()), "bmx", &title)
            .unwrap()
            .model,
        tie: [1, 9, a.guid[2], a.guid[3]],
    }
}
