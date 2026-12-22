mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_vehicles::*;
use pandamart_wallet::{Error as Payment, Wallet};

#[test]
fn first_free_bay_exact_receipt_and_distinct_copies() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 0, 1);
    assert_eq!(a.serial, 0x5bd1_e994);
    assert_eq!(
        a.location,
        Location::Parked(Bay {
            site: site(),
            slot: 0x2255_fa35
        })
    );
    let plan = g.plan(at(1), &cfg, "bmx", &title).unwrap();
    assert_eq!(plan.bay().slot, 0x1142_580e);
    assert_eq!(
        g.buy(
            at(1),
            &cfg,
            &title,
            plan.added(a.guid, 1),
            plan.parked(a.guid, 1)
        ),
        Err(Error::Duplicate)
    );
    let mut changed = plan.parked(guid(2), 1);
    changed.serial += 1;
    assert_eq!(
        g.buy(at(1), &cfg, &title, plan.added(guid(2), 1), changed),
        Err(Error::Identity)
    );
    let add = plan.added(guid(2), 1);
    // Another _valid_ copy of the same model cannot satisfy the move receipt.
    assert_eq!(
        g.buy(at(1), &cfg, &title, add, plan.parked(guid(3), 1)),
        Err(Error::Identity)
    );
    let b = buy(&mut g, &cfg, 1, 2);
    assert_eq!(
        g.buy(at(1), &cfg, &title, plan.added(guid(2), 1), b),
        Err(Error::Stale)
    );
    assert_eq!(g.wallet().count("bmx"), 2);
    assert_eq!(g.wallet().funds().cash, 2500);
    assert_eq!(g.cars().collect::<Vec<_>>(), [a, b]);
}

#[test]
fn refusal_before_charge() {
    let cat = Catalog::bundled();
    let mut cfg = Config::new(&cat);
    let mut g = Garage::new(
        OWNER,
        Wallet::new(77),
        &[Site {
            blocked: 3,
            ..site()
        }],
    )
    .unwrap();
    assert_eq!(g.plan(at(1), &cfg, "jet", &title), Err(Error::Aircraft));
    let plan = g.plan(at(1), &cfg, "bmx", &title).unwrap();
    let item = plan.parked(guid(1), 1);
    let stale = Frame {
        owner: Owner {
            generation: 2,
            ..OWNER
        },
        ms: 2,
    };
    assert_eq!(
        g.buy(stale, &cfg, &title, plan.added(guid(1), 1), item),
        Err(Error::Stale)
    );
    cfg.parse("bmx=9000", &mut |_| {});
    assert_eq!(
        g.buy(at(2), &cfg, &title, plan.added(guid(1), 1), item),
        Err(Error::Stale)
    );
    let plan = g.plan(at(3), &cfg, "bmx", &title).unwrap();
    assert_eq!(
        g.buy(at(3), &cfg, &title, plan.added(guid(1), 1), item),
        Err(Error::Payment(Payment::Short(6000)))
    );
    assert_eq!(g.wallet().log().len(), 0);
    cfg.parse("bmx=0", &mut |_| {});
    buy(&mut g, &cfg, 4, 1);
    assert_eq!(g.plan(at(5), &cfg, "bmx", &title), Err(Error::Full));
    assert_eq!(g.wallet().funds().cash, 3000);
}

#[test]
fn ambient_and_malformed_occupancy_never_create_free_bays() {
    let read = Container {
        property: 17,
        holder: guid(21),
        holder_slot: 0x8d67_a626,
        garage: guid(22),
        garage_slot: 0x48c2_6615,
        kind: 0x87d5_5cde,
    };
    assert!(
        Container {
            holder_slot: 0xbbaa_729f,
            ..read
        }
        .player(&[])
        .is_none()
    );
    let full = read.player(&[SLOTS[0], SLOTS[0]]).unwrap();
    assert_eq!(full.blocked, 3);
    let mut sites = [
        read.player(&[]).unwrap(),
        Container {
            garage: guid(23),
            ..read
        }
        .player(&[])
        .unwrap(),
    ];
    reserve(&mut sites, 17, SLOTS[1]);
    reserve(&mut sites, 17, SLOTS[1]);
    assert_eq!(sites[0].blocked, 2);
    assert_eq!(sites[1].blocked, 0);
    let mut g = Garage::new(OWNER, Wallet::new(77), &[full, sites[1]]).unwrap();
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    assert_eq!(
        g.plan(at(0), &cfg, "bmx", &title).unwrap().bay().site,
        sites[1]
    );
}
